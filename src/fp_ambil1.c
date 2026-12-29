#include "fp_internal.h"

#include <math.h>
#include <stdlib.h>

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#  include <arm_neon.h>
#  define FP_AMBI_NEON 1
#endif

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

/* Probe whether row `py` is a uniform black letterbox bar across 16 horizontal taps */
static inline int ambi_row_is_black(const uint8_t* yp, uint32_t width, uint32_t py) {
  const uint8_t* row = yp + (size_t)py * width;
  uint32_t step = width >> 4;
  if (step < 1u) step = 1u;
  uint32_t x = step >> 1;
  uint8_t lo = 255u, hi = 0u;
  for (int i = 0; i < 16 && x < width; ++i, x += step) {
    uint8_t v = row[x];
    if (v < lo) lo = v;
    if (v > hi) hi = v;
  }
  /* Limited-range BT.601/709 black is Y=16; allow H.264/HEVC quantization margin up to Y=24 */
  return (hi <= 24u && (uint32_t)(hi - lo) <= 8u);
}

/* Probe whether column `px` is a uniform black pillarbox bar across 16 vertical taps */
static inline int ambi_col_is_black(const uint8_t* yp, uint32_t width, uint32_t height, uint32_t px) {
  uint32_t step = height >> 4;
  if (step < 1u) step = 1u;
  uint32_t y = step >> 1;
  uint8_t lo = 255u, hi = 0u;
  for (int i = 0; i < 16 && y < height; ++i, y += step) {
    uint8_t v = yp[(size_t)y * width + px];
    if (v < lo) lo = v;
    if (v > hi) hi = v;
  }
  return (hi <= 24u && (uint32_t)(hi - lo) <= 8u);
}

