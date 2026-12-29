#include "fp_internal.h"

#include <math.h>
#include <stdlib.h>

typedef struct {
  int16_t L;
  int16_t a;
  int16_t b;
  int16_t pad;
} FpAmbiQ16;

struct FpAmbiL1 {
  uint32_t  colorspace;
  uint32_t  mode;
  FpAmbiQ16 q16_32_32[16 * 32 * 32]; /* 128 KiB direct lookup */
  FpAmbiQ16 q17_node[17 * 17 * 17];  /* 38.4 KiB trilinear vertices */
};

static inline uint8_t ambi_clamp_u8(float v) {
  int i = (int)(v + 0.5f);
  if (i < 0) return 0u;
  if (i > 255) return 255u;
  return (uint8_t)i;
}

static void ambi_yuv_to_oklab(
    uint8_t y, uint8_t u, uint8_t v, uint32_t colorspace,
    float* out_L, float* out_a, float* out_b) {
  float fy = 1.164383f * ((float)y - 16.0f);
  float fu = (float)u - 128.0f;
  float fv = (float)v - 128.0f;
  float rf, gf, bf;
  if (colorspace == FP_AMBI_BT709) {
    /* Limited-range ITU-R BT.709 (HD / UHD) */
    rf = fy + 1.792741f * fv;
    gf = fy - 0.213249f * fu - 0.532909f * fv;
    bf = fy + 2.112402f * fu;
  } else {
    /* Limited-range ITU-R BT.601 (SD / JPEG / ffmpeg default) */
    rf = fy + 1.596027f * fv;
    gf = fy - 0.391762f * fu - 0.812968f * fv;
    bf = fy + 2.017232f * fu;
  }
  uint8_t r8 = ambi_clamp_u8(rf);
  uint8_t g8 = ambi_clamp_u8(gf);
  uint8_t b8 = ambi_clamp_u8(bf);
  fp_srgb_f32_to_oklab((float)r8, (float)g8, (float)b8, out_L, out_a, out_b);
}

static inline FpAmbiQ16 ambi_pack(float L, float a, float b) {
  FpAmbiQ16 q;
  q.L = (int16_t)(L * 16384.0f);
  q.a = (int16_t)(a * 16384.0f);
  q.b = (int16_t)(b * 16384.0f);
  q.pad = 0;
  return q;
}

FP_EXPORT FpAmbiL1* fp_ambil1_create(uint32_t colorspace, uint32_t mode) {
  FpAmbiL1* ctx = (FpAmbiL1*)calloc(1u, sizeof(FpAmbiL1));
  if (!ctx) return NULL;
  ctx->colorspace = colorspace;
  ctx->mode = mode;

  if (mode == FP_AMBI_MODE_TRILINEAR_38K) {
    for (int iy = 0; iy < 17; ++iy) {
      int y = iy * 16;
      if (y > 255) y = 255;
      for (int iu = 0; iu < 17; ++iu) {
        int u = iu * 16;
        if (u > 255) u = 255;
        for (int iv = 0; iv < 17; ++iv) {
          int v = iv * 16;
          if (v > 255) v = 255;
          float L, a, b;
          ambi_yuv_to_oklab((uint8_t)y, (uint8_t)u, (uint8_t)v, colorspace, &L, &a, &b);
          ctx->q17_node[(iy * 17 + iu) * 17 + iv] = ambi_pack(L, a, b);
        }
      }
    }
  } else {
    for (int iy = 0; iy < 16; ++iy) {
      uint8_t y = (uint8_t)(iy * 16 + 8);
      for (int iu = 0; iu < 32; ++iu) {
        uint8_t u = (uint8_t)(iu * 8 + 4);
        for (int iv = 0; iv < 32; ++iv) {
          uint8_t v = (uint8_t)(iv * 8 + 4);
          float L, a, b;
          ambi_yuv_to_oklab(y, u, v, colorspace, &L, &a, &b);
          ctx->q16_32_32[(iy << 10) | (iu << 5) | iv] = ambi_pack(L, a, b);
        }
      }
    }
  }
  return ctx;
}

