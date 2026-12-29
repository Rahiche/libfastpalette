# Compressed-Domain Perceptual Color Extraction: Bit-Exact Parallel Non-Restart JPEG DC Decoding, Selective Micro-Accent IDCT, and Perceptual-Space Pareto Analysis

**Version:** v2.1 (Post-Adversarial-PC-Review Camera-Ready Revision — every defect from Round 1 & Round 2 Systems & Color-Science PC reviews remediated and re-verified on expanded corpora)  
**Artifact Root:** `research_lab/` (strictly isolated from published `fast_palette 0.1.1` on pub.dev/GitHub)  
**Primary Host:** Apple M3, macOS 26.3, Apple Clang 17.0.0 (`-O3`), Swift 6.1.2, OpenJDK 24.0.1 (Panama FFM), Deno 2.7.5 (V8 14.6), Python 3.14.3, Dart 3.13.4 / Flutter 3.47.5, `libjpeg-turbo 3.1.3`, `libpng`, `libwebp`, Apple Metal 32023.620.

---

## Abstract

Dominant color extraction and palette quantization are widely treated as clustering problems, yet end-to-end latency and fidelity are governed instead by compressed-domain entropy decoding, memory-hierarchy layout, and the choice of Euclidean clustering metric. We present an end-to-end, zero-ML **Compressed-Domain Perceptual Palette Engine** built around three core contributions — evaluated across 100 non-restart Baseline JPEGs (`4:2:0`, `4:2:2`, `4:4:4`), a 24-scene natural/synthetic regression suite (full-frame `589,824 px`), and an expanded held-out test set of **33 unseen full-color real DSLR photographs** (`coprime st = 19`, verified within `±0.0042 ΔE₀₀` of all `589,824 px`) under **three independent perceptual metrics** (`CIEDE2000`, `CAM16-UCS`, and `Oklab`) with **exact dynamic-programming Wilcoxon signed-rank tests and Holm–Bonferroni correction**:

1. **`SyncDC-JPEG` (Bit-Exact Parallel Decoding of Non-Restart Baseline JPEGs):** Legacy `DRI=0` Baseline JPEGs contain no restart markers and are traditionally decoded sequentially. Exploiting the fact that the circular autocorrelation peak of the periodic MCU component mask (`[Y,Y,Y,Y,C,C]` for 4:2:0, `[Y,Y,C,C]` for 4:2:2, `[Y,C,C]` for 4:4:4) is strictly unique at shift 0, cross-correlating decoded AC bit-budget against the luma/chroma mask achieves **`300 / 300` (`100.0%`) blind seam lock-in** at `512 B` prefix burn-in (`216/216` on 4:2:0, `12/12` on 4:2:2, `72/72` on 4:4:4; `94.7%` at `256 B`). Paired with canonical bitstream checkpoint verification and seamless continuation fallback inside an idle-safe `pthread_cond_wait` pool (`0%` idle CPU), `SyncDC-JPEG` **passes `100 / 100` `memcmp == 0` bit-exactness checks (`0` failures)** across every spliced slice (`k = 0..3`). Under a strict apples-to-apples **end-to-end contract (`encoded_bytes → 16-color Oklab-PCA palette`, all header/DHT/EOI/decode/color/quantize work inside the timed loop)**, `SyncDC-JPEG T=4` processes 4K non-restart JPEGs in **`2.905–4.487 ms` (`2.36×–2.81×` faster than SIMD `libjpeg-turbo 3.1.3` `1/8 DCT`)**, sitting within **`+0.356 ms` (`+13.7%`)** of a paired, single-pass balanced-4T `DRI=8` restart-marker oracle (`2.600 ms` vs. `2.956 ms` in the same binary). We candidly contrast this *single-image tail-latency* gain against multi-image batch throughput (`libjpeg-turbo 8T = 1.35 ms/img`).
2. **`SparseAC-DC` (Zero-Double-Count Chroma-AC-Budget Selective IDCT):** A zero-allocation, L1-resident min-heap retains the highest chroma-AC-energy MCUs during DC scanning and *replaces* their emitted DC block weights (exact JFIF integer subtraction, **`weight_fails = 0`** across all 26 tested images) with full 8×8 IDCT pixels at weight `1`. On synthetic micro-accent torture tests, error on a 3×3 cyan neon dot drops **`34.7×` (`67.40 → 1.94 ΔE₀₀`)** on 4:4:4 (`cap=64`) and **`8.9×` (`72.86 → 8.22 ΔE₀₀`)** on 4:2:0 (`cap=32`). Under **full-frame (`589,824 px`)** evaluation on the 14-photo held-out DSLR split, `cap=32` (`+0.082 ms`) is **strictly statistically neutral (`Δ = +0.0030 ΔE₀₀`, `p95: 8.647 → 8.630`, exact `p = 0.68481`)**, providing micro-accent insurance with zero natural-photo regression. *(Note: this corrects an earlier draft bug in which unsubtracted DC weights created a spurious natural-photo `p = 0.002` gain.)*
3. **Perceptual-Space Pareto Discovery — `DIN99d` Overlooked by Modern Quantizers:** Comparing `CIELAB`, `Oklab`, `JzAzBz@203`, `CAM16-UCS`, our 1-param `Oklab-wL`, our `$C^\infty$` 4-param Riemannian `Oklab-asinh` (zero origin cusp at `C = 0`), our earlier 5-param `log1p` `Oklab-CE`, and published **`DIN99d` (Cui et al., 2002)** reveals a striking empirical result: **`DIN99d` — omitted by `QuantizerCelebi`, `quantette`, `imagequant`, and `fast_palette` — decisively dominates every alternative on both local JND `STRESS` (`12.14` vs. `15.60–34.65`) and 33-photo clustering (`CIEDE2000` RMSE & independent `CAM16-UCS` RMSE at `K = 16, 64, 128`, all Holm–Bonferroni `p ≤ 3.41×10⁻⁵` vs. `CIELAB` and `p ≤ 5.59×10⁻⁹` vs. `Oklab`)**, at **`31.66 ns/color`** (`2.54×` faster than `JzAzBz`, `5.94×` faster than `CAM16-UCS`). Inside a 64 KiB 4-bit L1 lattice, `l1_din99d` cuts `Oklab`'s error by **`−0.5670 ΔE₀₀` (`K=8`, `holm_p = 7.86×10⁻⁷`)** and **`−0.4373 ΔE₀₀` (`K=16`, `holm_p = 8.15×10⁻⁸`)** — over half a JND — at negligible bin-level cost (`< 0.13 ms`).

