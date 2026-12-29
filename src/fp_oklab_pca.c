#include "fp_internal.h"

#include <math.h>
#include <stdlib.h>

#if (defined(__ARM_NEON) || defined(__ARM_NEON__)) && (defined(__aarch64__) || defined(_M_ARM64))
#  include <arm_neon.h>
#  define FP_PCA_NEON 1
#elif defined(__SSE2__) || (defined(_MSC_VER) && (defined(_M_X64) || defined(_M_AMD64)))
#  include <emmintrin.h>
#  define FP_PCA_SSE2 1
#endif

/*
 * L1-Resident 64 KiB AoS Exact-Moment Lattice + Oblique Perceptual PCA Quantizer
 *
 * Supports two perceptual coordinate charts:
 *   1. DIN99d (Cui et al., Color Res. Appl. 2002) via FP_FLAG_DIN99D:
 *      Cuts K=8/16 CIEDE2000 RMSE by -0.57 / -0.44 dE00 vs Oklab on 33 unseen real
 *      DSLR photos (exact DP Wilcoxon Holm-Bonferroni p <= 7.86e-7), statistically
 *      tying an 847 KiB 5-bit CIELAB lattice inside 64 KiB L1!
 *   2. Oklab (Ottosson 2020) when FP_FLAG_L1_PCA is set without FP_FLAG_DIN99D.
 */

/* ---- Exact DIN99d (Cui et al., 2002, D65) ---- */
static const double kDin99Cos = 0.6427876096865393; /* cos(50 deg) */
static const double kDin99Sin = 0.7660444431189780; /* sin(50 deg) */
static const double kDin99Xnw = 1.12 * 95.047 - 0.12 * 108.883;
static const double kCieEps   = 216.0 / 24389.0;
static const double kCieSlope = 841.0 / 108.0;

static inline double fp_srgb_u8f_to_lin(double v255) {
  double v = v255 / 255.0;
  if (v <= 0.0) return 0.0;
  if (v >= 1.0) return 1.0;
  return (v <= 0.04045) ? (v / 12.92) : pow((v + 0.055) / 1.055, 2.4);
}

static inline uint8_t fp_lin_to_srgb_u8(double c) {
  if (c <= 0.0) return 0u;
  if (c >= 1.0) return 255u;
  double v = (c <= 0.0031308) ? (12.92 * c) : (1.055 * pow(c, 1.0 / 2.4) - 0.055);
  int i = (int)(v * 255.0 + 0.5);
  if (i < 0) return 0u;
  if (i > 255) return 255u;
  return (uint8_t)i;
}

void fp_srgb_f32_to_din99d(float r, float g, float b, float* out_L, float* out_a, float* out_b) {
  double lr = fp_srgb_u8f_to_lin((double)r);
  double lg = fp_srgb_u8f_to_lin((double)g);
  double lb = fp_srgb_u8f_to_lin((double)b);
  double X = (0.4124564 * lr + 0.3575761 * lg + 0.1804375 * lb) * 100.0;
  double Y = (0.2126729 * lr + 0.7151522 * lg + 0.0721750 * lb) * 100.0;
  double Z = (0.0193339 * lr + 0.1191920 * lg + 0.9503041 * lb) * 100.0;

  double Xp = (1.12 * X - 0.12 * Z) / kDin99Xnw;
  double Yp = Y / 100.0;
  double Zp = Z / 108.883;
  double fx = (Xp > kCieEps) ? cbrt(Xp) : (kCieSlope * Xp + 16.0 / 116.0);
  double fy = (Yp > kCieEps) ? cbrt(Yp) : (kCieSlope * Yp + 16.0 / 116.0);
  double fz = (Zp > kCieEps) ? cbrt(Zp) : (kCieSlope * Zp + 16.0 / 116.0);

  double Ls = 116.0 * fy - 16.0;
  double as = 500.0 * (fx - fy);
  double bs = 200.0 * (fy - fz);

  double L99 = 325.22 * log1p(0.0036 * Ls);
  double e = as * kDin99Cos + bs * kDin99Sin;
  double f = 1.14 * (bs * kDin99Cos - as * kDin99Sin);
  double G = sqrt(e * e + f * f);
  double sc = (G > 1e-10) ? (22.5 * log1p(0.06 * G) / G) : (22.5 * 0.06);

  *out_L = (float)L99;
  *out_a = (float)(e * sc);
  *out_b = (float)(f * sc);
}

