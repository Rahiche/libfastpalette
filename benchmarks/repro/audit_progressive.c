/*
 * Reproducible Multi-Encoder & Multi-Scan-Script Progressive JPEG Audit Driver
 *
 * Evaluates libfastpalette's progressive JPEG handling across encoders and scan scripts:
 *   - Exact Scan-0 parameters (ns, Ss, Se, Ah, Al)
 *   - Whether the single-pass zero-dc_grid fast path (decode_progressive_dc_direct) qualified
 *     or fell back to multi-scan dc_grid
 *   - Exact bytes read vs total file bytes (% bytes skipped)
 *   - End-to-end wall-clock latency (median of 9 runs after 2 warmup) vs libjpeg-turbo 1/8
 *     and libjpeg-turbo 1/1
 *   - Per-image palette CIEDE2000 RMSE (K=16, DIN99d, evaluated against full 1/1 IDCT pixels
 *     at coprime stride st=19) compared against BOTH:
 *       (a) Full-IDCT Reference: libjpeg-turbo 1/1 RGB -> fp_quantize_rgb (DIN99d, K=16)
 *       (b) Full-DC (Al=0) Reference: libjpeg-turbo 1/8 RGB -> fp_quantize_rgb (DIN99d, K=16)
 */

#define _POSIX_C_SOURCE 200112L
#include "fast_palette.h"
#include "fp_internal.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <jpeglib.h>

static double now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6;
}

static int cmp_double(const void* a, const void* b) {
  double x = *(const double*)a, y = *(const double*)b;
  return (x > y) - (x < y);
}

static uint8_t* read_all(const char* path, size_t* out_len) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz <= 0) { fclose(f); return NULL; }
  if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
  uint8_t* buf = (uint8_t*)malloc((size_t)sz);
  if (!buf) { fclose(f); return NULL; }
  if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
  fclose(f);
  *out_len = (size_t)sz;
  return buf;
}

/* Exact sRGB -> CIELAB D65 & CIEDE2000 (Sharma-Wu-Dalal 2005) */
typedef struct { double L, a, b; } Lab;

static double srgb_lin_lut[256];
static void init_srgb_lut(void) {
  for (int i = 0; i < 256; ++i) {
    double v = i / 255.0;
    srgb_lin_lut[i] = (v <= 0.04045) ? (v / 12.92) : pow((v + 0.055) / 1.055, 2.4);
  }
}

static inline Lab rgb_to_lab(uint8_t r, uint8_t g, uint8_t b) {
  double lr = srgb_lin_lut[r], lg = srgb_lin_lut[g], lb = srgb_lin_lut[b];
  double X = (0.4124564 * lr + 0.3575761 * lg + 0.1804375 * lb) / 0.95047;
  double Y = (0.2126729 * lr + 0.7151522 * lg + 0.0721750 * lb);
  double Z = (0.0193339 * lr + 0.1191920 * lg + 0.9503041 * lb) / 1.08883;
  const double eps = 216.0 / 24389.0, kap = 841.0 / 108.0;
  double fx = (X > eps) ? cbrt(X) : (kap * X + 16.0 / 116.0);
  double fy = (Y > eps) ? cbrt(Y) : (kap * Y + 16.0 / 116.0);
  double fz = (Z > eps) ? cbrt(Z) : (kap * Z + 16.0 / 116.0);
  Lab out = { 116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz) };
  return out;
}