FP_EXPORT void fp_ambil1_destroy(FpAmbiL1* ctx) {
  free(ctx);
}

static inline void ambi_lookup_trilin(
    const FpAmbiQ16* tbl, uint8_t y, uint8_t u, uint8_t v,
    int32_t* oL, int32_t* oa, int32_t* ob) {
  int iy = y >> 4, fy = y & 15;
  int iu = u >> 4, fu = u & 15;
  int iv = v >> 4, fv = v & 15;
  int base = (iy * 17 + iu) * 17 + iv;
  const FpAmbiQ16* c000 = &tbl[base];
  const FpAmbiQ16* c001 = &tbl[base + 1];
  const FpAmbiQ16* c010 = &tbl[base + 17];
  const FpAmbiQ16* c011 = &tbl[base + 18];
  const FpAmbiQ16* c100 = &tbl[base + 289];
  const FpAmbiQ16* c101 = &tbl[base + 290];
  const FpAmbiQ16* c110 = &tbl[base + 306];
  const FpAmbiQ16* c111 = &tbl[base + 307];

  int wy0 = 16 - fy, wu0 = 16 - fu, wv0 = 16 - fv;
  int w000 = wy0 * wu0 * wv0, w001 = wy0 * wu0 * fv;
  int w010 = wy0 * fu * wv0,  w011 = wy0 * fu * fv;
  int w100 = fy * wu0 * wv0,  w101 = fy * wu0 * fv;
  int w110 = fy * fu * wv0,   w111 = fy * fu * fv;

  *oL += (w000 * c000->L + w001 * c001->L + w010 * c010->L + w011 * c011->L +
          w100 * c100->L + w101 * c101->L + w110 * c110->L + w111 * c111->L) >> 12;
  *oa += (w000 * c000->a + w001 * c001->a + w010 * c010->a + w011 * c011->a +
          w100 * c100->a + w101 * c101->a + w110 * c110->a + w111 * c111->a) >> 12;
  *ob += (w000 * c000->b + w001 * c001->b + w010 * c010->b + w011 * c011->b +
          w100 * c100->b + w101 * c101->b + w110 * c110->b + w111 * c111->b) >> 12;
}