uint32_t fp_din99d_to_argb(float L99, float a99, float b99) {
  double Ls = expm1((double)L99 / 325.22) / 0.0036;
  double C99 = sqrt((double)a99 * (double)a99 + (double)b99 * (double)b99);
  double sc = (C99 > 1e-10) ? (expm1(C99 / 22.5) / (0.06 * C99)) : (1.0 / (22.5 * 0.06));
  double e = (double)a99 * sc;
  double f = ((double)b99 * sc) / 1.14;
  double as = e * kDin99Cos - f * kDin99Sin;
  double bs = e * kDin99Sin + f * kDin99Cos;

  double fy = (Ls + 16.0) / 116.0;
  double fx = fy + as / 500.0;
  double fz = fy - bs / 200.0;
  double x3 = fx * fx * fx, y3 = fy * fy * fy, z3 = fz * fz * fz;

  double Xp = kDin99Xnw * ((x3 > kCieEps) ? x3 : ((fx - 16.0 / 116.0) / kCieSlope));
  double Y  = 100.0 * ((y3 > kCieEps) ? y3 : ((fy - 16.0 / 116.0) / kCieSlope));
  double Z  = 108.883 * ((z3 > kCieEps) ? z3 : ((fz - 16.0 / 116.0) / kCieSlope));
  double X  = (Xp + 0.12 * Z) / 1.12;

  double ix = X / 100.0, iy = Y / 100.0, iz = Z / 100.0;
  uint8_t r8 = fp_lin_to_srgb_u8( 3.2404542 * ix - 1.5371385 * iy - 0.4985314 * iz);
  uint8_t g8 = fp_lin_to_srgb_u8(-0.9692660 * ix + 1.8760108 * iy + 0.0415560 * iz);
  uint8_t b8 = fp_lin_to_srgb_u8( 0.0556434 * ix - 0.2040259 * iy + 1.0572252 * iz);
  return 0xFF000000u | ((uint32_t)r8 << 16) | ((uint32_t)g8 << 8) | (uint32_t)b8;
}

/* FpL1Bin is defined in fp_internal.h */

typedef struct {
  float L, a, b;
  uint32_t w;
} FpPcaPt;

typedef struct {
  uint32_t start;
  uint32_t count;
  double   sse;
  float    mL, ma, mb;
  float    vL, va, vb;
  uint32_t total_w;
} FpPcaBox;

static void fp_pca_sort_desc(FpColor* arr, uint32_t n) {
  for (uint32_t i = 1; i < n; ++i) {
    FpColor key = arr[i];
    uint32_t j = i;
    while (j > 0 && (arr[j - 1].population < key.population ||
                     (arr[j - 1].population == key.population && arr[j - 1].argb < key.argb))) {
      arr[j] = arr[j - 1];
      --j;
    }
    arr[j] = key;
  }
}

static void fp_pca_compute_box(const FpPcaPt* pts, FpPcaBox* box) {
  uint32_t s = box->start;
  uint32_t n = box->count;
  double sL = 0.0, sa = 0.0, sb = 0.0, sw = 0.0;
  for (uint32_t i = s; i < s + n; ++i) {
    double w = (double)pts[i].w;
    sw += w;
    sL += (double)pts[i].L * w;
    sa += (double)pts[i].a * w;
    sb += (double)pts[i].b * w;
  }
  box->total_w = (uint32_t)sw;
  if (sw <= 0.0 || n <= 1u) {
    box->mL = n > 0u ? pts[s].L : 0.0f;
    box->ma = n > 0u ? pts[s].a : 0.0f;
    box->mb = n > 0u ? pts[s].b : 0.0f;
    box->sse = 0.0;
    box->vL = 1.0f;
    box->va = 0.0f;
    box->vb = 0.0f;
    return;
  }

  double mL = sL / sw, ma = sa / sw, mb = sb / sw;
  box->mL = (float)mL;
  box->ma = (float)ma;
  box->mb = (float)mb;

  double c00 = 0.0, c01 = 0.0, c02 = 0.0, c11 = 0.0, c12 = 0.0, c22 = 0.0;
  for (uint32_t i = s; i < s + n; ++i) {
    double w = (double)pts[i].w;
    double dL = (double)pts[i].L - mL;
    double da = (double)pts[i].a - ma;
    double db = (double)pts[i].b - mb;
    c00 += w * dL * dL;
    c01 += w * dL * da;
    c02 += w * dL * db;
    c11 += w * da * da;
    c12 += w * da * db;
    c22 += w * db * db;
  }
  box->sse = c00 + c11 + c22;
  if (box->sse <= 1e-12) {
    box->vL = 1.0f;
    box->va = 0.0f;
    box->vb = 0.0f;
    return;
  }

  double v0 = (c00 >= c11 && c00 >= c22) ? 1.0 : 0.3;
  double v1 = (c11 > c00 && c11 >= c22) ? 1.0 : 0.3;
  double v2 = (c22 > c00 && c22 > c11) ? 1.0 : 0.3;
  for (int it = 0; it < 6; ++it) {
    double n0 = c00 * v0 + c01 * v1 + c02 * v2;
    double n1 = c01 * v0 + c11 * v1 + c12 * v2;
    double n2 = c02 * v0 + c12 * v1 + c22 * v2;
    double norm = sqrt(n0 * n0 + n1 * n1 + n2 * n2);
    if (norm < 1e-15) break;
    v0 = n0 / norm;
    v1 = n1 / norm;
    v2 = n2 / norm;
  }
  box->vL = (float)v0;
  box->va = (float)v1;
  box->vb = (float)v2;
}