static inline double ciede2000(Lab c1, Lab c2) {
  const double deg2rad = 3.14159265358979323846 / 180.0;
  const double rad2deg = 180.0 / 3.14159265358979323846;
  double C1 = sqrt(c1.a * c1.a + c1.b * c1.b);
  double C2 = sqrt(c2.a * c2.a + c2.b * c2.b);
  double Cab = 0.5 * (C1 + C2);
  double C7 = pow(Cab, 7.0);
  double G = 0.5 * (1.0 - sqrt(C7 / (C7 + 6103515625.0)));
  double a1p = (1.0 + G) * c1.a, a2p = (1.0 + G) * c2.a;
  double C1p = sqrt(a1p * a1p + c1.b * c1.b);
  double C2p = sqrt(a2p * a2p + c2.b * c2.b);
  double h1p = (C1p < 1e-12) ? 0.0 : atan2(c1.b, a1p) * rad2deg; if (h1p < 0.0) h1p += 360.0;
  double h2p = (C2p < 1e-12) ? 0.0 : atan2(c2.b, a2p) * rad2deg; if (h2p < 0.0) h2p += 360.0;
  double dLp = c2.L - c1.L;
  double dCp = C2p - C1p;
  double dhp = 0.0;
  if (C1p * C2p > 1e-12) {
    double dh = h2p - h1p;
    if (dh > 180.0) dh -= 360.0;
    else if (dh < -180.0) dh += 360.0;
    dhp = dh;
  }
  double dHp = 2.0 * sqrt(C1p * C2p) * sin(0.5 * dhp * deg2rad);
  double Lbp = 0.5 * (c1.L + c2.L);
  double Cbp = 0.5 * (C1p + C2p);
  double hbp = h1p + h2p;
  if (C1p * C2p > 1e-12) {
    if (fabs(h1p - h2p) <= 180.0) hbp = 0.5 * (h1p + h2p);
    else if (h1p + h2p < 360.0)   hbp = 0.5 * (h1p + h2p + 360.0);
    else                          hbp = 0.5 * (h1p + h2p - 360.0);
  }
  double T = 1.0 - 0.17 * cos((hbp - 30.0) * deg2rad)
                 + 0.24 * cos((2.0 * hbp) * deg2rad)
                 + 0.32 * cos((3.0 * hbp + 6.0) * deg2rad)
                 - 0.20 * cos((4.0 * hbp - 63.0) * deg2rad);
  double dth = 30.0 * exp(-pow((hbp - 275.0) / 25.0, 2.0));
  double Cbp7 = pow(Cbp, 7.0);
  double RC = 2.0 * sqrt(Cbp7 / (Cbp7 + 6103515625.0));
  double Lm50 = Lbp - 50.0;
  double SL = 1.0 + (0.015 * Lm50 * Lm50) / sqrt(20.0 + Lm50 * Lm50);
  double SC = 1.0 + 0.045 * Cbp;
  double SH = 1.0 + 0.015 * Cbp * T;
  double RT = -sin(2.0 * dth * deg2rad) * RC;
  double tL = dLp / SL, tC = dCp / SC, tH = dHp / SH;
  return sqrt(tL * tL + tC * tC + tH * tH + RT * tC * tH);
}

static uint8_t* decode_libjpeg(const uint8_t* data, size_t len, int scale_denom, uint32_t* ow, uint32_t* oh) {
  struct jpeg_decompress_struct cinfo;
  struct jpeg_error_mgr jerr;
  cinfo.err = jpeg_std_error(&jerr);
  jpeg_create_decompress(&cinfo);
  jpeg_mem_src(&cinfo, data, (unsigned long)len);
  jpeg_read_header(&cinfo, TRUE);
  cinfo.scale_num = 1;
  cinfo.scale_denom = (unsigned int)scale_denom;
  cinfo.out_color_space = JCS_RGB;
  jpeg_start_decompress(&cinfo);
  uint32_t w = cinfo.output_width, h = cinfo.output_height;
  uint8_t* rgb = (uint8_t*)malloc((size_t)w * (size_t)h * 3u);
  if (!rgb) { jpeg_destroy_decompress(&cinfo); return NULL; }
  while (cinfo.output_scanline < h) {
    JSAMPROW row = rgb + (size_t)cinfo.output_scanline * (size_t)w * 3u;
    jpeg_read_scanlines(&cinfo, &row, 1);
  }
  jpeg_finish_decompress(&cinfo);
  jpeg_destroy_decompress(&cinfo);
  *ow = w; *oh = h;
  return rgb;
}