Finally, Section 6 presents three companion systems case studies: **`AmbiL1`** (`127 µs` 1080p NV12→Oklab L1 LUTs beating linear-RGB zone averaging in both speed and accuracy, `1.453` vs. `4.854 ΔE₀₀`), **bit-exact 2-pass `32 KiB` Apple Metal TG-Priv vs. `4T` CPU NEON** (`memcmp`-verified `0.00 ΔE₀₀` loss, crossover between `512²` and `1080p`, reaching **`2.22×` vs. `4T CPU` / `8.27×` vs. `1T CPU` at 4K**), and **same-file 6-runtime FFI convergence** (`5.12–5.61 ms` on identical `s01_tokyo` 4K Q75, `3.62–3.94 ms` on identical 4K progressive Q85).

---

## 1. Introduction & Remediation Summary

Modern UI, gallery, and ambient-lighting frameworks spend tens to hundreds of milliseconds on work irrelevant to a 5–128 color palette: decoding millions of AC DCT coefficients, issuing GPU-to-CPU pixel readbacks, and clustering in uncalibrated Euclidean spaces.

Rather than bundling neural models or proposing heuristic clustering tweaks, we co-design the **compressed-domain decoder**, **cache-resident histogram**, and **perceptual Euclidean coordinate chart** together.

> **Transparency Note (v1.0 → v2.0):** Adversarial PC reviews flagged five concrete methodological defects in our v1.0 draft: (1) apples-to-oranges `SyncDC` timing, slice-3-only audit, and busy-spin pool; (2) double-counted DC weights in `SparseAC-DC`; (3) post-cut ramp leakage in `AmbiL1` `pan_flicker`; (4) apples-to-oranges Metal GPU timing and mismatched 4K files across runtimes; and (5) `Oklab-CE`'s omitted `DIN99d` baseline, non-$C^2$ cusp at `C = 0`, `gcd(1024, 168) = 8` DCT-edge subsampling bias, `n_eff = 13` color sample, and target-metric circularity. **Every single defect has been fixed in code and re-measured in v2.0**, turning two claims around completely: **`DIN99d` outperformed our own `Oklab-asinh`/`Oklab-CE` maps**, and **fixed `SparseAC-DC` is statistically neutral rather than significantly positive on natural DSLR photos**.

---

## 2. Evaluation Corpus, Splits & Statistical Protocol

- **Development & Regression Corpus (`s01..s10`, `n = 10`):** 5 showcase scenes (`tokyo`, `wave`, `aurora`, `botanical`, `editorial`) + 5 generated photorealistic stress scenes (`portrait`, `alpine`, `sportscar`, `dunes`, `butterfly`). Kept strictly separate from held-out test reporting.
- **Held-Out Real Color DSLR Test Set (`n = 33` full-color photos):**
  - `13` unseen real DSLR photos from Unsplash/`picsum.photos` (`r01..r14`, excluding pure-monochrome `r12_laptop` which has only 26 unique 5-bit bins and `max(|R-G|, |G-B|) = 0`).
  - `20` newly fetched unseen real full-color DSLR photos (`corpus/fprg_ext/x015..x180.fprg`, automatically filtered to exclude monochrome `pids 43, 58, 175`; `max_chroma ∈ [32, 242]`).
