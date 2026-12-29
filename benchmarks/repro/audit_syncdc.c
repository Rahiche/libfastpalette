/*
 * Reproducible SyncDC-JPEG Blind Seam & Bit-Exact Audit Driver
 *
 * Tests EVERY JPEG passed on the command line
 * through the production libfastpalette SyncDC-JPEG engine (src/fp_syncdc.c) and
 * compares against sequential T=1 DC decoding (src/fp_jpeg.c):
 *   - Records eligibility & exact reject/fallback reason (4:2:0, 4:2:2, 4:4:4,
 *     grayscale, DRI restart markers, small scans, progressive, varied encoders)
 *   - Records per-cut diagnostics for every interior seam (cut byte offset,
 *     picked MCU phase, checkpoints recorded, blind_lock, matched_ci,
 *     fallback_used, fallback_rejoin)
 *   - Verifies exact L1 histogram memcmp == 0 (for eligible SyncDC files) AND
 *     exact 16-color DIN99d palette memcmp == 0 across ALL files (including fallbacks).
 *
 * Output:
 *   stdout: CSV (one row per cut for eligible SyncDC files; one fallback row for
 *           non-eligible files)
 *   stderr: Summary report grouped by subsampling / encoder category.
 */

#include "fast_palette.h"
#include "fp_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t* read_all(const char* path, size_t* out_len) {
  FILE* f = fopen(path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
  long sz = ftell(f);
  if (sz <= 0) { fclose(f); return NULL; }
  if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
  uint8_t* buf = (uint8_t*)malloc((size_t)sz);
  if (!buf) { fclose(f); return NULL; }
  if (fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
    free(buf);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *out_len = (size_t)sz;
  return buf;
}

static const char* reject_str(int code) {
  switch (code) {
    case 0: return "ok";
    case 1: return "bad_header";
    case 2: return "progressive";
    case 3: return "dri_nonzero";
    case 4: return "not_3comp_gray";
    case 5: return "small_dim";
    case 6: return "small_scan";
    case 8: return "low_core_count";
    default: return "other";
  }
}

static const char* subsampling_label(const char* path, const FpSyncDcDiag* d) {
  if (d->eligible) {
    if (d->mcu_blocks == 6) return "4:2:0";
    if (d->mcu_blocks == 4) return "4:2:2";
    if (d->mcu_blocks == 3) return "4:4:4";
    return "other_3comp";
  }
  if (d->reject_code == 4 || strstr(path, "gray")) return "gray";
  if (d->reject_code == 3 || strstr(path, "dri")) return "dri_4:2:0";
  if (d->reject_code == 2 || strstr(path, "prog")) return "progressive";
  return "other";
}

static const char* encoder_category(const char* path) {
  if (strstr(path, "ffmpeg_mjpeg")) return "ffmpeg_mjpeg";
  if (strstr(path, "sips_"))        return "apple_sips";
  if (strstr(path, "_opt.jpg"))     return "cjpeg_optimize";
  if (strstr(path, "_q30_"))        return "cjpeg_q30";
  if (strstr(path, "_q50_"))        return "cjpeg_q50";
  if (strstr(path, "_q75_"))        return "cjpeg_q75";
  if (strstr(path, "_q85_"))        return "cjpeg_q85";
  if (strstr(path, "_q90_"))        return "cjpeg_q90";
  if (strstr(path, "_q95_"))        return "cjpeg_q95";
  if (strstr(path, "dri"))          return "cjpeg_dri";
  if (strstr(path, "sample_"))      return "fixture";
  return "other";
}

static const char* basename_of(const char* path) {
  const char* s = strrchr(path, '/');
  return s ? s + 1 : path;
}

typedef struct {
  int files;
  int eligible;
  int seams_total;
  int blind_locks;
  int fallbacks;
  int l1_exact_ok;
  int pal_exact_ok;
} CatStat;

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s <file1.jpg> [file2.jpg ...]\n", argv[0]);
    return 2;
  }

  printf("file,category,subsampling,width,height,file_bytes,scan_bytes,eligible,reject_reason,"
         "mcu_blocks,cut_idx,cut_offset_bytes,picked_phase,n_head_ck,blind_lock,matched_ci,"
         "fallback_used,fallback_rejoin,l1_hist_exact,palette_exact,api_format\n");

  CatStat all = {0};
  CatStat c420 = {0}, c422 = {0}, c444 = {0}, cgray = {0}, cdri = {0}, cenc = {0};

  FpL1Hist* l1_seq = (FpL1Hist*)malloc(sizeof(FpL1Hist));
  FpL1Hist* l1_par = (FpL1Hist*)malloc(sizeof(FpL1Hist));
  if (!l1_seq || !l1_par) return 1;

  for (int i = 1; i < argc; ++i) {
    const char* path = argv[i];
    size_t len = 0;
    uint8_t* data = read_all(path, &len);
    if (!data) {
      fprintf(stderr, "ERROR: cannot read %s\n", path);
      free(l1_seq);
      free(l1_par);
      return 1;
    }

    /* 1. Direct L1 comparison: SyncDC vs sequential DC */
    fp_l1_init(l1_seq, 16);
    fp_l1_init(l1_par, 16);
    FpImageInfo info_seq, info_par;
    memset(&info_seq, 0, sizeof(info_seq));
    memset(&info_par, 0, sizeof(info_par));

    int32_t st_seq = fp_decode_jpeg_to_l1(data, len, FP_FLAG_DEFAULT_FAST, l1_seq, &info_seq);
    int32_t st_par = fp_decode_jpeg_syncdc_to_l1(data, len, FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, l1_par, &info_par);

    FpSyncDcDiag diag;
    memset(&diag, 0, sizeof(diag));
    fp_syncdc_last_diag(&diag);

    int l1_exact = 0;
    if (st_par == FP_OK && st_seq == FP_OK) {
      l1_exact = (memcmp(l1_seq->bins, l1_par->bins, sizeof(l1_seq->bins)) == 0 &&
                  l1_seq->total_pixels == l1_par->total_pixels &&
                  l1_seq->chroma_diff == l1_par->chroma_diff) ? 1 : 0;
    } else if (st_par != FP_ERR_UNSUPPORTED_FMT || st_seq != FP_OK || diag.eligible) {
      fprintf(stderr, "Unexpected decoder status for %s (serial %d, parallel %d)\n", path, st_seq, st_par);
      return 1;
    }

    /* 2. Full public API comparison (fp_quantize_encoded parallel vs sequential) */
    FpColor pal_seq[16], pal_par[16];
    uint32_t cnt_seq = 0, cnt_par = 0;
    FpImageInfo api_seq, api_par;
    int32_t api_st_seq = fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST, pal_seq, &cnt_seq, &api_seq);
    int32_t api_st_par = fp_quantize_encoded(data, len, 16, FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, pal_par, &cnt_par, &api_par);

    int pal_exact = (api_st_seq == FP_OK && api_st_par == FP_OK &&
                     cnt_seq > 0 && cnt_seq == cnt_par &&
                     api_seq.is_exact == api_par.is_exact &&
                     api_seq.sampled_pixels == api_par.sampled_pixels &&
                     memcmp(pal_seq, pal_par, (size_t)cnt_seq * sizeof(FpColor)) == 0) ? 1 : 0;

    const char* fname = basename_of(path);
    const char* cat = encoder_category(path);
    const char* sub = subsampling_label(path, &diag);

    all.files++;
    if (diag.eligible) all.eligible++;
    if (l1_exact) all.l1_exact_ok++;
    if (pal_exact) all.pal_exact_ok++;

    CatStat* bucket = NULL;
    if (diag.eligible && diag.mcu_blocks == 6) bucket = &c420;
    else if (diag.eligible && diag.mcu_blocks == 4) bucket = &c422;
    else if (diag.eligible && diag.mcu_blocks == 3) bucket = &c444;
    else if (diag.reject_code == 4) bucket = &cgray;
    else if (diag.reject_code == 3) bucket = &cdri;

    if (bucket) {
      bucket->files++;
      if (diag.eligible) bucket->eligible++;
      if (l1_exact) bucket->l1_exact_ok++;
      if (pal_exact) bucket->pal_exact_ok++;
    }
    int is_alt_enc = (strstr(path, "ffmpeg_mjpeg") || strstr(path, "sips_") || strstr(path, "_opt.jpg") || strstr(path, "_q30_") || strstr(path, "_q95_"));
    if (is_alt_enc) {
      cenc.files++;
      if (diag.eligible) cenc.eligible++;
      if (l1_exact) cenc.l1_exact_ok++;
      if (pal_exact) cenc.pal_exact_ok++;
    }

    if (diag.eligible) {
      for (int c = 0; c < diag.num_cuts; ++c) {
        all.seams_total++;
        all.blind_locks += diag.blind_lock[c];
        all.fallbacks += diag.fallback_used[c];
        if (bucket) {
          bucket->seams_total++;
          bucket->blind_locks += diag.blind_lock[c];
          bucket->fallbacks += diag.fallback_used[c];
        }
        if (is_alt_enc) {
          cenc.seams_total++;
          cenc.blind_locks += diag.blind_lock[c];
          cenc.fallbacks += diag.fallback_used[c];
        }
        printf("%s,%s,%s,%u,%u,%zu,%zu,1,ok,%d,%d,%zu,%d,%d,%d,%d,%d,%d,%d,%d,%u\n",
               fname, cat, sub, api_seq.width, api_seq.height, len, diag.scan_bytes,
               diag.mcu_blocks, c + 1, diag.cut_offset[c], diag.picked_phase[c],
               diag.n_head_ck[c], diag.blind_lock[c], diag.matched_ci[c],
               diag.fallback_used[c], diag.fallback_rejoin[c],
               l1_exact, pal_exact, (unsigned)api_par.format);
      }
    } else {
      printf("%s,%s,%s,%u,%u,%zu,%zu,0,%s,0,0,0,-1,0,0,-1,0,0,,%d,%u\n",
             fname, cat, sub, api_seq.width, api_seq.height, len, diag.scan_bytes,
             reject_str(diag.reject_code), pal_exact, (unsigned)api_par.format);
    }

    free(data);
  }

  fp_jpeg_pool_shutdown();
  free(l1_seq);
  free(l1_par);

  fprintf(stderr, "\n=== SYNCDC-JPEG AUDIT SUMMARY ===\n");
  fprintf(stderr, "Total files audited       : %d (eligible SyncDC=%d, fallback=%d)\n",
          all.files, all.eligible, all.files - all.eligible);
  fprintf(stderr, "Bit-exact L1 hist passes  : %d/%d | Palette exact passes: %d/%d\n",
          all.l1_exact_ok, all.eligible, all.pal_exact_ok, all.files);
  fprintf(stderr, "Total interior seams      : %d | Blind locks: %d/%d (%.2f%%) | Continuation fallbacks: %d\n",
          all.seams_total, all.blind_locks, all.seams_total,
          all.seams_total ? 100.0 * all.blind_locks / all.seams_total : 0.0, all.fallbacks);
  fprintf(stderr, "  4:2:0 (P=6)             : %d files | seams=%d/%d (%.2f%%) | exact=%d/%d\n",
          c420.files, c420.blind_locks, c420.seams_total,
          c420.seams_total ? 100.0 * c420.blind_locks / c420.seams_total : 0.0, c420.pal_exact_ok, c420.files);
  fprintf(stderr, "  4:2:2 (P=4)             : %d files | seams=%d/%d (%.2f%%) | exact=%d/%d\n",
          c422.files, c422.blind_locks, c422.seams_total,
          c422.seams_total ? 100.0 * c422.blind_locks / c422.seams_total : 0.0, c422.pal_exact_ok, c422.files);
  fprintf(stderr, "  4:4:4 (P=3)             : %d files | seams=%d/%d (%.2f%%) | exact=%d/%d\n",
          c444.files, c444.blind_locks, c444.seams_total,
          c444.seams_total ? 100.0 * c444.blind_locks / c444.seams_total : 0.0, c444.pal_exact_ok, c444.files);
  fprintf(stderr, "  Grayscale (fallback)    : %d files | exact=%d/%d\n",
          cgray.files, cgray.pal_exact_ok, cgray.files);
  fprintf(stderr, "  DRI!=0 (fallback)       : %d files | exact=%d/%d\n",
          cdri.files, cdri.pal_exact_ok, cdri.files);
  fprintf(stderr, "  Alt encoders/Q subset   : %d files (elig=%d) | seams=%d/%d (%.2f%%) | exact=%d/%d\n",
          cenc.files, cenc.eligible, cenc.blind_locks, cenc.seams_total,
          cenc.seams_total ? 100.0 * cenc.blind_locks / cenc.seams_total : 0.0, cenc.pal_exact_ok, cenc.files);

  return (all.l1_exact_ok == all.eligible && all.pal_exact_ok == all.files) ? 0 : 1;
}
