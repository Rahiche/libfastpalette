#include "fp_internal.h"

#include <math.h>
#include <stdlib.h>

#if (defined(__ARM_NEON) || defined(__ARM_NEON__)) && (defined(__aarch64__) || defined(_M_ARM64))
#  include <arm_neon.h>
#  define FP_SIMD_NEON 1
#elif defined(__SSE2__) || (defined(_MSC_VER) && (defined(_M_X64) || defined(_M_AMD64)))
#  include <emmintrin.h>
#  define FP_SIMD_SSE2 1
#endif

/* Precomputed exact sRGB [0..255] -> linear [0..1] LUT (257 entries for safe +1 lerp) */
static const float kSrgbToLinear[257] = {
  0.00000000f, 0.00030353f, 0.00060705f, 0.00091058f, 0.00121411f, 0.00151763f, 0.00182116f, 0.00212469f,
  0.00242822f, 0.00273174f, 0.00303527f, 0.00334654f, 0.00367651f, 0.00402472f, 0.00439144f, 0.00477695f,
  0.00518152f, 0.00560539f, 0.00604883f, 0.00651209f, 0.00699541f, 0.00749903f, 0.00802319f, 0.00856813f,
  0.00913406f, 0.00972122f, 0.01032982f, 0.01096009f, 0.01161225f, 0.01228649f, 0.01298303f, 0.01370208f,
  0.01444384f, 0.01520851f, 0.01599629f, 0.01680738f, 0.01764195f, 0.01850022f, 0.01938236f, 0.02028856f,
  0.02121901f, 0.02217388f, 0.02315337f, 0.02415763f, 0.02518686f, 0.02624122f, 0.02732089f, 0.02842604f,
  0.02955683f, 0.03071344f, 0.03189603f, 0.03310477f, 0.03433981f, 0.03560131f, 0.03688945f, 0.03820437f,
  0.03954624f, 0.04091520f, 0.04231141f, 0.04373503f, 0.04518620f, 0.04666509f, 0.04817182f, 0.04970657f,
  0.05126946f, 0.05286065f, 0.05448028f, 0.05612849f, 0.05780543f, 0.05951124f, 0.06124605f, 0.06301002f,
  0.06480327f, 0.06662594f, 0.06847817f, 0.07036010f, 0.07227185f, 0.07421357f, 0.07618538f, 0.07818742f,
  0.08021982f, 0.08228271f, 0.08437621f, 0.08650046f, 0.08865559f, 0.09084171f, 0.09305896f, 0.09530747f,
  0.09758735f, 0.09989873f, 0.10224173f, 0.10461649f, 0.10702310f, 0.10946171f, 0.11193243f, 0.11443537f,
  0.11697067f, 0.11953843f, 0.12213877f, 0.12477182f, 0.12743768f, 0.13013648f, 0.13286832f, 0.13563333f,
  0.13843162f, 0.14126329f, 0.14412847f, 0.14702727f, 0.14995979f, 0.15292615f, 0.15592646f, 0.15896084f,
  0.16202938f, 0.16513220f, 0.16826940f, 0.17144110f, 0.17464740f, 0.17788842f, 0.18116424f, 0.18447499f,
  0.18782077f, 0.19120168f, 0.19461783f, 0.19806932f, 0.20155625f, 0.20507874f, 0.20863687f, 0.21223076f,
  0.21586050f, 0.21952620f, 0.22322796f, 0.22696587f, 0.23074005f, 0.23455058f, 0.23839757f, 0.24228112f,
  0.24620133f, 0.25015828f, 0.25415209f, 0.25818285f, 0.26225066f, 0.26635560f, 0.27049779f, 0.27467731f,
  0.27889426f, 0.28314874f, 0.28744084f, 0.29177065f, 0.29613827f, 0.30054379f, 0.30498731f, 0.30946892f,
  0.31398871f, 0.31854678f, 0.32314321f, 0.32777810f, 0.33245154f, 0.33716362f, 0.34191442f, 0.34670405f,
  0.35153260f, 0.35640014f, 0.36130678f, 0.36625260f, 0.37123768f, 0.37626212f, 0.38132601f, 0.38642943f,
  0.39157248f, 0.39675523f, 0.40197778f, 0.40724021f, 0.41254261f, 0.41788507f, 0.42326767f, 0.42869050f,
  0.43415364f, 0.43965717f, 0.44520119f, 0.45078578f, 0.45641102f, 0.46207700f, 0.46778380f, 0.47353149f,
  0.47932018f, 0.48514994f, 0.49102085f, 0.49693300f, 0.50288646f, 0.50888132f, 0.51491767f, 0.52099557f,
  0.52711513f, 0.53327640f, 0.53947949f, 0.54572446f, 0.55201140f, 0.55834039f, 0.56471151f, 0.57112483f,
  0.57758044f, 0.58407842f, 0.59061884f, 0.59720179f, 0.60382734f, 0.61049557f, 0.61720656f, 0.62396039f,
  0.63075714f, 0.63759687f, 0.64447968f, 0.65140564f, 0.65837482f, 0.66538730f, 0.67244316f, 0.67954247f,
  0.68668531f, 0.69387176f, 0.70110189f, 0.70837578f, 0.71569350f, 0.72305513f, 0.73046074f, 0.73791041f,
  0.74540421f, 0.75294222f, 0.76052450f, 0.76815115f, 0.77582222f, 0.78353779f, 0.79129794f, 0.79910274f,
  0.80695226f, 0.81484657f, 0.82278575f, 0.83076988f, 0.83879901f, 0.84687323f, 0.85499261f, 0.86315721f,
  0.87136712f, 0.87962240f, 0.88792312f, 0.89626935f, 0.90466117f, 0.91309865f, 0.92158186f, 0.93011086f,
  0.93868573f, 0.94730654f, 0.95597335f, 0.96468625f, 0.97344529f, 0.98225055f, 0.99110210f, 1.00000000f,
  1.00000000f
};

static inline float fp_srgb_f32_to_linear(float v) {
  if (v <= 0.0f) return 0.0f;
  if (v >= 255.0f) return 1.0f;
  int idx = (int)v;
  float frac = v - (float)idx;
  return kSrgbToLinear[idx] + frac * (kSrgbToLinear[idx + 1] - kSrgbToLinear[idx]);
}

static inline uint8_t fp_linear_to_srgb_u8(float v) {
  if (v <= 0.0f) return 0;
  if (v >= 1.0f) return 255;
  float s = (v <= 0.0031308f) ? (12.92f * v) : (1.055f * powf(v, 1.0f / 2.4f) - 0.055f);
  int iv = (int)(s * 255.0f + 0.5f);
  if (iv < 0) return 0;
  if (iv > 255) return 255;
  return (uint8_t)iv;
}