FP_EXPORT int32_t fp_ambil1_detect_crop_nv12(
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    FpAmbiCrop* out_crop) {
  if (!nv12 || !out_crop || width < 48u || height < 48u ||
      (width & 1u) != 0u || (height & 1u) != 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t y_size = (size_t)width * (size_t)height;
  if (len < y_size + (y_size >> 1)) return FP_ERR_INVALID_ARGS;

  memset(out_crop, 0, sizeof(*out_crop));

  /* 1. Letterbox detection (top & bottom horizontal black bars, max 25% each) */
  uint32_t max_tb = height >> 2;
  uint32_t top_bar = 0u;
  while (top_bar < max_tb && ambi_row_is_black(nv12, width, top_bar)) {
    top_bar += 4u;
  }
  uint32_t bot_bar = 0u;
  while (bot_bar < max_tb && ambi_row_is_black(nv12, width, height - 1u - bot_bar)) {
    bot_bar += 4u;
  }
  /* Require symmetric top & bottom bars (>= 16 px each) so dark skies never false-trigger */
  uint32_t tol_tb = height / 20u;
  if (tol_tb < 8u) tol_tb = 8u;
  uint32_t diff_tb = (top_bar > bot_bar) ? (top_bar - bot_bar) : (bot_bar - top_bar);
  if (top_bar >= 16u && bot_bar >= 16u && diff_tb <= tol_tb) {
    /* Confirm center of frame is NOT pure black (avoid triggering on fade-to-black scenes) */
    if (!ambi_row_is_black(nv12, width, height >> 1)) {
      /* Refine 1-row margin inside the active image */
      uint32_t t = (top_bar > 2u) ? ((top_bar + 2u) & ~1u) : top_bar;
      uint32_t b = (bot_bar > 2u) ? ((bot_bar + 2u) & ~1u) : bot_bar;
      if (t + b + 48u <= height) {
        out_crop->top = t;
        out_crop->bottom = b;
      }
    }
  }

  /* 2. Pillarbox detection (left & right vertical black bars for 4:3 content on 16:9) */
  uint32_t max_lr = width >> 2;
  uint32_t left_bar = 0u;
  while (left_bar < max_lr && ambi_col_is_black(nv12, width, height, left_bar)) {
    left_bar += 4u;
  }
  uint32_t right_bar = 0u;
  while (right_bar < max_lr && ambi_col_is_black(nv12, width, height, width - 1u - right_bar)) {
    right_bar += 4u;
  }
  uint32_t tol_lr = width / 20u;
  if (tol_lr < 8u) tol_lr = 8u;
  uint32_t diff_lr = (left_bar > right_bar) ? (left_bar - right_bar) : (right_bar - left_bar);
  if (left_bar >= 16u && right_bar >= 16u && diff_lr <= tol_lr) {
    if (!ambi_col_is_black(nv12, width, height, width >> 1)) {
      uint32_t l = (left_bar + 2u) & ~1u;
      uint32_t r = (right_bar + 2u) & ~1u;
      if (l + r + 48u <= width) {
        out_crop->left = l;
        out_crop->right = r;
      }
    }
  }

  return FP_OK;
}

/* Zone-rectangle accumulator: zero inner-loop divisions, register-pinned, NEON trilinear! */
static inline void ambi_accum_rect_fast(
    const FpAmbiQ16* tbl,
    const uint8_t* yp,
    const uint8_t* uvp,
    uint32_t width,
    uint32_t x0, uint32_t x1,
    uint32_t y0, uint32_t y1,
    uint32_t stride,
    FpAmbiZone* out) {
  int32_t sL = 0, sa = 0, sb = 0;
  uint32_t sc = 0;
#if defined(FP_AMBI_NEON)
  int32x4_t acc = vdupq_n_s32(0);
  for (uint32_t py = y0; py < y1; py += stride) {
    const uint8_t* yrow = yp + (size_t)py * width;
    const uint8_t* uvrow = uvp + (size_t)(py >> 1) * width;
    for (uint32_t px = x0; px < x1; px += stride) {
      uint32_t Y = yrow[px];
      uint32_t uvx = px & ~1u;
      uint32_t U = uvrow[uvx];
      uint32_t V = uvrow[uvx + 1u];
      const FpAmbiQ16* q = &tbl[((Y >> 4) << 10) | ((U >> 3) << 5) | (V >> 3)];
      acc = vaddw_s16(acc, vld1_s16(&q->L));
      sc++;
    }
  }
  sL = vgetq_lane_s32(acc, 0);
  sa = vgetq_lane_s32(acc, 1);
  sb = vgetq_lane_s32(acc, 2);
#else
  for (uint32_t py = y0; py < y1; py += stride) {
    const uint8_t* yrow = yp + (size_t)py * width;
    const uint8_t* uvrow = uvp + (size_t)(py >> 1) * width;
    for (uint32_t px = x0; px < x1; px += stride) {
      uint32_t Y = yrow[px];
      uint32_t uvx = px & ~1u;
      uint32_t U = uvrow[uvx];
      uint32_t V = uvrow[uvx + 1u];
      FpAmbiQ16 q = tbl[((Y >> 4) << 10) | ((U >> 3) << 5) | (V >> 3)];
      sL += q.L;
      sa += q.a;
      sb += q.b;
      sc++;
    }
  }
#endif
  if (sc == 0u) {
    out->argb = 0xFF000000u;
    out->L = 0.0f; out->a = 0.0f; out->b = 0.0f;
  } else {
    float inv = 1.0f / ((float)sc * 16384.0f);
    float L = (float)sL * inv;
    float a = (float)sa * inv;
    float b = (float)sb * inv;
    out->L = L; out->a = a; out->b = b;
    out->argb = fp_oklab_to_argb(L, a, b);
  }
}

static inline void ambi_accum_rect_trilin(
    const FpAmbiQ16* tbl,
    const uint8_t* yp,
    const uint8_t* uvp,
    uint32_t width,
    uint32_t x0, uint32_t x1,
    uint32_t y0, uint32_t y1,
    uint32_t stride,
    FpAmbiZone* out) {
  int32_t sL = 0, sa = 0, sb = 0;
  uint32_t sc = 0;
#if defined(FP_AMBI_NEON)
  int32x4_t acc = vdupq_n_s32(0);
  for (uint32_t py = y0; py < y1; py += stride) {
    const uint8_t* yrow = yp + (size_t)py * width;
    const uint8_t* uvrow = uvp + (size_t)(py >> 1) * width;
    for (uint32_t px = x0; px < x1; px += stride) {
      uint32_t Y = yrow[px];
      uint32_t uvx = px & ~1u;
      uint32_t U = uvrow[uvx];
      uint32_t V = uvrow[uvx + 1u];

      int iy = (int)(Y >> 4), fy = (int)(Y & 15u);
      int iu = (int)(U >> 4), fu = (int)(U & 15u);
      int iv = (int)(V >> 4), fv = (int)(V & 15u);
      int base = (iy * 17 + iu) * 17 + iv;

      int16_t wy0 = (int16_t)(16 - fy), wu0 = (int16_t)(16 - fu), wv0 = (int16_t)(16 - fv);
      int16_t w000 = (int16_t)(wy0 * wu0 * wv0), w001 = (int16_t)(wy0 * wu0 * fv);
      int16_t w010 = (int16_t)(wy0 * fu  * wv0), w011 = (int16_t)(wy0 * fu  * fv);
      int16_t w100 = (int16_t)(fy  * wu0 * wv0), w101 = (int16_t)(fy  * wu0 * fv);
      int16_t w110 = (int16_t)(fy  * fu  * wv0), w111 = (int16_t)(fy  * fu  * fv);

      int32x4_t v = vmull_n_s16(vld1_s16(&tbl[base].L), w000);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 1].L),   w001);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 17].L),  w010);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 18].L),  w011);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 289].L), w100);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 290].L), w101);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 306].L), w110);
      v = vmlal_n_s16(v, vld1_s16(&tbl[base + 307].L), w111);
      acc = vaddq_s32(acc, vshrq_n_s32(v, 12));
      sc++;
    }
  }
  sL = vgetq_lane_s32(acc, 0);
  sa = vgetq_lane_s32(acc, 1);
  sb = vgetq_lane_s32(acc, 2);