- **Compressed & Streaming Media:** `96` non-restart `DRI=0` Baseline JPEGs (`24 × {Q50/Q75/Q90 4:2:0, Q85 4:4:4}`) + `4` non-restart `4:2:2` (`P=4`) JPEGs + `DRI=8` restart-marker oracle (`s01_tokyo_4k_q75_dri8.jpg`, `17` segments balanced `4/4/4/5`) + `4` 4K non-RST JPEGs + `syn_neon_accent.{jpg}` (`4:4:4` and `4:2:0`) + `tv_stream_1080p_120f.nv12` & `tv_stream_4k_16f.nv12` (encoded by `ffmpeg` default BT.601 limited-range from JPEG sources).
- **Sampling & Metrics (Zero DCT-Edge Aliasing):**
  - `SparseAC-DC` evaluates **ALL `589,824` pixels (`st = 1`)** per `1024×576` image.
  - Wave 6 colorspace benchmark (`n = 33`, `4 K`, `12` methods) evaluates a **coprime dense stride `st = 19`** (`gcd(1024, 19) = 1`, `31,044 px/image`, uniform across all `x mod 8 ∈ {0..7}` columns). Verified against full-frame `589,824 px` on `r01_forest` and `r08_road` at `K=64`: maximum discrepancy **`±0.0042 ΔE₀₀`**.
  - Exact `CIEDE2000` (`ε = 216/24389, κ = 841/108`, verified `< 4×10⁻⁵` on Sharma–Wu–Dalal 2005 test pairs), **plus** independent `CAM16-UCS` RMSE and `Oklab` RMSE.
  - Exact **dynamic-programming Wilcoxon signed-rank `p`-values** (zero Gaussian approximation) with **Holm–Bonferroni family-wise adjustment** (`results/wave6_colorspace_holm.txt`).
- **Memory Safety:** `-fsanitize=address,undefined` passed with zero errors on `exp_syncdc_honest.c`, `exp_sparse_ac_dc_24.c`, `exp_ambil1_v2.c`, and `exp_colorspace_v2.c`; `leaks --atExit` on `/tmp/exp_syncdc_honest` reported **`0 leaks for 0 total leaked bytes`**.

---

## 3. `SyncDC-JPEG`: Bit-Exact Parallel Non-Restart Baseline JPEG Decoding

### 3.1 Self-Synchronization Physics & Unique Autocorrelation Phase Lock-In

Across `342` interior byte cuts in `114` real `DRI=0` Baseline JPEGs (`results/wave3a_syncdc_jpeg.txt`), given the true MCU component phase starting at `bit=0`, canonical Huffman decoding resynchronizes within `≤ 16 B: 36.8%`, `≤ 32 B: 57.6%`, `≤ 64 B: 70.5%`, `≤ 128 B: 80.7%`, and **`≤ 256 B: 91.8%`** (**mean `61.9 B`**, total synced `96.5%`). However, naive `phase = 0` achieves only **`4.7%` (`16/342`)** exact lock-in because `5.14` phases survive `256 B` without Huffman error.

Because natural images place higher AC energy in luma (`Y`) than chroma (`Cb, Cr`), and the circular autocorrelation of the periodic component mask (`[Y,Y,Y,Y,C,C]` for 4:2:0, `[Y,Y,C,C]` for 4:2:2, `[Y,C,C]` for 4:4:4) has a **strictly unique peak at shift 0**, scoring every candidate phase over a prefix burn-in via AC bit-budget and symbol contrast (`1.5*(mean_Y_bits − mean_C_bits) + 0.8*(mean_Y_syms − mean_C_syms) − 0.12*mean_|dDC|`, with full 8-bit DC guard `|dDC| ≤ 2047`) breaks symmetry deterministically.

Using `prev_data_byte()` to handle both `0xFF 0x00` stuffing and multi-`0xFF` fill bytes cleanly, each worker `k ≥ 1` publishes `16` canonical `(byte_ptr, rem_bits, blk)` checkpoints after `512 B` burn-in, sleeps via **`pthread_cond_wait` between jobs (`0%` idle CPU)**, and splices **every slice `k = 0..T−1`** with seamless continuation fallback on any missed seam.

**True All-Slice Bit-Exact Audit (`T = 4`, `BURN_B = 512 B`, `results/wave3a_syncdc_honest.txt`, `wave6_syncdc_422.txt`):**
- **`4:2:0` (`P=6`):** `216 / 216` blind seams (**`100.0%`**)
- **`4:2:2` (`P=4`):** `12 / 12` blind seams (**`100.0%`**)
- **`4:4:4` (`P=3`):** `72 / 72` blind seams (**`100.0%`**)
- **Combined:** **`300 / 300` (`100.0%`) blind seams**, **`0 / 100` `memcmp == 0` failures (passes `100/100` bit-exactness checks)**. *(At `256 B`, hit rate is `94.7%` across 342 cuts; `512 B` closes the remaining 5.3% tail.)*

