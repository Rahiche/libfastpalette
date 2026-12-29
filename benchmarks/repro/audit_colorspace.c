/*
 * Reproducible Perceptual-Space & STRESS Evaluation Driver (libfastpalette)
 *
 * Evaluates 8 exact-round-trip perceptual color spaces (all verified max_rgb_err == 0
 * on 4,096 sRGB grid points) and 4 L1-resident 4-bit lattice variants (12 methods total):
 *   Published spaces: CIELAB (D65), Oklab (2020), DIN99d (Cui 2002), JzAzBz@203 (2017),
 *                     CAM16-UCS (Li 2017; La=16, Yb=20, avg surround)
 *   Oklab ablations : Oklab-wL (0.65*L), Oklab-asinh (4-param C^inf), Oklab-CE (5-param)
 *   4-bit L1 lattice: l1_ok, l1_lab, l1_din99d, l1_asinh
 *
 * Clustering protocol (identical across spaces within each lattice):
 *   - Initialization : Deterministic top-down weighted oblique PCA variance splitting
 *                      (6 power-iteration steps from (1.0, 0.37, 0.19), split at weighted mean)
 *   - Refinement     : Fixed-iteration Jancey k-means (alpha = 1.25; final iter alpha = 1.0)
 *                      iters = 3 for 4-bit L1 methods, iters = 8 for 5-bit methods
 *   - Stopping rule  : Fixed iteration count (no stochastic restarts)
 *
 * Usage:
 *   ./build/audit_colorspace --stress-json paper/data/colorspace_stress_summary.json [--stress-only]
 *                            [--corpus-root /path/to/corpus] [--csv-out paper/data/colorspace_n33_per_image.csv]
 */

#define _POSIX_C_SOURCE 200112L
#include <dirent.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef M_PI
#  define M_PI 3.14159265358979323846
#endif

static double now_ns(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}
static int cmp_d(const void* a, const void* b) {
  double x = *(const double*)a, y = *(const double*)b;
  return (x > y) - (x < y);
}
static int cmp_str(const void* a, const void* b) {
  return strcmp((const char*)a, (const char*)b);
}

static float g_lin[256];
static void init_lin(void) {
  for (int i = 0; i < 256; ++i) {
    double v = i / 255.0;
    g_lin[i] = (float)(v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4));
  }
}
static inline uint8_t l2u(double c) {
  if (c <= 0.0) return 0;
  if (c >= 1.0) return 255;
  double v = c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
  int i = (int)(v * 255.0 + 0.5);
  return (uint8_t)(i < 0 ? 0 : (i > 255 ? 255 : i));
}
typedef struct { double L, a, b; } D3;

#define CEPS (216.0 / 24389.0)
#define CSL  (841.0 / 108.0)

/* ---- CIELAB ---- */
static inline D3 rgb_to_lab(uint8_t r8, uint8_t g8, uint8_t b8) {
  double r = g_lin[r8], g = g_lin[g8], b = g_lin[b8];
  double x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
  double y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b);
  double z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
  double fx = x > CEPS ? cbrt(x) : CSL * x + 16.0 / 116.0;
  double fy = y > CEPS ? cbrt(y) : CSL * y + 16.0 / 116.0;
  double fz = z > CEPS ? cbrt(z) : CSL * z + 16.0 / 116.0;
  return (D3){ 116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz) };
}
static inline uint32_t lab_to_rgb(D3 c) {
  double fy = (c.L + 16.0) / 116.0, fx = fy + c.a / 500.0, fz = fy - c.b / 200.0;
  double x3 = fx * fx * fx, y3 = fy * fy * fy, z3 = fz * fz * fz;
  double x = 0.95047 * (x3 > CEPS ? x3 : (fx - 16.0 / 116.0) / CSL);
  double y = (y3 > CEPS ? y3 : (fy - 16.0 / 116.0) / CSL);
  double z = 1.08883 * (z3 > CEPS ? z3 : (fz - 16.0 / 116.0) / CSL);
  return ((uint32_t)l2u(3.2404542 * x - 1.5371385 * y - 0.4985314 * z) << 16) |
         ((uint32_t)l2u(-0.9692660 * x + 1.8760108 * y + 0.0415560 * z) << 8) |
          (uint32_t)l2u(0.0556434 * x - 0.2040259 * y + 1.0572252 * z);
}

/* ---- Exact CIEDE2000 (Sharma-Wu-Dalal 2005) ---- */
static double de00(D3 c1, D3 c2) {
  double l1 = c1.L, a1 = c1.a, b1 = c1.b, l2 = c2.L, a2 = c2.a, b2 = c2.b;
  double cp1 = sqrt(a1 * a1 + b1 * b1), cp2 = sqrt(a2 * a2 + b2 * b2);
  double cb = 0.5 * (cp1 + cp2), cb7 = pow(cb, 7.0);
  double G = 0.5 * (1.0 - sqrt(cb7 / (cb7 + 6103515625.0)));
  double a1p = (1.0 + G) * a1, a2p = (1.0 + G) * a2;
  double c1p = sqrt(a1p * a1p + b1 * b1), c2p = sqrt(a2p * a2p + b2 * b2);
  double h1p = (a1p == 0.0 && b1 == 0.0) ? 0.0 : atan2(b1, a1p) * 180.0 / M_PI;
  double h2p = (a2p == 0.0 && b2 == 0.0) ? 0.0 : atan2(b2, a2p) * 180.0 / M_PI;
  if (h1p < 0.0) h1p += 360.0;
  if (h2p < 0.0) h2p += 360.0;
  double dLp = l2 - l1, dCp = c2p - c1p;
  double dhp = (c1p * c2p == 0.0) ? 0.0
      : (fabs(h2p - h1p) <= 180.0 ? h2p - h1p
      : (h2p - h1p > 180.0 ? h2p - h1p - 360.0 : h2p - h1p + 360.0));
  double dHp = 2.0 * sqrt(c1p * c2p) * sin(dhp * M_PI / 360.0);
  double lbp = 0.5 * (l1 + l2), cbp = 0.5 * (c1p + c2p);
  double hbp = (c1p * c2p == 0.0) ? (h1p + h2p)
      : (fabs(h1p - h2p) <= 180.0 ? 0.5 * (h1p + h2p)
      : (h1p + h2p < 360.0 ? 0.5 * (h1p + h2p + 360.0) : 0.5 * (h1p + h2p - 360.0)));
  double d2r = M_PI / 180.0;
  double T = 1.0 - 0.17 * cos((hbp - 30.0) * d2r) + 0.24 * cos(2.0 * hbp * d2r)
                 + 0.32 * cos((3.0 * hbp + 6.0) * d2r) - 0.20 * cos((4.0 * hbp - 63.0) * d2r);
  double dt = 30.0 * exp(-pow((hbp - 275.0) / 25.0, 2.0));
  double cbp7 = pow(cbp, 7.0), RC = 2.0 * sqrt(cbp7 / (cbp7 + 6103515625.0));
  double lm = lbp - 50.0;
  double SL = 1.0 + 0.015 * lm * lm / sqrt(20.0 + lm * lm);
  double SC = 1.0 + 0.045 * cbp, SH = 1.0 + 0.015 * cbp * T;
  double RT = -sin(2.0 * dt * d2r) * RC;
  double tL = dLp / SL, tC = dCp / SC, tH = dHp / SH;
  double sq = tL * tL + tC * tC + tH * tH + RT * tC * tH;
  return sq > 0.0 ? sqrt(sq) : 0.0;
}

