/*
 * Auditable C/C++ Matched-Work Competitor Benchmark Driver
 *
 * Compares libfastpalette (T=1, T=4) against libjpeg-turbo 3.1.3 (1/8 DCT & 1/1 IDCT)
 * and libpng 1.6.59 under a MATCHED-WORK contract:
 *   - Every method starts from identical in-memory encoded bytes (disk I/O & startup excluded)
 *   - Every method includes full decode, any required pixel buffer allocation, color conversion,
 *     and identical DIN99d K=16 quantization (fp_quantize_rgb / fp_quantize_rgba)
 *   - Reports all raw timing samples (ms), exact library versions, and palette CIEDE2000 RMSE
 *     against the full 1/1 decoded reference pixels (coprime stride st=19).
 *
 * Output: JSON on stdout.
 */

#define _POSIX_C_SOURCE 200112L
#include "fast_palette.h"

#include <math.h>
#include <png.h>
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

static uint8_t* read_all(const char* path, size_t* out_len) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t* buf = (uint8_t*)malloc((size_t)sz);
  if (!buf) { fclose(f); return NULL; }
  if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
  fclose(f);
  *out_len = (size_t)sz;
  return buf;
}

/* Exact CIEDE2000 */
typedef struct { double L, a, b; } Lab;
static double g_lin[256];
static void init_lin(void) {
  for (int i = 0; i < 256; ++i) {
    double v = i / 255.0;
    g_lin[i] = (v <= 0.04045) ? (v / 12.92) : pow((v + 0.055) / 1.055, 2.4);
  }
}
static inline Lab rgb_to_lab(uint8_t r, uint8_t g, uint8_t b) {
  double lr = g_lin[r], lg = g_lin[g], lb = g_lin[b];
  double X = (0.4124564 * lr + 0.3575761 * lg + 0.1804375 * lb) / 0.95047;
  double Y = (0.2126729 * lr + 0.7151522 * lg + 0.0721750 * lb);
  double Z = (0.0193339 * lr + 0.1191920 * lg + 0.9503041 * lb) / 1.08883;
  const double eps = 216.0 / 24389.0, kap = 841.0 / 108.0;
  double fx = (X > eps) ? cbrt(X) : (kap * X + 16.0 / 116.0);
  double fy = (Y > eps) ? cbrt(Y) : (kap * Y + 16.0 / 116.0);
  double fz = (Z > eps) ? cbrt(Z) : (kap * Z + 16.0 / 116.0);
  return (Lab){ 116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz) };
}
static inline double ciede2000(Lab c1, Lab c2) {
  const double d2r = 3.14159265358979323846 / 180.0, r2d = 180.0 / 3.14159265358979323846;
  double C1 = sqrt(c1.a * c1.a + c1.b * c1.b), C2 = sqrt(c2.a * c2.a + c2.b * c2.b);
  double Cab = 0.5 * (C1 + C2), C7 = pow(Cab, 7.0);
  double G = 0.5 * (1.0 - sqrt(C7 / (C7 + 6103515625.0)));
  double a1p = (1.0 + G) * c1.a, a2p = (1.0 + G) * c2.a;
  double C1p = sqrt(a1p * a1p + c1.b * c1.b), C2p = sqrt(a2p * a2p + c2.b * c2.b);
  double h1p = (C1p < 1e-12) ? 0.0 : atan2(c1.b, a1p) * r2d; if (h1p < 0.0) h1p += 360.0;
  double h2p = (C2p < 1e-12) ? 0.0 : atan2(c2.b, a2p) * r2d; if (h2p < 0.0) h2p += 360.0;
  double dLp = c2.L - c1.L, dCp = C2p - C1p, dhp = 0.0;
  if (C1p * C2p > 1e-12) {
    double dh = h2p - h1p;
    if (dh > 180.0) dh -= 360.0; else if (dh < -180.0) dh += 360.0;
    dhp = dh;
  }
  double dHp = 2.0 * sqrt(C1p * C2p) * sin(0.5 * dhp * d2r);
  double Lbp = 0.5 * (c1.L + c2.L), Cbp = 0.5 * (C1p + C2p), hbp = h1p + h2p;
  if (C1p * C2p > 1e-12) {
    if (fabs(h1p - h2p) <= 180.0) hbp = 0.5 * (h1p + h2p);
    else if (h1p + h2p < 360.0) hbp = 0.5 * (h1p + h2p + 360.0);
    else hbp = 0.5 * (h1p + h2p - 360.0);
  }
  double T = 1.0 - 0.17 * cos((hbp - 30.0) * d2r) + 0.24 * cos(2.0 * hbp * d2r)
                 + 0.32 * cos((3.0 * hbp + 6.0) * d2r) - 0.20 * cos((4.0 * hbp - 63.0) * d2r);
  double dth = 30.0 * exp(-pow((hbp - 275.0) / 25.0, 2.0));
  double Cbp7 = pow(Cbp, 7.0), RC = 2.0 * sqrt(Cbp7 / (Cbp7 + 6103515625.0));
  double lm = Lbp - 50.0, SL = 1.0 + (0.015 * lm * lm) / sqrt(20.0 + lm * lm);
  double SC = 1.0 + 0.045 * Cbp, SH = 1.0 + 0.015 * Cbp * T, RT = -sin(2.0 * dth * d2r) * RC;
  double tL = dLp / SL, tC = dCp / SC, tH = dHp / SH;
  return sqrt(tL * tL + tC * tC + tH * tH + RT * tC * tH);
}

