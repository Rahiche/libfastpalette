/*
 * Fast exact CIEDE2000 palette RMSE evaluator against full 1/1 decoded pixels.
 * Usage: eval_palette_quality <image_path> <hex1,hex2,...> [hex1,hex2,... ...]
 * Outputs one float (CIEDE2000 RMSE) per palette argument on stdout.
 */
#include <math.h>
#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jpeglib.h>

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

static uint8_t* load_pixels(const char* path, uint32_t* ow, uint32_t* oh, int* och) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  uint8_t sig[4] = {0};
  if (fread(sig, 1, 4, f) != 4) { fclose(f); return NULL; }
  fseek(f, 0, SEEK_SET);
  if (sig[0] == 0x89 && sig[1] == 'P') {
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);
    png_init_io(png, f);
    png_read_info(png, info);
    uint32_t w = png_get_image_width(png, info), h = png_get_image_height(png, info);
    int ctype = png_get_color_type(png, info), depth = png_get_bit_depth(png, info);
    if (depth == 16) png_set_strip_16(png);
    if (ctype == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (ctype == PNG_COLOR_TYPE_GRAY && depth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (ctype == PNG_COLOR_TYPE_RGB || ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_PALETTE)
      png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    if (ctype == PNG_COLOR_TYPE_GRAY || ctype == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    png_read_update_info(png, info);
    uint8_t* rgba = (uint8_t*)malloc((size_t)w * h * 4u);
    png_bytep* rows = (png_bytep*)malloc((size_t)h * sizeof(png_bytep));
    for (uint32_t y = 0; y < h; ++y) rows[y] = rgba + (size_t)y * w * 4u;
    png_read_image(png, rows);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(f);
    *ow = w; *oh = h; *och = 4;
    return rgba;
  }
  struct jpeg_decompress_struct cinfo;
  struct jpeg_error_mgr jerr;
  cinfo.err = jpeg_std_error(&jerr);
  jpeg_create_decompress(&cinfo);
  jpeg_stdio_src(&cinfo, f);
  jpeg_read_header(&cinfo, TRUE);
  cinfo.out_color_space = JCS_RGB;
  jpeg_start_decompress(&cinfo);
  uint32_t w = cinfo.output_width, h = cinfo.output_height;
  uint8_t* rgb = (uint8_t*)malloc((size_t)w * h * 3u);
  while (cinfo.output_scanline < h) {
    JSAMPROW row = rgb + (size_t)cinfo.output_scanline * w * 3u;
    jpeg_read_scanlines(&cinfo, &row, 1);
  }
  jpeg_finish_decompress(&cinfo);
  jpeg_destroy_decompress(&cinfo);
  fclose(f);
  *ow = w; *oh = h; *och = 3;
  return rgb;
}

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  init_lin();
  uint32_t w = 0, h = 0; int ch = 3;
  uint8_t* px = load_pixels(argv[1], &w, &h, &ch);
  if (!px) return 1;
  uint32_t total = w * h;
  uint32_t st = (total > 600000u) ? 97u : 19u;
  uint32_t n = (total + st - 1u) / st;
  Lab* labs = (Lab*)malloc((size_t)n * sizeof(Lab));
  uint32_t idx = 0;
  for (uint32_t p = 0; p < total; p += st) {
    labs[idx++] = rgb_to_lab(px[p * ch], px[p * ch + 1], px[p * ch + 2]);
  }
  free(px);

  for (int a = 2; a < argc; ++a) {
    Lab pal[64]; int np = 0;
    const char* s = argv[a];
    while (*s && np < 64) {
      while (*s == ',' || *s == ' ' || *s == '#') s++;
      if (!*s) break;
      unsigned int v = 0;
      if (sscanf(s, "%6x", &v) == 1) {
        pal[np++] = rgb_to_lab((uint8_t)((v >> 16) & 255), (uint8_t)((v >> 8) & 255), (uint8_t)(v & 255));
      }
      while (*s && *s != ',') s++;
    }
    if (np == 0) { printf("nan\n"); continue; }
    double sse = 0.0;
    for (uint32_t i = 0; i < idx; ++i) {
      double best = 1e30;
      for (int j = 0; j < np; ++j) {
        double d = ciede2000(labs[i], pal[j]);
        if (d < best) best = d;
      }
      sse += best * best;
    }
    printf("%.4f\n", sqrt(sse / (double)idx));
  }
  free(labs);
  return 0;
}
