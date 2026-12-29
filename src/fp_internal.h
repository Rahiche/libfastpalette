#ifndef FP_INTERNAL_H
#define FP_INTERNAL_H

#include "fast_palette.h"
#include <string.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#  include <arm_neon.h>
#  define FP_INTERNAL_NEON 1
#endif

#define FP_ERR_NEED_FALLBACK -10

#define FP_HIST_BITS 5
#define FP_HIST_MAX  32
#define FP_HIST_SIDE 33
#define FP_HIST_SIZE (33 * 33 * 33) /* 35,937 cells */

/* Open-addressed L1-resident hash table for exact-palette early exit */
#define FP_EXACT_HT_SIZE 512u
#define FP_EXACT_HT_MASK (FP_EXACT_HT_SIZE - 1u)

typedef struct {
  /* 5-bit 3D Wu histogram & cumulative moment arrays (~842 KB, L2-resident) */
  uint32_t wt[FP_HIST_SIZE];
  uint32_t mr[FP_HIST_SIZE];
  uint32_t mg[FP_HIST_SIZE];
  uint32_t mb[FP_HIST_SIZE];
  double   m2[FP_HIST_SIZE];

  /* Exact-palette L1 fast path (stops immediately once unique > exact_limit) */
  uint32_t exact_keys[FP_EXACT_HT_SIZE];
  uint32_t exact_counts[FP_EXACT_HT_SIZE];
  uint32_t exact_unique;
  uint32_t exact_limit;
  uint8_t  exact_overflow;

  /* Single-pass metadata */
  uint32_t total_pixels;
  uint32_t chroma_diff;
  uint32_t gray[256]; /* Exact 8-bit monochrome histogram while chroma_diff == 0 (1 KB) */
} FpHist;

static inline int fp_hist_index(int r, int g, int b) {
  return (r * 33 + g) * 33 + b;
}

static inline void fp_hist_init(FpHist* h, uint32_t max_colors) {
  memset(h, 0, sizeof(*h));
  h->exact_limit = max_colors > FP_MAX_COLORS ? FP_MAX_COLORS : max_colors;
}

static inline void fp_hist_track_exact(FpHist* h, uint8_t r, uint8_t g, uint8_t b, uint32_t w) {
  uint32_t key = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  uint32_t slot = ((key * 2654435761u) >> 23) & FP_EXACT_HT_MASK;
  for (uint32_t probe = 0; probe < FP_EXACT_HT_SIZE; ++probe) {
    uint32_t k = h->exact_keys[slot];
    if (k == key) {
      h->exact_counts[slot] += w;
      return;
    }
    if (k == 0u) {
      if (h->exact_unique >= h->exact_limit) {
        h->exact_overflow = 1;
        return;
      }
      h->exact_keys[slot] = key;
      h->exact_counts[slot] = w;
      h->exact_unique++;
      return;
    }
    slot = (slot + 1u) & FP_EXACT_HT_MASK;
  }
  h->exact_overflow = 1;
}

static inline void fp_hist_add_rgb(FpHist* h, uint8_t r, uint8_t g, uint8_t b) {
  int ir = (r >> 3) + 1;
  int ig = (g >> 3) + 1;
  int ib = (b >> 3) + 1;
  int idx = fp_hist_index(ir, ig, ib);

  h->wt[idx] += 1u;
  h->mr[idx] += (uint32_t)r;
  h->mg[idx] += (uint32_t)g;
  h->mb[idx] += (uint32_t)b;
  h->m2[idx] += (double)((uint32_t)r * r + (uint32_t)g * g + (uint32_t)b * b);

  h->total_pixels += 1u;
  h->chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
  if (h->chroma_diff == 0u) h->gray[r] += 1u;
  if (!h->exact_overflow) {
    fp_hist_track_exact(h, r, g, b, 1u);
  }
}

static inline void fp_hist_add_rgb_w(FpHist* h, uint8_t r, uint8_t g, uint8_t b, uint32_t w) {
  if (w == 0u) return;
  int ir = (r >> 3) + 1;
  int ig = (g >> 3) + 1;
  int ib = (b >> 3) + 1;
  int idx = fp_hist_index(ir, ig, ib);

  h->wt[idx] += w;
  h->mr[idx] += (uint32_t)r * w;
  h->mg[idx] += (uint32_t)g * w;
  h->mb[idx] += (uint32_t)b * w;
  h->m2[idx] += (double)w * (double)((uint32_t)r * r + (uint32_t)g * g + (uint32_t)b * b);

  h->total_pixels += w;
  h->chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
  if (h->chroma_diff == 0u) h->gray[r] += w;
  if (!h->exact_overflow) {
    fp_hist_track_exact(h, r, g, b, w);
  }
}

