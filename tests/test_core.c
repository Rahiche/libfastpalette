#include "fast_palette.h"
#include "fp_internal.h"

/* The tests call the API inside assertions, even in release builds. */
#ifdef NDEBUG
#  undef NDEBUG
#endif
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_din99d_roundtrip(void) {
  int max_err = 0;
  for (int ri = 0; ri < 16; ++ri) {
    for (int gi = 0; gi < 16; ++gi) {
      for (int bi = 0; bi < 16; ++bi) {
        uint8_t r = (uint8_t)(ri * 17);
        uint8_t g = (uint8_t)(gi * 17);
        uint8_t b = (uint8_t)(bi * 17);
        float L, a, bb;
        fp_srgb_f32_to_din99d((float)r, (float)g, (float)b, &L, &a, &bb);
        uint32_t out = fp_din99d_to_argb(L, a, bb);
        int er = abs((int)((out >> 16) & 0xFFu) - (int)r);
        int eg = abs((int)((out >> 8) & 0xFFu) - (int)g);
        int eb = abs((int)(out & 0xFFu) - (int)b);
        if (er > max_err) max_err = er;
        if (eg > max_err) max_err = eg;
        if (eb > max_err) max_err = eb;
      }
    }
  }
  assert(max_err == 0);
  printf("  [PASS] DIN99d exact round-trip (4,096 grid points, max_rgb_err=%d)\n", max_err);
}

static void test_raw_rgba_din99d_and_exact(void) {
  /* 1. Exact lossless 4-color icon */
  uint8_t icon[16 * 16 * 4];
  uint32_t cols[4] = {0xFFE63946u, 0xFF1D3557u, 0xFFF1FAEEu, 0xFF457B9Du};
  for (int i = 0; i < 256; ++i) {
    uint32_t c = cols[i & 3];
    icon[i * 4 + 0] = (uint8_t)((c >> 16) & 0xFFu);
    icon[i * 4 + 1] = (uint8_t)((c >> 8) & 0xFFu);
    icon[i * 4 + 2] = (uint8_t)(c & 0xFFu);
    icon[i * 4 + 3] = 255u;
  }
  FpColor out[16];
  uint32_t cnt = 0;
  FpImageInfo info;
  int32_t rc = fp_quantize_rgba(icon, sizeof(icon), 16, 16, 16, FP_FLAG_DEFAULT_FAST, out, &cnt, &info);
  assert(rc == FP_OK);
  assert(cnt == 4);
  assert(info.is_exact == 1);

  /* 2. Synthetic rich gradient (256x256) in both Oklab L1 and DIN99d L1 */
  size_t np = 256u * 256u;
  uint8_t* grad = (uint8_t*)malloc(np * 4u);
  assert(grad != NULL);
  for (uint32_t y = 0; y < 256; ++y) {
    for (uint32_t x = 0; x < 256; ++x) {
      size_t o = ((size_t)y * 256u + x) * 4u;
      grad[o + 0] = (uint8_t)x;
      grad[o + 1] = (uint8_t)y;
      grad[o + 2] = (uint8_t)((x ^ y) & 0xFFu);
      grad[o + 3] = 255u;
    }
  }
  uint32_t cnt_ok = 0, cnt_din = 0;
  rc = fp_quantize_rgba(grad, np * 4u, 256, 256, 16, FP_FLAG_L1_PCA, out, &cnt_ok, &info);
  assert(rc == FP_OK && cnt_ok >= 12 && cnt_ok <= 16);
  rc = fp_quantize_rgba(grad, np * 4u, 256, 256, 16, FP_FLAG_DEFAULT_FAST, out, &cnt_din, &info);
  assert(rc == FP_OK && cnt_din >= 12 && cnt_din <= 16);
  uint32_t pop_sum = 0;
  for (uint32_t i = 0; i < cnt_din; ++i) pop_sum += out[i].population;
  assert(pop_sum == np);
  free(grad);
  printf("  [PASS] Raw RGBA exact + L1 Oklab/DIN99d gradient (cnt=%u, pop=%u)\n", cnt_din, pop_sum);
}