static double eval_palette_de00_rmse(const Lab* px, uint32_t n_px, const FpColor* pal, uint32_t cnt) {
  Lab pLab[64];
  for (uint32_t j = 0; j < cnt; ++j) {
    pLab[j] = rgb_to_lab((uint8_t)((pal[j].argb >> 16) & 255u),
                         (uint8_t)((pal[j].argb >> 8) & 255u),
                         (uint8_t)(pal[j].argb & 255u));
  }
  double sse = 0.0;
  for (uint32_t i = 0; i < n_px; ++i) {
    double best = 1e30;
    for (uint32_t j = 0; j < cnt; ++j) {
      double d = ciede2000(px[i], pLab[j]);
      if (d < best) best = d;
    }
    sse += best * best;
  }
  return sqrt(sse / (double)n_px);
}

static const char* variant_of(const char* name) {
  if (strstr(name, "cjpeg_def_al1"))          return "cjpeg_def_al1";
  if (strstr(name, "cjpeg_opt_al1"))          return "cjpeg_opt_al1";
  if (strstr(name, "cjpeg_q50_al1"))          return "cjpeg_q50_al1";
  if (strstr(name, "cjpeg_444_al1"))          return "cjpeg_444_al1";
  if (strstr(name, "cjpeg_gray_al1"))         return "cjpeg_gray_al1";
  if (strstr(name, "cjpeg_scans_al0"))        return "cjpeg_scans_al0";
  if (strstr(name, "cjpeg_scans_al2"))        return "cjpeg_scans_al2";
  if (strstr(name, "cjpeg_scans_noninter"))   return "cjpeg_noninterleaved";
  if (strstr(name, "pillow_prog_q85"))        return "pillow_prog_q85";
  if (strstr(name, "sample_prog_"))           return "fixture_prog";
  return "other";
}

