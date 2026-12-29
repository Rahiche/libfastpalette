#ifndef FAST_PALETTE_H
#define FAST_PALETTE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32) || defined(__CYGWIN__)
#  define FP_EXPORT __declspec(dllexport)
#else
#  define FP_EXPORT __attribute__((visibility("default")))
#endif

/* Return status codes */
#define FP_OK                     0
#define FP_ERR_INVALID_ARGS      -1
#define FP_ERR_UNSUPPORTED_FMT   -2
#define FP_ERR_CORRUPT_DATA      -3
#define FP_ERR_ALLOC             -4
#define FP_ERR_NO_PIXELS         -5

/* Quantization & decoding flags */
#define FP_FLAG_NONE                   0u
#define FP_FLAG_IGNORE_TRANSPARENT     (1u << 0) /* Skip pixels with alpha < 128 */
#define FP_FLAG_FORCE_FULL_DECODE      (1u << 1) /* Full baseline JPEG IDCT or dense PNG sampling */
#define FP_FLAG_WU_ONLY                (1u << 2) /* Skip k-means polish */
#define FP_FLAG_USE_LLOYD              (1u << 3) /* Disable Jancey over-relaxation */
#define FP_FLAG_L1_PCA                 (1u << 4) /* 64 KiB L1 AoS SIMD lattice + Oblique PCA split */
#define FP_FLAG_EXPERIMENTAL_OKLAB_PCA FP_FLAG_L1_PCA
#define FP_FLAG_DIN99D                 (1u << 5) /* Cluster in DIN99d perceptual space (Cui 2002) */
#define FP_FLAG_PARALLEL_JPEG          (1u << 6) /* SyncDC-JPEG bit-exact parallel non-RST Baseline DC */
#define FP_FLAG_SPARSE_AC              (1u << 7) /* SparseAC-DC selective IDCT for micro-accents (cap=32) */

#define FP_FLAG_REFINE_PROGRESSIVE_DC  (1u << 8) /* Read available DC refinements instead of stopping at Al=1 */
#define FP_FLAG_DENSE_PNG              (1u << 9) /* Sample every PNG pixel up to 16 MP, leaving JPEG unchanged */

/* Recommended high-accuracy + L1-speed preset */
#define FP_FLAG_DEFAULT_FAST           (FP_FLAG_L1_PCA | FP_FLAG_DIN99D)

/* Decoded format identifiers reported in FpImageInfo.format */
#define FP_FMT_RAW           0
#define FP_FMT_JPEG_DC       1
#define FP_FMT_JPEG_IDCT     2
#define FP_FMT_PNG           3
#define FP_FMT_PNG_INDEXED   4
#define FP_FMT_GIF_INDEXED   5
#define FP_FMT_BMP_STREAMING 6
#define FP_FMT_JPEG_SYNCDC   7
#define FP_FMT_JPEG_SPARSE_AC 8

#define FP_MAX_COLORS 256u

typedef struct {
  uint32_t argb;       /* 0xFFRRGGBB */
  uint32_t population; /* pixel/sample weight assigned to this centroid */
  float    L;          /* Oklab lightness [0..1] */
  float    a;          /* Oklab green-red axis */
  float    b;          /* Oklab blue-yellow axis */
  float    chroma;     /* Oklab chroma sqrt(a^2 + b^2) */
} FpColor;

typedef struct {
  uint32_t width;
  uint32_t height;
  uint32_t sampled_pixels;
  uint32_t unique_bins;
  uint8_t  format;
  uint8_t  is_grayscale;
  uint8_t  is_exact;
  uint8_t  iterations;
} FpImageInfo;

/* Library version string ("0.2.0") */
FP_EXPORT const char* fp_version(void);