/* Subtract a previously emitted RGB weight from FpHist (exact conservation for SparseAC-DC) */
static inline void fp_hist_sub_rgb_w(FpHist* h, uint8_t r, uint8_t g, uint8_t b, uint32_t w) {
  if (w == 0u) return;
  int idx = fp_hist_index((r >> 3) + 1, (g >> 3) + 1, (b >> 3) + 1);
  if (h->wt[idx] >= w) {
    h->wt[idx] -= w;
    h->mr[idx] -= (uint32_t)r * w;
    h->mg[idx] -= (uint32_t)g * w;
    h->mb[idx] -= (uint32_t)b * w;
    h->m2[idx] -= (double)w * (double)((uint32_t)r * r + (uint32_t)g * g + (uint32_t)b * b);
    if (h->m2[idx] < 0.0) h->m2[idx] = 0.0;
    if (h->total_pixels >= w) h->total_pixels -= w;
  } else {
    uint32_t d = h->wt[idx];
    h->wt[idx] = 0u;
    h->mr[idx] = 0u;
    h->mg[idx] = 0u;
    h->mb[idx] = 0u;
    h->m2[idx] = 0.0;
    if (h->total_pixels >= d) h->total_pixels -= d;
  }
  /* Disable exact early-exit cache once modified */
  h->exact_overflow = 1;
}

typedef struct {
  uint32_t w;
  uint32_t r;
  uint32_t g;
  uint32_t b;
} FpL1Bin;

/* Direct 64 KiB L1-resident AoS histogram (12x smaller than FpHist, zero FP64 m2) */
typedef struct {
  FpL1Bin  bins[4096];
  uint32_t exact_keys[FP_EXACT_HT_SIZE];
  uint32_t exact_counts[FP_EXACT_HT_SIZE];
  uint32_t exact_unique;
  uint32_t exact_limit;
  uint8_t  exact_overflow;
  uint32_t total_pixels;
  uint32_t chroma_diff;
  uint32_t gray[256];
} FpL1Hist;

static inline void fp_l1_init(FpL1Hist* h, uint32_t max_colors) {
  memset(h, 0, sizeof(*h));
  h->exact_limit = max_colors > FP_MAX_COLORS ? FP_MAX_COLORS : max_colors;
}

static inline void fp_l1_track_exact(FpL1Hist* h, uint8_t r, uint8_t g, uint8_t b, uint32_t w) {
  uint32_t key = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
  uint32_t slot = ((key * 2654435761u) >> 23) & FP_EXACT_HT_MASK;
  for (uint32_t probe = 0; probe < FP_EXACT_HT_SIZE; ++probe) {
    uint32_t k = h->exact_keys[slot];
    if (k == key) {
      h->exact_counts[slot] += w;
      return;
    }
    if (k == 0u) {
      if (h->exact_unique >= h->exact_limit) {
        h->exact_overflow = 1;
        return;
      }
      h->exact_keys[slot] = key;
      h->exact_counts[slot] = w;
      h->exact_unique++;
      return;
    }
    slot = (slot + 1u) & FP_EXACT_HT_MASK;
  }
  h->exact_overflow = 1;
}

static inline void fp_l1_add_rgb(FpL1Hist* h, uint8_t r, uint8_t g, uint8_t b) {
  uint32_t idx = (((uint32_t)r >> 4) << 8) | (((uint32_t)g >> 4) << 4) | ((uint32_t)b >> 4);
#if defined(FP_INTERNAL_NEON)
  uint32x4_t cur = vld1q_u32(&h->bins[idx].w);
  uint32x4_t add = {1u, (uint32_t)r, (uint32_t)g, (uint32_t)b};
  vst1q_u32(&h->bins[idx].w, vaddq_u32(cur, add));
#else
  h->bins[idx].w += 1u;
  h->bins[idx].r += (uint32_t)r;
  h->bins[idx].g += (uint32_t)g;
  h->bins[idx].b += (uint32_t)b;
#endif
  h->total_pixels += 1u;
  h->chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
  if (h->chroma_diff == 0u) h->gray[r] += 1u;
  if (!h->exact_overflow) {
    fp_l1_track_exact(h, r, g, b, 1u);
  }
}

static inline void fp_l1_add_rgb_w(FpL1Hist* h, uint8_t r, uint8_t g, uint8_t b, uint32_t w) {
  if (w == 0u) return;
  uint32_t idx = (((uint32_t)r >> 4) << 8) | (((uint32_t)g >> 4) << 4) | ((uint32_t)b >> 4);
  h->bins[idx].w += w;
  h->bins[idx].r += (uint32_t)r * w;
  h->bins[idx].g += (uint32_t)g * w;
  h->bins[idx].b += (uint32_t)b * w;
  h->total_pixels += w;
  h->chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
  if (h->chroma_diff == 0u) h->gray[r] += w;
  if (!h->exact_overflow) {
    fp_l1_track_exact(h, r, g, b, w);
  }
}