static void test_ambil1_nv12_and_smoother(void) {
  const uint32_t w = 320, h = 180;
  size_t y_sz = (size_t)w * h;
  size_t uv_sz = y_sz / 2;
  uint8_t* nv12 = (uint8_t*)malloc(y_sz + uv_sz);
  assert(nv12 != NULL);

  /* Top half: vivid red-ish (Y=82, U=90, V=240); bottom half: vivid blue-ish (Y=41, U=240, V=110) */
  for (uint32_t y = 0; y < h; ++y) {
    memset(nv12 + (size_t)y * w, (y < h / 2) ? 82 : 41, w);
  }
  uint8_t* uv = nv12 + y_sz;
  for (uint32_t y = 0; y < h / 2; ++y) {
    uint8_t u = (y < h / 4) ? 90 : 240;
    uint8_t v = (y < h / 4) ? 240 : 110;
    for (uint32_t x = 0; x < w; x += 2) {
      uv[(size_t)y * w + x] = u;
      uv[(size_t)y * w + x + 1] = v;
    }
  }

  FpAmbiL1* fast_ctx = fp_ambil1_create(FP_AMBI_BT601, FP_AMBI_MODE_FAST_128K);
  FpAmbiL1* tri_ctx  = fp_ambil1_create(FP_AMBI_BT709, FP_AMBI_MODE_TRILINEAR_38K);
  assert(fast_ctx != NULL && tri_ctx != NULL);

  FpAmbiZone z_fast[FP_AMBI_ZONES], z_tri[FP_AMBI_ZONES], z_sm[FP_AMBI_ZONES];
  assert(fp_ambil1_extract_nv12(fast_ctx, nv12, y_sz + uv_sz, w, h, 2, z_fast) == FP_OK);
  assert(fp_ambil1_extract_nv12(tri_ctx,  nv12, y_sz + uv_sz, w, h, 2, z_tri)  == FP_OK);

  /* Top zone (z=0) should be strongly reddish (R > B); bottom zone (z=10) strongly bluish (B > R) */
  uint32_t top_r = (z_fast[0].argb >> 16) & 0xFFu, top_b = z_fast[0].argb & 0xFFu;
  uint32_t bot_r = (z_fast[10].argb >> 16) & 0xFFu, bot_b = z_fast[10].argb & 0xFFu;
  assert(top_r > 180 && top_b < 80);
  assert(bot_b > 180 && bot_r < 80);

  /* Test smoother: micro-jitter suppressed by deadband, hard cut snaps immediately */
  FpAmbiSmoother sm;
  fp_ambil1_smoother_init(&sm, 0.0f, 0.0f, 0.0f);
  fp_ambil1_smoother_step(&sm, z_fast, z_sm);
  assert(z_sm[0].argb == z_fast[0].argb);

  FpAmbiZone jitter[FP_AMBI_ZONES];
  memcpy(jitter, z_fast, sizeof(jitter));
  jitter[0].L += 0.002f; /* below deadband 0.006 */
  fp_ambil1_smoother_step(&sm, jitter, z_sm);
  assert(fabsf(z_sm[0].L - z_fast[0].L) < 1e-6f);

  FpAmbiZone cut[FP_AMBI_ZONES];
  memcpy(cut, z_fast, sizeof(cut));
  cut[0] = z_fast[10]; /* huge scene cut -> alpha=1.0 instant snap */
  fp_ambil1_smoother_step(&sm, cut, z_sm);
  assert(z_sm[0].argb == z_fast[10].argb);

  /* Test 2.39:1 letterbox detection (top 28 rows & bottom 28 rows black Y=16) */
  for (uint32_t y = 0; y < 28; ++y) {
    memset(nv12 + (size_t)y * w, 16, w);
    memset(nv12 + (size_t)(h - 1 - y) * w, 16, w);
  }
  FpAmbiCrop crop;
  assert(fp_ambil1_detect_crop_nv12(nv12, y_sz + uv_sz, w, h, &crop) == FP_OK);
  assert(crop.top >= 26 && crop.top <= 34 && crop.bottom >= 26 && crop.bottom <= 34);
  assert(crop.left == 0 && crop.right == 0);

  FpAmbiZone z_cropped[FP_AMBI_ZONES];
  assert(fp_ambil1_extract_nv12_crop(fast_ctx, nv12, y_sz + uv_sz, w, h, 2, &crop, z_cropped) == FP_OK);
  assert(((z_cropped[0].argb >> 16) & 0xFFu) > 180); /* Skips black bar into vivid red */

  /* Negative test: pure fade-to-black frame must NOT trigger letterbox crop */
  memset(nv12, 16, y_sz);
  assert(fp_ambil1_detect_crop_nv12(nv12, y_sz + uv_sz, w, h, &crop) == FP_OK);
  assert(crop.top == 0 && crop.bottom == 0 && crop.left == 0 && crop.right == 0);

  fp_ambil1_destroy(fast_ctx);
  fp_ambil1_destroy(tri_ctx);
  free(nv12);
  printf("  [PASS] AmbiL1 NV12 (BT.601 128K + BT.709 38.4K trilinear + auto-letterbox + cut snap)\n");
}