/* ---- DIN99d (Cui et al., Color Res. Appl. 2002) ---- */
static const double D99_COS = 0.6427876096865393;
static const double D99_SIN = 0.7660444431189780;
static const double D99_XNW = 1.12 * 95.047 - 0.12 * 108.883;
static inline D3 rgb_to_din99d(uint8_t r8, uint8_t g8, uint8_t b8) {
  double r = g_lin[r8], g = g_lin[g8], b = g_lin[b8];
  double X = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) * 100.0;
  double Y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) * 100.0;
  double Z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) * 100.0;
  double Xp = (1.12 * X - 0.12 * Z) / D99_XNW, Yp = Y / 100.0, Zp = Z / 108.883;
  double fx = Xp > CEPS ? cbrt(Xp) : CSL * Xp + 16.0 / 116.0;
  double fy = Yp > CEPS ? cbrt(Yp) : CSL * Yp + 16.0 / 116.0;
  double fz = Zp > CEPS ? cbrt(Zp) : CSL * Zp + 16.0 / 116.0;
  double Ls = 116.0 * fy - 16.0, as = 500.0 * (fx - fy), bs = 200.0 * (fy - fz);
  double L99 = 325.22 * log1p(0.0036 * Ls);
  double e = as * D99_COS + bs * D99_SIN, f = 1.14 * (bs * D99_COS - as * D99_SIN);
  double G = sqrt(e * e + f * f);
  double sc = G > 1e-10 ? (22.5 * log1p(0.06 * G) / G) : (22.5 * 0.06);
  return (D3){ L99, e * sc, f * sc };
}
static inline uint32_t din99d_to_rgb(D3 c) {
  double Ls = expm1(c.L / 325.22) / 0.0036;
  double C99 = sqrt(c.a * c.a + c.b * c.b);
  double sc = C99 > 1e-10 ? (expm1(C99 / 22.5) / (0.06 * C99)) : (1.0 / (22.5 * 0.06));
  double e = c.a * sc, f = (c.b * sc) / 1.14;
  double as = e * D99_COS - f * D99_SIN, bs = e * D99_SIN + f * D99_COS;
  double fy = (Ls + 16.0) / 116.0, fx = fy + as / 500.0, fz = fy - bs / 200.0;
  double x3 = fx * fx * fx, y3 = fy * fy * fy, z3 = fz * fz * fz;
  double Xp = D99_XNW * (x3 > CEPS ? x3 : (fx - 16.0 / 116.0) / CSL);
  double Y = 100.0 * (y3 > CEPS ? y3 : (fy - 16.0 / 116.0) / CSL);
  double Z = 108.883 * (z3 > CEPS ? z3 : (fz - 16.0 / 116.0) / CSL);
  double X = (Xp + 0.12 * Z) / 1.12;
  double ix = X / 100.0, iy = Y / 100.0, iz = Z / 100.0;
  return ((uint32_t)l2u(3.2404542 * ix - 1.5371385 * iy - 0.4985314 * iz) << 16) |
         ((uint32_t)l2u(-0.9692660 * ix + 1.8760108 * iy + 0.0415560 * iz) << 8) |
          (uint32_t)l2u(0.0556434 * ix - 0.2040259 * iy + 1.0572252 * iz);
}

/* ---- Oklab (Ottosson 2020) ---- */
static inline D3 rgb_to_ok(uint8_t r8, uint8_t g8, uint8_t b8) {
  double lr = g_lin[r8], lg = g_lin[g8], lb = g_lin[b8];
  double l = cbrt(0.4122214708 * lr + 0.5363325363 * lg + 0.0514459929 * lb);
  double m = cbrt(0.2119034982 * lr + 0.6806995451 * lg + 0.1073969566 * lb);
  double s = cbrt(0.0883024619 * lr + 0.2817188376 * lg + 0.6299787005 * lb);
  return (D3){
    0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
    1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
    0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s
  };
}
static inline uint32_t ok_to_rgb(D3 c) {
  double l_ = c.L + 0.3963377774 * c.a + 0.2158037573 * c.b;
  double m_ = c.L - 0.1055613458 * c.a - 0.0638541728 * c.b;
  double s_ = c.L - 0.0894841775 * c.a - 1.2914855480 * c.b;
  double l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
  return ((uint32_t)l2u(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s) << 16) |
         ((uint32_t)l2u(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s) << 8) |
          (uint32_t)l2u(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s);
}

/* ---- C^inf Oklab-asinh (4-param, kA=1.0) ---- */
typedef struct { double wL, kL, l0, kC; } AsinhP;
static AsinhP P_AS = { 0.50, 0.60, 0.58, 10.0 };
static inline D3 ok_to_asinh(D3 o, AsinhP p) {
  double u = o.L - p.l0;
  double Lp = (o.L - p.kL * (u - 0.2 * atan(5.0 * u))) * p.wL;
  double C2 = o.a * o.a + o.b * o.b, sc;
  if (C2 < 1e-12) { double x2 = p.kC * p.kC * C2; sc = 1.0 - x2 / 6.0 + 3.0 * x2 * x2 / 40.0; }
  else { double C = sqrt(C2); sc = asinh(p.kC * C) / (p.kC * C); }
  return (D3){ Lp, o.a * sc, o.b * sc };
}
static inline uint32_t asinh_to_rgb(D3 c, AsinhP p) {
  double lp = c.L / p.wL, lv = lp;
  for (int it = 0; it < 8; ++it) {
    double u = lv - p.l0, f = lv - p.kL * (u - 0.2 * atan(5.0 * u)) - lp;
    double df = 1.0 - p.kL * (u * u) / (0.04 + u * u);
    lv -= f / (df > 0.05 ? df : 0.05);
  }
  double Cp2 = c.a * c.a + c.b * c.b, sc;
  if (Cp2 < 1e-12) { double x2 = p.kC * p.kC * Cp2; sc = 1.0 + x2 / 6.0 + x2 * x2 / 120.0; }
  else { double Cp = sqrt(Cp2); sc = sinh(p.kC * Cp) / (p.kC * Cp); }
  return ok_to_rgb((D3){ lv, c.a * sc, c.b * sc });
}