static inline float fp_fast_cbrtf(float x) {
  if (x <= 1e-30f) return 0.0f;
  uint32_t bits;
  memcpy(&bits, &x, sizeof(bits));
  bits = bits / 3u + 0x2A517D47u;
  float y;
  memcpy(&y, &bits, sizeof(y));
  /* 2 Newton-Raphson iterations -> full 24-bit float32 precision */
  y = (2.0f * y + x / (y * y)) * (1.0f / 3.0f);
  y = (2.0f * y + x / (y * y)) * (1.0f / 3.0f);
  return y;
}

#if defined(FP_SIMD_NEON)
static inline float32x4_t fp_neon_cbrt(float32x4_t x) {
  const float32x4_t eps = vdupq_n_f32(1e-30f);
  uint32x4_t gt_zero = vcgtq_f32(x, eps);
  float32x4_t safe_x = vmaxq_f32(x, eps);

  uint32x4_t bits = vreinterpretq_u32_f32(safe_x);
  /* Fast approximate bits/3: (bits>>2) + (bits>>4) + (bits>>6) + (bits>>8) */
  uint32x4_t q = vaddq_u32(vshrq_n_u32(bits, 2), vshrq_n_u32(bits, 4));
  q = vaddq_u32(q, vshrq_n_u32(bits, 6));
  q = vaddq_u32(q, vshrq_n_u32(bits, 8));
  uint32x4_t guess_bits = vaddq_u32(q, vdupq_n_u32(0x2A517D47u));
  float32x4_t y = vreinterpretq_f32_u32(guess_bits);

  const float32x4_t two = vdupq_n_f32(2.0f);
  const float32x4_t third = vdupq_n_f32(1.0f / 3.0f);

  /* 3 Newton-Raphson iterations using exact NEON divide (vdivq_f32 on AArch64) */
  float32x4_t y2 = vmulq_f32(y, y);
  y = vmulq_f32(vfmaq_f32(vdivq_f32(safe_x, y2), two, y), third);
  y2 = vmulq_f32(y, y);
  y = vmulq_f32(vfmaq_f32(vdivq_f32(safe_x, y2), two, y), third);
  y2 = vmulq_f32(y, y);
  y = vmulq_f32(vfmaq_f32(vdivq_f32(safe_x, y2), two, y), third);

  return vbslq_f32(gt_zero, y, vdupq_n_f32(0.0f));
}
#elif defined(FP_SIMD_SSE2)
static inline __m128 fp_sse2_cbrt(__m128 x) {
  const __m128 eps = _mm_set1_ps(1e-30f);
  __m128 gt_zero = _mm_cmpgt_ps(x, eps);
  __m128 safe_x = _mm_max_ps(x, eps);

  __m128i bits = _mm_castps_si128(safe_x);
  __m128i q = _mm_add_epi32(_mm_srli_epi32(bits, 2), _mm_srli_epi32(bits, 4));
  q = _mm_add_epi32(q, _mm_srli_epi32(bits, 6));
  q = _mm_add_epi32(q, _mm_srli_epi32(bits, 8));
  __m128i guess_bits = _mm_add_epi32(q, _mm_set1_epi32(0x2A517D47));
  __m128 y = _mm_castsi128_ps(guess_bits);

  const __m128 two = _mm_set1_ps(2.0f);
  const __m128 third = _mm_set1_ps(1.0f / 3.0f);

  __m128 y2 = _mm_mul_ps(y, y);
  y = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(two, y), _mm_div_ps(safe_x, y2)), third);
  y2 = _mm_mul_ps(y, y);
  y = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(two, y), _mm_div_ps(safe_x, y2)), third);
  y2 = _mm_mul_ps(y, y);
  y = _mm_mul_ps(_mm_add_ps(_mm_mul_ps(two, y), _mm_div_ps(safe_x, y2)), third);

  return _mm_and_ps(gt_zero, y);
}
#endif

void fp_srgb_f32_to_oklab(float r_srgb, float g_srgb, float b_srgb, float* out_L, float* out_a, float* out_b) {
  float r = fp_srgb_f32_to_linear(r_srgb);
  float g = fp_srgb_f32_to_linear(g_srgb);
  float b = fp_srgb_f32_to_linear(b_srgb);

  float l = 0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b;
  float m = 0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b;
  float s = 0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b;

  float l_ = fp_fast_cbrtf(l);
  float m_ = fp_fast_cbrtf(m);
  float s_ = fp_fast_cbrtf(s);

  *out_L = 0.2104542553f * l_ + 0.7936177850f * m_ - 0.0040720468f * s_;
  *out_a = 1.9779984951f * l_ - 2.4285922050f * m_ + 0.4505937099f * s_;
  *out_b = 0.0259040371f * l_ + 0.7827717662f * m_ - 0.8086757660f * s_;
}