static const char* basename_of(const char* path) {
  const char* s = strrchr(path, '/');
  return s ? s + 1 : path;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <prog1.jpg> [prog2.jpg ...]\n", argv[0]);
    return 2;
  }
  init_srgb_lut();

  printf("file,variant,width,height,num_comps,bytes_total,bytes_consumed,bytes_skipped_pct,"
         "scan0_ns,scan0_ss,scan0_se,scan0_ah,scan0_al,scans_visited,fast_path_taken,used_dc_grid,"
         "fp_ms,turbo_1_8_ms,turbo_1_1_ms,speedup_vs_1_8,speedup_vs_1_1,"
         "fp_de00_rmse,ref_al0_dc_de00_rmse,ref_full_idct_de00_rmse,"
         "delta_vs_al0_dc,delta_vs_full_idct\n");

  const int WARMUP = 2, RUNS = 9;
  for (int i = 1; i < argc; ++i) {
    const char* path = argv[i];
    size_t len = 0;
    uint8_t* data = read_all(path, &len);
    if (!data) { fprintf(stderr, "ERROR: cannot read %s\n", path); return 1; }

    /* Run libfastpalette */
    FpColor pal_fp[16]; uint32_t cnt_fp = 0; FpImageInfo info_fp;
    FpProgDiag diag;
    double t_fp[16], t_18[16], t_11[16];
    for (int r = -WARMUP; r < RUNS; ++r) {
      double t0 = now_ms();
      int32_t st = fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST, pal_fp, &cnt_fp, &info_fp);
      double dt = now_ms() - t0;
      if (st != FP_OK) { fprintf(stderr, "ERROR: fp_quantize_encoded failed (%d) on %s\n", st, path); free(data); return 1; }
      if (r == 0) fp_jpeg_last_prog_diag(&diag);
      if (r >= 0) t_fp[r] = dt;
    }

    /* Reference A: Full 1/1 IDCT via libjpeg-turbo -> same DIN99d K=16 quantizer */
    FpColor pal_11[16]; uint32_t cnt_11 = 0; FpImageInfo info_11;
    uint32_t fw = 0, fh = 0;
    uint8_t* full_rgb = NULL;
    for (int r = -WARMUP; r < RUNS; ++r) {
      double t0 = now_ms();
      uint8_t* rgb = decode_libjpeg(data, len, 1, &fw, &fh);
      fp_quantize_rgb(rgb, (size_t)fw * fh * 3u, fw, fh, 16, FP_FLAG_DEFAULT_FAST, pal_11, &cnt_11, &info_11);
      double dt = now_ms() - t0;
      if (r >= 0) t_11[r] = dt;
      if (r == RUNS - 1) full_rgb = rgb; else free(rgb);
    }

    /* Reference B: Exact Al=0 DC via libjpeg-turbo 1/8 -> same DIN99d K=16 quantizer */
    FpColor pal_18[16]; uint32_t cnt_18 = 0; FpImageInfo info_18;
    for (int r = -WARMUP; r < RUNS; ++r) {
      double t0 = now_ms();
      uint32_t sw = 0, sh = 0;
      uint8_t* srgb = decode_libjpeg(data, len, 8, &sw, &sh);
      fp_quantize_rgb(srgb, (size_t)sw * sh * 3u, sw, sh, 16, FP_FLAG_DEFAULT_FAST, pal_18, &cnt_18, &info_18);
      double dt = now_ms() - t0;
      free(srgb);
      if (r >= 0) t_18[r] = dt;
    }

    qsort(t_fp, RUNS, sizeof(double), cmp_double);
    qsort(t_18, RUNS, sizeof(double), cmp_double);
    qsort(t_11, RUNS, sizeof(double), cmp_double);
    double med_fp = t_fp[RUNS / 2], med_18 = t_18[RUNS / 2], med_11 = t_11[RUNS / 2];

    /* Evaluate all 3 palettes against full 1/1 IDCT pixels (coprime stride st=19) */
    uint32_t total_px = fw * fh;
    const uint32_t st = 19u;
    uint32_t n_px = (total_px + st - 1u) / st;
    Lab* px_lab = (Lab*)malloc((size_t)n_px * sizeof(Lab));
    uint32_t idx = 0;
    for (uint32_t p = 0; p < total_px; p += st) {
      px_lab[idx++] = rgb_to_lab(full_rgb[p * 3u], full_rgb[p * 3u + 1u], full_rgb[p * 3u + 2u]);
    }
    double de_fp = eval_palette_de00_rmse(px_lab, idx, pal_fp, cnt_fp);
    double de_18 = eval_palette_de00_rmse(px_lab, idx, pal_18, cnt_18);
    double de_11 = eval_palette_de00_rmse(px_lab, idx, pal_11, cnt_11);
    free(px_lab);
    free(full_rgb);

    double skipped = diag.bytes_total ? 100.0 * (1.0 - (double)diag.bytes_consumed / (double)diag.bytes_total) : 0.0;
    const char* fname = basename_of(path);
    printf("%s,%s,%u,%u,%d,%zu,%zu,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%.4f,%.4f,%.4f,%.2f,%.2f,%.4f,%.4f,%.4f,%+.4f,%+.4f\n",
           fname, variant_of(fname), fw, fh, diag.num_comps,
           diag.bytes_total, diag.bytes_consumed, skipped,
           diag.scan0_ns, diag.scan0_ss, diag.scan0_se, diag.scan0_ah, diag.scan0_al,
           diag.scans_visited, diag.fast_path_taken, diag.used_dc_grid,
           med_fp, med_18, med_11,
           med_fp > 0 ? med_18 / med_fp : 0.0,
           med_fp > 0 ? med_11 / med_fp : 0.0,
           de_fp, de_18, de_11, de_fp - de_18, de_fp - de_11);
    free(data);
  }
  return 0;
}