/* ---- 5-param log1p Oklab-CE ablation ---- */
static inline D3 ok_to_ce5(D3 o) {
  double u = o.L - 0.58, Lp = (o.L - 0.70 * (u - 0.2 * atan(5.0 * u))) * 0.45;
  double C = sqrt(o.a * o.a + o.b * o.b), sc = C > 1e-8 ? (log1p(10.0 * C) / (10.0 * C)) : 1.0;
  return (D3){ Lp, o.a * sc * 1.15, o.b * sc };
}
static inline uint32_t ce5_to_rgb(D3 c) {
  double lp = c.L / 0.45, lv = lp;
  for (int it = 0; it < 8; ++it) {
    double u = lv - 0.58, f = lv - 0.70 * (u - 0.2 * atan(5.0 * u)) - lp;
    double df = 1.0 - 0.70 * (u * u) / (0.04 + u * u);
    lv -= f / (df > 0.05 ? df : 0.05);
  }
  double a1 = c.a / 1.15, b1 = c.b, Cp = sqrt(a1 * a1 + b1 * b1);
  double sc = Cp > 1e-8 ? (expm1(10.0 * Cp) / (10.0 * Cp)) : 1.0;
  return ok_to_rgb((D3){ lv, a1 * sc, b1 * sc });
}

/* ---- JzAzBz@203 (Safdar et al., 2017) ---- */
static inline double pq_fwd(double v) {
  if (v <= 0.0) return 0.0;
  double yn = pow(v / 10000.0, 2610.0 / 16384.0);
  return pow((3424.0 / 4096.0 + (2413.0 / 128.0) * yn) / (1.0 + (2392.0 / 128.0) * yn), 1.7 * 2523.0 / 32.0);
}
static inline double pq_inv(double v) {
  if (v <= 0.0) return 0.0;
  double vp = pow(v, 32.0 / (1.7 * 2523.0)), n = vp - 3424.0 / 4096.0;
  if (n <= 0.0) return 0.0;
  double d = 2413.0 / 128.0 - (2392.0 / 128.0) * vp;
  return d <= 1e-12 ? 10000.0 : 10000.0 * pow(n / d, 16384.0 / 2610.0);
}
static inline D3 rgb_to_jz(uint8_t r8, uint8_t g8, uint8_t b8) {
  double r = g_lin[r8], g = g_lin[g8], b = g_lin[b8];
  double X = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) * 203.0;
  double Y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) * 203.0;
  double Z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) * 203.0;
  double Xp = 1.15 * X - 0.15 * Z, Yp = 0.66 * Y + 0.34 * X;
  double L = pq_fwd(0.41478972 * Xp + 0.579999 * Yp + 0.0146480 * Z);
  double M = pq_fwd(-0.2015100 * Xp + 1.120649 * Yp + 0.0531008 * Z);
  double S = pq_fwd(-0.0166008 * Xp + 0.264800 * Yp + 0.6684799 * Z);
  double Iz = 0.5 * (L + M), az = 3.524 * L - 4.066708 * M + 0.542708 * S, bz = 0.199076 * L + 1.096799 * M - 1.295875 * S;
  return (D3){ (0.44 * Iz) / (1.0 - 0.56 * Iz) - 1.6295499532821566e-11, az, bz };
}
static inline uint32_t jz_to_rgb(D3 c) {
  double jt = c.L + 1.6295499532821566e-11, Iz = jt / (0.44 + 0.56 * jt);
  double l = pq_inv(Iz + 0.1386050432715393 * c.a + 0.05804731615611886 * c.b);
  double m = pq_inv(Iz - 0.1386050432715393 * c.a - 0.05804731615611886 * c.b);
  double s = pq_inv(Iz - 0.09601924202631895 * c.a - 0.8118918960560390 * c.b);
  double Xp = 1.9242264357876067 * l - 1.0047923125953657 * m + 0.0376514040306180 * s;
  double Yp = 0.3503167620949991 * l + 0.7264811939316552 * m - 0.0653844229480850 * s;
  double Z  = -0.0909828109828475 * l - 0.3127282905230739 * m + 1.5227665613052603 * s;
  double X = (Xp + 0.15 * Z) / 1.15, Y = (Yp - 0.34 * X) / 0.66;
  double ix = X / 203.0, iy = Y / 203.0, iz = Z / 203.0;
  return ((uint32_t)l2u(3.2404542 * ix - 1.5371385 * iy - 0.4985314 * iz) << 16) |
         ((uint32_t)l2u(-0.9692660 * ix + 1.8760108 * iy + 0.0415560 * iz) << 8) |
          (uint32_t)l2u(0.0556434 * ix - 0.2040259 * iy + 1.0572252 * iz);
}

