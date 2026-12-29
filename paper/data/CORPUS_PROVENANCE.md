# Corpus Provenance, Manifest & Reproduction Guide

This directory (`paper/data/`) contains the auditable raw measurements, per-image CSVs, raw timing samples, input manifests, and regenerated statistical reports backing [`paper/CONFERENCE_PAPER.md`](../CONFERENCE_PAPER.md) and [`paper/RESULTS.md`](../RESULTS.md).

---

## 1. What Is Checked In vs. Retrieved/Generated Locally

Because distributing ~450 full-resolution photographs, 4K PNGs, and multi-gigabyte uncompressed `NV12` video streams inside a lightweight C99 repository is impractical, we separate **checked-in artifacts** from **externally retrieved/generated media**:

### Checked Into Git (100% Self-Contained)
1. **Test Fixtures (`tests/fixtures/`, 10 files, `~840 KB` total):**
   - `sample_nonrst.jpg` (`768×512`, `4:2:0`, `DRI=0`), `sample_422_nonrst.jpg` (`4:2:2`, `DRI=0`), `sample_444_nonrst.jpg` (`4:4:4`, `DRI=0`), `sample_gray_nonrst.jpg` (`gray`, `DRI=0`), `sample_dri8.jpg` (`4:2:0`, `DRI=8`), `sample_prog_al1.jpg` (`SOF2`, `Al=1`, interleaved), `sample_prog_al2.jpg` (`SOF2`, `Al=2`, interleaved -> `dc_grid` fallback), `sample_prog_noninterleaved.jpg` (`SOF2`, `ns=1` -> `dc_grid` fallback), and `sample.png` (`64×64` RGB PNG).
   - `sample_two_grays.jpg` is an additional regression input outside the original manifest. It has two uniform horizontal bands at RGB 34 and 39, produced by [the companion fixture script](https://github.com/Rahiche/fast_palette/blob/main/test/fixtures/generate.sh). Both bands map to the same 4-bit bin.
   - Every fixture is required by `make test` and `make asan` (missing fixtures fail immediately).
2. **All Raw Per-Image / Per-Cut / Per-Run Audit Data (`paper/data/`):**
   - `corpus_manifest.csv` — SHA-256 hashes, dimensions, formats, subsampling, `DRI`, byte sizes, splits, and provenance for all `475` inputs across every experiment.
   - `colorspace_n33_per_image.csv` — `1,584` paired rows (`33` unseen real color DSLR photos × `4` palette sizes `K ∈ {8, 16, 64, 128}` × `12` methods × `{CIEDE2000, Oklab, CAM16-UCS}` RMSE).
   - `colorspace_stress_summary.json` — Deterministic `STRESS` (`seed = 0xCAFEBABE`, `N = 4,000` local `[0.5..5.0]` + `4,000` global pairs) and per-color transform latency (`median` + `IQR`).
   - `sparse_ac_24_per_image.csv` — `72` rows (`24` scenes across `DEV` `n=10` and `TEST_DSLR` `n=14`, `cap ∈ {0, 32, 64}`, full-frame `589,824 px`, `st = 1`).
   - `syncdc_seam_audit.csv` — `532` per-cut / per-file diagnostic rows across `202` JPEGs (`4:2:0`, `4:2:2`, `4:4:4`, grayscale, `DRI`, `cjpeg -optimize`, `Q30/Q50/Q75/Q90/Q95`, `ffmpeg MJPEG`, Apple `sips`).
   - `progressive_audit.csv` — `138` per-image diagnostic rows across `9` progressive encoder / scan-script variants (`cjpeg` default `Al=1`, `-optimize`, `Q50`, `4:4:4`, grayscale, custom `Al=0`, custom `Al=2`, non-interleaved `ns=1`, and `Pillow 13.0.0`).
   - `competitor_benchmarks_raw.json` — Full 5-ecosystem (`C/C++`, `Swift/Apple`, `Python 3`, `Node.js`, `Java 24`) × 5-resolution (`256px` → `4K`) × 3-format (`Base JPEG Q75`, `Prog JPEG Q85`, `PNG`) benchmark archive with ALL raw per-run timing samples, median, `IQR`, 95% bootstrap CIs, exact tool versions, thread policies, pipeline boundaries, matched-work vs. product-pipeline tags, input SHA-256 hashes, and exact palette `CIEDE2000` RMSE.
   - `stats_report.json` & `stats_report.md` — Recalculated exact DP Wilcoxon `p`-values, Holm–Bonferroni adjusted `p`-values, Hodges–Lehmann pseudomedians, rank-biserial `r_rb`, 95% bootstrap CIs, and TOST equivalence tests (`±0.05` / `±0.10 ΔE₀₀`).

### Retrieved / Generated Externally (Not Checked In)
- **Source Photographs (`corpus/raw/`, `24` JPEGs & `corpus/fprg_ext/`, `20` Picsum DSLR photos):**
  - `s01..s10` (`DEV`, `n = 10`): 5 high-chroma showcase scenes + 5 photorealistic stress scenes kept strictly separate from held-out reporting.
  - `r01..r14` (`TEST_DSLR`, `n = 14`, `13` full-color + monochrome `r12_laptop`) and `x015..x180` (`TEST_DSLR_EXT20`, `n = 20` full-color DSLR photos sourced from Lorem Picsum `https://picsum.photos/id/<ID>/1024/576`, excluding monochrome IDs `43, 58, 175`).
  - Exact SHA-256 digests of every source and derived file are recorded in `corpus_manifest.csv`. Because upstream web URLs can change over time, any downstream user regenerating media from new photographs should verify SHA-256 matches or treat absolute numbers as corpus-specific.
- **Derived Compressed Media (`corpus/jpeg_base/`, `corpus/jpeg_prog/`, `corpus/audit_extra/`):**
  - Deterministically generated from `corpus/raw/` using `benchmarks/repro/build_corpus.py`, `libjpeg-turbo 3.1.3` (`cjpeg`), `ffmpeg 7.1.1`, `Pillow 13.0.0`, and macOS `sips`.
- **Planar NV12 Video & Metal GPU Benchmarks (`AmbiL1` & `Metal TG-Priv`):**
  - Generated from `corpus/raw/` via `ffmpeg` (`tv_stream_1080p_120f.nv12`, `tv_stream_4k_16f.nv12`).
  - Timings for `AmbiL1`, `Metal TG-Priv`, `DRI=8` oracle scaling, and synthetic `SparseAC-DC` micro-accent torture tests were measured on the primary Apple M3 host and are explicitly marked **author-reported** where host-specific hardware (`Apple M3` GPU/NEON) or non-checked-in raw streams are required.

---

## 2. Exact Reproduction Commands

### A. Zero-Download Verification (Works Directly on a Fresh Clone)
```bash
# 1. Build core C99 library, Node N-API addon, run all fixture tests + ASan/UBSan
make clean all test asan node

# 2. Recalculate EVERY p-value, Holm-Bonferroni adjustment, effect size, CI, TOST test,
#    SyncDC seam count, progressive summary, and 4K competitor summary from checked-in raw data
python3 benchmarks/repro/analyze_stats.py

# 3. Regenerate exact STRESS table (seed 0xCAFEBABE, N=4000) & round-trip checks (< 1s, no corpus needed)
clang -O3 -std=c99 -Wall -Wextra benchmarks/repro/audit_colorspace.c -o build/audit_colorspace -lm
./build/audit_colorspace --stress-only --stress-json paper/data/colorspace_stress_summary.json

# 4. Run SyncDC seam & bit-exact audit on the checked-in fixtures
clang -O3 -std=c99 -Wall -Wextra -Iinclude -Isrc benchmarks/repro/audit_syncdc.c build/libfastpalette.a -o build/audit_syncdc -lm -lpthread
./build/audit_syncdc tests/fixtures/sample_*.jpg
```

### B. Reproduce the native C comparison

The [benchmark guide](../../benchmarks/README.md) explains how to recreate the original 15 inputs using one checked-in source image from fast_palette. The standalone command leaves the archived manifest intact.

### C. Full Corpus & 5-Ecosystem Competitor Regeneration
Prerequisites (macOS Homebrew example):
```bash
brew install jpeg-turbo libpng ffmpeg
python3 -m venv /tmp/fp_repro_venv
/tmp/fp_repro_venv/bin/pip install pillow modern-colorthief
mkdir -p /tmp/fp_repro_node && (cd /tmp/fp_repro_node && npm init -y && npm install sharp colorthief node-vibrant)
```
Then run:
```bash
# 1. Build derived SyncDC, Progressive, and 5-resolution benchmark variants + SHA-256 manifest
/tmp/fp_repro_venv/bin/python3 benchmarks/repro/build_corpus.py --corpus-root /path/to/corpus

# 2. Run full 202-file SyncDC seam audit -> paper/data/syncdc_seam_audit.csv
./build/audit_syncdc /path/to/corpus/jpeg_base/*.jpg /path/to/corpus/audit_extra/syncdc/*.jpg tests/fixtures/sample_*.jpg > paper/data/syncdc_seam_audit.csv

# 3. Run full 138-file multi-encoder Progressive JPEG audit -> paper/data/progressive_audit.csv
clang -O3 -std=c99 -Wall -Wextra -Iinclude -Isrc -I/opt/homebrew/opt/jpeg-turbo/include \
  benchmarks/repro/audit_progressive.c build/libfastpalette.a /opt/homebrew/opt/jpeg-turbo/lib/libjpeg.a \
  -o build/audit_progressive -lm -lpthread
./build/audit_progressive /path/to/corpus/audit_extra/prog/*.jpg tests/fixtures/sample_prog_*.jpg > paper/data/progressive_audit.csv

# 4. Run full 33-photo perceptual-space benchmark -> paper/data/colorspace_n33_per_image.csv
./build/audit_colorspace --corpus-root /path/to/corpus \
  --stress-json paper/data/colorspace_stress_summary.json \
  --csv-out paper/data/colorspace_n33_per_image.csv

# 5. Run complete 5-ecosystem competitor shootout -> paper/data/competitor_benchmarks_raw.json
/tmp/fp_repro_venv/bin/python3 benchmarks/repro/run_competitors.py \
  --bench-dir /path/to/corpus/audit_extra/bench_sizes \
  --node-path /tmp/fp_repro_node/node_modules

# 6. Regenerate statistical report & verification tables
python3 benchmarks/repro/analyze_stats.py
```