#else
  for (uint32_t py = y0; py < y1; py += stride) {
    const uint8_t* yrow = yp + (size_t)py * width;
    const uint8_t* uvrow = uvp + (size_t)(py >> 1) * width;
    for (uint32_t px = x0; px < x1; px += stride) {
      uint32_t Y = yrow[px];
      uint32_t uvx = px & ~1u;
      uint32_t U = uvrow[uvx];
      uint32_t V = uvrow[uvx + 1u];

      int iy = (int)(Y >> 4), fy = (int)(Y & 15u);
      int iu = (int)(U >> 4), fu = (int)(U & 15u);
      int iv = (int)(V >> 4), fv = (int)(V & 15u);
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
      int w010 = wy0 * fu  * wv0, w011 = wy0 * fu  * fv;
      int w100 = fy  * wu0 * wv0, w101 = fy  * wu0 * fv;
      int w110 = fy  * fu  * wv0, w111 = fy  * fu  * fv;

      sL += (w000 * c000->L + w001 * c001->L + w010 * c010->L + w011 * c011->L +
             w100 * c100->L + w101 * c101->L + w110 * c110->L + w111 * c111->L) >> 12;
      sa += (w000 * c000->a + w001 * c001->a + w010 * c010->a + w011 * c011->a +
             w100 * c100->a + w101 * c101->a + w110 * c110->a + w111 * c111->a) >> 12;
      sb += (w000 * c000->b + w001 * c001->b + w010 * c010->b + w011 * c011->b +
             w100 * c100->b + w101 * c101->b + w110 * c110->b + w111 * c111->b) >> 12;
      sc++;
    }
  }
#endif
  if (sc == 0u) {
    out->argb = 0xFF000000u;
    out->L = 0.0f; out->a = 0.0f; out->b = 0.0f;
  } else {
    float inv = 1.0f / ((float)sc * 16384.0f);
    float L = (float)sL * inv;
    float a = (float)sa * inv;
    float b = (float)sb * inv;
    out->L = L; out->a = a; out->b = b;
    out->argb = fp_oklab_to_argb(L, a, b);
  }
}