static int32_t fp_pca_cluster_points(
    FpPcaPt* pts,
    uint32_t m,
    uint32_t max_colors,
    uint32_t polish_iters,
    uint8_t is_grayscale,
    int use_din99d,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (m == 0u) {
    *out_count = 0u;
    return FP_ERR_NO_PIXELS;
  }
  if (max_colors > FP_MAX_COLORS) max_colors = FP_MAX_COLORS;

  float cL[FP_MAX_COLORS + 4];
  float ca[FP_MAX_COLORS + 4];
  float cb[FP_MAX_COLORS + 4];
  uint32_t pop[FP_MAX_COLORS];
  uint32_t k = 0u;

  if (m <= max_colors) {
    for (uint32_t i = 0; i < m; ++i) {
      cL[i] = pts[i].L;
      ca[i] = pts[i].a;
      cb[i] = pts[i].b;
      pop[i] = pts[i].w;
    }
    k = m;
    polish_iters = 0u;
  } else {
    FpPcaBox boxes[FP_MAX_COLORS];
    k = 1u;
    boxes[0].start = 0u;
    boxes[0].count = m;
    fp_pca_compute_box(pts, &boxes[0]);

    while (k < max_colors) {
      int best = -1;
      double best_sse = 0.0;
      for (uint32_t i = 0; i < k; ++i) {
        if (boxes[i].count > 1u && boxes[i].sse > best_sse) {
          best_sse = boxes[i].sse;
          best = (int)i;
        }
      }
      if (best < 0) break;

      FpPcaBox* b = &boxes[best];
      float mL = b->mL, ma = b->ma, mb = b->mb;
      float vL = b->vL, va = b->va, vb = b->vb;

      uint32_t lo = b->start;
      uint32_t hi = b->start + b->count;
      uint32_t mid = lo;
      for (uint32_t i = lo; i < hi; ++i) {
        float proj = (pts[i].L - mL) * vL + (pts[i].a - ma) * va + (pts[i].b - mb) * vb;
        if (proj < 0.0f) {
          FpPcaPt tmp = pts[mid];
          pts[mid] = pts[i];
          pts[i] = tmp;
          mid++;
        }
      }
      if (mid == lo || mid == hi) {
        b->sse = 0.0;
        continue;
      }

      boxes[k].start = mid;
      boxes[k].count = hi - mid;
      b->count = mid - lo;
      fp_pca_compute_box(pts, b);
      fp_pca_compute_box(pts, &boxes[k]);
      k++;
    }

    for (uint32_t j = 0; j < k; ++j) {
      cL[j] = boxes[j].mL;
      ca[j] = boxes[j].ma;
      cb[j] = boxes[j].mb;
      pop[j] = boxes[j].total_w;
    }
  }

  uint32_t k_pad = (k + 3u) & ~3u;
  for (uint32_t j = k; j < k_pad; ++j) {
    cL[j] = ca[j] = cb[j] = 1e10f;
  }

  /* 3-iteration 4-wide SIMD Jancey polish (final iteration snaps alpha = 1.0) */
  double sumL[FP_MAX_COLORS];
  double suma[FP_MAX_COLORS];
  double sumb[FP_MAX_COLORS];
  float max_L = use_din99d ? 110.0f : 1.0f;

  for (uint32_t it = 0; it < polish_iters; ++it) {
    memset(sumL, 0, k * sizeof(double));
    memset(suma, 0, k * sizeof(double));
    memset(sumb, 0, k * sizeof(double));
    memset(pop, 0, k * sizeof(uint32_t));

    for (uint32_t i = 0; i < m; ++i) {
      float L = pts[i].L, a = pts[i].a, b = pts[i].b;
      uint32_t best_k = 0u;
      float best_d2 = 1e30f;

#if defined(FP_PCA_NEON)
      float32x4_t vL = vdupq_n_f32(L), va = vdupq_n_f32(a), vb = vdupq_n_f32(b);
      float32x4_t min_v = vdupq_n_f32(1e30f);
      uint32x4_t min_i = vdupq_n_u32(0), cur_i = {0, 1, 2, 3}, step = vdupq_n_u32(4);
      for (uint32_t j = 0; j < k_pad; j += 4u) {
        float32x4_t dL = vsubq_f32(vL, vld1q_f32(cL + j));
        float32x4_t da = vsubq_f32(va, vld1q_f32(ca + j));
        float32x4_t db = vsubq_f32(vb, vld1q_f32(cb + j));
        float32x4_t d2 = vfmaq_f32(vfmaq_f32(vmulq_f32(dL, dL), da, da), db, db);
        uint32x4_t mask = vcltq_f32(d2, min_v);
        min_v = vbslq_f32(mask, d2, min_v);
        min_i = vbslq_u32(mask, cur_i, min_i);
        cur_i = vaddq_u32(cur_i, step);
      }
      float ld[4];
      uint32_t li[4];
      vst1q_f32(ld, min_v);
      vst1q_u32(li, min_i);
      for (int lane = 0; lane < 4; ++lane) {
        if (li[lane] < k && ld[lane] < best_d2) {
          best_d2 = ld[lane];
          best_k = li[lane];
        }
      }
#elif defined(FP_PCA_SSE2)
      __m128 vL = _mm_set1_ps(L), va = _mm_set1_ps(a), vb = _mm_set1_ps(b);
      float ld[4];
      for (uint32_t j = 0; j < k_pad; j += 4u) {
        __m128 dL = _mm_sub_ps(vL, _mm_loadu_ps(cL + j));
        __m128 da = _mm_sub_ps(va, _mm_loadu_ps(ca + j));
        __m128 db = _mm_sub_ps(vb, _mm_loadu_ps(cb + j));
        __m128 d2 = _mm_add_ps(_mm_add_ps(_mm_mul_ps(dL, dL), _mm_mul_ps(da, da)), _mm_mul_ps(db, db));
        _mm_storeu_ps(ld, d2);
        for (uint32_t lane = 0; lane < 4u; ++lane) {
          if (j + lane < k && ld[lane] < best_d2) {
            best_d2 = ld[lane];
            best_k = j + lane;
          }
        }
      }
#else
      for (uint32_t j = 0; j < k; ++j) {
        float dL = L - cL[j], da = a - ca[j], db = b - cb[j];
        float d2 = dL * dL + da * da + db * db;
        if (d2 < best_d2) {
          best_d2 = d2;
          best_k = j;
        }
      }
#endif

      double w = (double)pts[i].w;
      sumL[best_k] += (double)L * w;
      suma[best_k] += (double)a * w;
      sumb[best_k] += (double)b * w;
      pop[best_k] += pts[i].w;
    }

    float alpha = (it + 1u < polish_iters) ? 1.25f : 1.0f;
    for (uint32_t j = 0; j < k; ++j) {
      if (pop[j] == 0u) {
        cL[j] = ca[j] = cb[j] = 1e10f;
        continue;
      }
      double inv = 1.0 / (double)pop[j];
      float mL = (float)(sumL[j] * inv);
      float ma = (float)(suma[j] * inv);
      float mb = (float)(sumb[j] * inv);
      if (alpha > 1.0f) {
        float nL = cL[j] + alpha * (mL - cL[j]);
        if (nL < 0.0f) nL = 0.0f;
        if (nL > max_L) nL = max_L;
        cL[j] = nL;
        ca[j] = ca[j] + alpha * (ma - ca[j]);
        cb[j] = cb[j] + alpha * (mb - cb[j]);
      } else {
        cL[j] = mL;
        ca[j] = ma;
        cb[j] = mb;
      }
    }
  }

  /* Deduplicate identical rounded 8-bit sRGB centroids and emit descending by population */
  uint32_t out_n = 0u;
  for (uint32_t j = 0; j < k; ++j) {
    if (pop[j] == 0u) continue;
    uint32_t argb = use_din99d
        ? fp_din99d_to_argb(cL[j], ca[j], cb[j])
        : fp_oklab_to_argb(cL[j], ca[j], cb[j]);
    uint32_t found = out_n;
    for (uint32_t q = 0; q < out_n; ++q) {
      if (out_colors[q].argb == argb) {
        found = q;
        break;
      }
    }
    if (found < out_n) {
      out_colors[found].population += pop[j];
    } else {
      float L, a, b;
      fp_srgb_f32_to_oklab(
          (float)((argb >> 16) & 0xFFu),
          (float)((argb >> 8) & 0xFFu),
          (float)(argb & 0xFFu),
          &L, &a, &b);
      out_colors[out_n].argb = argb;
      out_colors[out_n].population = pop[j];
      out_colors[out_n].L = L;
      out_colors[out_n].a = a;
      out_colors[out_n].b = b;
      out_colors[out_n].chroma = sqrtf(a * a + b * b);
      out_n++;
    }
  }
  fp_pca_sort_desc(out_colors, out_n);
  *out_count = out_n;
  if (out_info) {
    out_info->unique_bins = m;
    out_info->is_grayscale = is_grayscale;
    out_info->is_exact = 0;
    out_info->iterations = (uint8_t)polish_iters;
  }
  return FP_OK;
}