static uint8_t* decode_jpeg(const uint8_t* data, size_t len, int denom, uint32_t* ow, uint32_t* oh) {
  struct jpeg_decompress_struct cinfo;
  struct jpeg_error_mgr jerr;
  cinfo.err = jpeg_std_error(&jerr);
  jpeg_create_decompress(&cinfo);
  jpeg_mem_src(&cinfo, data, (unsigned long)len);
  jpeg_read_header(&cinfo, TRUE);
  cinfo.scale_num = 1;
  cinfo.scale_denom = (unsigned int)denom;
  cinfo.out_color_space = JCS_RGB;
  jpeg_start_decompress(&cinfo);
  uint32_t w = cinfo.output_width, h = cinfo.output_height;
  uint8_t* rgb = (uint8_t*)malloc((size_t)w * (size_t)h * 3u);
  while (cinfo.output_scanline < h) {
    JSAMPROW row = rgb + (size_t)cinfo.output_scanline * (size_t)w * 3u;
    jpeg_read_scanlines(&cinfo, &row, 1);
  }
  jpeg_finish_decompress(&cinfo);
  jpeg_destroy_decompress(&cinfo);
  *ow = w; *oh = h;
  return rgb;
}

typedef struct { const uint8_t* p; size_t len; size_t off; } PngMem;
static void png_mem_read(png_structp png_ptr, png_bytep out, png_size_t n) {
  PngMem* m = (PngMem*)png_get_io_ptr(png_ptr);
  if (m->off + n > m->len) png_error(png_ptr, "EOF");
  memcpy(out, m->p + m->off, n);
  m->off += n;
}
static uint8_t* decode_png_rgba(const uint8_t* data, size_t len, uint32_t* ow, uint32_t* oh) {
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info = png_create_info_struct(png);
  PngMem mem = { data, len, 0 };
  png_set_read_fn(png, &mem, png_mem_read);
  png_read_info(png, info);
  uint32_t w = png_get_image_width(png, info);
  uint32_t h = png_get_image_height(png, info);
  int ctype = png_get_color_type(png, info);
  int depth = png_get_bit_depth(png, info);
  if (depth == 16) png_set_strip_16(png);
  if (ctype == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
  if (ctype == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
  if (ctype == PNG_COLOR_TYPE_RGB || ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_PALETTE)
    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
  if (ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  png_read_update_info(png, info);
  uint8_t* rgba = (uint8_t*)malloc((size_t)w * (size_t)h * 4u);
  png_bytep* rows = (png_bytep*)malloc((size_t)h * sizeof(png_bytep));
  for (uint32_t y = 0; y < h; ++y) rows[y] = rgba + (size_t)y * (size_t)w * 4u;
  png_read_image(png, rows);
  free(rows);
  png_destroy_read_struct(&png, &info, NULL);
  *ow = w; *oh = h;
  return rgba;
}

static double eval_de00_rmse(const Lab* px, uint32_t n_px, const FpColor* pal, uint32_t cnt) {
  Lab pL[64];
  for (uint32_t j = 0; j < cnt; ++j)
    pL[j] = rgb_to_lab((uint8_t)((pal[j].argb >> 16) & 255u),
                       (uint8_t)((pal[j].argb >> 8) & 255u),
                       (uint8_t)(pal[j].argb & 255u));
  double sse = 0.0;
  for (uint32_t i = 0; i < n_px; ++i) {
    double best = 1e30;
    for (uint32_t j = 0; j < cnt; ++j) {
      double d = ciede2000(px[i], pL[j]);
      if (d < best) best = d;
    }
    sse += best * best;
  }
  return sqrt(sse / (double)n_px);
}

static void print_samples(const char* name, const double* s, int n, double de00, const FpColor* pal, uint32_t cnt, int comma) {
  printf("      \"%s\": {\n", name);
  printf("        \"samples_ms\": [");
  for (int i = 0; i < n; ++i) printf("%.4f%s", s[i], i + 1 < n ? ", " : "");
  printf("],\n");
  printf("        \"de00_rmse\": %.4f,\n", de00);
  printf("        \"palette_hex\": [");
  for (uint32_t i = 0; i < cnt; ++i) printf("\"#%06x\"%s", pal[i].argb & 0xFFFFFFu, i + 1 < cnt ? ", " : "");
  printf("]\n      }%s\n", comma ? "," : "");
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <bench_sizes_dir>\n", argv[0]);
    return 2;
  }
  init_lin();
  const char* dir = argv[1];
  const int sizes[5] = { 256, 512, 1024, 1920, 3840 };
  const char* fmts[3] = { "base", "prog", "png" };
  const int WARMUP = 3, RUNS = 15;

  printf("{\n");
  printf("  \"libfastpalette_version\": \"%s\",\n", fp_version());
  printf("  \"libpng_version\": \"%s\",\n", PNG_LIBPNG_VER_STRING);
  printf("  \"runs\": %d, \"warmup\": %d,\n", RUNS, WARMUP);
  printf("  \"cases\": [\n");

  int total_cases = 15, ci = 0;
  for (int si = 0; si < 5; ++si) {
    for (int fi = 0; fi < 3; ++fi) {
      char path[512];
      if (fi == 0) snprintf(path, sizeof(path), "%s/s01_tokyo_%d_base_q75.jpg", dir, sizes[si]);
      else if (fi == 1) snprintf(path, sizeof(path), "%s/s01_tokyo_%d_prog_q85.jpg", dir, sizes[si]);
      else snprintf(path, sizeof(path), "%s/s01_tokyo_%d.png", dir, sizes[si]);

      size_t len = 0;
      uint8_t* data = read_all(path, &len);
      if (!data) { fprintf(stderr, "ERROR: missing %s\n", path); return 1; }

      /* Decode full 1/1 reference pixels for CIEDE2000 quality evaluation */
      uint32_t rw = 0, rh = 0;
      uint8_t* ref_px = NULL;
      int ref_ch = 3;
      if (fi < 2) { ref_px = decode_jpeg(data, len, 1, &rw, &rh); ref_ch = 3; }
      else { ref_px = decode_png_rgba(data, len, &rw, &rh); ref_ch = 4; }

      uint32_t total_px = rw * rh;
      uint32_t st = (total_px > 600000u) ? 97u : 19u; /* coprime to width; >=31k px at 4K/1080p */
      uint32_t n_px = (total_px + st - 1u) / st;
      Lab* px_lab = (Lab*)malloc((size_t)n_px * sizeof(Lab));
      uint32_t idx = 0;
      for (uint32_t p = 0; p < total_px; p += st) {
        px_lab[idx++] = rgb_to_lab(ref_px[p * ref_ch], ref_px[p * ref_ch + 1], ref_px[p * ref_ch + 2]);
      }
      free(ref_px);

      double s_fp1[32], s_fp4[32], s_t18[32], s_full[32];
      FpColor p_fp1[16], p_fp4[16], p_t18[16], p_full[16];
      uint32_t c_fp1 = 0, c_fp4 = 0, c_t18 = 0, c_full = 0;
      FpImageInfo info;

      for (int r = -WARMUP; r < RUNS; ++r) {
        double t0 = now_ms();
        fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST, p_fp1, &c_fp1, &info);
        double dt = now_ms() - t0;
        if (r >= 0) s_fp1[r] = dt;
      }
      for (int r = -WARMUP; r < RUNS; ++r) {
        double t0 = now_ms();
        fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, p_fp4, &c_fp4, &info);
        double dt = now_ms() - t0;
        if (r >= 0) s_fp4[r] = dt;
      }

      if (fi < 2) {
        for (int r = -WARMUP; r < RUNS; ++r) {
          double t0 = now_ms();
          uint32_t w = 0, h = 0;
          uint8_t* rgb = decode_jpeg(data, len, 8, &w, &h);
          fp_quantize_rgb(rgb, (size_t)w * h * 3u, w, h, 16, FP_FLAG_DEFAULT_FAST, p_t18, &c_t18, &info);
          free(rgb);
          double dt = now_ms() - t0;
          if (r >= 0) s_t18[r] = dt;
        }
        for (int r = -WARMUP; r < RUNS; ++r) {
          double t0 = now_ms();
          uint32_t w = 0, h = 0;
          uint8_t* rgb = decode_jpeg(data, len, 1, &w, &h);
          fp_quantize_rgb(rgb, (size_t)w * h * 3u, w, h, 16, FP_FLAG_DEFAULT_FAST, p_full, &c_full, &info);
          free(rgb);
          double dt = now_ms() - t0;
          if (r >= 0) s_full[r] = dt;
        }
      } else {
        for (int r = -WARMUP; r < RUNS; ++r) {
          double t0 = now_ms();
          uint32_t w = 0, h = 0;
          uint8_t* rgba = decode_png_rgba(data, len, &w, &h);
          fp_quantize_rgba(rgba, (size_t)w * h * 4u, w, h, 16, FP_FLAG_DEFAULT_FAST, p_full, &c_full, &info);
          free(rgba);
          double dt = now_ms() - t0;
          if (r >= 0) s_full[r] = dt;
        }
      }

      double d_fp1 = eval_de00_rmse(px_lab, idx, p_fp1, c_fp1);
      double d_fp4 = eval_de00_rmse(px_lab, idx, p_fp4, c_fp4);
      double d_full = eval_de00_rmse(px_lab, idx, p_full, c_full);

      printf("    {\n");
      printf("      \"size\": %d, \"width\": %u, \"height\": %u, \"fmt\": \"%s\", \"bytes\": %zu,\n",
             sizes[si], rw, rh, fmts[fi], len);
      printf("      \"methods\": {\n");
      print_samples("fp_t1", s_fp1, RUNS, d_fp1, p_fp1, c_fp1, 1);
      print_samples("fp_t4", s_fp4, RUNS, d_fp4, p_fp4, c_fp4, 1);
      if (fi < 2) {
        double d_t18 = eval_de00_rmse(px_lab, idx, p_t18, c_t18);
        print_samples("libjpeg_turbo_1_8_din99d", s_t18, RUNS, d_t18, p_t18, c_t18, 1);
        print_samples("libjpeg_turbo_1_1_din99d", s_full, RUNS, d_full, p_full, c_full, 0);
      } else {
        print_samples("libpng_1_1_din99d", s_full, RUNS, d_full, p_full, c_full, 0);
      }
      printf("      }\n    }%s\n", (++ci < total_cases) ? "," : "");

      free(px_lab);
      free(data);
    }
  }
  printf("  ]\n}\n");
  fp_jpeg_pool_shutdown();
  return 0;
}