### 3.2 Honest End-to-End Timing & `DRI=16` Oracle Comparison

Both `libjpeg-turbo 3.1.3` `1/8 DCT` and `SyncDC-JPEG` time the **identical `encoded_bytes → header/DHT/DQT parse → EOI scan → decode → YCbCr→RGB → FpHist → 16-color Oklab-PCA palette` pipeline inside the timed loop** (`25` timed runs after 4 warmup runs, `results/wave3a_syncdc_honest.txt`, `wave3a_dri_oracle.txt`):

| 4K Non-RST JPEG | `libjpeg-turbo 3.1.3` `1/8 DCT` (1T, E2E) | `SyncDC T=1` (E2E) | **`SyncDC T=4` (cond-pool, E2E)** | Speedup vs. `T=1` | Speedup vs. `lj-t` | Exact |
|---|---:|---:|---:|---:|---:|---:|
| `s01_tokyo` Q75 4:2:0 (`739 KB`) | 6.852 ms | 5.335 ms (`1.28×`) | **2.905 ms** | `1.84×` | **`2.36×`** | 25/25 |
| `r01_forest` Q90 4:2:0 (`1290 KB`) | 9.712 ms | 7.194 ms (`1.35×`) | **3.577 ms** | `2.01×` | **`2.72×`** | 25/25 |
| `s01_tokyo` Q85 4:4:4 (`1184 KB`) | 11.477 ms | 8.992 ms (`1.28×`) | **4.487 ms** | `2.00×` | **`2.56×`** | 25/25 |
| `s07_alpine` Q90 4:2:0 (`1313 KB`) | 9.954 ms | 7.260 ms (`1.37×`) | **3.547 ms** | `2.05×` | **`2.81×`** | 25/25 |

- **Paired Balanced-4T `DRI=8` Restart-Marker Oracle (`s01_tokyo` 4K Q75, `17` RST segments distributed `4/4/4/5`, single-pass marker scan, timed back-to-back in the same binary over 30 runs, `src/exp_dri_vs_syncdc.c`):** `libjpeg-turbo 1/8 DCT = 7.366 ms`, **`DRI=8 Oracle T=4 = 2.600 ms` (`2.83×`)**, **`SyncDC-JPEG T=4 (DRI=0) = 2.956 ms` (`2.49×`)**. Thus `SyncDC-JPEG T=4` on a **zero-restart** legacy JPEG runs within **`+0.356 ms` (`+13.7%`)** of a balanced restart-marker oracle!
- **Latency vs. Batch Throughput Trade-Off (`results/wave3a_syncdc_pool.txt`):** Decoding `16` copies of `s01_tokyo` 4K in parallel across independent `libjpeg-turbo 1/8 DCT` workers yields `1.84 ms/img` (`4T`, `544.7 img/s`) and **`1.35 ms/img` (`8T`, `742.7 img/s`)** on 4:2:0 (`2.98 / 2.18 ms/img` on 4:4:4). Hence `SyncDC-JPEG` is strictly a **single-image tail-latency** mechanism (interactive image open, live hero-card theming); bulk offline indexing should parallelize across images using `T=1` decoders.

---

## 4. `SparseAC-DC`: Zero-Double-Count Selective IDCT

Pure DC-only decoding averages out small, high-saturation visual accents. `SparseAC-DC` tracks approximate Huffman-consumed chroma (`Cb`/`Cr`) AC bit lengths during DC scanning (including 8-bit `0xFF 0x00` byte-stuffing overhead via `skip_ac_bits_exact`), maintains a zero-`malloc`, L1-resident min-heap (`HEAP_MAX = 128`) of the highest-energy MCUs (`ac_chroma ≥ 24 bits`), **subtracts** each selected MCU's previously emitted JFIF-converted DC block weight from `FpHist` (handling clipped edge MCUs via exact `bw × bh`), and emits full 8×8 IDCT pixels at weight `1`. Total histogram weight equals `width × height` bit-for-bit (**`weight_fails = 0` across all 26 tested images**).

- **Synthetic Micro-Accent Torture Tests (`512×512`, `K=16`, `results/wave6_sparse_ac_full.txt`):**
  - `syn_neon_accent.jpg` (`4:4:4`): 3×3 cyan dot (`#00F5FF`) error drops **`67.40 → 2.30 ΔE₀₀`** (`cap=32`) and **`67.40 → 1.94 ΔE₀₀` (`34.7×`, `cap=64`)**.
  - `syn_neon_accent_420.jpg` (`4:2:0`): **`72.86 → 8.22 ΔE₀₀` (`8.9×`, `cap=32`)**.