/* Extract palette from raw pixel buffers */
FP_EXPORT int32_t fp_quantize_rgba(
    const uint8_t* rgba,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

FP_EXPORT int32_t fp_quantize_bgra(
    const uint8_t* bgra,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

FP_EXPORT int32_t fp_quantize_rgb(
    const uint8_t* rgb,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

FP_EXPORT int32_t fp_quantize_argb(
    const uint32_t* argb,
    size_t pixel_count,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

/* Extract palette directly from encoded JPEG, PNG, GIF, or BMP bytes (zero framebuffer!) */
FP_EXPORT int32_t fp_quantize_encoded(
    const uint8_t* data,
    size_t len,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info);

/* Optional: shut down the idle-safe SyncDC-JPEG worker pool before process exit */
FP_EXPORT void fp_jpeg_pool_shutdown(void);

/* 64-byte SIMD-aligned buffer allocator for zero-copy streaming pipelines */
FP_EXPORT void* fp_aligned_alloc(size_t size);
FP_EXPORT void  fp_aligned_free(void* ptr);

/* ================= AmbiL1: 120 Hz Planar NV12 Ambient TV Lighting ================= */

#define FP_AMBI_ZONES              32u /* 10 top + 10 bottom + 6 left + 6 right */
#define FP_AMBI_BT601              0u  /* SD / JPEG / ffmpeg default limited-range BT.601 */
#define FP_AMBI_BT709              1u  /* HD / UHD broadcast limited-range BT.709 */
#define FP_AMBI_MODE_FAST_128K     0u  /* 128 KiB direct 16x32x32 LUT (1.45 dE00) */
#define FP_AMBI_MODE_TRILINEAR_38K 1u  /* 38.4 KiB pure-int 17^3 NEON trilinear LUT (0.44 dE00) */

typedef struct {
  uint32_t top;    /* Letterbox bar height at top in pixels */
  uint32_t bottom; /* Letterbox bar height at bottom in pixels */
  uint32_t left;   /* Pillarbox bar width at left in pixels */
  uint32_t right;  /* Pillarbox bar width at right in pixels */
} FpAmbiCrop;

typedef struct {
  uint32_t argb; /* 0xFFRRGGBB ready for LED controllers (WLED / Hyperion / HomeKit) */
  float    L;    /* Oklab L [0..1] */
  float    a;    /* Oklab a */
  float    b;    /* Oklab b */
} FpAmbiZone;

typedef struct FpAmbiL1 FpAmbiL1;

typedef struct {
  FpAmbiZone prev[FP_AMBI_ZONES];
  float      deadband;
  float      ema_alpha;
  float      cut_threshold;
  uint8_t    initialized;
} FpAmbiSmoother;

FP_EXPORT FpAmbiL1* fp_ambil1_create(uint32_t colorspace, uint32_t mode);
FP_EXPORT void      fp_ambil1_destroy(FpAmbiL1* ctx);

/* Detect symmetric cinema letterbox (2.39:1 / 21:9) or 4:3 pillarbox black bars directly on NV12 Y plane (~2 us) */
FP_EXPORT int32_t fp_ambil1_detect_crop_nv12(
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    FpAmbiCrop* out_crop);

/* Extract 32 non-overlapping border zones directly from planar NV12 with optional active-picture crop */
FP_EXPORT int32_t fp_ambil1_extract_nv12_crop(
    const FpAmbiL1* ctx,
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    const FpAmbiCrop* crop,
    FpAmbiZone out_zones[FP_AMBI_ZONES]);

/* Extract 32 non-overlapping border zones directly from planar NV12 (full frame) */
FP_EXPORT int32_t fp_ambil1_extract_nv12(
    const FpAmbiL1* ctx,
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    FpAmbiZone out_zones[FP_AMBI_ZONES]);

/* Perceptual Oklab deadband-EMA smoother with alpha=1.0 hard scene-cut snap */
FP_EXPORT void fp_ambil1_smoother_init(
    FpAmbiSmoother* st,
    float deadband,
    float ema_alpha,
    float cut_threshold);

FP_EXPORT void fp_ambil1_smoother_step(
    FpAmbiSmoother* st,
    const FpAmbiZone in_zones[FP_AMBI_ZONES],
    FpAmbiZone out_zones[FP_AMBI_ZONES]);

#ifdef __cplusplus
}
#endif

#endif /* FAST_PALETTE_H */