static uint8_t* read_required_fixture(const char* path, size_t* out_len) {
  FILE* f = fopen(path, "rb");
  if (!f) {
    fprintf(stderr, "ERROR: required test fixture missing: %s (run tests from repository root)\n", path);
    exit(1);
  }
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    fprintf(stderr, "ERROR: fseek failed on fixture: %s\n", path);
    exit(1);
  }
  long sz = ftell(f);
  if (sz <= 0) {
    fclose(f);
    fprintf(stderr, "ERROR: empty or unreadable fixture: %s\n", path);
    exit(1);
  }
  rewind(f);
  uint8_t* data = (uint8_t*)malloc((size_t)sz);
  assert(data != NULL);
  size_t rd = fread(data, 1, (size_t)sz, f);
  fclose(f);
  assert(rd == (size_t)sz);
  *out_len = (size_t)sz;
  return data;
}

static void test_jpeg_syncdc_fixture(const char* path, int expect_syncdc, int expected_mcu_blocks, int expect_sparse_ac) {
  size_t sz = 0;
  uint8_t* data = read_required_fixture(path, &sz);

  FpColor c_seq[16], c_par[16], c_sac[16];
  uint32_t n_seq = 0, n_par = 0, n_sac = 0;
  FpImageInfo i_seq, i_par, i_sac;

  assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST, c_seq, &n_seq, &i_seq) == FP_OK);
  assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, c_par, &n_par, &i_par) == FP_OK);
  assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_SPARSE_AC, c_sac, &n_sac, &i_sac) == FP_OK);

  FpSyncDcDiag diag;
  assert(fp_syncdc_last_diag(&diag) == 1);
#if !defined(FP_NO_PTHREADS) && !defined(_WIN32)
  if (expect_syncdc && diag.reject_code != 8) {
    assert(i_par.format == FP_FMT_JPEG_SYNCDC);
    assert(diag.eligible == 1);
    assert(diag.mcu_blocks == expected_mcu_blocks);
  } else {
    assert(i_par.format == FP_FMT_JPEG_DC);
    assert(diag.eligible == 0);
  }
#else
  (void)expect_syncdc;
  (void)expected_mcu_blocks;
  assert(i_par.format == FP_FMT_JPEG_DC);