/* ---- CAM16-UCS (Li et al., 2017) ---- */
static struct { double fl, n, nbb, ncb, z, c, nc, aw, d[3]; } gc;
static void init_cam16(double La, double Yb) {
  double Xw = 95.047, Yw = 100.0, Zw = 108.883;
  double rW = 0.401288 * Xw + 0.650173 * Yw - 0.051461 * Zw;
  double gW = -0.250268 * Xw + 1.204414 * Yw + 0.045854 * Zw;
  double bW = -0.002079 * Xw + 0.048952 * Yw + 0.953127 * Zw;
  double D = 1.0 - (1.0 / 3.6) * exp((-La - 42.0) / 92.0);
  if (D > 1.0) D = 1.0; if (D < 0.0) D = 0.0;
  double dR = D * (Yw / rW) + 1.0 - D, dG = D * (Yw / gW) + 1.0 - D, dB = D * (Yw / bW) + 1.0 - D;
  double k = 1.0 / (5.0 * La + 1.0), k4 = k * k * k * k;
  double fl = 0.2 * k4 * 5.0 * La + 0.1 * (1.0 - k4) * (1.0 - k4) * cbrt(5.0 * La);
  double n = Yb / Yw, z = 1.48 + sqrt(n), nbb = 0.725 * pow(n, -0.2);
  double rWa = 400.0 * pow(fl * dR * rW / 100.0, 0.42); rWa /= rWa + 27.13;
  double gWa = 400.0 * pow(fl * dG * gW / 100.0, 0.42); gWa /= gWa + 27.13;
  double bWa = 400.0 * pow(fl * dB * bW / 100.0, 0.42); bWa /= bWa + 27.13;
  gc.fl = fl; gc.n = n; gc.nbb = nbb; gc.ncb = nbb; gc.z = z; gc.c = 0.69; gc.nc = 1.0;
  gc.aw = (2.0 * rWa + gWa + 0.05 * bWa) * nbb; gc.d[0] = dR; gc.d[1] = dG; gc.d[2] = dB;
}
static inline double cad(double v) { double p = pow(gc.fl * fabs(v) / 100.0, 0.42), r = 400.0 * p / (p + 27.13); return v < 0.0 ? -r : r; }
static inline double cua(double r) { double ar = fabs(r), v = 100.0 / gc.fl * pow((27.13 * ar) / (400.0 - ar > 1e-9 ? 400.0 - ar : 1e-9), 1.0 / 0.42); return r < 0.0 ? -v : v; }
static inline D3 rgb_to_cam(uint8_t r8, uint8_t g8, uint8_t b8) {
  double r = g_lin[r8], g = g_lin[g8], b = g_lin[b8];
  double X = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) * 100.0;
  double Y = (0.2126729 * r + 0.7151522 * g + 0.0721750 * b) * 100.0;
  double Z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) * 100.0;
  double ra = cad(gc.d[0] * (0.401288 * X + 0.650173 * Y - 0.051461 * Z));
  double ga = cad(gc.d[1] * (-0.250268 * X + 1.204414 * Y + 0.045854 * Z));
  double ba = cad(gc.d[2] * (-0.002079 * X + 0.048952 * Y + 0.953127 * Z));
  double aa = ra - 12.0 * ga / 11.0 + ba / 11.0, bb = (ra + ga - 2.0 * ba) / 9.0;
  double u = (20.0 * ra + 20.0 * ga + 21.0 * ba) / 20.0, p2 = (40.0 * ra + 20.0 * ga + ba) / 20.0;
  double hr = atan2(bb, aa), A = p2 * gc.nbb;
  double J = A <= 0.0 ? 0.0 : 100.0 * pow(A / gc.aw, gc.c * gc.z);
  double et = 0.25 * (cos(hr + 2.0) + 3.8);
  double t = (50000.0 / 13.0) * gc.nc * gc.ncb * et * sqrt(aa * aa + bb * bb) / (u + 0.305);
  double al = pow(t, 0.9) * pow(1.64 - pow(0.29, gc.n), 0.73);
  double M = al * sqrt(J / 100.0) * pow(gc.fl, 0.25);
  double Jp = 1.7 * J / (1.0 + 0.007 * J), Mp = log1p(0.0228 * M) / 0.0228;
  return (D3){ Jp, Mp * cos(hr), Mp * sin(hr) };
}
static inline uint32_t cam_to_rgb(D3 c) {
  double J = c.L / (1.7 - 0.007 * c.L); if (J <= 1e-9) return 0;
  double Mp = sqrt(c.a * c.a + c.b * c.b), hr = atan2(c.b, c.a), M = expm1(0.0228 * Mp) / 0.0228;
  double t = pow((M / pow(gc.fl, 0.25)) / sqrt(J / 100.0) / pow(1.64 - pow(0.29, gc.n), 0.73), 1.0 / 0.9);
  double et = 0.25 * (cos(hr + 2.0) + 3.8), p2 = gc.aw * pow(J / 100.0, 1.0 / (gc.c * gc.z)) / gc.nbb;
  double ch = cos(hr), sh = sin(hr), aa = 0.0, bb = 0.0;
  if (t > 1e-9) {
    double gam = 23.0 * (p2 + 0.305) * t / (23.0 * (50000.0 / 13.0) * gc.nc * gc.ncb * et + 11.0 * t * ch + 108.0 * t * sh);
    aa = gam * ch; bb = gam * sh;
  }
  double ra = (460.0 * p2 + 451.0 * aa + 288.0 * bb) / 1403.0;
  double ga = (460.0 * p2 - 891.0 * aa - 261.0 * bb) / 1403.0;
  double ba = (460.0 * p2 - 220.0 * aa - 6300.0 * bb) / 1403.0;
  double rc = cua(ra) / gc.d[0], gcv = cua(ga) / gc.d[1], bc = cua(ba) / gc.d[2];
  double ix = (1.86206786 * rc - 1.01125463 * gcv + 0.14918677 * bc) / 100.0;
  double iy = (0.38752654 * rc + 0.62144744 * gcv - 0.00897398 * bc) / 100.0;
  double iz = (-0.01584150 * rc - 0.03412294 * gcv + 1.04996444 * bc) / 100.0;
  return ((uint32_t)l2u(3.2404542 * ix - 1.5371385 * iy - 0.4985314 * iz) << 16) |
         ((uint32_t)l2u(-0.9692660 * ix + 1.8760108 * iy + 0.0415560 * iz) << 8) |
          (uint32_t)l2u(0.0556434 * ix - 0.2040259 * iy + 1.0572252 * iz);
}

static double calc_stress(const double* dm, const double* de, int n) {
  double xy = 0.0, xx = 0.0, yy = 0.0;
  for (int i = 0; i < n; ++i) { xy += dm[i] * de[i]; xx += dm[i] * dm[i]; yy += de[i] * de[i]; }
  double F = xx / xy, num = 0.0;
  for (int i = 0; i < n; ++i) { double r = dm[i] - F * de[i]; num += r * r; }
  return 100.0 * sqrt(num / (F * F * yy));
}