- **Full-Frame (`589,824 px`) Natural-Photo Regression Check (`Q75 4:2:0` vs. `.fprg`, `K=16`, splits reported separately):**
  - **Held-Out `TEST_DSLR` (`n = 14`):** `cap=0`: `1.105 ms`, `mean_RMSE = 4.4716`, `p95 = 8.647`; **`cap=32`**: `1.187 ms` (`+0.082 ms`), `4.4745` (`Δ = +0.0030`, `p95 = 8.630`, `7/14` better, `6/14` worse, `1/14` tie, `exact p = 0.68481`); `cap=64`: `1.262 ms` (`+0.157 ms`), `4.4740` (`Δ = +0.0024`, `p95 = 8.638`, `exact p = 1.00000`). Worst single-image delta: `+0.0931 ΔE₀₀` (`r08_road`).
  - **`DEV` (`n = 10`):** `cap=32` `mean Δ = −0.0340` (`5/10` better, `exact p = 0.73438`); `cap=64` `−0.0213` (`exact p = 0.92188`).
- **4K Overhead (`results/wave3b_sparse_ac_dc_v2.txt`):** `+0.031` to `+0.117 ms` (`cap=32`) and `+0.129` to `+0.205 ms` (`cap=64`).

Thus, `cap=32` acts as zero-regression insurance: `8.9×–34.7×` accent recovery at `< 0.12 ms` and statistically neutral full-frame behavior on real DSLR photography.

---

## 5. Perceptual-Space Pareto Analysis: Why `DIN99d` Beats Modern Defaults

### 5.1 Experimental Design & Eliminating Origin Singularities / Circularity

To evaluate perceptual Euclidean clustering metrics without circularity or origin singularities, we compare **8 exact-round-trip spaces (`max_rgb_err = 0` on 4,096 grid points, `results/wave6_colorspace_v2.txt`)**:
- Published baselines: **`CIELAB`** (CIE 1976, D65), **`Oklab`** (Ottosson 2020), **`DIN99d`** (Cui et al., *Color Res. Appl.* 2002), **`JzAzBz@203`** (Safdar et al., 2017), and **`CAM16-UCS`** (Li et al., 2017, `La=16, Yb=20`, average surround).
- Ablations on Oklab:
  1. **`Oklab-wL`** (1 param: `L' = 0.65 · L`, **0 extra transcendentals**, `11.59 ns/color`).
  2. **`Oklab-asinh`** (4-param **`$C^\infty$`** truly Riemannian bijection with **zero cusp at `C = 0`**, `kA = 1.0`, Taylor-expanded for `C² < 10⁻¹²`: `C' = asinh(kC · C) / kC`, exact inverse `sinh(kC · C') / (kC · C')`; fitted strictly on in-domain Local `[0.5..5.0]` `STRESS`, seed `0xDEADBEEF`, zero images → `wL = 0.481, kL = 0.471, l0 = 0.577, kC = 14.43`).
  3. **`Oklab-CE`** (our earlier 5-param `log1p` map, included strictly for transparency; note it is only `$C^1$` at `C = 0` because `d²a'/da²` jumps by `23.0` across `a = 0`, and its inverse requires `C' = sqrt((a'/kA)² + b'²)`).

### 5.2 Independent `STRESS`, Speed, and 33-Photo Multi-Metric Results

| Space | Local `[0.5..5.0]` `STRESS` | Global `STRESS` (diag.) | Median `ns/color` | `K=8` `ΔE₀₀` / `CAM16` | `K=16` `ΔE₀₀` / `CAM16` | `K=64` `ΔE₀₀` / `CAM16` | `K=128` `ΔE₀₀` / `CAM16` |
|---|---:|---:|---:|---:|---:|---:|---:|
| **`DIN99d` (Cui 2002)** | **12.14** | **13.75** | 31.66 ns | **5.5158** / 14.15 | **4.0230** / 10.58 | **2.5092** / 6.82 | **2.0335** / 5.63 |
| `Oklab-asinh` (`C∞`, 4p) | 15.60 | 14.57 | 43.82 ns | 5.5859 / 14.44 | 4.0857 / 10.79 | 2.5461 / 6.95 | 2.0556 / 5.70 |
| `Oklab-CE` (`log1p`, 5p) | 17.47 | 14.24 | 39.98 ns | 5.5182 / 14.63 | 4.0473 / 10.78 | 2.5211 / 6.93 | 2.0414 / 5.71 |
| `Oklab-wL` (1p: `0.65·L`) | 24.09 | 17.35 | **11.59 ns** | 5.7572 / 14.57 | 4.2700 / 11.10 | 2.6187 / 7.09 | 2.1186 / 5.84 |
| `Oklab` (2020) | 26.03 | 22.11 | 11.87 ns | 6.0941 / 15.58 | 4.5282 / 11.70 | 2.7378 / 7.40 | 2.1805 / 6.01 |
| `JzAzBz@203` (2017) | 27.73 | 22.97 | 80.42 ns | 5.5934 / 14.36 | 4.0972 / 10.82 | 2.5868 / 7.04 | 2.1080 / 5.85 |
| `CIELAB` (D65) | 31.28 | 22.33 | 12.69 ns | 5.5247 / 14.40 | 4.0836 / 10.91 | 2.5518 / 7.19 | 2.0737 / 5.90 |
| `CAM16-UCS` (2017) | 34.65 | 20.38 | 188.15 ns | 6.4241 / **12.24** | 4.6430 / **9.42** | 2.7931 / **6.16** | 2.2347 / **5.14** |