FP_EXPORT int32_t fp_ambil1_extract_nv12_crop(
    const FpAmbiL1* ctx,
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    const FpAmbiCrop* crop,
    FpAmbiZone out_zones[FP_AMBI_ZONES]) {
  if (!ctx || !nv12 || !out_zones || width < 24u || height < 24u ||
      (width & 1u) != 0u || (height & 1u) != 0u) {
    return FP_ERR_INVALID_ARGS;
  }
  size_t y_size = (size_t)width * (size_t)height;
  size_t required = y_size + (y_size >> 1);
  if (len < required) return FP_ERR_INVALID_ARGS;
  if (stride == 0u) stride = 4u;

  uint32_t ct = 0u, cb = 0u, cl = 0u, cr = 0u;
  if (crop) {
    ct = crop->top; cb = crop->bottom; cl = crop->left; cr = crop->right;
    if (ct + cb + 24u > height || cl + cr + 24u > width) {
      ct = cb = cl = cr = 0u;
    }
  }
  uint32_t aw = width - cl - cr;
  uint32_t ah = height - ct - cb;
  uint32_t sx = aw / 12u;
  uint32_t sy = ah / 12u;
  if (sx == 0u) sx = 1u;
  if (sy == 0u) sy = 1u;
  uint32_t mid_y0 = ct + sy;
  uint32_t mid_h = ah - 2u * sy;
  if (mid_h == 0u) mid_h = 1u;

  uint32_t x_edge[11];
  for (uint32_t i = 0; i <= 10u; ++i) x_edge[i] = cl + (i * aw) / 10u;
  uint32_t y_edge[7];
  for (uint32_t i = 0; i <= 6u; ++i) y_edge[i] = mid_y0 + (i * mid_h) / 6u;

  const uint8_t* yp = nv12;
  const uint8_t* uvp = nv12 + y_size;
  int trilin = (ctx->mode == FP_AMBI_MODE_TRILINEAR_38K);

  if (trilin) {
    const FpAmbiQ16* tbl = ctx->q17_node;
    for (uint32_t z = 0; z < 10u; ++z) {
      ambi_accum_rect_trilin(tbl, yp, uvp, width, x_edge[z], x_edge[z + 1], ct, ct + sy, stride, &out_zones[z]);
      ambi_accum_rect_trilin(tbl, yp, uvp, width, x_edge[z], x_edge[z + 1], ct + ah - sy, ct + ah, stride, &out_zones[10u + z]);
    }
    for (uint32_t z = 0; z < 6u; ++z) {
      ambi_accum_rect_trilin(tbl, yp, uvp, width, cl, cl + sx, y_edge[z], y_edge[z + 1], stride, &out_zones[20u + z]);
      ambi_accum_rect_trilin(tbl, yp, uvp, width, cl + aw - sx, cl + aw, y_edge[z], y_edge[z + 1], stride, &out_zones[26u + z]);
    }
  } else {
    const FpAmbiQ16* tbl = ctx->q16_32_32;
    for (uint32_t z = 0; z < 10u; ++z) {
      ambi_accum_rect_fast(tbl, yp, uvp, width, x_edge[z], x_edge[z + 1], ct, ct + sy, stride, &out_zones[z]);
      ambi_accum_rect_fast(tbl, yp, uvp, width, x_edge[z], x_edge[z + 1], ct + ah - sy, ct + ah, stride, &out_zones[10u + z]);
    }
    for (uint32_t z = 0; z < 6u; ++z) {
      ambi_accum_rect_fast(tbl, yp, uvp, width, cl, cl + sx, y_edge[z], y_edge[z + 1], stride, &out_zones[20u + z]);
      ambi_accum_rect_fast(tbl, yp, uvp, width, cl + aw - sx, cl + aw, y_edge[z], y_edge[z + 1], stride, &out_zones[26u + z]);
    }
  }
  return FP_OK;
}

FP_EXPORT int32_t fp_ambil1_extract_nv12(
    const FpAmbiL1* ctx,
    const uint8_t* nv12,
    size_t len,
    uint32_t width,
    uint32_t height,
    uint32_t stride,
    FpAmbiZone out_zones[FP_AMBI_ZONES]) {
  return fp_ambil1_extract_nv12_crop(ctx, nv12, len, width, height, stride, NULL, out_zones);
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