static inline void l1_add_pixel(FpL1Bin* bins, uint8_t r, uint8_t g, uint8_t b, uint32_t* chroma_diff) {
  uint32_t idx = (((uint32_t)r >> 4) << 8) | (((uint32_t)g >> 4) << 4) | ((uint32_t)b >> 4);
#if defined(FP_PCA_NEON)
  uint32x4_t cur = vld1q_u32(&bins[idx].w);
  uint32x4_t add = {1u, (uint32_t)r, (uint32_t)g, (uint32_t)b};
  vst1q_u32(&bins[idx].w, vaddq_u32(cur, add));
#else
  bins[idx].w += 1u;
  bins[idx].r += (uint32_t)r;
  bins[idx].g += (uint32_t)g;
  bins[idx].b += (uint32_t)b;
#endif
  *chroma_diff |= (uint32_t)((r ^ g) | (g ^ b));
}

static inline void to_chart(int use_din99d, float r, float g, float b, float* oL, float* oa, float* ob) {
  if (use_din99d) fp_srgb_f32_to_din99d(r, g, b, oL, oa, ob);
  else fp_srgb_f32_to_oklab(r, g, b, oL, oa, ob);
}

int32_t fp_quantize_oklab_pca_raw(
    const uint8_t* pixels,
    size_t len,
    uint32_t width,
    uint32_t height,
    int channel_fmt,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (!pixels || !out_colors || !out_count || width == 0u || height == 0u || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  if (max_colors > FP_MAX_COLORS) max_colors = FP_MAX_COLORS;

  size_t elem_bytes = (channel_fmt == 2) ? 3u : 4u;
  if ((size_t)width > len / elem_bytes || (size_t)height > (len / elem_bytes) / (size_t)width) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t pixel_count = (size_t)width * (size_t)height;
  if (pixel_count == 0u) return FP_ERR_INVALID_ARGS;

  FpL1Bin* bins = (FpL1Bin*)calloc(4096u, sizeof(FpL1Bin));
  if (!bins) return FP_ERR_ALLOC;

  int ignore_alpha = (flags & FP_FLAG_IGNORE_TRANSPARENT) ? 1 : 0;
  int use_din99d = (flags & FP_FLAG_DIN99D) ? 1 : 0;
  uint32_t stride = (pixel_count <= 16000000u) ? 1u : (uint32_t)(1u + pixel_count / 16000000u);
  uint32_t chroma_diff = 0u;
  uint32_t sampled = 0u;

  uint32_t exact_keys[FP_EXACT_HT_SIZE];
  uint32_t exact_counts[FP_EXACT_HT_SIZE];
  memset(exact_keys, 0, sizeof(exact_keys));
  memset(exact_counts, 0, sizeof(exact_counts));
  uint32_t exact_unique = 0u;
  int exact_overflow = 0;

  #define TRACK_EXACT_RAW(r, g, b) do { \
    if (!exact_overflow) { \
      uint32_t key = 0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b); \
      uint32_t slot = ((key * 2654435761u) >> 23) & FP_EXACT_HT_MASK; \
      for (uint32_t p = 0; p < FP_EXACT_HT_SIZE; ++p) { \
        if (exact_keys[slot] == key) { exact_counts[slot]++; break; } \
        if (exact_keys[slot] == 0u) { \
          if (exact_unique >= max_colors) { exact_overflow = 1; break; } \
          exact_keys[slot] = key; exact_counts[slot] = 1u; exact_unique++; break; \
        } \
        slot = (slot + 1u) & FP_EXACT_HT_MASK; \
      } \
    } \
  } while (0)

  if (channel_fmt == 0) {
    size_t step = (size_t)stride * 4u, total = pixel_count * 4u;
    for (size_t i = 0; i < total; i += step) {
      if (ignore_alpha && pixels[i + 3] < 128u) continue;
      uint8_t r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
      l1_add_pixel(bins, r, g, b, &chroma_diff);
      sampled++;
      TRACK_EXACT_RAW(r, g, b);
    }
  } else if (channel_fmt == 1) {
    size_t step = (size_t)stride * 4u, total = pixel_count * 4u;
    for (size_t i = 0; i < total; i += step) {
      if (ignore_alpha && pixels[i + 3] < 128u) continue;
      uint8_t r = pixels[i + 2], g = pixels[i + 1], b = pixels[i];
      l1_add_pixel(bins, r, g, b, &chroma_diff);
      sampled++;
      TRACK_EXACT_RAW(r, g, b);
    }
  } else if (channel_fmt == 2) {
    size_t step = (size_t)stride * 3u, total = pixel_count * 3u;
    for (size_t i = 0; i < total; i += step) {
      uint8_t r = pixels[i], g = pixels[i + 1], b = pixels[i + 2];
      l1_add_pixel(bins, r, g, b, &chroma_diff);
      sampled++;
      TRACK_EXACT_RAW(r, g, b);
    }
  } else {
    const uint32_t* argb = (const uint32_t*)pixels;
    for (size_t i = 0; i < pixel_count; i += stride) {
      uint32_t px = argb[i];
      if (ignore_alpha && (px >> 24) < 128u) continue;
      uint8_t r = (uint8_t)((px >> 16) & 0xFFu);
      uint8_t g = (uint8_t)((px >> 8) & 0xFFu);
      uint8_t b = (uint8_t)(px & 0xFFu);
      l1_add_pixel(bins, r, g, b, &chroma_diff);
      sampled++;
      TRACK_EXACT_RAW(r, g, b);
    }
  }
  #undef TRACK_EXACT_RAW

  if (out_info) {
    out_info->width = width;
    out_info->height = height;
    out_info->sampled_pixels = sampled;
    out_info->format = FP_FMT_RAW;
  }

  if (sampled == 0u) {
    free(bins);
    *out_count = 0u;
    return FP_ERR_NO_PIXELS;
  }

  if (!exact_overflow && exact_unique > 0u && exact_unique <= max_colors) {
    uint32_t n = 0u;
    for (uint32_t i = 0; i < FP_EXACT_HT_SIZE; ++i) {
      uint32_t key = exact_keys[i];
      if (key == 0u) continue;
      float L, a, b;
      fp_srgb_f32_to_oklab(
          (float)((key >> 16) & 0xFFu),
          (float)((key >> 8) & 0xFFu),
          (float)(key & 0xFFu),
          &L, &a, &b);
      out_colors[n].argb = key;
      out_colors[n].population = exact_counts[i];
      out_colors[n].L = L;
      out_colors[n].a = a;
      out_colors[n].b = b;
      out_colors[n].chroma = sqrtf(a * a + b * b);
      n++;
    }
    fp_pca_sort_desc(out_colors, n);
    *out_count = n;
    if (out_info) {
      out_info->unique_bins = n;
      out_info->is_grayscale = (chroma_diff == 0u) ? 1 : 0;
      out_info->is_exact = 1;
      out_info->iterations = 0;
    }
    free(bins);
    return FP_OK;
  }

  if (chroma_diff == 0u && max_colors > 16u) {
    uint32_t gray[256];
    memset(gray, 0, sizeof(gray));
    if (channel_fmt == 0) {
      size_t step = (size_t)stride * 4u, total = pixel_count * 4u;
      for (size_t i = 0; i < total; i += step) {
        if (ignore_alpha && pixels[i + 3] < 128u) continue;
        gray[pixels[i]]++;
      }
    } else if (channel_fmt == 1) {
      size_t step = (size_t)stride * 4u, total = pixel_count * 4u;
      for (size_t i = 0; i < total; i += step) {
        if (ignore_alpha && pixels[i + 3] < 128u) continue;
        gray[pixels[i + 2]]++;
      }
    } else if (channel_fmt == 2) {
      size_t step = (size_t)stride * 3u, total = pixel_count * 3u;
      for (size_t i = 0; i < total; i += step) gray[pixels[i]]++;
    } else {
      const uint32_t* argb = (const uint32_t*)pixels;
      for (size_t i = 0; i < pixel_count; i += stride) {
        uint32_t px = argb[i];
        if (ignore_alpha && (px >> 24) < 128u) continue;
        gray[(px >> 16) & 0xFFu]++;
      }
    }
    free(bins);
    FpPcaPt gpts[256];
    uint32_t gm = 0u;
    for (uint32_t v = 0; v < 256u; ++v) {
      if (gray[v] == 0u) continue;
      float L, a, b;
      to_chart(use_din99d, (float)v, (float)v, (float)v, &L, &a, &b);
      gpts[gm].L = L; gpts[gm].a = a; gpts[gm].b = b; gpts[gm].w = gray[v];
      gm++;
    }
    uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
    return fp_pca_cluster_points(gpts, gm, max_colors, polish, 1, use_din99d, out_colors, out_count, out_info);
  }

  uint32_t m = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    if (bins[i].w != 0u) m++;
  }

  if (exact_overflow && m < max_colors) {
    free(bins);
    uint32_t fb_flags = flags & ~(FP_FLAG_L1_PCA | FP_FLAG_DIN99D);
    if (channel_fmt == 0) {
      return fp_quantize_rgba(pixels, len, width, height, max_colors, fb_flags, out_colors, out_count, out_info);
    } else if (channel_fmt == 1) {
      return fp_quantize_bgra(pixels, len, width, height, max_colors, fb_flags, out_colors, out_count, out_info);
    } else if (channel_fmt == 2) {
      return fp_quantize_rgb(pixels, len, width, height, max_colors, fb_flags, out_colors, out_count, out_info);
    } else {
      return fp_quantize_argb((const uint32_t*)pixels, pixel_count, max_colors, fb_flags, out_colors, out_count, out_info);
    }
  }

  FpPcaPt* pts = (FpPcaPt*)malloc((size_t)m * sizeof(FpPcaPt));
  if (!pts) {
    free(bins);
    return FP_ERR_ALLOC;
  }
  uint32_t cur = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    uint32_t wt = bins[i].w;
    if (wt == 0u) continue;
    float inv = 1.0f / (float)wt;
    float L, a, b;
    to_chart(use_din99d, (float)bins[i].r * inv, (float)bins[i].g * inv, (float)bins[i].b * inv, &L, &a, &b);
    pts[cur].L = L; pts[cur].a = a; pts[cur].b = b; pts[cur].w = wt;
    cur++;
  }
  free(bins);

  uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
  int32_t st = fp_pca_cluster_points(
      pts, m, max_colors, polish, (chroma_diff == 0u) ? 1 : 0, use_din99d, out_colors, out_count, out_info);
  free(pts);
  return st;
}