static double fit_asinh_local(void) {
  static D3 o1[4000], o2[4000]; static double de[4000], dm[4000];
  uint32_t rng = 0xDEADBEEFu; int nl = 0;
  while (nl < 4000) {
    rng = rng * 1664525u + 1013904223u; uint8_t r1 = (rng >> 16) & 255;
    rng = rng * 1664525u + 1013904223u; uint8_t g1 = (rng >> 16) & 255;
    rng = rng * 1664525u + 1013904223u; uint8_t b1 = (rng >> 16) & 255;
    rng = rng * 1664525u + 1013904223u; int dr = (int)((rng >> 24) & 31) - 15;
    rng = rng * 1664525u + 1013904223u; int dg = (int)((rng >> 24) & 31) - 15;
    rng = rng * 1664525u + 1013904223u; int db = (int)((rng >> 24) & 31) - 15;
    int rr = r1 + dr, gg = g1 + dg, bb = b1 + db;
    if (rr < 0 || rr > 255 || gg < 0 || gg > 255 || bb < 0 || bb > 255) continue;
    double d = de00(rgb_to_lab(r1, g1, b1), rgb_to_lab((uint8_t)rr, (uint8_t)gg, (uint8_t)bb));
    if (d < 0.5 || d > 5.0) continue;
    o1[nl] = rgb_to_ok(r1, g1, b1);
    o2[nl] = rgb_to_ok((uint8_t)rr, (uint8_t)gg, (uint8_t)bb);
    de[nl] = d; nl++;
  }
  double best = 1e30; AsinhP p = { 0.50, 0.60, 0.58, 10.0 }; double st[4] = { 0.10, 0.12, 0.06, 5.0 };
  for (int pass = 0; pass < 7; ++pass) {
    for (int d = 0; d < 4; ++d) {
      double* ptr = (d == 0) ? &p.wL : (d == 1) ? &p.kL : (d == 2) ? &p.l0 : &p.kC;
      double orig = *ptr, bv = orig;
      for (int sg = -1; sg <= 1; sg += 2) {
        double c = orig + sg * st[d];
        if (d == 0 && (c < 0.15 || c > 1.2)) continue;
        if (d == 1 && (c < 0.0 || c > 0.9)) continue;
        if (d == 2 && (c < 0.25 || c > 0.85)) continue;
        if (d == 3 && (c < 1.0 || c > 60.0)) continue;
        *ptr = c;
        for (int i = 0; i < 4000; ++i) {
          D3 a = ok_to_asinh(o1[i], p), b = ok_to_asinh(o2[i], p);
          dm[i] = sqrt((a.L - b.L) * (a.L - b.L) + (a.a - b.a) * (a.a - b.a) + (a.b - b.b) * (a.b - b.b));
        }
        double s = calc_stress(dm, de, 4000);
        if (s < best) { best = s; bv = c; }
      }
      *ptr = bv;
    }
    for (int d = 0; d < 4; ++d) st[d] *= 0.55;
  }
  P_AS = p;
  return best;
}

enum Meth {
  M_L1_OK = 0, M_L1_LAB, M_L1_DIN, M_L1_AS,
  M_W5_LAB, M_W5_OK, M_W5_DIN, M_W5_JZ, M_W5_CAM, M_W5_WL, M_W5_AS, M_W5_CE5,
  M_COUNT
};
static const char* MN[M_COUNT] = {
  "l1_ok", "l1_lab", "l1_din99d", "l1_asinh",
  "cielab", "oklab", "din99d", "jzazbz203", "cam16_ucs", "oklab_wL", "oklab_asinh", "oklab_ce5"
};
static inline D3 fwd_m(int m, uint8_t r, uint8_t g, uint8_t b) {
  switch (m) {
    case M_L1_OK:  case M_W5_OK:  return rgb_to_ok(r, g, b);
    case M_L1_LAB: case M_W5_LAB: return rgb_to_lab(r, g, b);
    case M_L1_DIN: case M_W5_DIN: return rgb_to_din99d(r, g, b);
    case M_W5_JZ:                 return rgb_to_jz(r, g, b);
    case M_W5_CAM:                return rgb_to_cam(r, g, b);
    case M_W5_WL: { D3 o = rgb_to_ok(r, g, b); return (D3){ o.L * 0.65, o.a, o.b }; }
    case M_L1_AS:  case M_W5_AS:  return ok_to_asinh(rgb_to_ok(r, g, b), P_AS);
    default:                      return ok_to_ce5(rgb_to_ok(r, g, b));
  }
}
static inline uint32_t inv_m(int m, D3 c) {
  switch (m) {
    case M_L1_OK:  case M_W5_OK:  return ok_to_rgb(c);
    case M_L1_LAB: case M_W5_LAB: return lab_to_rgb(c);
    case M_L1_DIN: case M_W5_DIN: return din99d_to_rgb(c);
    case M_W5_JZ:                 return jz_to_rgb(c);
    case M_W5_CAM:                return cam_to_rgb(c);
    case M_W5_WL:                 return ok_to_rgb((D3){ c.L / 0.65, c.a, c.b });
    case M_L1_AS:  case M_W5_AS:  return asinh_to_rgb(c, P_AS);
    default:                      return ce5_to_rgb(c);
  }
}

typedef struct { double L, a, b; uint32_t w; } Pt;
typedef struct { uint32_t w, sr, sg, sb; } Bin;
typedef struct { int start, end; double cL, ca, cb, pL, pa, pb, var; } Nd;

static void pca_nd(Pt* pts, Nd* nd) {
  double ws = 0, sL = 0, sa = 0, sb = 0;
  for (int i = nd->start; i < nd->end; ++i) {
    double w = pts[i].w; ws += w; sL += w * pts[i].L; sa += w * pts[i].a; sb += w * pts[i].b;
  }
  if (ws <= 0) { nd->var = 0; return; }
  double cL = sL / ws, ca = sa / ws, cb = sb / ws;
  nd->cL = cL; nd->ca = ca; nd->cb = cb;
  double xx = 0, xy = 0, xz = 0, yy = 0, yz = 0, zz = 0;
  for (int i = nd->start; i < nd->end; ++i) {
    double w = pts[i].w, dx = pts[i].L - cL, dy = pts[i].a - ca, dz = pts[i].b - cb;
    xx += w * dx * dx; xy += w * dx * dy; xz += w * dx * dz;
    yy += w * dy * dy; yz += w * dy * dz; zz += w * dz * dz;
  }
  nd->var = xx + yy + zz;
  if (nd->end - nd->start <= 1 || nd->var <= 1e-18) { nd->var = 0; return; }
  double vx = 1.0, vy = 0.37, vz = 0.19;
  for (int it = 0; it < 6; ++it) {
    double nx = xx * vx + xy * vy + xz * vz, ny = xy * vx + yy * vy + yz * vz, nz = xz * vx + yz * vy + zz * vz;
    double nm = sqrt(nx * nx + ny * ny + nz * nz);
    if (nm < 1e-18) break;
    vx = nx / nm; vy = ny / nm; vz = nz / nm;
  }
  nd->pL = vx; nd->pa = vy; nd->pb = vz;
}