FP_EXPORT int32_t fp_ambil1_extract_nv12(
    const FpAmbiL1* ctx,
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    FpAmbiZone out_zones[FP_AMBI_ZONES]) {
  if (!ctx || !nv12 || !out_zones || width < 24u || height < 24u ||
      (width & 1u) != 0u || (height & 1u) != 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t y_size = (size_t)width * (size_t)height;
  size_t required = y_size + (y_size >> 1);
  if (len < required) return FP_ERR_INVALID_ARGS;
  if (stride == 0u) stride = 4u;

  const uint8_t* yp = nv12;
  const uint8_t* uvp = nv12 + y_size;
  uint32_t sx = width / 12u;
  uint32_t sy = height / 12u;
  if (sx == 0u) sx = 1u;
  if (sy == 0u) sy = 1u;
  uint32_t mid_h = height - 2u * sy;
  if (mid_h == 0u) mid_h = 1u;

  int32_t  qL[FP_AMBI_ZONES] = {0};
  int32_t  qa[FP_AMBI_ZONES] = {0};
  int32_t  qb[FP_AMBI_ZONES] = {0};
  uint32_t cnt[FP_AMBI_ZONES] = {0};
  int trilin = (ctx->mode == FP_AMBI_MODE_TRILINEAR_38K);

  #define AMBI_SAMPLE(z, px, py) do { \
    uint8_t Y = yp[(size_t)(py) * width + (px)]; \
    size_t uvo = (size_t)((py) >> 1) * width + ((px) & ~1u); \
    uint8_t U = uvp[uvo], V = uvp[uvo + 1u]; \
    if (trilin) { \
      ambi_lookup_trilin(ctx->q17_node, Y, U, V, &qL[z], &qa[z], &qb[z]); \
    } else { \
      FpAmbiQ16 q = ctx->q16_32_32[((Y >> 4) << 10) | ((U >> 3) << 5) | (V >> 3)]; \
      qL[z] += q.L; qa[z] += q.a; qb[z] += q.b; \
    } \
    cnt[z]++; \
  } while (0)

  /* Non-overlapping border bands: 10 top, 10 bottom, 6 interior left, 6 interior right */
  for (uint32_t py = 0; py < sy; py += stride) {
    for (uint32_t px = 0; px < width; px += stride) {
      uint32_t z = (px * 10u) / width;
      AMBI_SAMPLE(z, px, py);
    }
  }
  for (uint32_t py = height - sy; py < height; py += stride) {
    for (uint32_t px = 0; px < width; px += stride) {
      uint32_t z = 10u + (px * 10u) / width;
      AMBI_SAMPLE(z, px, py);
    }
  }
  for (uint32_t py = sy; py < height - sy; py += stride) {
    uint32_t z = 20u + ((py - sy) * 6u) / mid_h;
    if (z > 25u) z = 25u;
    for (uint32_t px = 0; px < sx; px += stride) {
      AMBI_SAMPLE(z, px, py);
    }
  }
  for (uint32_t py = sy; py < height - sy; py += stride) {
    uint32_t z = 26u + ((py - sy) * 6u) / mid_h;
    if (z > 31u) z = 31u;
    for (uint32_t px = width - sx; px < width; px += stride) {
      AMBI_SAMPLE(z, px, py);
    }
  }
  #undef AMBI_SAMPLE

  for (uint32_t z = 0; z < FP_AMBI_ZONES; ++z) {
    if (cnt[z] == 0u) {
      out_zones[z].argb = 0xFF000000u;
      out_zones[z].L = 0.0f;
      out_zones[z].a = 0.0f;
      out_zones[z].b = 0.0f;
    } else {
      float inv = 1.0f / ((float)cnt[z] * 16384.0f);
      float L = (float)qL[z] * inv;
      float a = (float)qa[z] * inv;
      float b = (float)qb[z] * inv;
      out_zones[z].L = L;
      out_zones[z].a = a;
      out_zones[z].b = b;
      out_zones[z].argb = fp_oklab_to_argb(L, a, b);
    }
  }
  return FP_OK;
}

FP_EXPORT void fp_ambil1_smoother_init(
    FpAmbiSmoother* st,
    float deadband,
    float ema_alpha,
    float cut_threshold) {
  if (!st) return;
  memset(st, 0, sizeof(*st));
  st->deadband = (deadband > 0.0f) ? deadband : 0.006f;
  st->ema_alpha = (ema_alpha > 0.0f && ema_alpha <= 1.0f) ? ema_alpha : 0.25f;
  st->cut_threshold = (cut_threshold > 0.0f) ? cut_threshold : 0.08f;
  st->initialized = 0u;
}

FP_EXPORT void fp_ambil1_smoother_step(
    FpAmbiSmoother* st,
    const FpAmbiZone in_zones[FP_AMBI_ZONES],
    FpAmbiZone out_zones[FP_AMBI_ZONES]) {
  if (!st || !in_zones || !out_zones) return;
  if (!st->initialized) {
    memcpy(st->prev, in_zones, sizeof(st->prev));
    memcpy(out_zones, in_zones, sizeof(st->prev));
    st->initialized = 1u;
    return;
  }
  for (uint32_t z = 0; z < FP_AMBI_ZONES; ++z) {
    float dL = in_zones[z].L - st->prev[z].L;
    float da = in_zones[z].a - st->prev[z].a;
    float db = in_zones[z].b - st->prev[z].b;
    float d = sqrtf(dL * dL + da * da + db * db);
    float alpha = st->ema_alpha;
    if (d < st->deadband) alpha = 0.0f;
    else if (d > st->cut_threshold) alpha = 1.0f;
    st->prev[z].L += alpha * dL;
    st->prev[z].a += alpha * da;
    st->prev[z].b += alpha * db;
    st->prev[z].argb = fp_oklab_to_argb(st->prev[z].L, st->prev[z].a, st->prev[z].b);
    out_zones[z] = st->prev[z];
  }
}