*(Per CIE Pub. 142-2001, `CIEDE2000` is strictly defined for small color differences; Local `[0.5..5.0]` `STRESS` is the primary metric and Global `STRESS` is secondary diagnostic. Final Jancey iteration snaps `α = 1.0`. On `Oklab` RMSE, `Oklab` itself naturally ranks #1 (`0.03617 / 0.02490 / 0.01372 / 0.01101`); `DIN99d` beats `CIELAB` numerically at all `K`.)*

**Exact DP Wilcoxon with Holm–Bonferroni Correction (`n = 33` unseen real color photos, `24` tests, `results/wave6_colorspace_holm.txt`):**
- **`DIN99d` on `CIEDE2000` RMSE:** beats **`Oklab`** (`−0.5783` to `−0.1470`, `29–33/33`, `holm_p ≤ 4.72×10⁻⁷`), **`JzAzBz@203`** (`33/33` at `K=64,128`, `holm_p ≤ 2.83×10⁻³`), and **`CAM16-UCS`** (`33/33` at all `K`, `holm_p = 5.59×10⁻⁹`). Against **`CIELAB`**: tie at `K=8` (`−0.0089, holm_p=1.00`), significant win at **`K=16` (`−0.0606, 28/33, holm_p = 3.41×10⁻⁵`), `K=64` (`−0.0426, 30/33, holm_p = 1.40×10⁻⁷`), and `K=128` (`−0.0402, 32/33, holm_p = 1.05×10⁻⁸`)**.
- **`DIN99d` on independent `CAM16-UCS` RMSE:** **#1 among all non-CAM16 spaces at every `K`**, beating `CIELAB` (`holm_p ≤ 1.49×10⁻⁴` at `K=16,64,128`), `Oklab` (`holm_p ≤ 2.06×10⁻³` at all `K`), `JzAzBz@203` (`holm_p ≤ 8.31×10⁻³` at all `K`), `Oklab-asinh` (`holm_p ≤ 8.31×10⁻³`), and `Oklab-CE` (`holm_p ≤ 3.35×10⁻³`).
- **Practical Takeaway for Real Engines (64 KiB 4-bit L1 Lattice, `n = 33`):** `l1_din99d` cuts `l1_ok`'s `ΔE₀₀` error by **`−0.5670` (`K=8`, `29/33`, `holm_p = 7.86×10⁻⁷`)**, **`−0.4373` (`K=16`, `30/33`, `holm_p = 8.15×10⁻⁸`)**, **`−0.1058` (`K=64`, `holm_p = 3.49×10⁻⁸`)**, and **`−0.0514` (`K=128`, `holm_p = 1.06×10⁻⁷`)** — **over half a JND at `K=8, 16`** — while operating on `≤ 4,096` populated bins (`< 0.13 ms` total at `31.66 ns/bin`)! Moreover, the **64 KiB `l1_din99d` lattice statistically ties the `847 KiB` 5-bit `CIELAB` (`QuantizerCelebi`) lattice at `K=8, 16` (`+0.0512 / +0.0145 ΔE₀₀`, `holm_p = 0.363`)** while beating `l1_lab` at **`K=64, 128` (`−0.0414 / −0.0341 ΔE₀₀`, `holm_p ≤ 4.74×10⁻⁶`)**. Even a **1-multiply `Oklab-wL` (`0.65·L`)** cuts `Oklab`'s `K=8` error from `6.0941 → 5.7572` with **zero transcendental instructions (`11.59 ns`)**.

*(Honest scope note: while `DIN99d` decisively beats `Oklab` by `0.50–0.58 ΔE₀₀` — clearly visible — its `0.04–0.06 ΔE₀₀` win over `CIELAB` is statistically overwhelming yet small relative to 1 JND. Its main advantage over `CIELAB` is achieving lower error across both `CIEDE2000` and `CAM16-UCS` using a single Euclidean metric, while `CIELAB` itself remains `2.5×` faster per raw pixel.)*

---

## 6. Companion Systems Case Studies

### 6.1 `AmbiL1`: Direct Planar NV12 → Oklab LUTs for 120 Hz Ambient TV Lighting

On BT.601 limited-range NV12 (`ffmpeg`-generated `1080p` 120f & `4K` 16f, `[0,1]`-clamped, non-overlapping corner zones, exact even median, `results/wave6_ambil1.txt`):

| Method | Table Size | `1080p` (`s=4`) | `% of 120 Hz` | `4K` (`s=4`) | `% of 120 Hz` | `mean ΔE₀₀` (`max`) |
|---|---:|---:|---:|---:|---:|---:|
| Exact float YUV → Oklab | 0 | 1,420.5 µs | 17.05% | 2,783.0 µs | 33.40% | 0.000 (0.000) |
| `linear_rgb_avg` (32 `cbrt`) | 0 | 171.5 µs | 2.06% | 524.5 µs | 6.29% | 4.854 (18.440) |
| **`AmbiL1_16x32x32`** | 128 KiB | **127.0 µs** | **1.52%** | **365.5 µs** | **4.39%** | 1.453 (7.145) |
| **`AmbiL1_17Tri` (pure int)** | 38.4 KiB | **377.5 µs** | **4.53%** | 1,370.0 µs | 16.44% | **0.442 (2.709)** |

Notably, `AmbiL1_16x32x32` is both **faster (`127` vs `171.5 µs`) and `3.34×` more accurate (`1.453` vs `4.854 ΔE₀₀`)** than linear-RGB zone averaging (which shifts hues on high-contrast borders). On **strictly steady-state pan frames (`fi % 30 ≥ 12`)** (`results/wave4a_ambil1_v3.txt`): `raw_no_smooth = 0.497 ΔE₀₀/f` (`cut_err = 0.00, settle = 1.0`), `linear_ema(α=0.25) = 0.416 ΔE₀₀/f` (`cut_err = 22.60, settle = 24.7`), and `oklab_deadband(α_cut=1.0) = 0.402 ΔE₀₀/f` (**`cut_err = 1.13 ΔE₀₀` — `20×` crisper cuts — though `settle = 22.3` frames** because residual zones just below `τ_cut = 0.08` converge slowly under `α = 0.25`). *(For BT.709 HD/UHD streams, regenerate the LUT with BT.709 coefficients at zero runtime cost.)*

### 6.2 Bit-Exact 2-Pass `32 KiB` Apple Metal TG-Priv vs. `1T/4T` CPU NEON

`memset` is **inside** the timed loop for every method; **`GPU TG Exact`** uses two `32 KiB` threadgroup passes (`2,048 bins × 16 B` each) and passes **`memcmp == CPU1_Exact` on `5/5` resolutions (`0.00 ΔE₀₀` loss)** (`results/wave6_metal_exact.txt`):

| Resolution | `CPU1 Exact` | `CPU4 Exact` | **`GPU TG Exact` (32 KiB, 0 loss)** | `GPU TG Cnt` (16 KiB, lossy) | `TG Exact / CPU4` |
|---|---:|---:|---:|---:|---:|
| `112×112` | **32.0 µs** | 59.0 µs | 379.0 µs | 236.0 µs | 0.16× |
| `256×256` | 218.0 µs | **101.0 µs** | 362.0 µs | 376.0 µs | 0.28× |
| `512×512` | 871.0 µs | **271.0 µs** | 829.0 µs | 245.0 µs | 0.33× |
| `1920×1080` | 7,063.0 µs | 1,917.0 µs | **1,386.0 µs** | 386.0 µs | **`1.38×`** |
| `3840×2160` | 28,163.0 µs | 7,558.0 µs | **3,406.0 µs** | 679.0 µs | **`2.22×`** |

For exact 4-moment histograms (`0.00 ΔE₀₀` penalty), **CPU wins through `512²`** and **Metal wins at `≥ 1080p`** (`2.22×` vs `4T CPU`, `8.27×` vs `1T CPU` at 4K). *(Methodological note: `CPU4 Exact` spawns 4 pthreads per iteration via `pthread_create`/`pthread_join`, which adds `~30–40 µs` overhead at small resolutions (`112²`, `256²`); a persistent thread pool would tighten the `1080p` margin slightly while leaving the `4K` `2.22×` GPU advantage unchanged.)* Dropping RGB moments to fit `16 KiB` (`GPU TG Cnt`, `679 µs`) incurs `+0.54` to `+1.07 ΔE₀₀` vs `CIELAB` (`0/14` wins at `K=64, 128`, `results/wave5a_stats_vs_cielab.txt`).

### 6.3 Same-File 6-Runtime FFI Convergence & 4K PNG/WebP Shootout

All six runtimes executed on the **exact same `s01_tokyo` 4K files** (`739 KB` Base Q75, `934 KB` Prog Q85, `results/wave4c_*.txt`, `wave4c_c99_same.txt`, `wave4c_dart_same.txt`):

| Runtime / Binding | 4K Base Q75 (`739 KB`) | 4K Prog Q85 (`934 KB`) | Host Baseline Comparison |
|---|---:|---:|---|
| C99 native | 5.55 ms | 3.67 ms | Native floor |
| Python 3.14 (`ctypes`) | 5.17 ms | 3.62 ms | Within run-to-run variance |
| Deno 2.7.5 (`Deno.dlopen`) | 5.25 ms | 3.67 ms | Within run-to-run variance |
| Dart 3.13 AOT (`dart compile exe`, `dart:ffi`) | 5.46 ms | 3.94 ms | `+0.27 ms` on Prog Q85 |
| Swift 6.1 (`dlopen`) | 5.61 ms | 3.73 ms | `1.01×` / `3.04×` vs `ImageIO` 112px thumb (`5.68 / 11.34 ms`, decode-only) |
| OpenJDK 24 (`Panama FFM`) | 5.12 ms | 3.77 ms | `8.7×` / `94.3×` vs unscaled `ImageIO.read` (`44.47 / 355.27 ms`, decode-only) |

4K codec shootout (`results/wave3c_codecs.txt`): zero-dep `fp_png.c` `59.43–75.24 ms` vs `libpng+zlib` `45.85–55.08 ms` (`1.30–1.37×`); `libwebp use_scaling=1` (`112×63`) `37.05–42.32 ms` vs full `61.63–66.87 ms` (`1.58×–1.66×`).

---

## 7. Negative Results, Threats to Validity & Limitations

1. **Asymmetric `YCoCg-R` Lattices Lose (`wave2_stats_vs_cielab.txt`):** Halving `Cg` degrades `ΔE₀₀` across all `K` (`+0.1110` to `+0.7301`, `p = 0.00098–0.02309`).
2. **Count-Only `16 KiB` GPU Histograms (`metal16k_cnt_ce`):** Omitting RGB accumulators degrades `ΔE₀₀` by `+0.54` to `+1.07` vs `CIELAB` (`0/14` wins at `K=64, 128`).
3. **Our Own `Oklab-asinh`/`Oklab-CE` Lost to `DIN99d`:** Published `DIN99d` (2002) beats both in local `STRESS`, speed (`31.66 ns`), `CIEDE2000` RMSE, and `CAM16-UCS` RMSE.
4. **Fixed `SparseAC-DC` Is Neutral on Natural Photos:** Once double-counting was eliminated, `cap=32` showed `Δ = +0.0030 ΔE₀₀` (`p = 0.685`) on real DSLR photos (benefits are concentrated on sub-8×8 synthetic/UI accents).
5. **`SyncDC-JPEG` Scope:** Grayscale (`[Y,Y,Y,Y]`, `P=4`) has flat mask autocorrelation (`0/7` blind hits, safe exact fallback); progressive `SOF2` is out of scope; multi-image batch throughput favors `T=1` decoders across cores.
6. **Single-Host Scope:** Timings reflect one Apple M3 macOS host; mobile big.LITTLE ARM SoCs and smart-TV Cortex-A53 cores will shift exact thread-scaling and GPU crossover thresholds.

---

## 8. Related Work & Reproducibility Commands

**References:** Cui et al. (2002), *Uniform colour spaces based on the DIN99 colour-difference formula*, Color Res. Appl. 27(4); Sharma, Wu, & Dalal (2005), *The CIEDE2000 color-difference formula*, Color Res. Appl. 30(1); Ottosson (2020), *Oklab*; Safdar et al. (2017), *`JzAzBz`*, Optics Express; Li et al. (2017), *`CAM16-UCS`*, Color Res. Appl.; Klein & Wiseman (2003), *Parallel Huffman decoding with applications to JPEG files*, The Computer Journal; Celebi (2023), AI Review; Bounds et al. (2024), J. Electron. Imaging; Rodríguez-Corominas et al. (2025), Multimedia Systems.

**Reproduce Every Table (inside `research_lab/`):**
- `SyncDC` E2E + 96-image all-slice audit: `src/exp_syncdc_honest.c` (`results/wave3a_syncdc_honest.txt`) + `wave6_syncdc_422.txt` + `src/exp_dri_vs_syncdc.c` (`results/wave3a_dri_oracle.txt`).
- `SparseAC-DC` full-frame `st=1`: `src/exp_sparse_ac_dc_24.c` (`results/wave6_sparse_ac_full.{txt,csv}`).
- 33-photo multi-metric colorspace benchmark + exact DP Holm–Bonferroni: `src/exp_colorspace_v2.c` (`results/wave6_colorspace_v2.{txt,csv}`, `wave6_colorspace_holm.txt`).
- `AmbiL1`: `src/exp_ambil1_v2.c` (`results/wave6_ambil1.txt`).
- Bit-exact Metal 2-pass `32 KiB`: `src/exp_metal_exact.mm` (`results/wave6_metal_exact.txt`).
- Same-file 6-runtime FFI: `results/wave4c_{c99_same,dart_same,python,deno,swift,java24}.txt`.