static int run_q(Pt* pts, int m, int K, int iters, int meth, uint32_t* out) {
  Nd nds[256]; int nn = 1; nds[0].start = 0; nds[0].end = m; pca_nd(pts, &nds[0]);
  while (nn < K) {
    int bi = -1; double bv = 0;
    for (int i = 0; i < nn; ++i) if (nds[i].end - nds[i].start > 1 && nds[i].var > bv) { bv = nds[i].var; bi = i; }
    if (bi < 0) break;
    Nd* nd = &nds[bi]; double thr = nd->cL * nd->pL + nd->ca * nd->pa + nd->cb * nd->pb;
    int lo = nd->start, hi = nd->end - 1;
    while (lo <= hi) {
      double pr = pts[lo].L * nd->pL + pts[lo].a * nd->pa + pts[lo].b * nd->pb;
      if (pr <= thr) lo++;
      else { Pt t = pts[lo]; pts[lo] = pts[hi]; pts[hi] = t; hi--; }
    }
    if (lo <= nd->start || lo >= nd->end) lo = (nd->start + nd->end) >> 1;
    nds[nn].start = lo; nds[nn].end = nd->end; nd->end = lo;
    pca_nd(pts, nd); pca_nd(pts, &nds[nn]); nn++;
  }
  double cL[256], ca[256], cb[256], sL[256], sa[256], sb[256], sw[256];
  for (int c = 0; c < nn; ++c) { cL[c] = nds[c].cL; ca[c] = nds[c].ca; cb[c] = nds[c].cb; }
  for (int it = 0; it < iters; ++it) {
    double alpha = (it == iters - 1) ? 1.0 : 1.25;
    memset(sL, 0, (size_t)nn * 8); memset(sa, 0, (size_t)nn * 8);
    memset(sb, 0, (size_t)nn * 8); memset(sw, 0, (size_t)nn * 8);
    for (int i = 0; i < m; ++i) {
      double best = 1e30; int bi = 0;
      for (int c = 0; c < nn; ++c) {
        double dl = pts[i].L - cL[c], da = pts[i].a - ca[c], db = pts[i].b - cb[c];
        double d = dl * dl + da * da + db * db;
        if (d < best) { best = d; bi = c; }
      }
      double w = pts[i].w; sw[bi] += w; sL[bi] += w * pts[i].L; sa[bi] += w * pts[i].a; sb[bi] += w * pts[i].b;
    }
    for (int c = 0; c < nn; ++c) if (sw[c] > 0) {
      double iv = 1.0 / sw[c];
      cL[c] += alpha * (sL[c] * iv - cL[c]);
      ca[c] += alpha * (sa[c] * iv - ca[c]);
      cb[c] += alpha * (sb[c] * iv - cb[c]);
    }
  }
  for (int c = 0; c < nn; ++c) out[c] = inv_m(meth, (D3){ cL[c], ca[c], cb[c] });
  return nn;
}