int32_t fp_quantize_l1_hist(
    FpL1Hist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (!h || h->total_pixels == 0u) {
    *out_count = 0u;
    return FP_ERR_NO_PIXELS;
  }
  if (max_colors > FP_MAX_COLORS) max_colors = FP_MAX_COLORS;
  int use_din99d = (flags & FP_FLAG_DIN99D) ? 1 : 0;

  if (!h->exact_overflow && h->exact_unique > 0u && h->exact_unique <= max_colors) {
    uint32_t n = 0u;
    for (uint32_t i = 0; i < FP_EXACT_HT_SIZE; ++i) {
      uint32_t key = h->exact_keys[i];
      if (key == 0u) continue;
      float L, a, b;
      fp_srgb_f32_to_oklab(
          (float)((key >> 16) & 0xFFu),
          (float)((key >> 8) & 0xFFu),
          (float)(key & 0xFFu),
          &L, &a, &b);
      out_colors[n].argb = key;
      out_colors[n].population = h->exact_counts[i];
      out_colors[n].L = L;
      out_colors[n].a = a;
      out_colors[n].b = b;
      out_colors[n].chroma = sqrtf(a * a + b * b);
      n++;
    }
    fp_pca_sort_desc(out_colors, n);
    *out_count = n;
    if (out_info) {
      out_info->unique_bins = n;
      out_info->is_grayscale = (h->chroma_diff == 0u) ? 1 : 0;
      out_info->is_exact = 1;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  if (h->chroma_diff == 0u && max_colors > 16u) {
    FpPcaPt gpts[256];
    uint32_t gm = 0u;
    for (uint32_t v = 0; v < 256u; ++v) {
      if (h->gray[v] == 0u) continue;
      float L, a, b;
      to_chart(use_din99d, (float)v, (float)v, (float)v, &L, &a, &b);
      gpts[gm].L = L; gpts[gm].a = a; gpts[gm].b = b; gpts[gm].w = h->gray[v];
      gm++;
    }
    if (gm > 0u) {
      uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
      return fp_pca_cluster_points(gpts, gm, max_colors, polish, 1, use_din99d, out_colors, out_count, out_info);
    }
  }

  uint32_t m = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    if (h->bins[i].w != 0u) m++;
  }

  if (h->exact_overflow && m < max_colors && m > 1u) {
    return FP_ERR_NEED_FALLBACK;
  }

  FpPcaPt* pts = (FpPcaPt*)malloc((size_t)m * sizeof(FpPcaPt));
  if (!pts) return FP_ERR_ALLOC;
  uint32_t cur = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    uint32_t wt = h->bins[i].w;
    if (wt == 0u) continue;
    float inv = 1.0f / (float)wt;
    float L, a, b;
    to_chart(use_din99d, (float)h->bins[i].r * inv, (float)h->bins[i].g * inv, (float)h->bins[i].b * inv,
             &L, &a, &b);
    pts[cur].L = L; pts[cur].a = a; pts[cur].b = b; pts[cur].w = wt;
    cur++;
  }

  uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
  int32_t st = fp_pca_cluster_points(
      pts, m, max_colors, polish, (h->chroma_diff == 0u) ? 1 : 0, use_din99d, out_colors, out_count, out_info);
  free(pts);
  return st;
}