/* Quantize an accumulated histogram into out_colors (sorted descending by population). */
int32_t fp_quantize_hist(
    FpHist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

/* Compressed-domain JPEG decoder directly into FpHist (supports SparseAC-DC via FP_FLAG_SPARSE_AC). */
int32_t fp_decode_jpeg_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info);

/* Bit-exact parallel SyncDC-JPEG decoder for non-restart Baseline JPEGs (returns FP_OK or fallback). */
int32_t fp_decode_jpeg_syncdc_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info);

/* Streaming zero-framebuffer PNG decoder directly into FpHist. */
int32_t fp_decode_png_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info);

/* Streaming zero-framebuffer GIF (GIF87a/89a) palette-index decoder. */
int32_t fp_decode_gif_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info);

/* Streaming zero-framebuffer uncompressed BMP (8/24/32-bit) decoder. */
int32_t fp_decode_bmp_to_hist(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpHist* hist,
    FpImageInfo* info);

/* Color conversions shared across modules */
void     fp_srgb_f32_to_oklab(float r, float g, float b, float* out_L, float* out_a, float* out_b);
uint32_t fp_oklab_to_argb(float L, float a, float b);
void     fp_srgb_f32_to_din99d(float r, float g, float b, float* out_L, float* out_a, float* out_b);
uint32_t fp_din99d_to_argb(float L99, float a99, float b99);

/* L1-Resident 64 KiB AoS Exact-Moment Lattice + Oblique PCA (Oklab or DIN99d) */
int32_t fp_quantize_oklab_pca_raw(
    const uint8_t* pixels,
    size_t len,
    uint32_t width,
    uint32_t height,
    int channel_fmt, /* 0=RGBA, 1=BGRA, 2=RGB, 3=ARGB32 */
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

/* Direct-L1 64 KiB decoder entry points (zero 842 KiB FpHist allocation) */
int32_t fp_decode_jpeg_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info);

int32_t fp_decode_jpeg_syncdc_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info);

int32_t fp_decode_png_to_l1(
    const uint8_t* data,
    size_t len,
    uint32_t flags,
    FpL1Hist* l1,
    FpImageInfo* info);

int32_t fp_quantize_l1_hist(
    FpL1Hist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

int32_t fp_quantize_oklab_pca_hist(
    FpHist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

/* Audit results belong to the calling thread. In particular, a progressive
 * fallback must not queue behind an unrelated SyncDC job to publish them. */
#if defined(_MSC_VER)
#  define FP_THREAD_LOCAL __declspec(thread)
#elif defined(__GNUC__) || defined(__clang__)
#  define FP_THREAD_LOCAL __thread
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  define FP_THREAD_LOCAL _Thread_local
#else
#  define FP_THREAD_LOCAL /* single-threaded C99 targets */
#endif
typedef struct {
  int      eligible;          /* 1 if SyncDC ran, 0 if rejected to sequential fallback */
  int      reject_code;       /* 0=ok, 1=bad_hdr, 2=progressive, 3=dri, 4=not_3comp, 5=small_dim, 6=small_scan, 7=other, 8=low_cpu */
  int      threads;
  int      mcu_blocks;        /* 6=4:2:0, 4=4:2:2, 3=4:4:4 */
  uint32_t width;
  uint32_t height;
  size_t   scan_bytes;
  int      num_cuts;          /* threads - 1 interior seams */
  size_t   cut_offset[8];     /* byte offset from start of entropy scan */
  int      picked_phase[8];   /* phase chosen by sdc_pick_phase for slice k */
  int      n_head_ck[8];      /* checkpoints recorded by slice k */
  int      blind_lock[8];     /* 1 if slice k-1 matched slice k checkpoint before fallback */
  int      matched_ci[8];     /* matched checkpoint index (-1 if fallback) */
  int      fallback_used[8];  /* 1 if continuation fallback ran across cut k */
  int      fallback_rejoin[8];/* 1 if fallback rejoined slice k+1 */
} FpSyncDcDiag;

typedef struct {
  int      is_progressive;
  int      fast_path_taken;   /* 1 if decode_progressive_dc_direct ran */
  int      used_dc_grid;      /* 1 if multi-scan dc_grid fallback ran */
  int      num_comps;
  int      scan0_ns;
  int      scan0_ss;
  int      scan0_se;
  int      scan0_ah;
  int      scan0_al;
  int      scans_visited;
  size_t   bytes_total;
  size_t   bytes_consumed;    /* furthest byte offset read in input buffer */
} FpProgDiag;

int fp_syncdc_last_diag(FpSyncDcDiag* out);
int fp_jpeg_last_prog_diag(FpProgDiag* out);

#endif /* FP_INTERNAL_H */