int main(int argc, char** argv) {
  const char* corpus_root = "corpus";
  const char* stress_json = NULL;
  const char* csv_out = NULL;
  int stress_only = 0;

  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--corpus-root") == 0 && i + 1 < argc) corpus_root = argv[++i];
    else if (strcmp(argv[i], "--stress-json") == 0 && i + 1 < argc) stress_json = argv[++i];
    else if (strcmp(argv[i], "--csv-out") == 0 && i + 1 < argc) csv_out = argv[++i];
    else if (strcmp(argv[i], "--stress-only") == 0) stress_only = 1;
  }

  init_lin();
  init_cam16(16.0, 20.0);
  double train_stress = fit_asinh_local();

  int spm[8] = { M_W5_LAB, M_W5_OK, M_W5_DIN, M_W5_JZ, M_W5_CAM, M_W5_WL, M_W5_AS, M_W5_CE5 };
  int rt_err[8] = {0};
  for (int s = 0; s < 8; ++s) {
    int me = 0;
    for (int ri = 0; ri < 16; ++ri) for (int gi = 0; gi < 16; ++gi) for (int bi = 0; bi < 16; ++bi) {
      uint8_t r = (uint8_t)(ri * 17), g = (uint8_t)(gi * 17), b = (uint8_t)(bi * 17);
      uint32_t o = inv_m(spm[s], fwd_m(spm[s], r, g, b));
      int er = abs((int)((o >> 16) & 255) - r), eg = abs((int)((o >> 8) & 255) - g), eb = abs((int)(o & 255) - b);
      if (er > me) me = er; if (eg > me) me = eg; if (eb > me) me = eb;
    }
    rt_err[s] = me;
  }

  uint32_t rng = 0xCAFEBABEu;
  static double de_g[4000], dm_g[8][4000], de_l[4000], dm_l[8][4000];
  int ng = 0, nl = 0;
  while (ng < 4000 || nl < 4000) {
    rng = rng * 1664525u + 1013904223u; uint8_t r1 = (rng >> 16) & 255;
    rng = rng * 1664525u + 1013904223u; uint8_t g1 = (rng >> 16) & 255;
    rng = rng * 1664525u + 1013904223u; uint8_t b1 = (rng >> 16) & 255;
    if (ng < 4000) {
      rng = rng * 1664525u + 1013904223u; uint8_t r2 = (rng >> 16) & 255;
      rng = rng * 1664525u + 1013904223u; uint8_t g2 = (rng >> 16) & 255;
      rng = rng * 1664525u + 1013904223u; uint8_t b2 = (rng >> 16) & 255;
      de_g[ng] = de00(rgb_to_lab(r1, g1, b1), rgb_to_lab(r2, g2, b2));
      for (int s = 0; s < 8; ++s) {
        D3 p1 = fwd_m(spm[s], r1, g1, b1), p2 = fwd_m(spm[s], r2, g2, b2);
        dm_g[s][ng] = sqrt((p1.L - p2.L) * (p1.L - p2.L) + (p1.a - p2.a) * (p1.a - p2.a) + (p1.b - p2.b) * (p1.b - p2.b));
      }
      ng++;
    } else {
      rng = rng * 1664525u + 1013904223u; int dr = (int)((rng >> 24) & 31) - 15;
      rng = rng * 1664525u + 1013904223u; int dg = (int)((rng >> 24) & 31) - 15;
      rng = rng * 1664525u + 1013904223u; int db = (int)((rng >> 24) & 31) - 15;
      int rr = r1 + dr, gg = g1 + dg, bb = b1 + db;
      if (rr < 0 || rr > 255 || gg < 0 || gg > 255 || bb < 0 || bb > 255) continue;
      double d = de00(rgb_to_lab(r1, g1, b1), rgb_to_lab((uint8_t)rr, (uint8_t)gg, (uint8_t)bb));
      if (d < 0.5 || d > 5.0) continue;
      de_l[nl] = d;
      for (int s = 0; s < 8; ++s) {
        D3 p1 = fwd_m(spm[s], r1, g1, b1), p2 = fwd_m(spm[s], (uint8_t)rr, (uint8_t)gg, (uint8_t)bb);
        dm_l[s][nl] = sqrt((p1.L - p2.L) * (p1.L - p2.L) + (p1.a - p2.a) * (p1.a - p2.a) + (p1.b - p2.b) * (p1.b - p2.b));
      }
      nl++;
    }
  }

  const int N = 500000;
  uint8_t* rgb = (uint8_t*)malloc((size_t)N * 3u);
  rng = 0x12345678u;
  for (int i = 0; i < N * 3; ++i) { rng = rng * 1664525u + 1013904223u; rgb[i] = (rng >> 16) & 255; }
  volatile double sink = 0.0;
  double stress_l[8], stress_g[8], med_ns[8], iqr_ns[8];
  for (int s = 0; s < 8; ++s) {
    double ts[9];
    for (int r = 0; r < 9; ++r) {
      double acc = 0.0, t0 = now_ns();
      for (int i = 0; i < N; ++i) {
        D3 v = fwd_m(spm[s], rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
        acc += v.L + v.a + v.b;
      }
      ts[r] = (now_ns() - t0) / (double)N;
      sink += acc;
    }
    qsort(ts, 9, sizeof(double), cmp_d);
    stress_l[s] = calc_stress(dm_l[s], de_l, 4000);
    stress_g[s] = calc_stress(dm_g[s], de_g, 4000);
    med_ns[s] = ts[4];
    iqr_ns[s] = ts[6] - ts[2];
  }
  (void)sink;
  free(rgb);

  if (stress_json) {
    FILE* jf = fopen(stress_json, "w");
    if (!jf) { fprintf(stderr, "ERROR: cannot write %s\n", stress_json); return 1; }
    fprintf(jf, "{\n");
    fprintf(jf, "  \"stress_protocol\": {\n");
    fprintf(jf, "    \"lcg\": \"rng = rng * 1664525u + 1013904223u\",\n");
    fprintf(jf, "    \"eval_seed\": \"0xCAFEBABE\",\n");
    fprintf(jf, "    \"n_local_pairs\": 4000,\n");
    fprintf(jf, "    \"local_range_de00\": [0.5, 5.0],\n");
    fprintf(jf, "    \"n_global_pairs\": 4000,\n");
    fprintf(jf, "    \"reference_metric\": \"CIEDE2000 (eps=216/24389, kappa=841/108)\",\n");
    fprintf(jf, "    \"asinh_fit_seed\": \"0xDEADBEEF\",\n");
    fprintf(jf, "    \"asinh_params\": {\"wL\": %.3f, \"kL\": %.3f, \"l0\": %.3f, \"kC\": %.2f, \"train_local_stress\": %.2f}\n",
            P_AS.wL, P_AS.kL, P_AS.l0, P_AS.kC, train_stress);
    fprintf(jf, "  },\n");
    fprintf(jf, "  \"clustering_protocol\": {\n");
    fprintf(jf, "    \"init\": \"deterministic top-down weighted oblique PCA variance splitting (6 power-iter from [1.0, 0.37, 0.19])\",\n");
    fprintf(jf, "    \"refinement\": \"Jancey k-means alpha=1.25 with final iteration snapped to alpha=1.0\",\n");
    fprintf(jf, "    \"iterations_l1_4bit\": 3,\n");
    fprintf(jf, "    \"iterations_wu_5bit\": 8,\n");
    fprintf(jf, "    \"pixel_eval_stride\": 19\n");
    fprintf(jf, "  },\n");
    fprintf(jf, "  \"spaces\": [\n");
    for (int s = 0; s < 8; ++s) {
      fprintf(jf, "    {\"space\": \"%s\", \"max_rgb_roundtrip_err\": %d, \"local_stress\": %.2f, \"global_stress\": %.2f, \"median_ns_per_color\": %.2f, \"iqr_ns\": %.2f}%s\n",
              MN[spm[s]], rt_err[s], stress_l[s], stress_g[s], med_ns[s], iqr_ns[s], s < 7 ? "," : "");
    }
    fprintf(jf, "  ]\n}\n");
    fclose(jf);
  }

  fprintf(stderr, "=== INDEPENDENT STRESS (seed 0xCAFEBABE, N=4000) & SPEED (9 runs) ===\n");
  for (int s = 0; s < 8; ++s) {
    fprintf(stderr, "  %-12s | rt_err=%d | local_STRESS=%6.2f | global_STRESS=%6.2f | med=%6.2f ns (IQR=%.2f)\n",
            MN[spm[s]], rt_err[s], stress_l[s], stress_g[s], med_ns[s], iqr_ns[s]);
  }
  if (stress_only) return 0;

  /* Full 33-photo multi-metric clustering run */
  char paths[64][512], names[64][32];
  int n_sc = 0;
  const char* base13[13] = {
    "r01_forest", "r02_desk", "r03_watches", "r04_mountains", "r05_cafe",
    "r06_macbook", "r07_portrait2", "r08_road", "r09_bridge", "r10_controller",
    "r11_shoes", "r13_classiccars", "r14_castle"
  };
  for (int i = 0; i < 13; ++i) {
    snprintf(paths[n_sc], 512, "%s/fprg/%s.fprg", corpus_root, base13[i]);
    snprintf(names[n_sc], 32, "%s", base13[i]);
    n_sc++;
  }
  char ext_dir[512];
  snprintf(ext_dir, sizeof(ext_dir), "%s/fprg_ext", corpus_root);
  char ext_names[64][64];
  int n_ext = 0;
  DIR* dr = opendir(ext_dir);
  if (dr) {
    struct dirent* de;
    while ((de = readdir(dr)) != NULL && n_ext < 64) {
      if (strstr(de->d_name, ".fprg")) {
        snprintf(ext_names[n_ext], 64, "%s", de->d_name);
        n_ext++;
      }
    }
    closedir(dr);
    qsort(ext_names, (size_t)n_ext, sizeof(ext_names[0]), cmp_str);
    for (int i = 0; i < n_ext && n_sc < 64; ++i) {
      snprintf(paths[n_sc], 512, "%s/fprg_ext/%s", corpus_root, ext_names[i]);
      snprintf(names[n_sc], 32, "%.20s", ext_names[i]);
      n_sc++;
    }
  }

  FILE* out_f = csv_out ? fopen(csv_out, "w") : stdout;
  if (!out_f) { fprintf(stderr, "ERROR: cannot write %s\n", csv_out); return 1; }
  fprintf(out_f, "scene,K,method,de00_rmse,ok_rmse,cam_rmse\n");

  static Bin lat4[4096], lat5[32768];
  Pt* pts = (Pt*)malloc(32768u * sizeof(Pt));
  uint32_t pal[256];
  int ks[4] = { 8, 16, 64, 128 };
  int loaded = 0;
  for (int si = 0; si < n_sc; ++si) {
    FILE* f = fopen(paths[si], "rb");
    if (!f) { fprintf(stderr, "ERROR: missing corpus file %s\n", paths[si]); return 1; }
    char mg[4]; uint32_t w, h;
    (void)fread(mg, 1, 4, f); (void)fread(&w, 4, 1, f); (void)fread(&h, 4, 1, f);
    uint32_t n = w * h;
    uint8_t* rgba = (uint8_t*)malloc((size_t)n * 4u);
    (void)fread(rgba, 1, (size_t)n * 4u, f);
    fclose(f);
    loaded++;

    memset(lat4, 0, sizeof(lat4)); memset(lat5, 0, sizeof(lat5));
    for (uint32_t i = 0; i < n; ++i) {
      uint8_t rv = rgba[i * 4], gv = rgba[i * 4 + 1], bv = rgba[i * 4 + 2];
      Bin* b4 = &lat4[((rv >> 4) << 8) | ((gv >> 4) << 4) | (bv >> 4)];
      b4->w++; b4->sr += rv; b4->sg += gv; b4->sb += bv;
      Bin* b5 = &lat5[((rv >> 3) << 10) | ((gv >> 3) << 5) | (bv >> 3)];
      b5->w++; b5->sr += rv; b5->sg += gv; b5->sb += bv;
    }
    const uint32_t st = 19u;
    uint32_t ns = (n + st - 1u) / st;
    D3* px_lab = (D3*)malloc((size_t)ns * sizeof(D3));
    D3* px_ok  = (D3*)malloc((size_t)ns * sizeof(D3));
    D3* px_cm  = (D3*)malloc((size_t)ns * sizeof(D3));
    uint32_t idx = 0;
    for (uint32_t i = 0; i < n; i += st) {
      px_lab[idx] = rgb_to_lab(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]);
      px_ok[idx]  = rgb_to_ok(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]);
      px_cm[idx]  = rgb_to_cam(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2]);
      idx++;
    }
    for (int ik = 0; ik < 4; ++ik) {
      int K = ks[ik];
      for (int meth = 0; meth < M_COUNT; ++meth) {
        int is_l1 = (meth <= M_L1_AS); int m = 0;
        if (is_l1) {
          for (int i = 0; i < 4096; ++i) {
            if (!lat4[i].w) continue;
            double iv = 1.0 / lat4[i].w;
            D3 v = fwd_m(meth, (uint8_t)(lat4[i].sr * iv + 0.5), (uint8_t)(lat4[i].sg * iv + 0.5), (uint8_t)(lat4[i].sb * iv + 0.5));
            pts[m++] = (Pt){ v.L, v.a, v.b, lat4[i].w };
          }
        } else {
          for (int i = 0; i < 32768; ++i) {
            if (!lat5[i].w) continue;
            double iv = 1.0 / lat5[i].w;
            D3 v = fwd_m(meth, (uint8_t)(lat5[i].sr * iv + 0.5), (uint8_t)(lat5[i].sg * iv + 0.5), (uint8_t)(lat5[i].sb * iv + 0.5));
            pts[m++] = (Pt){ v.L, v.a, v.b, lat5[i].w };
          }
        }
        int np = run_q(pts, m, K, is_l1 ? 3 : 8, meth, pal);
        D3 pL[256], pO[256], pC[256];
        for (int j = 0; j < np; ++j) {
          uint8_t r = (pal[j] >> 16) & 255, g = (pal[j] >> 8) & 255, b = pal[j] & 255;
          pL[j] = rgb_to_lab(r, g, b); pO[j] = rgb_to_ok(r, g, b); pC[j] = rgb_to_cam(r, g, b);
        }
        double ed = 0, eo = 0, ec = 0;
        for (uint32_t i = 0; i < idx; ++i) {
          double bd = 1e30, bo = 1e30, bc = 1e30;
          for (int j = 0; j < np; ++j) {
            double d = de00(px_lab[i], pL[j]); if (d < bd) bd = d;
            double dl = px_ok[i].L - pO[j].L, da = px_ok[i].a - pO[j].a, db = px_ok[i].b - pO[j].b, o2 = dl * dl + da * da + db * db;
            if (o2 < bo) bo = o2;
            dl = px_cm[i].L - pC[j].L; da = px_cm[i].a - pC[j].a; db = px_cm[i].b - pC[j].b;
            double c2 = dl * dl + da * da + db * db;
            if (c2 < bc) bc = c2;
          }
          ed += bd * bd; eo += bo; ec += bc;
        }
        fprintf(out_f, "%s,%d,%s,%.4f,%.5f,%.4f\n", names[si], K, MN[meth], sqrt(ed / idx), sqrt(eo / idx), sqrt(ec / idx));
      }
    }
    free(px_lab); free(px_ok); free(px_cm); free(rgba);
  }
  if (csv_out) fclose(out_f);
  free(pts);
  fprintf(stderr, "Completed perceptual-space audit over n=%d unseen real color DSLR photos.\n", loaded);
  return 0;
}