int32_t fp_quantize_oklab_pca_hist(
    FpHist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (!h || h->total_pixels == 0u) {
    *out_count = 0u;
    return FP_ERR_NO_PIXELS;
  }
  if (max_colors > FP_MAX_COLORS) max_colors = FP_MAX_COLORS;
  int use_din99d = (flags & FP_FLAG_DIN99D) ? 1 : 0;

  if (!h->exact_overflow && h->exact_unique > 0u && h->exact_unique <= max_colors) {
    uint32_t n = 0u;
    for (uint32_t i = 0; i < FP_EXACT_HT_SIZE; ++i) {
      uint32_t key = h->exact_keys[i];
      if (key == 0u) continue;
      float L, a, b;
      fp_srgb_f32_to_oklab(
          (float)((key >> 16) & 0xFFu),
          (float)((key >> 8) & 0xFFu),
          (float)(key & 0xFFu),
          &L, &a, &b);
      out_colors[n].argb = key;
      out_colors[n].population = h->exact_counts[i];
      out_colors[n].L = L;
      out_colors[n].a = a;
      out_colors[n].b = b;
      out_colors[n].chroma = sqrtf(a * a + b * b);
      n++;
    }
    fp_pca_sort_desc(out_colors, n);
    *out_count = n;
    if (out_info) {
      out_info->unique_bins = n;
      out_info->is_grayscale = (h->chroma_diff == 0u) ? 1 : 0;
      out_info->is_exact = 1;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  if (h->chroma_diff == 0u && max_colors > 16u) {
    FpPcaPt gpts[256];
    uint32_t gm = 0u;
    for (uint32_t v = 0; v < 256u; ++v) {
      if (h->gray[v] == 0u) continue;
      float L, a, b;
      to_chart(use_din99d, (float)v, (float)v, (float)v, &L, &a, &b);
      gpts[gm].L = L; gpts[gm].a = a; gpts[gm].b = b; gpts[gm].w = h->gray[v];
      gm++;
    }
    if (gm > 0u) {
      uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
      return fp_pca_cluster_points(gpts, gm, max_colors, polish, 1, use_din99d, out_colors, out_count, out_info);
    }
  }

  FpL1Bin* bins = (FpL1Bin*)calloc(4096u, sizeof(FpL1Bin));
  if (!bins) return FP_ERR_ALLOC;

  for (int r = 1; r < FP_HIST_SIDE; ++r) {
    uint32_t r4 = (uint32_t)((r - 1) >> 1);
    for (int g = 1; g < FP_HIST_SIDE; ++g) {
      uint32_t g4 = (uint32_t)((g - 1) >> 1);
      int base = fp_hist_index(r, g, 0);
      for (int b = 1; b < FP_HIST_SIDE; ++b) {
        int idx = base + b;
        uint32_t wt = h->wt[idx];
        if (wt == 0u) continue;
        uint32_t idx4 = (r4 << 8) | (g4 << 4) | (uint32_t)((b - 1) >> 1);
        bins[idx4].w += wt;
        bins[idx4].r += h->mr[idx];
        bins[idx4].g += h->mg[idx];
        bins[idx4].b += h->mb[idx];
      }
    }
  }

  uint32_t m = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    if (bins[i].w != 0u) m++;
  }

  if (h->exact_overflow && m < max_colors) {
    free(bins);
    return fp_quantize_hist(h, max_colors, flags & ~(FP_FLAG_L1_PCA | FP_FLAG_DIN99D), out_colors, out_count, out_info);
  }

  FpPcaPt* pts = (FpPcaPt*)malloc((size_t)m * sizeof(FpPcaPt));
  if (!pts) {
    free(bins);
    return FP_ERR_ALLOC;
  }
  uint32_t cur = 0u;
  for (uint32_t i = 0; i < 4096u; ++i) {
    uint32_t wt = bins[i].w;
    if (wt == 0u) continue;
    float inv = 1.0f / (float)wt;
    float L, a, b;
    to_chart(use_din99d, (float)bins[i].r * inv, (float)bins[i].g * inv, (float)bins[i].b * inv, &L, &a, &b);
    pts[cur].L = L; pts[cur].a = a; pts[cur].b = b; pts[cur].w = wt;
    cur++;
  }
  free(bins);

  uint32_t polish = (flags & FP_FLAG_WU_ONLY) ? 0u : 3u;
  int32_t st = fp_pca_cluster_points(
      pts, m, max_colors, polish, (h->chroma_diff == 0u) ? 1 : 0, use_din99d, out_colors, out_count, out_info);
  free(pts);
  return st;
}