#endif

  /* SyncDC-JPEG and fallback paths must be bit-identical to sequential T=1 */
  assert(n_seq == n_par && n_seq > 0);
  assert(i_seq.sampled_pixels == i_par.sampled_pixels);
  assert(i_seq.is_exact == i_par.is_exact);
  assert(memcmp(c_seq, c_par, n_seq * sizeof(FpColor)) == 0);

  /* SparseAC-DC on 3-component color JPEGs must conserve exact pixel area width*height */
  if (expect_sparse_ac) {
    assert(i_sac.format == FP_FMT_JPEG_SPARSE_AC);
    assert(i_sac.sampled_pixels == i_sac.width * i_sac.height);
  } else {
    assert(i_sac.format == FP_FMT_JPEG_DC);
    assert(i_sac.sampled_pixels > 0);
  }

  printf("  [PASS] JPEG SyncDC/fallback (%s: fmt=%u, elig=%d, mcu=%d, n=%u, memcmp==0, SparseAC_px=%u)\n",
         path, i_par.format, diag.eligible, diag.mcu_blocks, n_par, i_sac.sampled_pixels);
  free(data);
}

/* Two grays in the same 4-bit bin, in different worker slices. */
static void test_exact_dc_colors(void) {
  size_t len;
  uint8_t* data = read_required_fixture("tests/fixtures/sample_two_grays.jpg", &len);
  FpColor seq[16], par[16];
  uint32_t ns, np;
  FpImageInfo a, b;
  assert(fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST, seq, &ns, &a) == FP_OK);
  assert(fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG,
                             par, &np, &b) == FP_OK);
#if !defined(FP_NO_PTHREADS) && !defined(_WIN32)
  FpSyncDcDiag diag;
  assert(fp_syncdc_last_diag(&diag));
  if (diag.reject_code != 8) assert(b.format == FP_FMT_JPEG_SYNCDC);
#endif
  assert(a.is_exact && b.is_exact && ns == 2 && np == ns);
  assert(memcmp(seq, par, ns * sizeof(FpColor)) == 0);
  assert(par[0].argb == 0xff272727u && par[1].argb == 0xff222222u);
  assert(par[0].population == 24576 && par[1].population == 24576);
  free(data);
  printf("  [PASS] Two exact DC colors sharing a single bin (fmt=%u)\n", b.format);
}

static void test_jpeg_progressive_fixture(const char* path, int expect_fast_path) {
  size_t sz = 0;
  uint8_t* data = read_required_fixture(path, &sz);

  FpColor out[16];
  uint32_t cnt = 0;
  FpImageInfo info;
  assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST, out, &cnt, &info) == FP_OK);
  assert(cnt > 0 && info.format == FP_FMT_JPEG_DC);

  FpProgDiag pd;
  assert(fp_jpeg_last_prog_diag(&pd) == 1);
  assert(pd.is_progressive == 1);
  assert(pd.fast_path_taken == expect_fast_path);
  assert(pd.used_dc_grid == (expect_fast_path ? 0 : 1));
  if (expect_fast_path) {
    assert(pd.bytes_consumed < pd.bytes_total / 2);

    FpProgDiag refined;
    assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_REFINE_PROGRESSIVE_DC,
                               out, &cnt, &info) == FP_OK);
    assert(fp_jpeg_last_prog_diag(&refined) == 1);
    assert(refined.used_dc_grid && !refined.fast_path_taken);
    assert(refined.bytes_consumed > pd.bytes_consumed);
    assert(info.format == FP_FMT_JPEG_DC && cnt > 0);

    /* FP_FLAG_FORCE_FULL_DECODE must reject SOF2 progressive DC-only shortcut cleanly */
    FpColor out_full[16];
    uint32_t cnt_full = 0;
    FpImageInfo info_full;
    int32_t rc_full = fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_FORCE_FULL_DECODE,
                                          out_full, &cnt_full, &info_full);
    assert(rc_full == FP_ERR_UNSUPPORTED_FMT);
  }

  printf("  [PASS] Progressive JPEG (%s: fast=%d, grid=%d, Al=%d, ns=%d, consumed=%zu/%zu B)\n",
         path, pd.fast_path_taken, pd.used_dc_grid, pd.scan0_al, pd.scan0_ns,
         pd.bytes_consumed, pd.bytes_total);
  free(data);
}

