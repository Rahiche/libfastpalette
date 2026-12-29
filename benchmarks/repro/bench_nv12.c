/* Time native halo work on a rotating set of synthetic, already decoded frames.
 * CSV on stdout. Frame generation, LUT creation, playback and I/O are excluded. */
#define _POSIX_C_SOURCE 200809L
#include "fast_palette.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { FRAMES = 16, RUNS = 128 };

static double now_us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1e6 + ts.tv_nsec * 1e-3;
}

static int compare(const void* left, const void* right) {
  double a = *(const double*)left, b = *(const double*)right;
  return (a > b) - (a < b);
}

static int measure(uint32_t w, uint32_t h) {
  size_t pixels = (size_t)w * h, len = pixels + pixels / 2;
  uint8_t* frames = malloc(len * FRAMES);
  FpAmbiL1* ctx = fp_ambil1_create(FP_AMBI_BT709, FP_AMBI_MODE_FAST_128K);
  int status = 1;
  if (!frames || !ctx) goto cleanup;
  for (int f = 0; f < FRAMES; ++f) {
    uint8_t* data = frames + len * f;
    for (uint32_t y = 0; y < h; ++y) {
      for (uint32_t x = 0; x < w; ++x) {
        data[y * w + x] = (uint8_t)(32 + (x / 8 + y / 4 + f * 3) % 200);
      }
    }
    for (size_t i = 0; i < pixels / 2; i += 2) {
      data[pixels + i] = (uint8_t)(48 + ((i % w) / 8 + f * 7) % 160);
      data[pixels + i + 1] = (uint8_t)(48 + (i / w + f * 9) % 160);
    }
  }

  FpAmbiSmoother smoother;
  fp_ambil1_smoother_init(&smoother, 0, 0, 0);
  double samples[2][RUNS];
  for (int r = -FRAMES; r < RUNS; ++r) {
    const uint8_t* frame = frames + len * ((r + FRAMES) % FRAMES);
    for (int i = 0; i < 2; ++i) {
      int pipeline = (r + FRAMES + i) % 2;
      FpAmbiZone zones[FP_AMBI_ZONES], smoothed[FP_AMBI_ZONES];
      FpAmbiCrop crop;
      double start = now_us();
      if (pipeline && fp_ambil1_detect_crop_nv12(frame, len, w, h, &crop) != FP_OK) goto cleanup;
      if (fp_ambil1_extract_nv12_crop(ctx, frame, len, w, h, 4, pipeline ? &crop : NULL, zones) != FP_OK)
        goto cleanup;
      if (pipeline) fp_ambil1_smoother_step(&smoother, zones, smoothed);
      double elapsed = now_us() - start;
      if (pipeline && (crop.top || crop.bottom || crop.left || crop.right)) goto cleanup;
      if (r >= 0) samples[pipeline][r] = elapsed;
    }
  }
  for (int r = 0; r < RUNS; ++r)
    printf("%u,%u,%d,%.3f,%.3f\n", w, h, r, samples[0][r], samples[1][r]);
  for (int i = 0; i < 2; ++i) {
    double* t = samples[i];
    qsort(t, RUNS, sizeof(double), compare);
    fprintf(stderr, "%ux%u %-24s median %.2f us, p95 %.2f us\n", w, h,
            i ? "crop + extract + smooth" : "extract",
            0.5 * (t[RUNS / 2 - 1] + t[RUNS / 2]), t[(RUNS * 95 + 99) / 100 - 1]);
  }
  status = 0;
cleanup:
  fp_ambil1_destroy(ctx);
  free(frames);
  return status;
}

int main(void) {
  puts("width,height,round,extract_us,crop_extract_smooth_us");
  return measure(1920, 1080) || measure(3840, 2160);
}