static void fp_linear_rgb_to_oklab_batch(
    const float* lin_r,
    const float* lin_g,
    const float* lin_b,
    float* out_L,
    float* out_a,
    float* out_b,
    uint32_t count) {
  uint32_t i = 0;

#if defined(FP_SIMD_NEON)
  const float32x4_t m00 = vdupq_n_f32(0.4122214708f);
  const float32x4_t m01 = vdupq_n_f32(0.5363325363f);
  const float32x4_t m02 = vdupq_n_f32(0.0514459929f);
  const float32x4_t m10 = vdupq_n_f32(0.2119034982f);
  const float32x4_t m11 = vdupq_n_f32(0.6806995451f);
  const float32x4_t m12 = vdupq_n_f32(0.1073969566f);
  const float32x4_t m20 = vdupq_n_f32(0.0883024619f);
  const float32x4_t m21 = vdupq_n_f32(0.2817188376f);
  const float32x4_t m22 = vdupq_n_f32(0.6299787005f);

  const float32x4_t o00 = vdupq_n_f32(0.2104542553f);
  const float32x4_t o01 = vdupq_n_f32(0.7936177850f);
  const float32x4_t o02 = vdupq_n_f32(-0.0040720468f);
  const float32x4_t o10 = vdupq_n_f32(1.9779984951f);
  const float32x4_t o11 = vdupq_n_f32(-2.4285922050f);
  const float32x4_t o12 = vdupq_n_f32(0.4505937099f);
  const float32x4_t o20 = vdupq_n_f32(0.0259040371f);
  const float32x4_t o21 = vdupq_n_f32(0.7827717662f);
  const float32x4_t o22 = vdupq_n_f32(-0.8086757660f);

  for (; i + 4u <= count; i += 4u) {
    float32x4_t r = vld1q_f32(lin_r + i);
    float32x4_t g = vld1q_f32(lin_g + i);
    float32x4_t b = vld1q_f32(lin_b + i);

    float32x4_t l = vfmaq_f32(vfmaq_f32(vmulq_f32(m00, r), m01, g), m02, b);
    float32x4_t m = vfmaq_f32(vfmaq_f32(vmulq_f32(m10, r), m11, g), m12, b);
    float32x4_t s = vfmaq_f32(vfmaq_f32(vmulq_f32(m20, r), m21, g), m22, b);

    float32x4_t l_ = fp_neon_cbrt(l);
    float32x4_t m_ = fp_neon_cbrt(m);
    float32x4_t s_ = fp_neon_cbrt(s);

    float32x4_t L = vfmaq_f32(vfmaq_f32(vmulq_f32(o00, l_), o01, m_), o02, s_);
    float32x4_t A = vfmaq_f32(vfmaq_f32(vmulq_f32(o10, l_), o11, m_), o12, s_);
    float32x4_t B = vfmaq_f32(vfmaq_f32(vmulq_f32(o20, l_), o21, m_), o22, s_);

    vst1q_f32(out_L + i, L);
    vst1q_f32(out_a + i, A);
    vst1q_f32(out_b + i, B);
  }
#elif defined(FP_SIMD_SSE2)
  const __m128 m00 = _mm_set1_ps(0.4122214708f);
  const __m128 m01 = _mm_set1_ps(0.5363325363f);
  const __m128 m02 = _mm_set1_ps(0.0514459929f);
  const __m128 m10 = _mm_set1_ps(0.2119034982f);
  const __m128 m11 = _mm_set1_ps(0.6806995451f);
  const __m128 m12 = _mm_set1_ps(0.1073969566f);
  const __m128 m20 = _mm_set1_ps(0.0883024619f);
  const __m128 m21 = _mm_set1_ps(0.2817188376f);
  const __m128 m22 = _mm_set1_ps(0.6299787005f);

  const __m128 o00 = _mm_set1_ps(0.2104542553f);
  const __m128 o01 = _mm_set1_ps(0.7936177850f);
  const __m128 o02 = _mm_set1_ps(-0.0040720468f);
  const __m128 o10 = _mm_set1_ps(1.9779984951f);
  const __m128 o11 = _mm_set1_ps(-2.4285922050f);
  const __m128 o12 = _mm_set1_ps(0.4505937099f);
  const __m128 o20 = _mm_set1_ps(0.0259040371f);
  const __m128 o21 = _mm_set1_ps(0.7827717662f);
  const __m128 o22 = _mm_set1_ps(-0.8086757660f);

  for (; i + 4u <= count; i += 4u) {
    __m128 r = _mm_loadu_ps(lin_r + i);
    __m128 g = _mm_loadu_ps(lin_g + i);
    __m128 b = _mm_loadu_ps(lin_b + i);

    __m128 l = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m00, r), _mm_mul_ps(m01, g)), _mm_mul_ps(m02, b));
    __m128 m = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m10, r), _mm_mul_ps(m11, g)), _mm_mul_ps(m12, b));
    __m128 s = _mm_add_ps(_mm_add_ps(_mm_mul_ps(m20, r), _mm_mul_ps(m21, g)), _mm_mul_ps(m22, b));

    __m128 l_ = fp_sse2_cbrt(l);
    __m128 m_ = fp_sse2_cbrt(m);
    __m128 s_ = fp_sse2_cbrt(s);

    __m128 L = _mm_add_ps(_mm_add_ps(_mm_mul_ps(o00, l_), _mm_mul_ps(o01, m_)), _mm_mul_ps(o02, s_));
    __m128 A = _mm_add_ps(_mm_add_ps(_mm_mul_ps(o10, l_), _mm_mul_ps(o11, m_)), _mm_mul_ps(o12, s_));
    __m128 B = _mm_add_ps(_mm_add_ps(_mm_mul_ps(o20, l_), _mm_mul_ps(o21, m_)), _mm_mul_ps(o22, s_));

    _mm_storeu_ps(out_L + i, L);
    _mm_storeu_ps(out_a + i, A);
    _mm_storeu_ps(out_b + i, B);
  }
#endif

  for (; i < count; ++i) {
    float r = lin_r[i];
    float g = lin_g[i];
    float b = lin_b[i];
    float l = 0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b;
    float m = 0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b;
    float s = 0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b;
    float l_ = fp_fast_cbrtf(l);
    float m_ = fp_fast_cbrtf(m);
    float s_ = fp_fast_cbrtf(s);
    out_L[i] = 0.2104542553f * l_ + 0.7936177850f * m_ - 0.0040720468f * s_;
    out_a[i] = 1.9779984951f * l_ - 2.4285922050f * m_ + 0.4505937099f * s_;
    out_b[i] = 0.0259040371f * l_ + 0.7827717662f * m_ - 0.8086757660f * s_;
  }
}

uint32_t fp_oklab_to_argb(float L, float a, float b) {
  float l_ = L + 0.3963377774f * a + 0.2158037573f * b;
  float m_ = L - 0.1055613458f * a - 0.0638541728f * b;
  float s_ = L - 0.0894841775f * a - 1.2914855480f * b;

  float l = l_ * l_ * l_;
  float m = m_ * m_ * m_;
  float s = s_ * s_ * s_;

  float r = +4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s;
  float g = -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s;
  float bl = -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s;

  uint8_t r8 = fp_linear_to_srgb_u8(r);
  uint8_t g8 = fp_linear_to_srgb_u8(g);
  uint8_t b8 = fp_linear_to_srgb_u8(bl);
  return 0xFF000000u | ((uint32_t)r8 << 16) | ((uint32_t)g8 << 8) | (uint32_t)b8;
}