static void test_png_file(const char* path) {
  size_t sz = 0;
  uint8_t* data = read_required_fixture(path, &sz);
  FpColor out[16];
  uint32_t cnt = 0;
  FpImageInfo info;
  assert(fp_quantize_encoded(data, sz, 16, FP_FLAG_DEFAULT_FAST, out, &cnt, &info) == FP_OK);
  assert(info.format == FP_FMT_PNG && info.width == 64 && info.height == 64 && cnt >= 8);
  free(data);
  printf("  [PASS] PNG streaming zero-framebuffer decode (%ux%u, cnt=%u)\n", info.width, info.height, cnt);
}

static void test_png_sampling(const char* path, uint32_t area, uint32_t divisor) {
  size_t len;
  uint8_t* data = read_required_fixture(path, &len);
  const uint32_t modes[] = {0, FP_FLAG_DEFAULT_FAST};
  const uint32_t options[] = {0, FP_FLAG_DENSE_PNG, FP_FLAG_FORCE_FULL_DECODE};
  for (size_t i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {
    for (size_t j = 0; j < sizeof(options) / sizeof(options[0]); ++j) {
      FpColor colors[16];
      FpImageInfo info;
      uint32_t count;
      uint32_t flags = modes[i] | options[j] | FP_FLAG_IGNORE_TRANSPARENT;
      assert(fp_quantize_encoded(data, len, 16, flags, colors, &count, &info) == FP_OK);
      uint32_t samples = options[j] ? area : area / divisor;
      assert(info.sampled_pixels == samples && info.is_exact && count == 4);
      for (uint32_t k = 0; k < count; ++k) assert(colors[k].population == samples / 4);
    }
  }
  free(data);
  printf("  [PASS] PNG repeating colors, sampled and dense (%s)\n", path);
}

int main(void) {
  printf("libfastpalette v%s core test suite:\n", fp_version());
  test_din99d_roundtrip();
  test_raw_rgba_din99d_and_exact();
  test_ambil1_nv12_and_smoother();
  test_png_sampling("tests/fixtures/grid_rgba.png", 1024 * 512, 4);
  test_png_sampling("tests/fixtures/grid_large.png", 2048 * 1152, 16);
  test_png_sampling("tests/fixtures/grid_indexed.png", 1024 * 512, 1);
  test_png_file("tests/fixtures/sample.png");
  /* Baseline JPEGs: SyncDC eligible (4:2:0, 4:2:2, 4:4:4) + clean fallbacks (grayscale, DRI!=0) */
  test_jpeg_syncdc_fixture("tests/fixtures/sample_nonrst.jpg", 1, 6, 1);
  test_jpeg_syncdc_fixture("tests/fixtures/sample_422_nonrst.jpg", 1, 4, 1);
  test_jpeg_syncdc_fixture("tests/fixtures/sample_444_nonrst.jpg", 1, 3, 1);
  test_jpeg_syncdc_fixture("tests/fixtures/sample_gray_nonrst.jpg", 0, 0, 0);
  test_jpeg_syncdc_fixture("tests/fixtures/sample_dri8.jpg", 0, 0, 0);
  fp_jpeg_pool_shutdown();
  test_exact_dc_colors(); /* restart the pool after shutdown */
  /* Progressive JPEGs: Scan-0 Al<=1 fast path + dc_grid fallbacks (Al=2, non-interleaved ns=1) */
  test_jpeg_progressive_fixture("tests/fixtures/sample_prog_al1.jpg", 1);
  test_jpeg_progressive_fixture("tests/fixtures/sample_prog_al2.jpg", 0);
  test_jpeg_progressive_fixture("tests/fixtures/sample_prog_noninterleaved.jpg", 0);
  fp_jpeg_pool_shutdown();
  printf("ALL CORE TESTS PASSED!\n");
  return 0;
}
