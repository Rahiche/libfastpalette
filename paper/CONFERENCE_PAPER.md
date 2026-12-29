# Compressed-Domain Perceptual Color Extraction: Bit-Exact Parallel Non-Restart JPEG DC Decoding, Single-Pass Progressive Early Exit, and Cache-Resident Ambient Video Lighting

**Artifact Root:** `paper/` (accompanies [`libfastpalette`](../README.md))  
**Auditable Raw Data & Manifests:** [`paper/data/`](./data/) (`corpus_manifest.csv`, `CORPUS_PROVENANCE.md`, `stats_report.md`, `competitor_benchmarks_raw.json`, `syncdc_seam_audit.csv`, `progressive_audit.csv`, `colorspace_n33_per_image.csv`, `colorspace_stress_summary.json`, `sparse_ac_24_per_image.csv`)  
**Interactive Visual Demo:** [`https://rahiche.github.io/libfastpalette/`](https://rahiche.github.io/libfastpalette/) (local native server: `demos/tv_halo_studio/server.py`)  
**Primary Host & External Verification Fleet (10 Hardware Environments):** Primary analysis on Apple M3 (8 cores, macOS 26.3 `arm64`, Apple Clang 17.0.0 `-O3`, Swift 6.1.2, OpenJDK 24.0.1, Node.js v25.2.1, Python 3.14.3, `libjpeg-turbo 3.1.3`, `libpng 1.6.59`, `Pillow 13.0.0`, `sharp 0.35.6` / `libvips 8.18.8`, `colorthief 3.5.0`, `node-vibrant 4.0.4`). Externally verified on **4 cloud Linux VMs** (Intel Xeon Sapphire Rapids `c3-standard-8`, AMD EPYC Genoa `c3d-standard-8`, Google Axion Neoverse-V2 `c4a-standard-8`, Ampere Altra Neoverse-N1 `t2a-standard-2`; GCC 12/13, Clang 14/18, Valgrind) and **5 physical mobile devices** on Firebase Test Lab (**iPhone 16 Pro** A18 Pro, **iPhone SE 3** A15 Bionic, **Samsung Galaxy S24** Snapdragon 8 Gen 3, **Google Pixel 9 Pro** Tensor G4, **Samsung Galaxy A05s** Snapdragon 680). Raw external artifacts live in [`paper/data/cloud/`](./data/cloud/) and [`paper/data/mobile/`](./data/mobile/).

---

## Abstract

Dominant color extraction and palette quantization are widely treated as clustering problems, yet end-to-end latency and fidelity are governed instead by compressed-domain entropy decoding, memory-hierarchy layout, and the choice of Euclidean clustering metric. We present **`libfastpalette`**, a zero-dependency, zero-framebuffer **Compressed-Domain Perceptual Palette & Ambient Video Engine** in portable C99 built around five co-designed systems and empirical contributions, audited across checked-in raw per-image and per-run artifacts (`paper/data/`):

1. **Direct-L1 64 KiB Histogram Fusion & Bit-Exact Parallel `SyncDC-JPEG`:** Replacing the intermediate `842 KiB` 5-bit histogram (`FpHist`) and FP64 variance accumulators with direct entropy-to-`64 KiB` 4-bit L1 accumulation (`FpL1Hist`, 12× smaller) using persistent thread-local `64 KiB` bins and ARM NEON 4-way merge enables **bit-exact parallel decoding of non-restart (`DRI=0`) Baseline JPEGs**. Exploiting the unique shift-0 circular autocorrelation peak of periodic MCU component masks (`[Y,Y,Y,Y,C,C]` for 4:2:0, `[Y,Y,C,C]` for 4:2:2, `[Y,C,C]` for 4:4:4) over a `512 B` burn-in, `SyncDC-JPEG` is audited across **202 JPEGs** (`165` eligible `4:2:0`/`4:2:2`/`4:4:4` files across `cjpeg`, `cjpeg -optimize`, `Q30–Q95`, `ffmpeg MJPEG`, and Apple `sips`, plus `37` clean sequential fallbacks for grayscale, `DRI != 0`, and progressive streams): **`492 / 495` (`99.39%`) blind seam locks**, **`3 / 495` (`0.61%`) exact continuation fallbacks**, and **`202 / 202` (`100.0%`) bit-exact `memcmp == 0`** matches against sequential `T = 1` output. In matched-work C/C++ evaluation (`encoded_bytes → 16-color DIN99d palette`), 4K Baseline JPEG drops to **`2.015 ms`** (IQR `0.036 ms`, `6.604 ΔE₀₀`) — **`3.35×`** faster than `libjpeg-turbo 3.1.3 1/8 DCT` (`6.757 ms`, `6.606 ΔE₀₀`) and **`14.9×`** faster than full `libjpeg-turbo 1/1` (`30.078 ms`, `6.596 ΔE₀₀`).
2. **Precondition-Gated Single-Pass Progressive JPEG `Al <= 1` Early Exit:** When a `SOF2` progressive JPEG opens with an interleaved all-component DC scan (`Ss=0, Se=0, Ah=0, Al<=1, ns==num_comps`, `width>=256 || height>=256`, without `FP_FLAG_FORCE_FULL_DECODE`), decoding Scan 0 directly into `FpL1Hist` with zero `dc_grid` allocation and `al_bias = 0` skips **`88.2%–92.3%`** of file bytes on qualifying layouts (`100%` of default `cjpeg`, `cjpeg -optimize`, `Pillow 13`, `4:4:4`, grayscale, and custom interleaved `Al=0` files), while non-interleaved (`ns=1`) and `Al=2` scripts automatically fall back to exact multi-scan `dc_grid` decoding (`100%` fallback, `~25.8%` bytes skipped). Across **138 multi-encoder progressive JPEGs** (9 variants), default `Q85 4:2:0` (`cjpeg`/`Pillow`) achieves **`~24.8×–25.1×`** speedup over `libjpeg-turbo 1/8` at `+0.0387 ΔE₀₀` vs. exact `Al=0` DC (`+0.1266 ΔE₀₀` vs. full `1/1` IDCT), while at `Q50` the larger DC quantization step increases the `Al=1` truncation shift to `+0.3265 ΔE₀₀` vs. `Al=0` DC (`+0.4427 ΔE₀₀` vs. full `1/1` IDCT). On 4K `Q85` Progressive JPEG, latency drops to **`1.518 ms`** (IQR `0.016 ms`, `6.671 ΔE₀₀`) — **`21.4×`** faster than `libjpeg-turbo 1/8` (`32.498 ms`, `6.643 ΔE₀₀`) and **`37.0×`** faster than `libjpeg-turbo 1/1` (`56.219 ms`, `6.598 ΔE₀₀`).
3. **Empirical Perceptual-Space Pipeline Evaluation (`DIN99d`):** Evaluating established **`DIN99d` (Cui et al., 2002)** against `CIELAB`, `Oklab`, `JzAzBz@203`, `CAM16-UCS`, and three `Oklab` ablations across **33 unseen full-color real DSLR photographs** under **three independent distortion metrics** (`CIEDE2000`, `CAM16-UCS`, `Oklab`) with exact dynamic-programming Wilcoxon tests, Holm–Bonferroni correction, effect sizes, bootstrap CIs, and TOST equivalence checks shows a clear metric-qualified Pareto advantage: `DIN99d` (`28.49 ns/color`) achieves the lowest `CIEDE2000` RMSE at all tested `K ∈ {8, 16, 64, 128}` (significant vs. `CIELAB` at `K ≥ 16`, `holm_p ≤ 3.41×10⁻⁵`, and vs. `Oklab`, `JzAzBz@203`, `CAM16-UCS` at all `K`) and the lowest `CAM16-UCS` RMSE among all non-CAM16 spaces, whereas `CAM16-UCS` achieves the lowest `CAM16-UCS` RMSE and `Oklab` achieves the lowest `Oklab` RMSE. Inside our `64 KiB` L1 lattice, `l1_din99d` reduces `l1_ok`'s `CIEDE2000` RMSE by **`−0.5670` (`K=8`)** and **`−0.4373` (`K=16`)** (`holm_p ≤ 7.86×10⁻⁷`), with no significant difference detected vs. an `847 KiB` 5-bit `CIELAB` lattice at `K = 16` (`+0.0145 ΔE₀₀`, `holm_p = 0.363`, TOST-equivalent within `±0.05 ΔE₀₀` at `p_TOST = 0.0232`).
4. **`SparseAC-DC` (Zero-Double-Count Selective Micro-Accent IDCT):** An opt-in L1 min-heap retains high chroma-AC-energy MCUs during Baseline DC scanning (`num_comps == 3, DRI == 0`), subtracts each selected MCU's DC block weight exactly (`weight_exact = 1` across all 24 full-frame scenes), and emits full 8×8 IDCT pixels. On held-out full-frame DSLR photos (`n = 14`, `589,824 px`), `cap = 32` shows no significant difference detected vs. `cap = 0` (`+0.0030 ΔE₀₀`, 95% CI `[-0.0112, +0.0202]`, `exact p = 0.6848`, TOST-equivalent within `±0.05 ΔE₀₀` at `p_TOST = 4.27×10⁻⁴`), while recovering synthetic 3×3 cyan accents by `8.9×–34.7×` *(author-reported synthetic torture tests)*.
5. **Division-Free NEON `AmbiL1` + Automatic Cinema Letterbox Detection *(author-reported host video benchmarks)*:** For 120 Hz ambient TV lighting directly from planar `NV12` frames, precomputed zone edges and ARM NEON accumulation achieve `88.42 µs/frame` (`11,310 FPS`) at 1080p and `220.69 µs/frame` (`4,531 FPS`) at 4K (`1.453 ΔE₀₀` vs. `4.854 ΔE₀₀` for linear-RGB averaging), with a `0.60 µs/frame` 16-tap luma probe for automatic 2.39:1 letterbox and 4:3 pillarbox detection.

In an auditable **5-ecosystem shootout** (`256px → 4K`, raw timing samples + dispersion + `CIEDE2000` RMSE in `paper/data/competitor_benchmarks_raw.json`), separating **matched-work C/C++** comparisons from **end-to-end product-pipeline** comparisons (Swift, Python, Node.js, Java 24), `libfastpalette` outperforms the fastest rival in every ecosystem on 4K JPEG by **`2.71×–16.5×`** (Baseline) and **`7.72×–158.6×`** (Progressive), while achieving lower `CIEDE2000` RMSE (`6.60–6.67 ΔE₀₀`) than every product-pipeline rival (`7.21–20.54 ΔE₀₀`). External cross-architecture verification across **4 cloud Linux servers** (Intel Sapphire Rapids, AMD EPYC Genoa, Google Axion Neoverse-V2, Ampere Altra; GCC & Clang, Valgrind `0` leaks) and **5 physical smartphones** (iPhone 16 Pro, iPhone SE 3, Galaxy S24, Pixel 9 Pro, Galaxy A05s) confirms **`100%` bit-exact cross-device palette determinism**, **`16.5×–20.0×`** matched-work 4K Progressive JPEG speedups on cloud CPUs (`1.58×–1.79×` vs. Linux `libpng`), **`5.87×–6.80×`** speedups vs. Apple `ImageIO` on physical iPhones (`21.4×–27.3×` vs. Metal `CIKMeans`), and **`17.3×–21.9×`** speedups vs. official subsampled `androidx.palette:1.0.0` on physical Android phones (`1.62×–3.07×` on 4K Baseline JPEG, at `−0.74` to `−1.35 ΔE₀₀` lower RMSE), while surfacing and fixing two real portability/scheduling bugs (32-bit ARMv7 NEON guards and low-core/`big.LITTLE` SyncDC spin-wait contention).

---

## 1. Introduction

Modern UI, gallery, web backend, and ambient-lighting frameworks spend tens to hundreds of milliseconds on work irrelevant to a 5–128 color palette: decoding millions of high-frequency AC DCT coefficients, allocating multi-megabyte RGBA framebuffers, issuing GPU-to-CPU pixel readbacks, and clustering in Euclidean spaces poorly aligned with perceptual difference metrics.

Rather than bundling neural models or claiming a new color space, we co-design the **compressed-domain entropy decoder**, **L1-cache-resident 64 KiB histogram**, **perceptual Euclidean coordinate chart (evaluating established `DIN99d` inside this pipeline)**, and **direct YUV video zone extractor (`AmbiL1`)** in one zero-dependency C99 library (`~140 KB` shared object, `0` leaks, clean under ASan+UBSan).

---

## 2. Auditability, Corpus Provenance & Statistical Protocol

### 2.1 Auditable Artifact Map

Every primary table and statistical claim in this paper maps directly to checked-in raw per-image/per-run data and deterministic scripts:

| Claim / Section | Raw Data File (Checked In) | Generator / Audit Driver | Scope & Reproducibility Status |
|---|---|---|---|
| Input inventory (`475` files) | [`paper/data/corpus_manifest.csv`](./data/corpus_manifest.csv), [`CORPUS_PROVENANCE.md`](./data/CORPUS_PROVENANCE.md) | `benchmarks/repro/build_corpus.py` | **Fully auditable** (filenames, dimensions, subsampling, DRI, SHA-256, provenance; 9 core test fixtures checked into `tests/fixtures/`) |
| Perceptual-space clustering (`n = 33`, 1,584 rows) | [`paper/data/colorspace_n33_per_image.csv`](./data/colorspace_n33_per_image.csv) | `benchmarks/repro/analyze_stats.py` | **Fully recalculable** from checked-in per-image paired CSV |
| Pairwise `STRESS` & `ns/color` (`8` spaces) | [`paper/data/colorspace_stress_summary.json`](./data/colorspace_stress_summary.json) | `benchmarks/repro/audit_colorspace.c` | **Fully reproducible** (zero external images; fixed LCG seeds `0xCAFEBABE` / `0xDEADBEEF`) |
| `SyncDC-JPEG` seam audit (`202` files, `495` seams) | [`paper/data/syncdc_seam_audit.csv`](./data/syncdc_seam_audit.csv) | `benchmarks/repro/audit_syncdc.c` | **Fully auditable** per-file & per-cut diagnostics; checked-in fixtures verified by `make test` |
| Multi-encoder Progressive audit (`138` files, 9 variants) | [`paper/data/progressive_audit.csv`](./data/progressive_audit.csv) | `benchmarks/repro/audit_progressive.c` | **Fully auditable** per-image bytes skipped, fallback, speed, and dual-reference `ΔE₀₀` |
| `SparseAC-DC` natural-photo regression (`24` scenes, `st = 1`) | [`paper/data/sparse_ac_24_per_image.csv`](./data/sparse_ac_24_per_image.csv) | `benchmarks/repro/analyze_stats.py` | **Fully recalculable** from checked-in full-frame (`589,824 px`) paired CSV |
| 5-Ecosystem Competitor Shootout (`256px → 4K`) | [`paper/data/competitor_benchmarks_raw.json`](./data/competitor_benchmarks_raw.json) | `benchmarks/repro/run_competitors.py` + `bench_{c,swift,node,java}_rivals` | **Fully reproducible** with raw per-run timings, dispersion, versions, and `CIEDE2000` RMSE |
| External Cloud Linux Matrix (4 VMs, GCC+Clang, Valgrind) | [`paper/data/cloud/`](./data/cloud/) (`intel_c3`, `amd_c3d`, `axion_c4a`, `altra_t2a`) | `benchmarks/repro/run_gce_vm.sh` | **Externally verified** on GCE (`x86_64` & `aarch64`, Ubuntu 24.04 & Debian 12, 36 raw artifacts) |
| Physical Mobile Verification (2 iPhones + 3 Android phones) | [`paper/data/mobile/`](./data/mobile/) (`ios_*.json`, `android_*.json`) | `benchmarks/mobile/{ios,android}/` | **Externally verified** on real Firebase Test Lab hardware (XCTest + AndroidX `palette:1.0.0`, full `CIEDE2000` scored) |
| All p-values, CIs, effect sizes, TOST tests | [`paper/data/stats_report.md`](./data/stats_report.md), [`stats_report.json`](./data/stats_report.json) | `make stats` (`benchmarks/repro/analyze_stats.py`) | **Fully recalculable** in ~12 s using pure Python standard library |
| `AmbiL1` NV12 streams, Metal `TG-Priv`, `DRI=8` oracle, batch scaling, synthetic 3×3 micro-accent tests | Reported in §3.2, §4, §6.1, §6.2 | Host-local media & Metal harnesses | **Author-reported** on the documented Apple M3 host (external video/Metal fixtures are not checked into git due to size/OS specificity; functional `AmbiL1` unit tests run in `make test`) |

### 2.2 Evaluation Splits, Metrics & Hypothesis-Testing Protocol

- **Development vs. Held-Out Splits:** `s01..s10` (`n = 10` development/showcase scenes) are kept strictly separate from held-out evaluation sets: `n = 14` held-out real DSLR photos (`r01..r14`) for `SparseAC-DC`, and **`n = 33` unseen full-color real DSLR photos** (`13` color photos from `r01..r14` excluding monochrome `r12_laptop` + `20` unseen full-color DSLR photos `x015..x180`, excluding monochrome IDs `43, 58, 175`; `max_chroma ∈ [32, 242]`) for the perceptual-space study.
- **Zero DCT-Edge Aliasing:** `SparseAC-DC` evaluates all `589,824` pixels (`st = 1`) per `1024×576` image. The `n = 33` perceptual-space benchmark uses coprime dense stride `st = 19` (`gcd(1024, 19) = 1`, `31,044 px/image`, uniform across `x mod 8 ∈ {0..7}`), verified within `±0.0042 ΔE₀₀` of full-frame `589,824 px`. Competitor palette fidelity (`eval_palette_quality.c`) evaluates full `1/1` decoded reference pixels (`libjpeg-turbo 1/1` or `libpng 1/1`) at coprime stride (`st = 97` for `≥ 1080p`, `st = 19` for `≤ 1024px`).
- **Exact Hypothesis Testing & Equivalence Protocol (`benchmarks/repro/analyze_stats.py`):**
  - **Null hypothesis (`H0`):** `median(metric(A) − metric(B)) = 0` across paired per-image measurements.
  - **Test & direction:** Two-sided **exact dynamic-programming Wilcoxon signed-rank test** (zero normal approximation; exact tail enumeration over `2^n` sign assignments).
  - **Correction families:** Holm–Bonferroni family-wise error rate (FWER) adjustment applied strictly per family: `m = 24` per metric for 5-bit `DIN99d` vs. 6 baselines × 4 `K` values; `m = 16` for 4-bit `l1_din99d` vs. 4 baselines × 4 `K` values; `m = 2` per split for `SparseAC-DC` (`cap=32, 64` vs. `cap=0`).
  - **Effect sizes & uncertainty:** Mean difference, Hodges–Lehmann pseudomedian (`HL`), rank-biserial correlation (`r_rb`), and 10,000-resample 95% percentile bootstrap CIs (deterministic seed `20260401`).
  - **Non-significance vs. equivalence:** A nonsignificant Wilcoxon test (`p ≥ 0.05`) is reported strictly as *"no significant difference detected"* — never as proof of equivalence. Where practical equivalence is claimed, we report explicit **Two One-Sided Tests (TOST)** using exact one-sided Wilcoxon signed-rank tests against pre-specified margins `ε ∈ {±0.05, ±0.10} ΔE₀₀` (`p_TOST = max(p_lower, p_upper) < 0.05`).
- **Scale Interpretation of `ΔE₀₀` RMSE vs. Human JND:** Throughout this paper, palette quality is measured by **whole-image nearest-centroid `CIEDE2000` RMSE** (`ε = 216/24389, κ = 841/108`, verified `< 4×10⁻⁵` against Sharma–Wu–Dalal 2005 reference pairs). Because whole-image RMSE aggregates pixel-to-palette quantization distortion across complex natural scenes—whereas a classical human just-noticeable difference (JND `≈ 1.0 ΔE₀₀`) is defined psychophysically on adjacent uniform color patches under controlled viewing conditions—references to `1.0 ΔE₀₀` serve solely as a **conventional magnitude scale**, not as a claim of psychophysical invisibility on every image region.
- **Memory & Safety Verification:** `-Wall -Wextra` clean, `-fsanitize=address,undefined -fno-sanitize-recover=all` clean across all 9 required fixtures in `tests/test_core.c`, `leaks --atExit` reports `0 leaks for 0 total leaked bytes`, and freestanding `-DFP_NO_PTHREADS=1` compiles and passes all tests.

---

## 3. Direct-L1 Fusion, `SyncDC-JPEG`, and Progressive Early Exit

### 3.1 Direct-L1 64 KiB Histogram Fusion (`FpL1Hist`)

Conventional quantizers accumulate into a 5-bit `32³` histogram (`842 KiB`, overflowing L1 and thrashing L2) with per-bin FP64 variance accumulators (`m2`), then collapse to a 4-bit lattice before clustering. In `libfastpalette`, both the JPEG DC decoders and the NEON PNG row unfilterer emit pixels directly into a **`64 KiB` 4-bit L1 AoS structure (`FpL1Hist`: `4,096 × 16 B` `{uint32_t w, r, g, b}`)** — **`12×` smaller** than `FpHist` with zero FP64 arithmetic during pixel ingestion. When `FP_FLAG_SPARSE_AC` or `FP_SPACE_WU_5BIT` is requested, dispatch routes cleanly to the 5-bit `FpHist` path.

### 3.2 `SyncDC-JPEG`: Bit-Exact Parallel Non-Restart Baseline JPEG Decoding

Canonical Huffman decoding of a `DRI = 0` Baseline JPEG starting from an interior byte offset resynchronizes rapidly when initialized at the true MCU component phase (`36.8% ≤ 16 B`, `70.5% ≤ 64 B`, `91.8% ≤ 256 B`, mean `61.9 B` across 342 cuts *(author-reported sync-distance sweep)*). Because natural images concentrate higher AC energy in luma (`Y`) than chroma (`Cb, Cr`), and the circular autocorrelation of the periodic component mask (`[Y,Y,Y,Y,C,C]` for `4:2:0`, `[Y,Y,C,C]` for `4:2:2`, `[Y,C,C]` for `4:4:4`) has a **strictly unique peak at shift 0**, scoring candidate phases over a `512 B` burn-in via AC bit-budget and symbol contrast (`1.5*(mean_Y_bits − mean_C_bits) + 0.8*(mean_Y_syms − mean_C_syms) − 0.12*mean_|dDC|`, with `|dDC| ≤ 2047` guard) identifies the correct phase without restart markers.

Inside an idle-safe `pthread_cond_wait` worker pool (`0%` idle CPU), a **2-phase atomic barrier** fuses parallel entropy decoding with parallel YCbCr→RGB conversion and thread-local `64 KiB` `FpL1Hist` emission (`4 × 64 KiB` persistent pool buffers), followed by an **ARM NEON `vaddq_u32` 4-way bin merge**. Whenever slice `k − 1`'s exact bitstream trajectory fails to land on one of slice `k`'s head checkpoints (e.g., an anomalous local entropy texture or short high-Q tail slice), slice `k − 1` runs an **exact continuation fallback** across cut `k` to preserve bit-exactness unconditionally.

**Reproducible Multi-Encoder Seam Audit (`benchmarks/repro/audit_syncdc.c` → [`paper/data/syncdc_seam_audit.csv`](./data/syncdc_seam_audit.csv)):**

We audited **202 JPEG files** (`165` SyncDC-eligible non-restart 3-component Baseline JPEGs across `cjpeg Q30–Q95`, `cjpeg -optimize`, `ffmpeg MJPEG`, and macOS `sips`, plus `37` non-eligible files testing clean sequential fallback) at `T = 4` (`BURN_B = 512 B`):

| Subset / Category | Files Audited | Eligible SyncDC | Interior Seams | Blind Locks | Exact Continuation Fallbacks | Bit-exact palette (L1 checked on eligible files) |
|---|---:|---:|---:|---:|---:|---:|
| Baseline `4:2:0` (`P=6`, `DRI=0`) | 109 | 109 | 327 | 325 (`99.39%`) | 2 (`0.61%`) | **109 / 109 (`100.0%`)** |
| Baseline `4:2:2` (`P=4`, `DRI=0`) | 25 | 25 | 75 | 74 (`98.67%`) | 1 (`1.33%`) | **25 / 25 (`100.0%`)** |
| Baseline `4:4:4` (`P=3`, `DRI=0`) | 31 | 31 | 93 | 93 (`100.00%`) | 0 (`0.00%`) | **31 / 31 (`100.0%`)** |
| *Alt-Encoder & Extreme-Q Subset* (`-opt`, `Q30/95`, `ffmpeg`, `sips`)* | *30* | *24* | *72* | *71 (`98.61%`)* | *1 (`1.39%`)* | ***30 / 30 (`100.0%`)*** |
| Grayscale (`1`-comp, fallback) | 15 | 0 | 0 | — (sequential) | — | **15 / 15 (`100.0%`)** |
| Restart-Marker (`DRI != 0`, fallback) | 16 | 0 | 0 | — (sequential) | — | **16 / 16 (`100.0%`)** |
| Progressive (`SOF2`, fallback) | 6 | 0 | 0 | — (sequential) | — | **6 / 6 (`100.0%`)** |
| **Total Audited Corpus** | **202** | **165** | **495** | **492 (`99.39%`)** | **3 (`0.61%`)** | **202 / 202 (`100.0%`)** |

*\*Alt-encoder subset rows are included in the per-subsampling totals above. The 3 continuation fallbacks occurred on `s08_sportscar_q90_420.jpg` (cut 3), `r01_forest_q90_422.jpg` (cut 3), and `r04_mountains_ffmpeg_mjpeg_420.jpg` (cut 3); all 3 rejoined cleanly and produced bit-exact L1 histograms and palettes (`memcmp == 0`).*

The histogram comparison covers the 165 eligible files. All 202 public API calls returned matching palettes, including 37 serial fallbacks.

**Scaling & Latency vs. Batch Trade-Off:**
- On 4K Baseline JPEG (`3840×2160`, `757,124 B`, SHA-256 `576ad032...`), `SyncDC T = 4` runs in **`2.015 ms`** (IQR `0.036 ms`) vs. `4.119 ms` (`T = 1`), `6.757 ms` for matched-work `libjpeg-turbo 3.1.3 1/8 DCT` (**`3.35×`**), and `30.078 ms` for full `libjpeg-turbo 1/1` (**`14.9×`**). On 1080p Baseline JPEG (`288,390 B`), `SyncDC T = 4` runs in **`0.696 ms`** (IQR `0.025 ms`) vs. `2.166 ms` (`3.11×`) and `7.562 ms` (`10.9×`).
- Against a paired balanced-4T `DRI = 8` restart-marker oracle (`17` segments `4/4/4/5`), `SyncDC-JPEG T = 4` runs within `+0.356 ms` (`+13.7%`) *(author-reported)*.
- **Throughput Caveat:** Decoding 16 independent 4K JPEGs across separate `libjpeg-turbo 1/8` workers achieves `1.84 ms/img` (`4T`) and `1.35 ms/img` (`8T`) *(author-reported)*. `SyncDC-JPEG` targets **single-image interactive tail latency**; offline batch indexing should parallelize across files with `T = 1` decoders.

### 3.3 Precondition-Gated Single-Pass Progressive JPEG `Al <= 1` Early Exit

**Exact Implemented Preconditions (`src/fp_jpeg.c`, lines 1463–1474):**  
The single-pass zero-`dc_grid` fast path (`decode_progressive_dc_direct`) executes **if and only if** all of the following hold on the first `SOS` marker of a `SOF2` progressive JPEG:
1. `d->is_progressive == 1` (`SOF2`) and `used_grid == 0` (first scan);
2. `!(flags & FP_FLAG_FORCE_FULL_DECODE)` and `(d->width >= 256 || d->height >= 256)` (otherwise `SOF2` returns `FP_ERR_UNSUPPORTED_FMT`);
3. `Ss == 0 && Se == 0 && Ah == 0 && Al <= 1` (DC-only first pass with at most 1-bit point transform);
4. `ns == d->num_comps` (all image components interleaved in Scan 0).

Within `decode_progressive_dc_direct`, a further direct-L1 `4:2:0` YCbCr fast loop runs when `l1 != NULL && num_comps == 3 && !is_rgb_ids && adobe_transform != 0 && H = [2,1,1], V = [2,1,1]`; other qualifying layouts (such as `4:4:4` or grayscale) execute the general single-pass Scan-0 loop with `al_bias = 0` (preserving exact `Cb = Cr = 0` grayscale neutrality). Any progressive scan script violating conditions (3) or (4) — such as non-interleaved per-component DC scans (`ns = 1`) or `Al ≥ 2` point transforms — **automatically falls back to the multi-scan `dc_grid` path**, accumulating DC refinement scans until every component reaches `Al == 0` and skipping remaining AC scans once DC is exact.

**Important Distinction — Measured Corpus Behavior vs. General Format Behavior:**  
JPEG (`ISO/IEC 10918-1`) permits arbitrary progressive scan scripts; the `Al <= 1` fast path is **not** a universal guarantee over all valid progressive bitstreams, nor is the fraction of skipped bytes fixed. Rather, it targets the default progressive scan script emitted by `libjpeg`, `libjpeg-turbo`, `MozJPEG`, and `Pillow` (interleaved Scan 0 with `Ss=0, Se=0, Ah=0, Al=1`).

**Multi-Encoder Progressive JPEG Audit (`benchmarks/repro/audit_progressive.c` → [`paper/data/progressive_audit.csv`](./data/progressive_audit.csv), `n = 138` files across 9 variants × 15 real photos + 3 checked-in fixtures):**

Each file is evaluated against **two explicitly defined references** using the identical `DIN99d` `K = 16` quantizer on full `1/1` decoded pixels (`eval_palette_quality` / `libjpeg-turbo 1/1`):
- **`Al=0` DC Reference:** exact `Al == 0` DC-only decode (equivalent to full `dc_grid` refinement).
- **Full `1/1` IDCT Reference:** full `libjpeg-turbo 3.1.3` `1/1` IDCT decode fed into the identical `DIN99d` `K = 16` quantizer.

| Variant (`n = 15` photos each) | Fast-Path Share | `dc_grid` Fallback | Mean Bytes Skipped | `fp_ms` | `turbo 1/8 ms` (`Speedup`) | `ΔE₀₀ vs Al=0 DC` (95% Boot CI) | `ΔE₀₀ vs Full 1/1 IDCT` (95% Boot CI) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `cjpeg_def_al1` (`Q85 4:2:0`) | **100.0%** | 0.0% | 90.48% | 0.269 | 6.671 (**`24.8×`**) | `+0.0387` `[-0.0160, +0.1010]` | `+0.1266` `[+0.0308, +0.2294]` |
| `cjpeg_opt_al1` (`-opt Q85 4:2:0`) | **100.0%** | 0.0% | 90.48% | 0.267 | 6.701 (**`25.1×`**) | `+0.0387` `[-0.0160, +0.1010]` | `+0.1266` `[+0.0308, +0.2294]` |
| `pillow_prog_q85` (`Pillow 13`) | **100.0%** | 0.0% | 90.48% | 0.268 | 6.659 (**`24.8×`**) | `+0.0387` `[-0.0160, +0.1010]` | `+0.1266` `[+0.0308, +0.2294]` |
| `cjpeg_444_al1` (`Q85 4:4:4`) | **100.0%** | 0.0% | 88.18% | 0.623 | 9.008 (**`14.5×`**) | `+0.0212` `[-0.0275, +0.0634]` | `+0.1062` `[+0.0239, +0.1947]` |
| `cjpeg_gray_al1` (`Q85 gray`) | **100.0%** | 0.0% | 92.34% | 0.343 | 5.838 (**`17.0×`**) | `+0.0041` `[-0.0116, +0.0218]` | `+0.0116` `[-0.0327, +0.0634]` |
| `cjpeg_scans_al0` (custom `Al=0`) | **100.0%** | 0.0% | 88.51% | 0.270 | 6.590 (**`24.4×`**) | `−0.0001` `[-0.0474, +0.0454]` | `+0.0877` `[+0.0043, +0.1762]` |
| `cjpeg_q50_al1` (`Q50 4:2:0`) | **100.0%** | 0.0% | 89.16% | 0.263 | 5.091 (**`19.4×`**) | **`+0.3265`** `[+0.2219, +0.4557]` | **`+0.4427`** `[+0.2953, +0.5931]` |
| `cjpeg_noninterleaved` (`ns=1`) | 0.0% | **100.0%** | 25.87% | 0.526 | 6.756 (**`12.8×`**) | `−0.0001` `[-0.0474, +0.0454]` | `+0.0877` `[+0.0043, +0.1762]` |
| `cjpeg_scans_al2` (`Al=2`) | 0.0% | **100.0%** | 25.67% | 0.742 | 6.822 (**`9.2×`**) | `−0.0001` `[-0.0474, +0.0454]` | `+0.0877` `[+0.0043, +0.1762]` |

**Key Audit Findings:**
1. On default `Q85` progressive scripts (`cjpeg`, `cjpeg -optimize`, `Pillow 13`), `100%` of files qualify, `90.48%` of bytes are skipped, and mean distortion vs. exact `Al = 0` DC is `+0.0387 ΔE₀₀` (`+0.1266 ΔE₀₀` vs. full `1/1` IDCT), with `+0.0041 ΔE₀₀` on grayscale (`al_bias = 0`).
2. **Quality-Factor Sensitivity (`Q50` Caveat):** At `Q50`, the coarser DC quantization step `q0` magnifies 1-bit `Al = 1` truncation, increasing the shift to `+0.3265 ΔE₀₀` vs. `Al = 0` DC (`+0.4427 ΔE₀₀` vs. full `1/1` IDCT). Applications requiring exact `Al = 0` DC on low-quality (`Q ≤ 50`) progressive images should be aware of this quantization-step amplification.
3. **Graceful Fallback:** Non-interleaved (`ns = 1`) and `Al = 2` scripts cleanly fall back (`100%`) to `dc_grid`, still skipping `~25.7%–25.9%` of trailing AC scans (`9.2×–12.8×` vs. `libjpeg-turbo 1/8`) with zero `Al` truncation error (`−0.0001 ΔE₀₀` vs. `Al = 0` DC).

---

## 4. `SparseAC-DC`: Zero-Double-Count Selective IDCT

Pure DC-only decoding averages out small, high-saturation visual accents. Opt-in `SparseAC-DC` (`FP_FLAG_SPARSE_AC`, active for 3-component `DRI = 0` Baseline JPEGs via the 5-bit `FpHist` sink) tracks approximate Huffman-consumed chroma (`Cb`/`Cr`) AC bit lengths during DC scanning, retains up to `cap` highest-energy MCUs (`ac_chroma ≥ 24 bits`) in a zero-`malloc` L1 min-heap (`HEAP_MAX = 128`), **subtracts** each selected MCU's previously emitted JFIF DC block weight (`bw × bh` for clipped edges), and emits full 8×8 IDCT pixels at weight `1`. Exact area conservation (`sampled_pixels == width × height`, `weight_exact = 1`) holds on **24 / 24** full-frame natural scenes ([`paper/data/sparse_ac_24_per_image.csv`](./data/sparse_ac_24_per_image.csv)) and all color baseline fixtures in `make test`.

**Auditable Full-Frame (`589,824 px`, `st = 1`) Natural-Photo Regression Check (`Q75 4:2:0`, `K = 16`, recalculated by `make stats`):**

| Split | Comparison | `n` | Mean `ΔE₀₀` | `HL` | 95% Boot CI | `r_rb` | Exact `p` | Holm `p` (`m=2`) | TOST `±0.05` `p` | TOST `±0.10` `p` |
|---|---|---:|---:|---:|---|---:|---:|---:|---:|---:|
| `test` (held-out DSLR) | `cap=32` vs `cap=0` | 14 | `+0.0030` | `+0.0011` | `[-0.0112, +0.0202]` | `+0.143` | `0.6848` | `1.0000` | **`4.27×10⁻⁴`** | **`6.10×10⁻⁵`** |
| `test` (held-out DSLR) | `cap=64` vs `cap=0` | 14 | `+0.0024` | `−0.0000` | `[-0.0111, +0.0198]` | `−0.011` | `1.0000` | `1.0000` | **`8.54×10⁻⁴`** | **`6.10×10⁻⁵`** |
| `dev` (`s01..s10`) | `cap=32` vs `cap=0` | 10 | `−0.0340` | `−0.0093` | `[-0.1467, +0.0683]` | `−0.156` | `0.7344` | `1.0000` | `0.2158` | `0.1611` |
| `dev` (`s01..s10`) | `cap=64` vs `cap=0` | 10 | `−0.0213` | `+0.0009` | `[-0.1388, +0.0685]` | `+0.054` | `0.9219` | `1.0000` | `0.1377` | `0.0420` |

- On held-out real DSLR photography (`n = 14`), **no significant difference is detected** between `cap = 32` and `cap = 0` (`exact p = 0.6848`, worst single-image delta `+0.0931 ΔE₀₀`, mean latency `+0.082 ms`: `1.105 → 1.187 ms`), **and exact TOST equivalence is established within `±0.05 ΔE₀₀` (`p_TOST = 4.27×10⁻⁴`)**.
- **Synthetic Micro-Accent Torture Tests (`512×512`, `K = 16`, author-reported):** On a 3×3 cyan neon dot (`#00F5FF`), error drops `67.40 → 2.30 ΔE₀₀` (`cap=32`) and `67.40 → 1.94 ΔE₀₀` (`34.7×`, `cap=64`) on `4:4:4`, and `72.86 → 8.22 ΔE₀₀` (`8.9×`, `cap=32`) on `4:2:0`, at `+0.031–0.117 ms` overhead on 4K inputs.

---

## 5. Perceptual-Space Pipeline Evaluation: `DIN99d` in Oblique-PCA Quantization

### 5.1 Framing the Contribution & Clustering Protocol

**Scope of Contribution:** `DIN99d` (Cui et al., *Color Res. Appl.* 2002) is an established perceptual color space, not a new space introduced by this work. Our contribution is an **empirical and systems-pipeline evaluation** showing that embedding `DIN99d` inside a deterministic `64 KiB` L1 oblique-PCA + Jancey `k`-means quantizer yields strong, metric-qualified improvements over popular modern defaults (`Oklab`, `CIELAB`, `JzAzBz@203`, `CAM16-UCS`) at low per-bin cost (`28.49 ns/color`).

**Exact Clustering Settings (`src/fp_oklab_pca.c` & `benchmarks/repro/audit_colorspace.c`):**
- **Color-space round-trip verification:** Every evaluated space satisfies `max_rgb_roundtrip_err = 0` across all 4,096 grid points (`0, 17, ..., 255`³).
- **Initialization:** Deterministic top-down weighted oblique PCA variance splitting — repeatedly splitting the highest weighted-variance cluster along its principal eigenvector estimated via **6 power iterations** initialized deterministically from `[1.0, 0.37, 0.19]` (zero random restarts).
- **Refinement & Stopping Rule:** Fixed-iteration Jancey `k`-means with over-relaxation `α = 1.25` for iterations `0 .. iters − 2` and final iteration snapped to `α = 1.0` (`iters = 3` for 4-bit L1 `≤ 4,096` bins; `iters = 8` for 5-bit `≤ 32,768` bins).
- **Ablations Evaluated:** Published baselines (`CIELAB` D65, `Oklab`, `DIN99d`, `JzAzBz@203`, `CAM16-UCS` `La=16, Yb=20`) plus three `Oklab` ablations (`Oklab-wL`: `L' = 0.65·L`; `Oklab-asinh`: 4-param `$C^\infty$` bijection `wL=0.481, kL=0.471, l0=0.577, kC=14.43` fitted on seed `0xDEADBEEF` Local `STRESS` with zero images; `Oklab-CE`: 5-param `log1p` map).

### 5.2 Pairwise `STRESS` (What It Measures & What It Does Not) and 33-Photo Multi-Metric Results

Pairwise `STRESS` (`benchmarks/repro/audit_colorspace.c` → [`paper/data/colorspace_stress_summary.json`](./data/colorspace_stress_summary.json), deterministic LCG seed `0xCAFEBABE`, 4,000 local `[0.5, 5.0] ΔE₀₀` pairs and 4,000 global pairs) measures **how linearly proportional Euclidean distances in a coordinate chart are to `CIEDE2000` across sampled color pairs**. Lower `STRESS` is a useful diagnostic for Euclidean `k`-means compatibility with `CIEDE2000`, **but `STRESS` alone does not establish palette quality, cluster-boundary optimality, adaptation to non-D65 viewing surrounds, or human aesthetic preference**. We therefore evaluate downstream clustering directly on **33 unseen full-color DSLR photos** ([`paper/data/colorspace_n33_per_image.csv`](./data/colorspace_n33_per_image.csv)) across **three distinct distortion metrics** (`CIEDE2000` RMSE, `CAM16-UCS` RMSE, and `Oklab` RMSE):

| Space (5-bit, `iters=8`) | Local `STRESS` | Global `STRESS` | Median `ns/color` (IQR) | `K=8` (`ΔE₀₀` / `CAM16` / `Ok`) | `K=16` (`ΔE₀₀` / `CAM16` / `Ok`) | `K=64` (`ΔE₀₀` / `CAM16` / `Ok`) | `K=128` (`ΔE₀₀` / `CAM16` / `Ok`) |
|---|---:|---:|---:|---:|---:|---:|---:|
| **`DIN99d` (Cui 2002)** | **12.14** | **13.75** | 28.49 (0.32) | **5.5158** / 14.15 / 0.03917 | **4.0230** / 10.58 / 0.02714 | **2.5092** / 6.82 / 0.01483 | **2.0335** / 5.63 / 0.01169 |
| `Oklab-asinh` (`C∞`, 4p) | 15.60 | 14.57 | 40.56 (1.06) | 5.5859 / 14.44 / 0.03846 | 4.0857 / 10.79 / 0.02625 | 2.5461 / 6.95 / 0.01443 | 2.0556 / 5.70 / 0.01141 |
| `Oklab-CE` (`log1p`, 5p) | 17.47 | 14.24 | 37.24 (0.48) | 5.5182 / 14.63 / 0.03905 | 4.0473 / 10.78 / 0.02678 | 2.5211 / 6.93 / 0.01469 | 2.0414 / 5.71 / 0.01159 |
| `Oklab-wL` (1p: `0.65·L`) | 24.09 | 17.35 | 11.41 (0.15) | 5.7572 / 14.57 / 0.03658 | 4.2700 / 11.10 / 0.02523 | 2.6187 / 7.09 / 0.01393 | 2.1186 / 5.84 / 0.01112 |
| `Oklab` (2020) | 26.03 | 22.11 | **10.68 (0.33)** | 6.0941 / 15.58 / **0.03617** | 4.5282 / 11.70 / **0.02490** | 2.7378 / 7.40 / **0.01372** | 2.1805 / 6.01 / **0.01101** |
| `JzAzBz@203` (2017) | 27.73 | 22.97 | 72.67 (0.49) | 5.5934 / 14.36 / 0.03881 | 4.0972 / 10.82 / 0.02683 | 2.5868 / 7.04 / 0.01461 | 2.1080 / 5.85 / 0.01153 |
| `CIELAB` (D65) | 31.28 | 22.33 | 12.58 (1.71) | 5.5247 / 14.40 / 0.03994 | 4.0836 / 10.91 / 0.02727 | 2.5518 / 7.19 / 0.01511 | 2.0737 / 5.90 / 0.01183 |
| `CAM16-UCS` (2017) | 34.65 | 20.38 | 169.77 (1.58) | 6.4241 / **12.24** / 0.05121 | 4.6430 / **9.42** / 0.03441 | 2.7931 / **6.16** / 0.01775 | 2.2347 / **5.14** / 0.01383 |

**Metric- and `K`-Qualified Conclusions (Full tables of `HL`, `r_rb`, 95% CIs, Holm `p`, and TOST in [`paper/data/stats_report.md`](./data/stats_report.md)):**
1. **Under `CIEDE2000` RMSE (`m = 24` family):** `DIN99d` achieves the lowest mean RMSE at every `K ∈ {8, 16, 64, 128}`:
   - vs. **`Oklab`**: `−0.5783` (`K=8`, 95% CI `[-0.788, -0.392]`, `r_rb = −0.943`, `holm_p = 4.72×10⁻⁷`), `−0.5052` (`K=16`, `33/33`, `holm_p = 5.59×10⁻⁹`), `−0.2286` (`K=64`, `33/33`), `−0.1470` (`K=128`, `32/33`).
   - vs. **`CAM16-UCS`**: `−0.9083` to `−0.2012` (`33/33` at all `K`, `holm_p = 5.59×10⁻⁹`).
   - vs. **`JzAzBz@203`**: `−0.0776` to `−0.0742` (`holm_p ≤ 2.77×10⁻³` at all `K`).
   - vs. **`CIELAB`**: at `K = 8`, no significant difference detected (`−0.0089`, 95% CI `[-0.0475, +0.0308]`, `holm_p = 1.00`, TOST-equivalent within `±0.05 ΔE₀₀` at `p_TOST = 0.0104`); at `K = 16, 64, 128`, `DIN99d` is significantly lower (`−0.0606`, `28/33`, `holm_p = 3.41×10⁻⁵`; `−0.0426`, `30/33`, `holm_p = 1.40×10⁻⁷`; `−0.0402`, `32/33`, `holm_p = 1.05×10⁻⁸`).
2. **Under Independent `CAM16-UCS` RMSE (`m = 24` family):** As expected when optimizing and evaluating in the same metric, **`CAM16-UCS` achieves the lowest `CAM16-UCS` RMSE at every `K`** (`12.24 / 9.42 / 6.16 / 5.14`, beating `DIN99d` by `0.49–1.92`, `holm_p ≤ 2.93×10⁻⁸`), at `5.96×` higher conversion cost (`169.77` vs. `28.49 ns/color`). Among **all non-CAM16 spaces**, `DIN99d` ranks #1 at every `K`, significantly outperforming `CIELAB` at `K ≥ 16` (`holm_p ≤ 1.49×10⁻⁴`), `Oklab` at all `K` (`holm_p ≤ 2.06×10⁻³`), `JzAzBz@203`, `Oklab-asinh`, and `Oklab-CE` (`holm_p ≤ 7.81×10⁻³`).
3. **Under Independent `Oklab` RMSE (`m = 24` family):** Likewise, **`Oklab` achieves the lowest `Oklab` RMSE at every `K`** (`0.03617 / 0.02490 / 0.01372 / 0.01101`, beating `DIN99d` by `+0.00068` to `+0.00299`, `holm_p ≤ 1.98×10⁻⁸`), while `DIN99d` strongly outperforms `CAM16-UCS` (`33/33` at all `K`, `holm_p = 5.59×10⁻⁹`) and shows no significant difference vs. `CIELAB` (`holm_p ≥ 0.0525`).
4. **Inside Our `64 KiB` 4-bit L1 Lattice (`m = 16` family, `iters = 3`):**
   - `l1_din99d` reduces `l1_ok`'s `CIEDE2000` RMSE by **`−0.5670`** (`K=8`, 95% CI `[-0.762, -0.389]`, `holm_p = 7.86×10⁻⁷`), **`−0.4373`** (`K=16`, `[-0.552, -0.326]`, `holm_p = 8.15×10⁻⁸`), `−0.1058` (`K=64`, `holm_p = 3.49×10⁻⁸`), and `−0.0514` (`K=128`, `holm_p = 1.06×10⁻⁷`).
   - Against the `12×` larger **`847 KiB` 5-bit `CIELAB` lattice**: at `K = 16`, no significant difference is detected (`+0.0145`, 95% CI `[-0.0169, +0.0434]`, `holm_p = 0.363`, **TOST-equivalent within `±0.05 ΔE₀₀` at `p_TOST = 0.0232`**); at `K = 8`, no significant difference is detected (`+0.0512`, `[-0.0051, +0.1110]`, `holm_p = 0.363`, **TOST-equivalent within `±0.10 ΔE₀₀` at `p_TOST = 0.0104`**). At larger palettes (`K = 64, 128`), 4-bit pre-binning introduces a small statistically significant penalty vs. 5-bit `CIELAB` (`+0.0621` at `K=64`, `+0.1067` at `K=128`, `holm_p ≤ 2.37×10⁻⁵`), while `l1_din99d` still beats 4-bit `l1_lab` (`−0.0414` / `−0.0341`, `holm_p ≤ 4.63×10⁻⁶`).

---

## 6. Systems Evaluations & Auditable 5-Ecosystem Shootout

### 6.1 Division-Free NEON `AmbiL1` & Automatic Letterbox Detection *(Author-Reported Host Video Benchmarks)*

Replacing per-pixel zone divisions with precomputed `x_edge[11]` / `y_edge[7]` loops, ARM NEON `vaddw_s16` zone accumulation, and NEON 4-lane trilinear interpolation (`vmull_n_s16` / `vmlal_n_s16`) directly on planar `NV12` (`tv_stream_1080p_120f.nv12` & `tv_stream_4k_16f.nv12`, author-reported on Apple M3; functional equivalence, smoother cut-snap, and letterbox/fade-to-black logic unit-tested in `make test`):

| Method | Table Size | `1080p` (`s=4`) | Max FPS (`1080p`) | `% of 120 Hz` | `4K UHD` (`s=4`) | Max FPS (`4K`) | `mean ΔE₀₀` (`max`) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Exact float YUV → Oklab | 0 | 1,420.5 µs | 704 FPS | 17.05% | 2,783.0 µs | 359 FPS | 0.000 (0.000) |
| `linear_rgb_avg` (32 `cbrt`) | 0 | 171.5 µs | 5,831 FPS | 2.06% | 524.5 µs | 1,907 FPS | 4.854 (18.440) |
| **`AmbiL1_16x32x32` (NEON)** | 128 KiB | **88.42 µs** | **11,310 FPS** | **1.06%** | **220.69 µs** | **4,531 FPS** | 1.453 (7.145) |
| **`AmbiL1_17Tri` (NEON)** | 38.4 KiB | **152.28 µs** | **6,567 FPS** | **1.83%** | **464.44 µs** | **2,153 FPS** | **0.442 (2.709)** |
| **Auto-Letterbox/Pillarbox Probe** | 0 | **0.60 µs** | — | **0.007%** | **0.50 µs** | — | Exact bar crop |

`AmbiL1_16x32x32` is `1.94×` faster and `3.34×` lower-error (`1.453` vs. `4.854 ΔE₀₀`) than linear-RGB zone averaging; `AmbiL1_17Tri` (`0.442 ΔE₀₀`) also runs faster than linear-RGB averaging at both 1080p and 4K. Deadband-EMA temporal smoothing with `α = 1.0` scene-cut snapping reduces hard-cut lag by `20×` (`22.60 → 1.13 ΔE₀₀`), while the 16-tap symmetric luma probe (`fp_ambil1_detect_crop_nv12`) detects 2.39:1 cinema bars (`0.60 µs/frame`) with a center-frame guard so fade-to-black scenes do not trigger false crops.

### 6.2 Bit-Exact 2-Pass `32 KiB` Apple Metal TG-Priv vs. `1T/4T` CPU NEON *(Author-Reported)*

With `memset` inside the timed loop, 2-pass `32 KiB` threadgroup accumulation (`GPU TG Exact`, `memcmp == CPU1_Exact` on 5/5 resolutions, `0.00 ΔE₀₀` loss) crosses over `4T CPU NEON` at `≥ 1080p`:

| Resolution | `CPU1 Exact` | `CPU4 Exact` | **`GPU TG Exact` (32 KiB, 0 loss)** | `GPU TG Cnt` (16 KiB, lossy) | `TG Exact / CPU4` |
|---|---:|---:|---:|---:|---:|
| `112×112` | **32.0 µs** | 59.0 µs | 379.0 µs | 236.0 µs | 0.16× |
| `256×256` | 218.0 µs | **101.0 µs** | 362.0 µs | 376.0 µs | 0.28× |
| `512×512` | 871.0 µs | **271.0 µs** | 829.0 µs | 245.0 µs | 0.33× |
| `1920×1080` | 7,063.0 µs | 1,917.0 µs | **1,386.0 µs** | 386.0 µs | **`1.38×`** |
| `3840×2160` | 28,163.0 µs | 7,558.0 µs | **3,406.0 µs** | 679.0 µs | **`2.22×`** |

### 6.3 Auditable 5-Ecosystem Shootout (`256px → 4K`, Matched-Work vs. Product-Pipeline)

All benchmark drivers live in `benchmarks/repro/` (`run_competitors.py`, `bench_c_rivals.c`, `bench_swift_rivals.swift`, `bench_node_rivals.mjs`, `BenchJavaRivals.java`, `eval_palette_quality.c`), outputting raw per-run samples, medians, IQRs, 95% bootstrap CIs, exact versions, input SHA-256 hashes, and `CIEDE2000` RMSE to [`paper/data/competitor_benchmarks_raw.json`](./data/competitor_benchmarks_raw.json).

**Explicit Timing Boundaries & Thread Policies:**
- **Timed region:** In-memory `encoded_bytes → palette` (includes image decoding, buffer allocation, pixel/color conversion, and palette quantization; excludes process startup and disk I/O, except `modern_colorthief` whose Rust API takes a file path and reads from OS page cache).
- **Thread policies:** `fp_t1` runs single-threaded; `fp_t4` uses our 4-thread `SyncDC-JPEG` pool (on Baseline JPEG; Progressive JPEG and PNG execute single-threaded inside `fp_t4`). `libjpeg-turbo`, `libpng`, `Pillow`, and `Java ImageIO` run single-threaded; `sharp` (`libvips 8.18.8`) uses its default thread pool; Apple `CoreImage CIKMeans` dispatches to the Apple M3 GPU.
- **Palette count (`K`):** All methods request `K = 16`, **except `node-vibrant 4.0.4`**, which emits at most `K = 6` semantic swatches (explicitly flagged in Table B).
- **Quality reference:** Exact `CIEDE2000` RMSE of each returned palette against full `1/1` decoded pixels (`libjpeg-turbo 1/1` or `libpng 1/1`, coprime stride `st = 97` at `≥ 1080p`, `st = 19` at `≤ 1024px`).

#### Table A — Matched-Work Comparisons (C/C++ Native, Identical `DIN99d` `K = 16` Quantizer)

*4K UHD (`3840×2160`): Base JPEG `757,124 B` (`576ad032...`), Prog JPEG `957,310 B` (`903b1f2b...`), PNG `15,374,654 B` (`e8a2bc72...`); `n = 15` timed runs after 3 warmups.*

| Format | Method | Median (ms) | IQR (ms) | 95% Boot CI (ms) | Speedup vs. `FP` Best | `CIEDE2000` RMSE (`K=16`) |
|---|---|---:|---:|---|---:|---:|
| **4K Base JPEG** | **`libfastpalette` (`T=4` SyncDC)** | **2.015** | 0.036 | `[1.998, 2.026]` | `1.00×` | **6.604** |
| 4K Base JPEG | `libfastpalette` (`T=1` DC) | 4.119 | 0.295 | `[3.893, 4.175]` | `2.04×` | 6.604 |
| 4K Base JPEG | `libjpeg-turbo 3.1.3 1/8` + `DIN99d` | 6.757 | 0.057 | `[6.735, 6.788]` | **`3.35×`** | 6.606 |
| 4K Base JPEG | `libjpeg-turbo 3.1.3 1/1` + `DIN99d` | 30.078 | 0.452 | `[29.794, 30.210]` | **`14.9×`** | 6.596 |
| **4K Prog JPEG** | **`libfastpalette` (`T=1` Scan-0)** | **1.518** | 0.016 | `[1.507, 1.522]` | `1.00×` | 6.671 |
| 4K Prog JPEG | `libjpeg-turbo 3.1.3 1/8` + `DIN99d` | 32.498 | 1.063 | `[32.229, 33.109]` | **`21.4×`** | 6.643 |
| 4K Prog JPEG | `libjpeg-turbo 3.1.3 1/1` + `DIN99d` | 56.219 | 0.982 | `[55.458, 56.391]` | **`37.0×`** | 6.598 |
| **4K PNG** | **`libfastpalette` (zero-FB)** | **71.159** | 1.466 | `[70.472, 71.830]` | `1.00×` *(near parity)* | 6.610 |
| 4K PNG | `libpng 1.6.59 1/1` + `DIN99d` | 74.184 | 0.575 | `[73.940, 74.487]` | `1.04×` *(near parity)* | 6.574 |

#### Table B — End-to-End Product-Pipeline Comparisons (4K UHD `3840×2160`, Swift, Python, Node.js, Java 24)

Each rival runs its idiomatic decoding, downscaling/subsampling, and palette quantization pipeline. Both latency dispersion and full-`1/1` `CIEDE2000` RMSE are reported side by side:

| Ecosystem | Format | **`libfastpalette` Best** (Median ± IQR, `ΔE₀₀`) | Fastest Idiomatic Rival (Median ± IQR, `ΔE₀₀`) | Other Popular Rivals (Median, `K`, `ΔE₀₀`) | Speedup vs. Fastest Rival |
|---|---|---|---|---|---:|
| **Swift 6.1** | Base JPEG | **2.035 ms** (`0.053`, **`6.604`**) | `ImageIO` 112px+MMCQ: `5.523 ms` (`0.352`, `7.285`) | Metal `CIKMeans`: `21.925 ms` (`K=16`, `20.41`) · Full: `31.997 ms` (`7.477`) | **`2.71×`** (`10.8×` vs GPU) |
| **Swift 6.1** | Prog JPEG | **1.533 ms** (`0.060`, **`6.671`**) | `ImageIO` 112px+MMCQ: `11.828 ms` (`1.408`, `7.311`) | Metal `CIKMeans`: `27.489 ms` (`20.54`) · Full: `62.490 ms` (`7.474`) | **`7.72×`** (`17.9×` vs GPU) |
| **Swift 6.1** | PNG | `73.022 ms` (`1.261`, **`6.610`**) | **`ImageIO` 112px+MMCQ: `67.603 ms`** (`1.181`, `7.363`) | Metal `CIKMeans`: `84.913 ms` (`20.23`) · Full: `76.193 ms` (`7.493`) | `0.93×` *(near parity; `−0.75 ΔE₀₀`)* |
| **Python 3.14** | Base JPEG | **2.064 ms** (`0.034`, **`6.604`**) | `Pillow 13 draft()+MMCQ`: `9.707 ms` (`0.175`, `8.576`) | `Pillow Full`: `393.2 ms` (`8.788`) · Rust `modern_colorthief`: `772.8 ms` (`7.702`) | **`4.70×`** (`374×` vs Rust) |
| **Python 3.14** | Prog JPEG | **1.451 ms** (`0.048`, **`6.671`**) | `Pillow 13 draft()+MMCQ`: `31.969 ms` (`0.313`, `8.512`) | `Pillow Full`: `424.9 ms` (`8.771`) · Rust `modern_colorthief`: `1,131.6 ms` (`7.683`) | **`22.0×`** (`780×` vs Rust) |
| **Python 3.14** | PNG | **74.511 ms** (`0.522`, **`6.610`**) | `Pillow 13`+MMCQ: `88.132 ms` (`0.384`, `8.546`) | `Pillow Full`: `456.4 ms` (`8.739`) · Rust `modern_colorthief`: `2,104.8 ms` (`7.672`) | **`1.18×`** (`28.2×` vs Rust) |
| **Node.js v25** | Base JPEG | **1.970 ms** (`0.033`, **`6.604`**) | `sharp` (`libvips`)+MMCQ: `7.536 ms` (`0.160`, `7.210`) | `colorthief`: `172.7 ms` (`8.391`) · `node-vibrant`: `283.0 ms` (`K=6`, `19.08`) | **`3.83×`** (`144×` vs Vibrant) |
| **Node.js v25** | Prog JPEG | **1.504 ms** (`0.161`, **`6.671`**) | `sharp` (`libvips`)+MMCQ: `35.287 ms` (`1.914`, `7.217`) | `colorthief`: `212.4 ms` (`8.413`) · `node-vibrant`: `379.7 ms` (`K=6`, `19.12`) | **`23.5×`** (`252×` vs Vibrant) |
| **Node.js v25** | PNG | **74.243 ms** (`0.541`, **`6.610`**) | `sharp` (`libvips`)+MMCQ: `96.392 ms` (`0.353`, `7.376`) | `colorthief`: `243.1 ms` (`8.108`) · `node-vibrant`: `385.7 ms` (`K=6`, `19.29`) | **`1.30×`** (`5.19×` vs Vibrant) |
| **Java 24 / AOSP** | Base JPEG | **1.987 ms** (`0.029`, **`6.604`**) | Subsampled `ImageIO`+AOSP: `32.712 ms` (`0.241`, `7.491`) | Full `ImageIO`+AOSP `ColorCutQuantizer`: `135.5 ms` (`7.467`) | **`16.5×`** (`68.2×` vs Full) |
| **Java 24 / AOSP** | Prog JPEG | **1.616 ms** (`0.036`, **`6.671`**) | Subsampled `ImageIO`+AOSP: `256.236 ms` (`2.822`, `7.503`) | Full `ImageIO`+AOSP `ColorCutQuantizer`: `432.1 ms` (`7.475`) | **`158.6×`** (`267×` vs Full) |
| **Java 24 / AOSP** | PNG | **74.180 ms** (`0.462`, **`6.610`**) | Subsampled `ImageIO`+AOSP: `205.717 ms` (`1.557`, `7.467`) | Full `ImageIO`+AOSP `ColorCutQuantizer`: `342.6 ms` (`7.493`) | **`2.77×`** (`4.62×` vs Full) |

#### Multi-Resolution Matched-Work Scaling (C/C++ Native, `256px → 4K`, Median ms / `ΔE₀₀`)

| Resolution | Base JPEG (`FP` vs `turbo 1/8` / `1/1`) | Prog JPEG (`FP` vs `turbo 1/8` / `1/1`) | PNG (`FP` zero-FB vs `libpng 1.6.59`) |
|---|---:|---:|---:|
| `256px` | `0.131 ms` (`7.82`) vs `0.132` (`7.67`) / `0.377 ms` (`6.73`) — *near parity / `2.88×`* | **0.049 ms** (`7.94`) vs `0.245` (`7.50`) / `0.402 ms` (`6.55`) (`5.00×` / `8.20×`) | `0.542 ms` vs **0.498 ms** (`0.92×`, *near parity*, both `6.52`) |
| `512px` | **0.150 ms** (`7.00`) vs `0.223` (`6.84`) / `0.644 ms` (`6.70`) (`1.49×` / `4.29×`) | **0.069 ms** (`7.03`) vs `0.927` (`6.88`) / `1.385 ms` (`6.70`) (`13.4×` / `20.1×`) | `1.981 ms` vs **1.722 ms** (`0.87×`, both `6.56`) |
| `1024px` | **0.295 ms** (`6.76`) vs `0.775` (`6.85`) / `2.292 ms` (`6.53`) (`2.63×` / `7.77×`) | **0.157 ms** (`6.80`) vs `3.426` (`6.77`) / `4.934 ms` (`6.67`) (`21.8×` / `31.4×`) | `6.385 ms` vs **6.259 ms** (`0.98×`, *near parity*, `6.63` vs `6.58`) |
| `1920px` (1080p) | **0.696 ms** (`6.68`) vs `2.166` (`6.67`) / `7.562 ms` (`6.64`) (`3.11×` / `10.9×`) | **0.420 ms** (`6.64`) vs `10.202` (`6.71`) / `15.545 ms` (`6.63`) (`24.3×` / `37.0×`) | `20.707 ms` vs **20.208 ms** (`0.98×`, *near parity*, `6.58` vs `6.58`) |
| `3840px` (4K) | **2.015 ms** (`6.60`) vs `6.757` (`6.61`) / `30.078 ms` (`6.60`) (`3.35×` / `14.9×`) | **1.518 ms** (`6.67`) vs `32.498` (`6.64`) / `56.219 ms` (`6.60`) (`21.4×` / `37.0×`) | **71.159 ms** vs `74.184 ms` (`1.04×`, *near parity*, `6.61` vs `6.57`) |

**Fairness & Quality Insights:**
- At **`256px`**, `libfastpalette` is at near parity with `libjpeg-turbo 1/8` on Baseline JPEG (`0.131` vs. `0.132 ms`), and both DC-only `1/8` decoders pay `+0.94–1.09 ΔE₀₀` vs. full `1/1` IDCT because `256px` has only `32 × 18` DC blocks (note that `< 256px` automatically switches to full IDCT). By `1080p` and `4K`, DC-only and `1/1` IDCT converge within `0.008–0.073 ΔE₀₀`.
- On **PNG**, because DEFLATE is inherently sequential across all scanlines, `libfastpalette` and `libpng 1.6.59` stay within **near parity (`0.87×–1.04×`)** across all sizes on macOS (and Apple `ImageIO` edges `libfastpalette` at 4K PNG by `0.93×` while yielding `+0.75 ΔE₀₀` higher RMSE). On Linux servers and physical Android phones (§6.5), `libfastpalette`'s streaming PNG decoder is **`1.58×–1.79×`** faster than system `libpng` and **`1.09×–1.29×`** faster than Android `BitmapFactory`+`androidx.palette`, while eliminating the 33 MB RGBA framebuffer.

### 6.5 External Cross-Architecture Cloud & Physical Mobile Verification (10 Hardware Environments)

To validate that `libfastpalette`'s speedups, bit-exactness, and memory safety generalize beyond Apple M3 macOS, we executed identical SHA-256-verified inputs across **9 additional external hardware environments** (**10 total across 6 CPU/SoC vendors**): 4 Google Cloud Compute Engine Linux VMs (`benchmarks/repro/run_gce_vm.sh` → [`paper/data/cloud/`](./data/cloud/)) and 5 physical smartphones on Firebase Test Lab (`benchmarks/mobile/{ios,android}/` → [`paper/data/mobile/`](./data/mobile/)).

#### A. Multi-Architecture Cloud Linux Verification (4 VMs × GCC & Clang + Valgrind)

All 4 cloud VMs passed `12/12` verification checks (`gcc_test`, `gcc_asan_ubsan`, `clang_test`, `clang_asan_ubsan`, `freestanding_no_pthreads`, `valgrind_zero_leaks` with `0` leaked bytes, `python_binding`, `node_napi_binding`, `java24_ffm_binding`, `audit_colorspace` with identical `STRESS`, `audit_syncdc` with `82/82` bit-exact L1+palette matches and `151/153 = 98.69%` blind locks, and `audit_progressive`). Matched-work 4K (`3840×2160`) C/C++ medians (GCC `-O3`; Clang `-O3` stays within `±2%` except Intel `T=4` at `4.52 ms`):

| Cloud / Desktop Host | Architecture / OS | Base `T=1` | Base `T=4` | `ljt 1/8` (`Speedup`) | `ljt 1/1` | Prog FP | `ljt 1/8` (`Speedup`) | PNG FP | `libpng` (`Speedup`) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Apple M3** (8c) | ARM64 / macOS 26.3 | 4.12 ms | **2.02 ms** | 6.76 ms (**3.35×**) | 30.08 ms | **1.52 ms** | 32.50 ms (**21.4×**) | **71.16 ms** | 74.18 ms (`1.04×`) |
| **Google Axion** (`c4a-standard-8`, Neoverse-V2, 8 vCPU) | ARM64 / Ubuntu 24.04 | 5.09 ms | **2.56 ms** | 8.83 ms (**3.44×**) | 33.28 ms | **2.19 ms** | 36.19 ms (**16.5×**) | **75.95 ms** | 135.85 ms (**1.79×**) |
| **AMD EPYC Genoa** (`c3d-standard-8`, 9B14, 8 vCPU) | x86\_64 / Debian 12 | 5.95 ms | **3.12 ms** | 9.14 ms (**2.93×**) | 37.01 ms | **2.52 ms** | 48.33 ms (**19.2×**) | **92.85 ms** | 155.57 ms (**1.68×**) |
| **Intel Sapphire Rapids** (`c3-standard-8`, Xeon 8481C, 8 vCPU) | x86\_64 / Ubuntu 24.04 | 7.63 ms | **3.94 ms** | 10.72 ms (**2.72×**) | 40.86 ms | **3.15 ms** | 54.33 ms (**17.3×**) | **118.65 ms** | 212.52 ms (**1.79×**) |
| **Ampere Altra** (`t2a-standard-2`, Neoverse-N1, 2 vCPU) | ARM64 / Ubuntu 24.04 | **6.95 ms** | 11.00 ms\* | 11.98 ms (**1.72×**) | 51.86 ms | **2.77 ms** | 55.05 ms (**19.9×**) | **110.89 ms** | 175.46 ms (**1.58×**) |

*\*Pre-fix measurement on 2-vCPU `t2a-standard-2` that exposed 4-thread spin-wait oversubscription (fixed via `sysconf(_SC_NPROCESSORS_ONLN) < 4` guard + yield-aware spin-wait in `src/fp_syncdc.c`; see §7.9).* Across all 4 Linux VMs, Python/Node/Java bindings preserved the same ordering: 4K Progressive JPEG ran **`17.9×–20.8×`** faster than `Pillow draft()`, **`21.0×–24.5×`** faster than `sharp`, and **`150×–257×`** faster than Java `ImageIO`+AOSP.

#### B. Physical Smartphone Verification (2 iPhones + 3 Android Phones, Real Production Rivals)

On physical iPhones (Xcode 16.4 Release `-O3` XCTest against Apple `ImageIO` + Metal `CIKMeans`) and physical Android devices (NDK 27 Clang `-O3` JNI against official Maven `androidx.palette:palette:1.0.0` + `BitmapFactory`), all 5 devices passed `5/5` SyncDC bit-exactness checks and produced **zero hex mismatches (`0/75` palettes)** against one another (`ΔE₀₀ = 6.60` Base, `6.67` Prog, `6.61` PNG on 4K):

| Physical Device (SoC / OS) | 4K Format | **`libfastpalette` Best** (`ΔE₀₀`) | Fastest Official Platform Rival (`ΔE₀₀`) | Full / GPU Platform Rival (`ΔE₀₀`) | Speedup vs. Fastest |
|---|---|---:|---:|---:|---:|
| **iPhone 16 Pro** (`iPhone17,1`, A18 Pro, iOS 18.3.2) | Base JPEG | **3.38 ms** (`T=4`, `6.60`) | Apple `ImageIO` 112px: `5.77 ms` (`7.40`) | Metal `CIKMeans`: `32.83 ms` (`20.52`) | **`1.71×`** (`9.7×` GPU) |
| **iPhone 16 Pro** (`iPhone17,1`, A18 Pro, iOS 18.3.2) | Prog JPEG | **1.35 ms** (`T=1`, `6.67`) | Apple `ImageIO` 112px: `9.16 ms` (`7.31`) | Metal `CIKMeans`: `36.76 ms` · Full: `114.0 ms` | **`6.80×`** (`27.3×` GPU) |
| **iPhone 16 Pro** (`iPhone17,1`, A18 Pro, iOS 18.3.2) | PNG | `70.87 ms` (`6.61`) | Apple `ImageIO` 112px: **`67.35 ms`** (`7.36`) | Metal `CIKMeans`: `94.17 ms` · Full: `75.24 ms` | `0.95×` *(−0.75 ΔE₀₀)* |
| **iPhone SE 3** (`iPhone14,6`, A15 Bionic, iOS 18.4) | Base JPEG | **4.50 ms** (`T=4`, `6.60`) | Apple `ImageIO` 112px: `6.66 ms` (`7.40`) | Metal `CIKMeans`: `37.80 ms` (`20.52`) | **`1.48×`** (`8.4×` GPU) |
| **iPhone SE 3** (`iPhone14,6`, A15 Bionic, iOS 18.4) | Prog JPEG | **2.10 ms** (`T=1`, `6.67`) | Apple `ImageIO` 112px: `12.35 ms` (`7.31`) | Metal `CIKMeans`: `44.88 ms` · Full: `152.5 ms` | **`5.87×`** (`21.4×` GPU) |
| **iPhone SE 3** (`iPhone14,6`, A15 Bionic, iOS 18.4) | PNG | `95.08 ms` (`6.61`) | Apple `ImageIO` 112px: **`84.41 ms`** (`7.36`) | Metal `CIKMeans`: `118.7 ms` · Full: `96.92 ms` | `0.89×` *(−0.75 ΔE₀₀)* |
| **Galaxy S24** (`SC-51E`, Snapdragon 8 Gen 3, Android 16) | Base JPEG | **2.89 ms** (`T=4`, `6.60`) | `androidx.palette` sub: `8.87 ms` (`7.96`) | `androidx.palette` full: `23.51 ms` (`7.79`) | **`3.07×`** (`8.14×` Full) |
| **Galaxy S24** (`SC-51E`, Snapdragon 8 Gen 3, Android 16) | Prog JPEG | **2.54 ms** (`T=1`, `6.67`) | `androidx.palette` sub: `44.00 ms` (`7.41`) | `androidx.palette` full: `57.54 ms` (`7.78`) | **`17.3×`** (`22.6×` Full) |
| **Galaxy S24** (`SC-51E`, Snapdragon 8 Gen 3, Android 16) | PNG | **89.12 ms** (`6.61`) | `androidx.palette` sub: `115.15 ms` (`8.38`) | `androidx.palette` full: `122.07 ms` (`7.83`) | **`1.29×`** (`1.37×` Full) |
| **Pixel 9 Pro** (`caiman`, Google Tensor G4, Android 15) | Base JPEG | **6.51 ms** (`T=4`, `6.60`) | `androidx.palette` sub: `10.52 ms` (`7.96`) | `androidx.palette` full: `41.15 ms` (`7.79`) | **`1.62×`** (`6.32×` Full) |
| **Pixel 9 Pro** (`caiman`, Google Tensor G4, Android 15) | Prog JPEG | **3.09 ms** (`T=1`, `6.67`) | `androidx.palette` sub: `59.55 ms` (`7.41`) | `androidx.palette` full: `86.11 ms` (`7.78`) | **`19.2×`** (`27.8×` Full) |
| **Pixel 9 Pro** (`caiman`, Google Tensor G4, Android 15) | PNG | **110.46 ms** (`6.61`) | `androidx.palette` sub: `138.40 ms` (`8.38`) | `androidx.palette` full: `166.72 ms` (`7.83`) | **`1.25×`** (`1.51×` Full) |
| **Galaxy A05s** (`SM-A057G`, Snapdragon 680, Android 15) | Base JPEG | **14.08 ms** (`T=1`*, `6.60`) | `androidx.palette` sub: `23.64 ms` (`7.96`) | `androidx.palette` full: `81.52 ms` (`7.79`) | **`1.68×`** (`5.79×` Full) |
| **Galaxy A05s** (`SM-A057G`, Snapdragon 680, Android 15) | Prog JPEG | **5.85 ms** (`T=1`, `6.67`) | `androidx.palette` sub: `127.90 ms` (`7.41`) | `androidx.palette` full: `175.86 ms` (`7.78`) | **`21.9×`** (`30.1×` Full) |
| **Galaxy A05s** (`SM-A057G`, Snapdragon 680, Android 15) | PNG | **194.62 ms** (`6.61`) | `androidx.palette` sub: `212.19 ms` (`8.38`) | `androidx.palette` full: `245.43 ms` (`7.83`) | **`1.09×`** (`1.26×` Full) |

*\*On budget `big.LITTLE` Android (Galaxy A05s) and `512px` (`33 KB`) scans on S24/Pixel 9 Pro, pre-fix `T=4` suffered `7.5–30.9 ms` spin-wait contention under Android EAS (`IQR ~26–34 ms`); §7.9 details the root cause and fix.*

---

## 7. Negative Results, Threats to Validity & Limitations

1. **Asymmetric `YCoCg-R` Lattices Lose *(author-reported)*:** Halving `Cg` degrades `ΔE₀₀` across all `K` (`+0.1110` to `+0.7301`).
2. **Count-Only `16 KiB` GPU Histograms (`GPU TG Cnt`) *(author-reported)*:** Omitting RGB moment accumulators degrades `ΔE₀₀` by `+0.54` to `+1.07` vs. `CIELAB`.
3. **Our `Oklab-asinh`/`Oklab-CE` Ablations Lost to Published `DIN99d`:** `DIN99d` (Cui et al., 2002) beats both on `STRESS`, conversion latency (`28.49` vs. `37.24–40.56 ns`), `CIEDE2000` RMSE, and `CAM16-UCS` RMSE.
4. **Metric-Specific Trade-Offs:** `DIN99d` does not dominate every perceptual metric: `CAM16-UCS` wins `CAM16-UCS` RMSE and `Oklab` wins `Oklab` RMSE (§5.2).
5. **4-Bit vs. 5-Bit Lattice Trade-Off at Large `K`:** While `l1_din99d` shows no significant difference vs. 5-bit `CIELAB` at `K = 8, 16` (TOST-equivalent within `±0.05 ΔE₀₀` at `K = 16`), 4-bit pre-binning incurs a small statistically significant penalty at `K = 64` (`+0.0621 ΔE₀₀`) and `K = 128` (`+0.1067 ΔE₀₀`).
6. **Progressive `Al = 1` Quantization-Step Sensitivity & Midpoint Bias:** Adding `+1` midpoint bias to shifted `Cb/Cr` DC values tinted grayscale images; setting `al_bias = 0` restores neutrality (`+0.0041 ΔE₀₀`), but coarse low-quality quantization (`Q50`) still yields `+0.3265 ΔE₀₀` vs. `Al = 0` DC (`+0.4427` vs. `1/1`). Non-interleaved (`ns = 1`) and `Al ≥ 2` progressive scripts do not take the fast path and fall back to `dc_grid`.
7. **`SyncDC-JPEG` Scope & Continuation Fallbacks:** `3 / 495` (`0.61%`) interior seams triggered exact continuation fallbacks (preserving `100%` bit-exactness); grayscale (`1`-comp) and `DRI != 0` files fall back to sequential decoding; multi-image batch throughput favors `T = 1` decoders across cores.
8. **`SparseAC-DC` Natural-Photo Neutrality:** On held-out natural DSLR photos, `cap = 32` is TOST-equivalent to `cap = 0` within `±0.05 ΔE₀₀` (`p_TOST = 4.27×10⁻⁴`); its gains target sub-8×8 synthetic/UI accents.
9. **Cross-Platform Findings & Remaining Hardware Scope:** Multi-architecture verification across 10 hardware environments surfaced two real systems issues that single-host testing missed: (a) 32-bit Android (`armeabi-v7a`) cross-compilation revealed AArch64-only NEON intrinsics (`vdivq_f32`, `vfmaq_f32`) behind `#if defined(__ARM_NEON)` in `src/fp_quantize.c` and `src/fp_oklab_pca.c` (fixed to require `defined(__aarch64__) || defined(_M_ARM64)`), and (b) 2-vCPU cloud VMs (`t2a-standard-2`: `T=4` regressed `6.95 → 11.00 ms`) and heterogeneous `big.LITTLE`/EAS Android phones (Galaxy A05s `T=4` `14.08 → 30.87 ms`; `512px` `33 KB` scans spiking to `7.5–20.2 ms` with `~26 ms` IQR) exposed unbounded user-space `sdc_cpu_pause()` spin-waits and an overly small `10 KiB` SyncDC scan threshold. We remediated `src/fp_syncdc.c` with a `sysconf(_SC_NPROCESSORS_ONLN) < 4` fallback guard (`reject_code = 8`), bounded spin-then-`sched_yield()` barrier/completion waits, and a `40 KiB` minimum scan threshold (preserving `100%` of the audited SyncDC corpus while keeping `≤ 512px` thumbnails on fast `T = 1` decoding). Dedicated Smart TV SoCs, Windows MSVC, and bare-metal microcontrollers remain future hardware targets.

---

## 8. Related Work & Reproduction Instructions

**References:** Cui et al. (2002), *Uniform colour spaces based on the DIN99 colour-difference formula*, Color Res. Appl. 27(4); Sharma, Wu, & Dalal (2005), *The CIEDE2000 color-difference formula*, Color Res. Appl. 30(1); Ottosson (2020), *Oklab*; Safdar et al. (2017), *`JzAzBz`*, Optics Express; Li et al. (2017), *`CAM16-UCS`*, Color Res. Appl.; Klein & Wiseman (2003), *Parallel Huffman decoding with applications to JPEG files*, The Computer Journal; Celebi (2023), AI Review; Bounds et al. (2024), J. Electron. Imaging; Rodríguez-Corominas et al. (2025), Multimedia Systems.

**Reproduce Everything From Checked-In Code & Data:**
```bash
# 1. Core library, all 9 required fixtures (SyncDC 4:2:0/4:2:2/4:4:4/gray/DRI8, Progressive Al=1/Al=2/ns=1, PNG), ASan+UBSan, Node N-API
make clean all test asan node
leaks --atExit -- ./build/test_core

# 2. Recalculate every p-value, Holm-Bonferroni adjustment, effect size, bootstrap CI, TOST test, and audit summary from paper/data/
make stats

# 3. Reproduce pairwise STRESS & ns/color benchmark (zero external media required)
cc -O3 -std=c99 -Iinclude -Isrc benchmarks/repro/audit_colorspace.c -lm -o build/audit_colorspace
./build/audit_colorspace paper/data/colorspace_stress_summary.json

# 4. Re-run SyncDC & Progressive audits on checked-in fixtures (or full corpus per paper/data/CORPUS_PROVENANCE.md)
cc -O3 -std=c99 -Iinclude -Isrc benchmarks/repro/audit_syncdc.c build/libfastpalette.a -lm -lpthread -o build/audit_syncdc
./build/audit_syncdc tests/fixtures/ /tmp/syncdc_fixtures.csv

# 5. Re-run full 5-ecosystem competitor shootout (requires Pillow, modern-colorthief, sharp, colorthief, node-vibrant, libjpeg-turbo, libpng)
python3 benchmarks/repro/run_competitors.py --bench-dir <bench_sizes_dir>
```