static void fp_sort_colors_desc(FpColor* arr, uint32_t n) {
  /* Insertion sort: n <= 256, deterministic tie-break on argb */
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

/* ================= Wu 5-bit 3D Quantizer ================= */

typedef struct {
  int r0, r1;
  int g0, g1;
  int b0, b1;
  int vol;
} WuBox;

enum { WU_DIR_R = 0, WU_DIR_G = 1, WU_DIR_B = 2 };

static void wu_compute_moments(FpHist* h) {
  uint32_t area_w[FP_HIST_SIDE];
  uint32_t area_r[FP_HIST_SIDE];
  uint32_t area_g[FP_HIST_SIDE];
  uint32_t area_b[FP_HIST_SIDE];
  double   area_2[FP_HIST_SIDE];

  for (int r = 1; r < FP_HIST_SIDE; ++r) {
    memset(area_w, 0, sizeof(area_w));
    memset(area_r, 0, sizeof(area_r));
    memset(area_g, 0, sizeof(area_g));
    memset(area_b, 0, sizeof(area_b));
    memset(area_2, 0, sizeof(area_2));

    for (int g = 1; g < FP_HIST_SIDE; ++g) {
      uint32_t line_w = 0, line_r = 0, line_g = 0, line_b = 0;
      double line_2 = 0.0;
      int base = fp_hist_index(r, g, 0);
      int prev = fp_hist_index(r - 1, g, 0);
      for (int b = 1; b < FP_HIST_SIDE; ++b) {
        int idx = base + b;
        int pidx = prev + b;
        line_w += h->wt[idx];
        line_r += h->mr[idx];
        line_g += h->mg[idx];
        line_b += h->mb[idx];
        line_2 += h->m2[idx];

        area_w[b] += line_w;
        area_r[b] += line_r;
        area_g[b] += line_g;
        area_b[b] += line_b;
        area_2[b] += line_2;

        h->wt[idx] = h->wt[pidx] + area_w[b];
        h->mr[idx] = h->mr[pidx] + area_r[b];
        h->mg[idx] = h->mg[pidx] + area_g[b];
        h->mb[idx] = h->mb[pidx] + area_b[b];
        h->m2[idx] = h->m2[pidx] + area_2[b];
      }
    }
  }
}

static inline int64_t wu_vol_u32(const WuBox* c, const uint32_t* m) {
  return (int64_t)m[fp_hist_index(c->r1, c->g1, c->b1)]
       - (int64_t)m[fp_hist_index(c->r1, c->g1, c->b0)]
       - (int64_t)m[fp_hist_index(c->r1, c->g0, c->b1)]
       + (int64_t)m[fp_hist_index(c->r1, c->g0, c->b0)]
       - (int64_t)m[fp_hist_index(c->r0, c->g1, c->b1)]
       + (int64_t)m[fp_hist_index(c->r0, c->g1, c->b0)]
       + (int64_t)m[fp_hist_index(c->r0, c->g0, c->b1)]
       - (int64_t)m[fp_hist_index(c->r0, c->g0, c->b0)];
}

static inline double wu_vol_f64(const WuBox* c, const double* m) {
  return m[fp_hist_index(c->r1, c->g1, c->b1)]
       - m[fp_hist_index(c->r1, c->g1, c->b0)]
       - m[fp_hist_index(c->r1, c->g0, c->b1)]
       + m[fp_hist_index(c->r1, c->g0, c->b0)]
       - m[fp_hist_index(c->r0, c->g1, c->b1)]
       + m[fp_hist_index(c->r0, c->g1, c->b0)]
       + m[fp_hist_index(c->r0, c->g0, c->b1)]
       - m[fp_hist_index(c->r0, c->g0, c->b0)];
}

static inline int64_t wu_bottom(const WuBox* c, int dir, const uint32_t* m) {
  if (dir == WU_DIR_R) {
    return -(int64_t)m[fp_hist_index(c->r0, c->g1, c->b1)]
           + (int64_t)m[fp_hist_index(c->r0, c->g1, c->b0)]
           + (int64_t)m[fp_hist_index(c->r0, c->g0, c->b1)]
           - (int64_t)m[fp_hist_index(c->r0, c->g0, c->b0)];
  } else if (dir == WU_DIR_G) {
    return -(int64_t)m[fp_hist_index(c->r1, c->g0, c->b1)]
           + (int64_t)m[fp_hist_index(c->r1, c->g0, c->b0)]
           + (int64_t)m[fp_hist_index(c->r0, c->g0, c->b1)]
           - (int64_t)m[fp_hist_index(c->r0, c->g0, c->b0)];
  } else {
    return -(int64_t)m[fp_hist_index(c->r1, c->g1, c->b0)]
           + (int64_t)m[fp_hist_index(c->r1, c->g0, c->b0)]
           + (int64_t)m[fp_hist_index(c->r0, c->g1, c->b0)]
           - (int64_t)m[fp_hist_index(c->r0, c->g0, c->b0)];
  }
}

static inline int64_t wu_top(const WuBox* c, int dir, int pos, const uint32_t* m) {
  if (dir == WU_DIR_R) {
    return (int64_t)m[fp_hist_index(pos, c->g1, c->b1)]
         - (int64_t)m[fp_hist_index(pos, c->g1, c->b0)]
         - (int64_t)m[fp_hist_index(pos, c->g0, c->b1)]
         + (int64_t)m[fp_hist_index(pos, c->g0, c->b0)];
  } else if (dir == WU_DIR_G) {
    return (int64_t)m[fp_hist_index(c->r1, pos, c->b1)]
         - (int64_t)m[fp_hist_index(c->r1, pos, c->b0)]
         - (int64_t)m[fp_hist_index(c->r0, pos, c->b1)]
         + (int64_t)m[fp_hist_index(c->r0, pos, c->b0)];
  } else {
    return (int64_t)m[fp_hist_index(c->r1, c->g1, pos)]
         - (int64_t)m[fp_hist_index(c->r1, c->g0, pos)]
         - (int64_t)m[fp_hist_index(c->r0, c->g1, pos)]
         + (int64_t)m[fp_hist_index(c->r0, c->g0, pos)];
  }
}

static double wu_variance(const FpHist* h, const WuBox* c) {
  int64_t w = wu_vol_u32(c, h->wt);
  if (w <= 0) return 0.0;
  double dr = (double)wu_vol_u32(c, h->mr);
  double dg = (double)wu_vol_u32(c, h->mg);
  double db = (double)wu_vol_u32(c, h->mb);
  double xx = wu_vol_f64(c, h->m2);
  return xx - (dr * dr + dg * dg + db * db) / (double)w;
}

static double wu_maximize(
    const FpHist* h,
    const WuBox* c,
    int dir,
    int first,
    int last,
    int* cut,
    int64_t whole_r,
    int64_t whole_g,
    int64_t whole_b,
    int64_t whole_w) {
  int64_t base_r = wu_bottom(c, dir, h->mr);
  int64_t base_g = wu_bottom(c, dir, h->mg);
  int64_t base_b = wu_bottom(c, dir, h->mb);
  int64_t base_w = wu_bottom(c, dir, h->wt);

  double max_val = 0.0;
  *cut = -1;
  for (int i = first; i < last; ++i) {
    int64_t half_r = base_r + wu_top(c, dir, i, h->mr);
    int64_t half_g = base_g + wu_top(c, dir, i, h->mg);
    int64_t half_b = base_b + wu_top(c, dir, i, h->mb);
    int64_t half_w = base_w + wu_top(c, dir, i, h->wt);
    if (half_w <= 0) continue;

    double dr = (double)half_r, dg = (double)half_g, db = (double)half_b;
    double temp = (dr * dr + dg * dg + db * db) / (double)half_w;

    int64_t rem_w = whole_w - half_w;
    if (rem_w <= 0) continue;
    dr = (double)(whole_r - half_r);
    dg = (double)(whole_g - half_g);
    db = (double)(whole_b - half_b);
    temp += (dr * dr + dg * dg + db * db) / (double)rem_w;

    if (temp > max_val) {
      max_val = temp;
      *cut = i;
    }
  }
  return max_val;
}

static int wu_cut(const FpHist* h, WuBox* one, WuBox* two) {
  int64_t whole_r = wu_vol_u32(one, h->mr);
  int64_t whole_g = wu_vol_u32(one, h->mg);
  int64_t whole_b = wu_vol_u32(one, h->mb);
  int64_t whole_w = wu_vol_u32(one, h->wt);

  int cut_r = -1, cut_g = -1, cut_b = -1;
  double max_r = wu_maximize(h, one, WU_DIR_R, one->r0 + 1, one->r1, &cut_r, whole_r, whole_g, whole_b, whole_w);
  double max_g = wu_maximize(h, one, WU_DIR_G, one->g0 + 1, one->g1, &cut_g, whole_r, whole_g, whole_b, whole_w);
  double max_b = wu_maximize(h, one, WU_DIR_B, one->b0 + 1, one->b1, &cut_b, whole_r, whole_g, whole_b, whole_w);

  int dir;
  if (max_r >= max_g && max_r >= max_b) {
    if (cut_r < 0) return 0;
    dir = WU_DIR_R;
  } else if (max_g >= max_r && max_g >= max_b) {
    if (cut_g < 0) return 0;
    dir = WU_DIR_G;
  } else {
    if (cut_b < 0) return 0;
    dir = WU_DIR_B;
  }

  two->r1 = one->r1;
  two->g1 = one->g1;
  two->b1 = one->b1;

  if (dir == WU_DIR_R) {
    one->r1 = cut_r;
    two->r0 = cut_r;
    two->g0 = one->g0;
    two->b0 = one->b0;
  } else if (dir == WU_DIR_G) {
    one->g1 = cut_g;
    two->r0 = one->r0;
    two->g0 = cut_g;
    two->b0 = one->b0;
  } else {
    one->b1 = cut_b;
    two->r0 = one->r0;
    two->g0 = one->g0;
    two->b0 = cut_b;
  }

  one->vol = (one->r1 - one->r0) * (one->g1 - one->g0) * (one->b1 - one->b0);
  two->vol = (two->r1 - two->r0) * (two->g1 - two->g0) * (two->b1 - two->b0);
  return 1;
}

static uint32_t wu_create_boxes(const FpHist* h, uint32_t max_colors, WuBox* cubes) {
  double vv[FP_MAX_COLORS];
  cubes[0].r0 = 0; cubes[0].r1 = FP_HIST_MAX;
  cubes[0].g0 = 0; cubes[0].g1 = FP_HIST_MAX;
  cubes[0].b0 = 0; cubes[0].b1 = FP_HIST_MAX;
  cubes[0].vol = FP_HIST_MAX * FP_HIST_MAX * FP_HIST_MAX;
  vv[0] = wu_variance(h, &cubes[0]);

  uint32_t next = 0;
  uint32_t count = max_colors;
  for (uint32_t i = 1; i < max_colors; ++i) {
    if (wu_cut(h, &cubes[next], &cubes[i])) {
      vv[next] = (cubes[next].vol > 1) ? wu_variance(h, &cubes[next]) : 0.0;
      vv[i] = (cubes[i].vol > 1) ? wu_variance(h, &cubes[i]) : 0.0;
    } else {
      vv[next] = 0.0;
      --i;
    }

    next = 0;
    double best = vv[0];
    for (uint32_t j = 1; j <= i; ++j) {
      if (vv[j] > best) {
        best = vv[j];
        next = j;
      }
    }
    if (best <= 0.0) {
      count = i + 1;
      break;
    }
  }
  return count;
}

/* ================= Hamerly TIE + SIMD Accelerated Jancey K-Means in Oklab ================= */

static inline uint32_t fp_nearest_centroid_simd(
    float L, float a, float b,
    const float* cL, const float* ca, const float* cb,
    uint32_t k, uint32_t k_pad,
    float* out_d2) {
  uint32_t best_k = 0;
  float best_d2 = 1e30f;

#if defined(FP_SIMD_NEON)
  float32x4_t vL = vdupq_n_f32(L);
  float32x4_t va = vdupq_n_f32(a);
  float32x4_t vb = vdupq_n_f32(b);
  float32x4_t min_v = vdupq_n_f32(1e30f);
  uint32x4_t min_idx = vdupq_n_u32(0);
  uint32x4_t cur_idx = {0, 1, 2, 3};
  const uint32x4_t step = vdupq_n_u32(4);

  for (uint32_t j = 0; j < k_pad; j += 4u) {
    float32x4_t dL = vsubq_f32(vL, vld1q_f32(cL + j));
    float32x4_t da = vsubq_f32(va, vld1q_f32(ca + j));
    float32x4_t db = vsubq_f32(vb, vld1q_f32(cb + j));
    float32x4_t d2 = vfmaq_f32(vfmaq_f32(vmulq_f32(dL, dL), da, da), db, db);
    uint32x4_t mask = vcltq_f32(d2, min_v);
    min_v = vbslq_f32(mask, d2, min_v);
    min_idx = vbslq_u32(mask, cur_idx, min_idx);
    cur_idx = vaddq_u32(cur_idx, step);
  }
  float lanes_d[4];
  uint32_t lanes_i[4];
  vst1q_f32(lanes_d, min_v);
  vst1q_u32(lanes_i, min_idx);
  for (int lane = 0; lane < 4; ++lane) {
    if (lanes_i[lane] < k && lanes_d[lane] < best_d2) {
      best_d2 = lanes_d[lane];
      best_k = lanes_i[lane];
    }
  }
#elif defined(FP_SIMD_SSE2)
  __m128 vL = _mm_set1_ps(L);
  __m128 va = _mm_set1_ps(a);
  __m128 vb = _mm_set1_ps(b);
  float lanes_d[4];
  for (uint32_t j = 0; j < k_pad; j += 4u) {
    __m128 dL = _mm_sub_ps(vL, _mm_loadu_ps(cL + j));
    __m128 da = _mm_sub_ps(va, _mm_loadu_ps(ca + j));
    __m128 db = _mm_sub_ps(vb, _mm_loadu_ps(cb + j));
    __m128 d2 = _mm_add_ps(_mm_add_ps(_mm_mul_ps(dL, dL), _mm_mul_ps(da, da)), _mm_mul_ps(db, db));
    _mm_storeu_ps(lanes_d, d2);
    for (uint32_t lane = 0; lane < 4u; ++lane) {
      uint32_t idx = j + lane;
      if (idx < k && lanes_d[lane] < best_d2) {
        best_d2 = lanes_d[lane];
        best_k = idx;
      }
    }
  }
#else
  (void)k_pad;
  for (uint32_t j = 0; j < k; ++j) {
    float dL = L - cL[j];
    float da = a - ca[j];
    float db = b - cb[j];
    float d2 = dL * dL + da * da + db * db;
    if (d2 < best_d2) {
      best_d2 = d2;
      best_k = j;
    }
  }
#endif

  *out_d2 = best_d2;
  return best_k;
}

static uint32_t fp_emit_dedup_colors(
    const float* cL,
    const float* ca,
    const float* cb,
    const uint32_t* pop,
    uint32_t k,
    FpColor* out_colors) {
  uint32_t out_n = 0;
  for (uint32_t i = 0; i < k; ++i) {
    if (pop[i] == 0u) continue;
    uint32_t argb = fp_oklab_to_argb(cL[i], ca[i], cb[i]);
    uint32_t found = out_n;
    for (uint32_t j = 0; j < out_n; ++j) {
      if (out_colors[j].argb == argb) {
        found = j;
        break;
      }
    }
    if (found < out_n) {
      out_colors[found].population += pop[i];
    } else {
      float L, a, b;
      uint8_t r = (uint8_t)((argb >> 16) & 0xFFu);
      uint8_t g = (uint8_t)((argb >> 8) & 0xFFu);
      uint8_t bl = (uint8_t)(argb & 0xFFu);
      fp_srgb_f32_to_oklab((float)r, (float)g, (float)bl, &L, &a, &b);
      out_colors[out_n].argb = argb;
      out_colors[out_n].population = pop[i];
      out_colors[out_n].L = L;
      out_colors[out_n].a = a;
      out_colors[out_n].b = b;
      out_colors[out_n].chroma = sqrtf(a * a + b * b);
      out_n++;
    }
  }
  fp_sort_colors_desc(out_colors, out_n);
  return out_n;
}

/* Grayscale 1D fast path: skips 3D prefix sum and 3D Oklab math completely */
static int32_t fp_quantize_grayscale(
    const FpHist* h,
    uint32_t max_colors,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  float pL[32];
  uint32_t pw[32];
  uint32_t m = 0;
  uint64_t total_w = 0;

  for (int i = 1; i < FP_HIST_SIDE; ++i) {
    int idx = fp_hist_index(i, i, i);
    uint32_t w = h->wt[idx];
    if (w == 0u) continue;
    float v = (float)h->mr[idx] / (float)w;
    float lin = fp_srgb_f32_to_linear(v);
    pL[m] = fp_fast_cbrtf(lin); /* Exact Oklab L for neutral gray (a=0, b=0) */
    pw[m] = w;
    total_w += w;
    m++;
  }

  if (m == 0u) return FP_ERR_NO_PIXELS;

  uint32_t k = m < max_colors ? m : max_colors;
  float cL[FP_MAX_COLORS];
  float ca[FP_MAX_COLORS];
  float cb[FP_MAX_COLORS];
  uint32_t pop[FP_MAX_COLORS];
  memset(ca, 0, sizeof(ca));
  memset(cb, 0, sizeof(cb));

  if (m <= max_colors) {
    for (uint32_t i = 0; i < m; ++i) {
      cL[i] = pL[i];
      pop[i] = pw[i];
    }
    *out_count = fp_emit_dedup_colors(cL, ca, cb, pop, m, out_colors);
    if (out_info) {
      out_info->unique_bins = m;
      out_info->is_grayscale = 1;
      out_info->is_exact = 0;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  /* Quantile initialization along sorted 1D luminance */
  uint64_t cum = 0;
  uint32_t bin = 0;
  for (uint32_t j = 0; j < k; ++j) {
    uint64_t target = (total_w * (2u * j + 1u)) / (2u * k);
    while (bin + 1u < m && cum + pw[bin] < target) {
      cum += pw[bin];
      bin++;
    }
    cL[j] = pL[bin];
  }

  uint8_t assign[32];
  memset(assign, 0xFF, sizeof(assign));
  uint8_t iters = 0;
  for (uint8_t it = 0; it < 12; ++it) {
    iters = (uint8_t)(it + 1);
    uint32_t moved = 0;
    double sumL[FP_MAX_COLORS];
    memset(sumL, 0, k * sizeof(double));
    memset(pop, 0, k * sizeof(uint32_t));

    for (uint32_t i = 0; i < m; ++i) {
      float best_d = 1e30f;
      uint32_t best_j = 0;
      for (uint32_t j = 0; j < k; ++j) {
        float d = fabsf(pL[i] - cL[j]);
        if (d < best_d) {
          best_d = d;
          best_j = j;
        }
      }
      if (assign[i] != (uint8_t)best_j) {
        assign[i] = (uint8_t)best_j;
        moved++;
      }
      sumL[best_j] += (double)pL[i] * (double)pw[i];
      pop[best_j] += pw[i];
    }
    for (uint32_t j = 0; j < k; ++j) {
      if (pop[j] > 0u) cL[j] = (float)(sumL[j] / (double)pop[j]);
    }
    if (moved == 0u && it > 0) break;
  }

  *out_count = fp_emit_dedup_colors(cL, ca, cb, pop, k, out_colors);
  if (out_info) {
    out_info->unique_bins = m;
    out_info->is_grayscale = 1;
    out_info->is_exact = 0;
    out_info->iterations = iters;
  }
  return FP_OK;
}

int32_t fp_quantize_hist(
    FpHist* h,
    uint32_t max_colors,
    uint32_t flags,
    FpColor* out_colors,
    uint32_t* out_count,
    FpImageInfo* out_info) {
  if (!h || !out_colors || !out_count || max_colors == 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  if (max_colors > FP_MAX_COLORS) {
    max_colors = FP_MAX_COLORS;
  }
  if (h->total_pixels == 0u) {
    *out_count = 0;
    return FP_ERR_NO_PIXELS;
  }

  /* Fast Path 1: Exact palette (unique colors <= max_colors) -> 0 quantization error! */
  if (!h->exact_overflow && h->exact_unique > 0u && h->exact_unique <= max_colors) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < FP_EXACT_HT_SIZE; ++i) {
      uint32_t key = h->exact_keys[i];
      if (key == 0u) continue;
      uint8_t r = (uint8_t)((key >> 16) & 0xFFu);
      uint8_t g = (uint8_t)((key >> 8) & 0xFFu);
      uint8_t b = (uint8_t)(key & 0xFFu);
      float L, a, ob;
      fp_srgb_f32_to_oklab((float)r, (float)g, (float)b, &L, &a, &ob);
      out_colors[n].argb = key;
      out_colors[n].population = h->exact_counts[i];
      out_colors[n].L = L;
      out_colors[n].a = a;
      out_colors[n].b = ob;
      out_colors[n].chroma = sqrtf(a * a + ob * ob);
      n++;
    }
    fp_sort_colors_desc(out_colors, n);
    *out_count = n;
    if (out_info) {
      out_info->unique_bins = n;
      out_info->is_grayscale = (h->chroma_diff == 0u) ? 1 : 0;
      out_info->is_exact = 1;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  /* Fast Path 2: Strictly grayscale image -> skip 3D Wu prefix sum completely */
  if (h->chroma_diff == 0u) {
    return fp_quantize_grayscale(h, max_colors, out_colors, out_count, out_info);
  }

  /* Stage 1: Compact all non-empty 5-bit bins BEFORE wu_compute_moments overwrites them */
  uint32_t m = 0;
  for (int r = 1; r < FP_HIST_SIDE; ++r) {
    for (int g = 1; g < FP_HIST_SIDE; ++g) {
      int base = fp_hist_index(r, g, 0);
      for (int b = 1; b < FP_HIST_SIDE; ++b) {
        if (h->wt[base + b] != 0u) m++;
      }
    }
  }
  if (m == 0u) {
    *out_count = 0;
    return FP_ERR_NO_PIXELS;
  }

  /* Allocate single contiguous workspace for M weighted Oklab bins */
  size_t m_pad = (size_t)((m + 3u) & ~3u);
  size_t ws_bytes = m_pad * (sizeof(float) * 6u + sizeof(uint32_t) + sizeof(uint16_t));
  uint8_t* ws = (uint8_t*)malloc(ws_bytes);
  if (!ws) return FP_ERR_ALLOC;

  float* lin_r  = (float*)ws;
  float* lin_g  = lin_r + m_pad;
  float* lin_b  = lin_g + m_pad;
  float* pL     = lin_b + m_pad;
  float* pa     = pL + m_pad;
  float* pb     = pa + m_pad;
  uint32_t* pw  = (uint32_t*)(pb + m_pad);
  uint16_t* assign = (uint16_t*)(pw + m_pad);

  uint32_t idx_m = 0;
  for (int r = 1; r < FP_HIST_SIDE; ++r) {
    for (int g = 1; g < FP_HIST_SIDE; ++g) {
      int base = fp_hist_index(r, g, 0);
      for (int b = 1; b < FP_HIST_SIDE; ++b) {
        int idx = base + b;
        uint32_t w = h->wt[idx];
        if (w == 0u) continue;
        float inv_w = 1.0f / (float)w;
        lin_r[idx_m] = fp_srgb_f32_to_linear((float)h->mr[idx] * inv_w);
        lin_g[idx_m] = fp_srgb_f32_to_linear((float)h->mg[idx] * inv_w);
        lin_b[idx_m] = fp_srgb_f32_to_linear((float)h->mb[idx] * inv_w);
        pw[idx_m] = w;
        idx_m++;
      }
    }
  }

  /* SIMD batch linear RGB -> Oklab on only the M non-empty bins */
  fp_linear_rgb_to_oklab_batch(lin_r, lin_g, lin_b, pL, pa, pb, m);

  /* Fast Path 3: Non-empty bins <= max_colors -> already optimal! */
  if (m <= max_colors) {
    *out_count = fp_emit_dedup_colors(pL, pa, pb, pw, m, out_colors);
    free(ws);
    if (out_info) {
      out_info->unique_bins = m;
      out_info->is_grayscale = 0;
      out_info->is_exact = 0;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  /* Stage 2: Cache-resident 5-bit Wu 3D Moment Quantizer for deterministic initial centroids */
  wu_compute_moments(h);
  WuBox cubes[FP_MAX_COLORS];
  uint32_t wu_k = wu_create_boxes(h, max_colors, cubes);

  float cL[FP_MAX_COLORS + 4];
  float ca[FP_MAX_COLORS + 4];
  float cb[FP_MAX_COLORS + 4];
  uint32_t pop[FP_MAX_COLORS];

  uint32_t k = 0;
  for (uint32_t i = 0; i < wu_k; ++i) {
    int64_t w = wu_vol_u32(&cubes[i], h->wt);
    if (w <= 0) continue;
    float inv_w = 1.0f / (float)w;
    float mr = (float)wu_vol_u32(&cubes[i], h->mr) * inv_w;
    float mg = (float)wu_vol_u32(&cubes[i], h->mg) * inv_w;
    float mb = (float)wu_vol_u32(&cubes[i], h->mb) * inv_w;
    fp_srgb_f32_to_oklab(mr, mg, mb, &cL[k], &ca[k], &cb[k]);
    pop[k] = (uint32_t)w;
    k++;
  }

  if (k == 0u) {
    free(ws);
    *out_count = 0;
    return FP_ERR_NO_PIXELS;
  }

  /* Optional Wu-only mode */
  if (flags & FP_FLAG_WU_ONLY) {
    *out_count = fp_emit_dedup_colors(cL, ca, cb, pop, k, out_colors);
    free(ws);
    if (out_info) {
      out_info->unique_bins = m;
      out_info->is_grayscale = 0;
      out_info->is_exact = 0;
      out_info->iterations = 0;
    }
    return FP_OK;
  }

  /* Pad SIMD centroid tail with sentinel values */
  uint32_t k_pad = (k + 3u) & ~3u;
  for (uint32_t j = k; j < k_pad; ++j) {
    cL[j] = 1e10f;
    ca[j] = 1e10f;
    cb[j] = 1e10f;
  }

  /* Stage 3: Hamerly TIE + 4-wide SIMD Accelerated Jancey K-Means in Oklab */
  float s2[FP_MAX_COLORS]; /* min squared distance from centroid k to any other centroid */
  double sumL[FP_MAX_COLORS];
  double suma[FP_MAX_COLORS];
  double sumb[FP_MAX_COLORS];
  const uint32_t max_iters = 12u;
  int use_jancey = (flags & FP_FLAG_USE_LLOYD) ? 0 : 1;
  double prev_sse = 1e300;
  uint8_t iters_run = 0;
  int last_was_overrelaxed = 0;

  for (uint32_t iter = 0; iter < max_iters; ++iter) {
    iters_run = (uint8_t)(iter + 1u);
    uint32_t moved = 0;
    double cur_sse = 0.0;

    memset(sumL, 0, k * sizeof(double));
    memset(suma, 0, k * sizeof(double));
    memset(sumb, 0, k * sizeof(double));
    memset(pop, 0, k * sizeof(uint32_t));

    if (iter == 0u || k <= 16u) {
      /* Direct 4-wide SIMD nearest-centroid search */
      for (uint32_t i = 0; i < m; ++i) {
        float best_d2;
        uint32_t best_k = fp_nearest_centroid_simd(
            pL[i], pa[i], pb[i], cL, ca, cb, k, k_pad, &best_d2);
        if (iter == 0u || assign[i] != (uint16_t)best_k) {
          assign[i] = (uint16_t)best_k;
          moved++;
        }
        double w = (double)pw[i];
        cur_sse += (double)best_d2 * w;
        sumL[best_k] += (double)pL[i] * w;
        suma[best_k] += (double)pa[i] * w;
        sumb[best_k] += (double)pb[i] * w;
        pop[best_k] += pw[i];
      }
    } else {
      /* Hamerly / Elkan O(K^2) nearest-neighbor centroid bound (zero sorting, zero malloc!) */
      for (uint32_t a_i = 0; a_i < k; ++a_i) s2[a_i] = 1e30f;
      for (uint32_t a_i = 0; a_i < k; ++a_i) {
        if (cL[a_i] > 1e5f) continue;
        float aL = cL[a_i], aA = ca[a_i], aB = cb[a_i];
        float min_a = s2[a_i];
        for (uint32_t b_i = a_i + 1u; b_i < k; ++b_i) {
          if (cL[b_i] > 1e5f) continue;
          float dL = aL - cL[b_i];
          float da = aA - ca[b_i];
          float db = aB - cb[b_i];
          float d2 = dL * dL + da * da + db * db;
          if (d2 < min_a) min_a = d2;
          if (d2 < s2[b_i]) s2[b_i] = d2;
        }
        s2[a_i] = min_a;
      }

      for (uint32_t i = 0; i < m; ++i) {
        float L = pL[i], a = pa[i], b = pb[i];
        uint32_t prev_k = assign[i];
        float dL0 = L - cL[prev_k];
        float da0 = a - ca[prev_k];
        float db0 = b - cb[prev_k];
        float best_d2 = dL0 * dL0 + da0 * da0 + db0 * db0;
        uint32_t best_k = prev_k;

        /* Exact Triangle Inequality check: if 4*d2(p, c_prev) <= min_{j!=prev} d2(c_prev, c_j),
         * no other centroid can be closer! Otherwise run 4-wide SIMD scan. */
        if (4.0f * best_d2 > s2[prev_k]) {
          best_k = fp_nearest_centroid_simd(L, a, b, cL, ca, cb, k, k_pad, &best_d2);
          if (best_k != prev_k) {
            assign[i] = (uint16_t)best_k;
            moved++;
          }
        }

        double w = (double)pw[i];
        cur_sse += (double)best_d2 * w;
        sumL[best_k] += (double)L * w;
        suma[best_k] += (double)a * w;
        sumb[best_k] += (double)b * w;
        pop[best_k] += pw[i];
      }
    }

    if (moved == 0u && iter > 0u) {
      /* Ensure final centroids are exact means if prior step used over-relaxation */
      if (last_was_overrelaxed) {
        for (uint32_t j = 0; j < k; ++j) {
          if (pop[j] > 0u) {
            double inv = 1.0 / (double)pop[j];
            cL[j] = (float)(sumL[j] * inv);
            ca[j] = (float)(suma[j] * inv);
            cb[j] = (float)(sumb[j] * inv);
          }
        }
      }
      break;
    }

    /* Safeguard Jancey over-relaxation: if SSE rises, immediately switch to exact Lloyd */
    if (use_jancey && iter > 1u && cur_sse > prev_sse * 1.0005) {
      use_jancey = 0;
    }
    prev_sse = cur_sse;

    float alpha = 1.0f;
    if (use_jancey && iter + 2u < max_iters) {
      /* Accelerated Jancey K-Means (Bounds, Celebi, & Maxwell, 2024):
       * Damped successive over-relaxation in (1.0, 1.6], always finishing with alpha = 1.0 */
      alpha = 1.55f - 0.45f * ((float)iter / (float)(max_iters - 2u));
      last_was_overrelaxed = 1;
    } else {
      last_was_overrelaxed = 0;
    }

    for (uint32_t j = 0; j < k; ++j) {
      if (pop[j] == 0u) {
        cL[j] = 1e10f;
        ca[j] = 1e10f;
        cb[j] = 1e10f;
        continue;
      }
      double inv = 1.0 / (double)pop[j];
      float meanL = (float)(sumL[j] * inv);
      float meana = (float)(suma[j] * inv);
      float meanb = (float)(sumb[j] * inv);
      if (alpha > 1.0f) {
        float nL = cL[j] + alpha * (meanL - cL[j]);
        float na = ca[j] + alpha * (meana - ca[j]);
        float nb = cb[j] + alpha * (meanb - cb[j]);
        if (nL < 0.0f) nL = 0.0f;
        if (nL > 1.0f) nL = 1.0f;
        cL[j] = nL;
        ca[j] = na;
        cb[j] = nb;
      } else {
        cL[j] = meanL;
        ca[j] = meana;
        cb[j] = meanb;
      }
    }
  }

  *out_count = fp_emit_dedup_colors(cL, ca, cb, pop, k, out_colors);

  free(ws);

  if (out_info) {
    out_info->unique_bins = m;
    out_info->is_grayscale = 0;
    out_info->is_exact = 0;
    out_info->iterations = iters_run;
  }
  return FP_OK;
}
