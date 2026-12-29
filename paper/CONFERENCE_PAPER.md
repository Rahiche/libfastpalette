# Compressed-Domain Perceptual Color Extraction: Bit-Exact Parallel Non-Restart JPEG DC Decoding, Single-Pass Progressive Early Exit, and Cache-Resident Ambient Video Lighting

**Artifact Root:** `paper/` (accompanies [`libfastpalette`](../README.md))  
**Interactive Visual Demo:** [`https://rahiche.github.io/libfastpalette/`](https://rahiche.github.io/libfastpalette/) (local native server: `demos/tv_halo_studio/server.py`)  
**Primary Host:** Apple M3, macOS 26.3, Apple Clang 17.0.0 (`-O3`), Swift 6.1.2, OpenJDK 24.0.1 (Panama FFM), Node.js v23 (N-API), Deno 2.7.5 (V8 14.6), Python 3.14.3, `libjpeg-turbo 3.1.3`, `libpng 1.6.59`, `libwebp`, Apple Metal 32023.620.

---

## Abstract

Dominant color extraction and palette quantization are widely treated as clustering problems, yet end-to-end latency and fidelity are governed instead by compressed-domain entropy decoding, memory-hierarchy layout, and the choice of Euclidean clustering metric. We present **`libfastpalette`**, an end-to-end, zero-dependency, zero-framebuffer **Compressed-Domain Perceptual Palette & Ambient Video Engine** built around five co-designed contributions — evaluated across 100 non-restart Baseline JPEGs (`4:2:0`, `4:2:2`, `4:4:4`), 15 real Progressive JPEGs, a 24-scene natural/synthetic regression suite (full-frame `589,824 px`), an expanded held-out test set of **33 unseen full-color real DSLR photographs** (`coprime st = 19`, verified within `±0.0042 ΔE₀₀` of all `589,824 px`) under **three independent perceptual metrics** (`CIEDE2000`, `CAM16-UCS`, and `Oklab`) with **exact dynamic-programming Wilcoxon signed-rank tests and Holm–Bonferroni correction**, and a **5-ecosystem multi-resolution competitor shootout (`256px` → `4K`)**:

1. **Direct-L1 64 KiB Histogram Fusion & Parallel `SyncDC-JPEG`:** Eliminating the intermediate `842 KiB` 5-bit `FpHist` (and FP64 variance accumulators) in favor of direct entropy-to-`64 KiB` 4-bit L1 accumulation (`FpL1Hist`, 12× smaller) with persistent thread-local `64 KiB` bins and ARM NEON 4-way merge enables **bit-exact parallel decoding of legacy non-restart (`DRI=0`) Baseline JPEGs**. Exploiting the unique circular autocorrelation peak at shift 0 of periodic MCU component masks (`[Y,Y,Y,Y,C,C]` for 4:2:0, `[Y,Y,C,C]` for 4:2:2, `[Y,C,C]` for 4:4:4), `SyncDC-JPEG` achieves **`300 / 300` (`100.0%`) blind seam lock-in** at `512 B` burn-in and passes **`100 / 100` `memcmp == 0` bit-exactness checks**. End-to-end (`encoded_bytes → 16-color DIN99d palette`), 4K Baseline JPEG drops to **`1.99 ms`** (**`3.23×`** faster than SIMD `libjpeg-turbo 3.1.3 1/8 DCT` at `6.44 ms`, **`14.5×`** faster than full `libjpeg-turbo 1/1` at `28.95 ms`) and 1080p Baseline JPEG drops to **`0.73 ms`**.
2. **Single-Pass Zero-`dc_grid` Progressive JPEG `Al <= 1` Early Exit:** Standard Progressive JPEGs (`libjpeg`, `MozJPEG`, `Pillow`) emit all three components' DC coefficients in Scan 0 with successive-approximation point transform `Al = 1` within the first `~12.8%` of the file, deferring the final 1-bit LSB refinement until `~61%` into the bitstream. Decoding Scan 0 directly into `FpL1Hist` with zero `dc_grid` allocation and `al_bias = 0` (preserving exact `Cb = Cr = 0` grayscale neutrality) skips `~87%` of file bytes, cutting 4K Progressive JPEG to **`1.43 ms`** (**`22.3×`** faster than `libjpeg-turbo 1/8` at `31.91 ms`, **`37.6×`** faster than `libjpeg-turbo 1/1` at `53.70 ms`) and 1080p Progressive JPEG to **`0.40 ms`**, at a measured fidelity difference of only **`+0.073 ΔE₀₀`** across 15 real photographs (`14×` below human JND, `-0.018 ΔE₀₀` on pure grayscale).
3. **Perceptual-Space Pareto Discovery — `DIN99d` Overlooked by Modern Quantizers:** Comparing `CIELAB`, `Oklab`, `JzAzBz@203`, `CAM16-UCS`, `Oklab-wL`, `$C^\infty$` Riemannian `Oklab-asinh`, `Oklab-CE`, and published **`DIN99d` (Cui et al., 2002)** shows that `DIN99d` decisively dominates every alternative on both local JND `STRESS` (`12.14` vs. `15.60–34.65`) and 33-photo clustering (`CIEDE2000` RMSE & independent `CAM16-UCS` RMSE at `K = 16, 64, 128`, all Holm–Bonferroni `p ≤ 3.41×10⁻⁵` vs. `CIELAB` and `p ≤ 5.59×10⁻⁹` vs. `Oklab`), at **`31.66 ns/color`**. Inside our `64 KiB` L1 lattice, `l1_din99d` cuts `Oklab`'s error by **`−0.5670 ΔE₀₀` (`K=8`)** and **`−0.4373 ΔE₀₀` (`K=16`)** — over half a JND — while tying an `847 KiB` 5-bit `CIELAB` lattice.
4. **`SparseAC-DC` (Zero-Double-Count Selective Micro-Accent IDCT):** A zero-allocation L1 min-heap retains the highest chroma-AC-energy MCUs during DC scanning and replaces their emitted DC block weights (exact JFIF integer subtraction, `weight_fails = 0` across all 26 tested images) with full 8×8 IDCT pixels at weight `1`. Error on a 3×3 cyan neon accent drops **`34.7×` (`67.40 → 1.94 ΔE₀₀`)** on 4:4:4 and **`8.9×` (`72.86 → 8.22 ΔE₀₀`)** on 4:2:0, while remaining **strictly statistically neutral (`Δ = +0.0030 ΔE₀₀`, `p = 0.685`)** on full-frame real DSLR photography at `< 0.12 ms` overhead.
5. **Division-Free NEON `AmbiL1` + `0.60 µs` Automatic 2.39:1 Cinema Letterbox Detection:** For real-time 120 Hz ambient TV halos directly from planar `NV12` video frames, replacing inner-loop divisions with precomputed zone edges and ARM NEON vector accumulation achieves **`88.42 µs/frame` (`11,310 FPS`, `1.06%` of a 120 Hz budget)** at 1080p and **`220.69 µs/frame` (`4,531 FPS`)** at 4K (`1.453 ΔE₀₀` vs. `4.854 ΔE₀₀` for linear-RGB zone averaging), while NEON 4-lane trilinear (`38.4 KiB`, `0.442 ΔE₀₀`) runs at **`152.28 µs/frame` (`6,567 FPS`, `2.48×` faster than scalar)**. A symmetric 16-tap luma probe with center-frame fade-to-black guard detects 2.39:1 letterbox and 4:3 pillarbox bars in **`0.60 µs/frame`**, preventing dead-black top/bottom TV halos.

Across **Swift/Apple**, **Python**, **Node.js**, **Java 24 / Android**, and **C/C++**, `libfastpalette` outperforms the fastest real native/SIMD options in every ecosystem by **`2.8×–16.5×`** on 4K Baseline JPEG, **`6.7×–166×`** on 4K Progressive JPEG (up to **`491×`** vs. Rust `modern_colorthief` and **`265×`** vs. `node-vibrant`), and **`1.07×–3.1×`** on 4K PNG with zero framebuffer allocation.

---

## 1. Introduction

Modern UI, gallery, web backend, and ambient-lighting frameworks spend tens to hundreds of milliseconds on work irrelevant to a 5–128 color palette: decoding millions of high-frequency AC DCT coefficients, allocating multi-megabyte RGBA framebuffers, issuing GPU-to-CPU pixel readbacks, and clustering in uncalibrated Euclidean spaces.

Rather than bundling neural models or proposing heuristic clustering tweaks, we co-design the **compressed-domain entropy decoder**, **L1-cache-resident 64 KiB histogram**, **perceptual Euclidean coordinate chart (`DIN99d`)**, and **direct YUV video zone extractor (`AmbiL1`)** in one zero-dependency C99 engine (`~140 KB` shared library, `0` leaks, clean under ASan+UBSan).

---

## 2. Evaluation Corpus, Splits & Statistical Protocol

- **Development & Regression Corpus (`s01..s10`, `n = 10`):** 5 showcase scenes (`tokyo`, `wave`, `aurora`, `botanical`, `editorial`) + 5 photorealistic stress scenes (`portrait`, `alpine`, `sportscar`, `dunes`, `butterfly`). Kept strictly separate from held-out test reporting.
- **Held-Out Real Color DSLR Test Set (`n = 33` full-color photos):** `13` unseen real DSLR photos (`r01..r14`, excluding pure-monochrome `r12_laptop` with `max(|R-G|, |G-B|) = 0`) + `20` unseen full-color DSLR photos (`x015..x180`, excluding monochrome `pids 43, 58, 175`; `max_chroma ∈ [32, 242]`).
- **Compressed & Streaming Media:**
  - `96` non-restart `DRI=0` Baseline JPEGs (`24 × {Q50/Q75/Q90 4:2:0, Q85 4:4:4}`) + `4` non-restart `4:2:2` (`P=4`) JPEGs + `DRI=8` restart-marker oracle (`s01_tokyo_4k_q75_dri8.jpg`, `17` segments balanced `4/4/4/5`).
  - `15` real Progressive JPEGs (including monochrome stress test) for `Al <= 1` early-exit fidelity verification.
  - `5` multi-resolution (`256px`, `512px`, `1024px`, `1920px`, `3840px`) × `3` format (`Baseline JPEG Q75`, `Progressive JPEG Q85`, `PNG`) benchmarks across all 5 ecosystems (`benchmarks/results_v020.json`).
  - `tv_stream_1080p_120f.nv12`, `tv_stream_4k_16f.nv12`, and `halo_reel.mp4` (`480` frames including real 2.39:1 letterboxed cinema footage and hard scene cuts).
- **Sampling & Metrics (Zero DCT-Edge Aliasing):**
  - `SparseAC-DC` evaluates **ALL `589,824` pixels (`st = 1`)** per `1024×576` image.
  - Perceptual-space benchmark (`n = 33`, `4 K`, `12` methods) evaluates a **coprime dense stride `st = 19`** (`gcd(1024, 19) = 1`, `31,044 px/image`, uniform across all `x mod 8 ∈ {0..7}` columns), verified within **`±0.0042 ΔE₀₀`** of full-frame `589,824 px`.
  - Exact `CIEDE2000` (`ε = 216/24389, κ = 841/108`, verified `< 4×10⁻⁵` on Sharma–Wu–Dalal 2005 test pairs), **plus** independent `CAM16-UCS` RMSE and `Oklab` RMSE.
  - Exact **dynamic-programming Wilcoxon signed-rank `p`-values** (zero Gaussian approximation) with **Holm–Bonferroni family-wise adjustment**.
- **Memory & Undefined-Behavior Safety:** `-Wall -Wextra` clean, `-fsanitize=address,undefined -fno-sanitize-recover=all` clean across all tests, `leaks --atExit` reports **`0 leaks for 0 total leaked bytes`**, and freestanding `-DFP_NO_PTHREADS=1` compiles and passes all core tests.

---

## 3. Direct-L1 Fusion, `SyncDC-JPEG`, and Progressive `Al <= 1` Early Exit

### 3.1 Direct-L1 64 KiB Histogram Fusion (`FpL1Hist`)

Conventional quantizers accumulate into a 5-bit `32³` histogram (`842 KiB`, overflowing L1 and thrashing L2) with per-bin FP64 variance accumulators (`m2`), then collapse to a 4-bit lattice before clustering. In `libfastpalette`, both the JPEG DC decoders and the NEON PNG row unfilterer emit pixels directly into a **`64 KiB` 4-bit L1 AoS structure (`FpL1Hist`: `4,096 × 16 B` `{uint32_t cnt, r_sum, g_sum, b_sum}`)** — **`12×` smaller** than `FpHist` with zero FP64 arithmetic during pixel ingestion. When `FP_FLAG_SPARSE_AC` or `FP_SPACE_WU_5BIT` is requested, dispatch falls back seamlessly to the 5-bit path.

### 3.2 `SyncDC-JPEG`: Bit-Exact Parallel Non-Restart Baseline JPEG Decoding

Across `342` interior byte cuts in `114` real `DRI=0` Baseline JPEGs, canonical Huffman decoding starting from the true MCU component phase resynchronizes within `≤ 16 B: 36.8%`, `≤ 64 B: 70.5%`, and **`≤ 256 B: 91.8%`** (**mean `61.9 B`**). Because natural images place higher AC energy in luma (`Y`) than chroma (`Cb, Cr`), and the circular autocorrelation of the periodic component mask (`[Y,Y,Y,Y,C,C]` for 4:2:0, `[Y,Y,C,C]` for 4:2:2, `[Y,C,C]` for 4:4:4) has a **strictly unique peak at shift 0**, scoring candidate phases over a `512 B` prefix burn-in via AC bit-budget and symbol contrast (`1.5*(mean_Y_bits − mean_C_bits) + 0.8*(mean_Y_syms − mean_C_syms) − 0.12*mean_|dDC|`, with `|dDC| ≤ 2047` guard) breaks symmetry deterministically.

Inside an idle-safe `pthread_cond_wait` worker pool (`0%` idle CPU), a **2-phase atomic barrier** fuses parallel entropy decoding with parallel YCbCr→RGB conversion and thread-local `64 KiB` `FpL1Hist` emission (`4 × 64 KiB` persistent pool buffers), followed by an **ARM NEON `vaddq_u32` 4-way bin merge (`~8 µs`)**.

**True All-Slice Bit-Exact Audit (`T = 4`, `BURN_B = 512 B`):**
- **`4:2:0` (`P=6`):** `216 / 216` blind seams (**`100.0%`**)
- **`4:2:2` (`P=4`):** `12 / 12` blind seams (**`100.0%`**)
- **`4:4:4` (`P=3`):** `72 / 72` blind seams (**`100.0%`**)
- **Combined:** **`300 / 300` (`100.0%`) blind seams**, **`100 / 100` `memcmp == 0` bit-exact passes (`0` failures)** against sequential `T = 1` output.

**End-to-End Scaling & Paired `DRI=8` Oracle (`encoded_bytes → 16-color DIN99d palette`):**
- On 4K Baseline JPEG (`3840×2160`, `757 KB`), Direct-L1 `SyncDC T=4` runs in **`1.99 ms`** vs. `3.88 ms` (`T=1`), **`6.44 ms`** for SIMD `libjpeg-turbo 3.1.3 1/8 DCT` (**`3.23×`** speedup), and **`28.95 ms`** for full `libjpeg-turbo 1/1` (**`14.5×`** speedup).
- On 1080p Baseline JPEG (`289 KB`), `SyncDC T=4` runs in **`0.73 ms`** vs. `2.13 ms` for `libjpeg-turbo 1/8` (**`2.90×`**) and `6.98 ms` for full `libjpeg-turbo 1/1` (**`9.52×`**).
- Against a paired balanced-4T `DRI=8` restart-marker oracle (`17` RST segments `4/4/4/5`), `SyncDC-JPEG T=4` on a zero-restart file runs within **`+0.356 ms` (`+13.7%`)** of restart-marker-assisted decoding.
- **Latency vs. Batch Throughput Trade-Off:** Decoding `16` copies of a 4K JPEG across independent `libjpeg-turbo 1/8 DCT` workers yields `1.84 ms/img` (`4T`) and `1.35 ms/img` (`8T`). `SyncDC-JPEG` targets **single-image interactive tail latency**; bulk offline indexing should parallelize across images using `T=1` decoders.

### 3.3 Single-Pass Zero-`dc_grid` Progressive JPEG `Al <= 1` Early Exit

Inspecting real-world Progressive JPEGs generated by `libjpeg`, `MozJPEG`, and `Pillow` reveals a universal scan layout:
- **Scan 0 (`Ss = 0, Se = 0, Ah = 0, Al = 1`, all 3 components interleaved):** Occupies only the **first `~12.8%` of the file** and carries the top 10 of 11 DC bits (`<< 1`, maximum ±1 DCT quantization step out of 255 RGB levels).
- **Scans 1–5 (AC spectral bands):** Occupy the next `~48%` of the file.
- **Scan 6 (`Ah = 1, Al = 0`, DC LSB refinement):** Arrives **`~60.9%` into the file**, forcing conventional progressive decoders (and `libjpeg-turbo 1/8 DCT`!) to parse and skip tens of thousands of AC symbols just to collect 1 least-significant DC bit.

In `fp_jpeg.c`, when Scan 0 is interleaved (`nsc == ncomp`) with `Ss == 0 && Se == 0 && Ah == 0 && Al <= 1`, `libfastpalette` decodes Scan 0 **directly into `FpL1Hist` with zero `dc_grid` heap allocation** and returns immediately, **skipping `~87%` of the file**. Setting `al_bias = 0` (rather than `+1` midpoint rounding) preserves exact `Cb = Cr = 0` chromatic neutrality on grayscale images.

- **Measured Fidelity Across 15 Real Photographs (`K = 16`, `DIN99d`):** Mean CIEDE2000 RMSE difference vs. full DC refinement (`Al = 0`) is **`+0.073 ΔE₀₀`** (`14×` below human JND = `1.0`), with **`−0.018 ΔE₀₀`** on pure grayscale (zero tint).
- **Measured Speedup:** 4K Progressive JPEG (`957 KB`) drops from `3.58 ms` to **`1.43 ms`** — **`22.3×`** faster than `libjpeg-turbo 1/8 DCT` (`31.91 ms`) and **`37.6×`** faster than full `libjpeg-turbo 1/1` (`53.70 ms`). At 1080p (`365 KB`), Progressive JPEG runs in **`0.40 ms`** (**`25.1×`** faster than `libjpeg-turbo 1/8` at `9.99 ms`).

---

## 4. `SparseAC-DC`: Zero-Double-Count Selective IDCT

Pure DC-only decoding averages out small, high-saturation visual accents. `SparseAC-DC` tracks approximate Huffman-consumed chroma (`Cb`/`Cr`) AC bit lengths during DC scanning (including `0xFF 0x00` byte-stuffing overhead), maintains a zero-`malloc`, L1-resident min-heap (`HEAP_MAX = 128`) of the highest-energy MCUs (`ac_chroma ≥ 24 bits`), **subtracts** each selected MCU's previously emitted JFIF-converted DC block weight from `FpHist` (handling clipped edge MCUs via exact `bw × bh`), and emits full 8×8 IDCT pixels at weight `1`. Total histogram weight equals `width × height` bit-for-bit (**`weight_fails = 0` across all 26 tested images**).

- **Synthetic Micro-Accent Torture Tests (`512×512`, `K=16`):**
  - `syn_neon_accent.jpg` (`4:4:4`): 3×3 cyan dot (`#00F5FF`) error drops **`67.40 → 2.30 ΔE₀₀`** (`cap=32`) and **`67.40 → 1.94 ΔE₀₀` (`34.7×`, `cap=64`)**.
  - `syn_neon_accent_420.jpg` (`4:2:0`): **`72.86 → 8.22 ΔE₀₀` (`8.9×`, `cap=32`)**.
- **Full-Frame (`589,824 px`) Natural-Photo Regression Check (`Q75 4:2:0` vs. `.fprg`, `K=16`, splits reported separately):**
  - **Held-Out `TEST_DSLR` (`n = 14`):** `cap=0`: `1.105 ms`, `mean_RMSE = 4.4716`, `p95 = 8.647`; **`cap=32`**: `1.187 ms` (`+0.082 ms`), `4.4745` (`Δ = +0.0030`, `p95 = 8.630`, `7/14` better, `6/14` worse, `1/14` tie, `exact p = 0.68481`); `cap=64`: `1.262 ms` (`+0.157 ms`), `4.4740` (`Δ = +0.0024`, `exact p = 1.00000`). Worst single-image delta: `+0.0931 ΔE₀₀`.
  - **`DEV` (`n = 10`):** `cap=32` `mean Δ = −0.0340` (`exact p = 0.73438`); `cap=64` `−0.0213` (`exact p = 0.92188`).
- **4K Overhead:** `+0.031` to `+0.117 ms` (`cap=32`) and `+0.129` to `+0.205 ms` (`cap=64`).

Thus, opt-in `SparseAC-DC` (`FP_FLAG_SPARSE_AC`, `cap=32`) acts as zero-regression insurance: `8.9×–34.7×` micro-accent recovery at `< 0.12 ms` and statistically neutral full-frame behavior on real DSLR photography.

---

## 5. Perceptual-Space Pareto Analysis: Why `DIN99d` Beats Modern Defaults

### 5.1 Experimental Design & Eliminating Origin Singularities / Circularity

We compare **8 exact-round-trip spaces (`max_rgb_err = 0` on 4,096 grid points)**:
- Published baselines: **`CIELAB`** (CIE 1976, D65), **`Oklab`** (Ottosson 2020), **`DIN99d`** (Cui et al., *Color Res. Appl.* 2002), **`JzAzBz@203`** (Safdar et al., 2017), and **`CAM16-UCS`** (Li et al., 2017, `La=16, Yb=20`, average surround).
- Ablations on Oklab: **`Oklab-wL`** (1 param: `L' = 0.65 · L`, `11.59 ns/color`), **`Oklab-asinh`** (4-param `$C^\infty$` Riemannian bijection with zero origin cusp at `C = 0`: `C' = asinh(kC · C) / kC`, fitted strictly on Local `[0.5..5.0]` `STRESS` with zero images), and **`Oklab-CE`** (5-param `log1p` map, `$C^1$` at `C = 0`).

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

**Exact DP Wilcoxon with Holm–Bonferroni Correction (`n = 33` unseen real color photos, `24` tests):**
- **`DIN99d` on `CIEDE2000` RMSE:** beats **`Oklab`** (`−0.5783` to `−0.1470`, `29–33/33`, `holm_p ≤ 4.72×10⁻⁷`), **`JzAzBz@203`** (`33/33` at `K=64,128`, `holm_p ≤ 2.83×10⁻³`), and **`CAM16-UCS`** (`33/33` at all `K`, `holm_p = 5.59×10⁻⁹`). Against **`CIELAB`**: tie at `K=8` (`−0.0089, holm_p=1.00`), significant win at **`K=16` (`−0.0606, 28/33, holm_p = 3.41×10⁻⁵`), `K=64` (`−0.0426, 30/33, holm_p = 1.40×10⁻⁷`), and `K=128` (`−0.0402, 32/33, holm_p = 1.05×10⁻⁸`)**.
- **`DIN99d` on independent `CAM16-UCS` RMSE:** **#1 among all non-CAM16 spaces at every `K`**, beating `CIELAB` (`holm_p ≤ 1.49×10⁻⁴` at `K=16,64,128`), `Oklab` (`holm_p ≤ 2.06×10⁻³` at all `K`), `JzAzBz@203`, `Oklab-asinh`, and `Oklab-CE`.
- **Practical Takeaway (64 KiB L1 Lattice, `n = 33`):** `l1_din99d` cuts `l1_ok`'s `ΔE₀₀` error by **`−0.5670` (`K=8`, `holm_p = 7.86×10⁻⁷`)** and **`−0.4373` (`K=16`, `holm_p = 8.15×10⁻⁸`)** — over half a JND — while operating on `≤ 4,096` populated bins (`< 0.13 ms` total), statistically tying the **`847 KiB` 5-bit `CIELAB` (`QuantizerCelebi`) lattice** at `K=8, 16` (`holm_p = 0.363`) and beating `l1_lab` at `K=64, 128` (`holm_p ≤ 4.74×10⁻⁶`).

---

## 6. Systems Evaluations & Cross-Ecosystem Shootout

### 6.1 Division-Free NEON `AmbiL1` + `0.60 µs` Automatic Cinema Letterbox Detection

Replacing per-pixel zone index divisions with precomputed `x_edge[11]` / `y_edge[7]` loops, ARM NEON `vaddw_s16` zone accumulation, and NEON 4-lane trilinear interpolation (`vmull_n_s16` / `vmlal_n_s16`) directly on planar `NV12` (`1080p` 120f & `4K` 16f, `[0,1]`-clamped, non-overlapping corner zones):

| Method | Table Size | `1080p` (`s=4`) | Max FPS (`1080p`) | `% of 120 Hz` | `4K UHD` (`s=4`) | Max FPS (`4K`) | `mean ΔE₀₀` (`max`) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Exact float YUV → Oklab | 0 | 1,420.5 µs | 704 FPS | 17.05% | 2,783.0 µs | 359 FPS | 0.000 (0.000) |
| `linear_rgb_avg` (32 `cbrt`) | 0 | 171.5 µs | 5,831 FPS | 2.06% | 524.5 µs | 1,907 FPS | 4.854 (18.440) |
| **`AmbiL1_16x32x32` (NEON)** | 128 KiB | **88.42 µs** | **11,310 FPS** | **1.06%** | **220.69 µs** | **4,531 FPS** | 1.453 (7.145) |
| **`AmbiL1_17Tri` (NEON)** | 38.4 KiB | **152.28 µs** | **6,567 FPS** | **1.83%** | **464.44 µs** | **2,153 FPS** | **0.442 (2.709)** |
| **Auto-Letterbox/Pillarbox Probe** | 0 | **0.60 µs** | — | **0.007%** | **0.50 µs** | — | Exact bar crop |

`AmbiL1_16x32x32` is **`1.94×` faster and `3.34×` more accurate (`1.453` vs. `4.854 ΔE₀₀`)** than linear-RGB zone averaging, and even `AmbiL1_17Tri` (`0.442 ΔE₀₀`, `11.0×` more accurate!) beats linear-RGB averaging in speed at both 1080p (`152.3` vs. `171.5 µs`) and 4K (`464.4` vs. `524.5 µs`).
- **Temporal Cut-Snap (`Oklab` deadband EMA):** On steady-state pan frames (`fi % 30 ≥ 12`), jitter is `0.402 ΔE₀₀/f` vs. `0.416` for linear EMA, while hard scene-cut error drops **`20×` (`22.60 → 1.13 ΔE₀₀`)** via `α = 1.0` cut snapping.
- **Automatic 2.39:1 Cinema Letterbox / 4:3 Pillarbox Detection (`fp_ambil1_detect_crop_nv12`):** Probes 16 symmetric luma taps per row/column directly on the `NV12` Y-plane (`0.60 µs/frame` at 1080p, `0.50 µs/frame` at 4K) with a center-frame black guard so fade-to-black sequences never trigger false crops. On 2.39:1 letterboxed footage (`halo_reel.mp4`), it detects `top=74, bot=74` immediately, restoring vivid top/bottom ambient lighting (`#385b7b`) where naive full-frame zone averaging outputs dead black (`#030303`).

### 6.2 Bit-Exact 2-Pass `32 KiB` Apple Metal TG-Priv vs. `1T/4T` CPU NEON

`memset` is **inside** the timed loop for every method; **`GPU TG Exact`** uses two `32 KiB` threadgroup passes (`2,048 bins × 16 B` each) and passes **`memcmp == CPU1_Exact` on `5/5` resolutions (`0.00 ΔE₀₀` loss)**:

| Resolution | `CPU1 Exact` | `CPU4 Exact` | **`GPU TG Exact` (32 KiB, 0 loss)** | `GPU TG Cnt` (16 KiB, lossy) | `TG Exact / CPU4` |
|---|---:|---:|---:|---:|---:|
| `112×112` | **32.0 µs** | 59.0 µs | 379.0 µs | 236.0 µs | 0.16× |
| `256×256` | 218.0 µs | **101.0 µs** | 362.0 µs | 376.0 µs | 0.28× |
| `512×512` | 871.0 µs | **271.0 µs** | 829.0 µs | 245.0 µs | 0.33× |
| `1920×1080` | 7,063.0 µs | 1,917.0 µs | **1,386.0 µs** | 386.0 µs | **`1.38×`** |
| `3840×2160` | 28,163.0 µs | 7,558.0 µs | **3,406.0 µs** | 679.0 µs | **`2.22×`** |

For exact 4-moment histograms (`0.00 ΔE₀₀` penalty), **CPU wins through `512²`** and **Metal wins at `≥ 1080p`** (`2.22×` vs. `4T CPU`, `8.27×` vs. `1T CPU` at 4K). Dropping RGB moments to fit `16 KiB` (`GPU TG Cnt`, `679 µs`) degrades fidelity by `+0.54` to `+1.07 ΔE₀₀` vs. `CIELAB` (`0/14` wins at `K=64, 128`).

### 6.3 Full 5-Ecosystem Multi-Size Competitor Shootout (`256px` → `4K`)

Every competitor was timed end-to-end (`encoded_bytes → 16-color palette`, median wall-clock ms after warmup) on identical real photographic inputs across **5 resolutions (`256px`, `512px`, `1024px`, `1920px`, `3840px`)** and **3 formats (`Baseline JPEG Q75`, `Progressive JPEG Q85`, `PNG`)** (`benchmarks/results_v020.json`):

#### 4K UHD (`3840×2160`, `K = 16`, Median Wall-Clock Milliseconds)

| Ecosystem | Format | **`libfastpalette` (Best)** | Fastest Real Ecosystem Rival | Secondary Popular Rivals | Speedup vs. Fastest Rival |
|---|---|---:|---:|---|---:|
| **C / C++** | Base JPEG (`757 KB`) | **1.99 ms** (`T=4`) | `libjpeg-turbo 1/8` SIMD: `6.44 ms` | `libjpeg-turbo 1/1` SIMD: `28.95 ms` | **`3.23×`** (`14.5×` vs 1/1) |
| **C / C++** | Prog JPEG (`957 KB`) | **1.43 ms** (`T=1/4`) | `libjpeg-turbo 1/8` SIMD: `31.91 ms` | `libjpeg-turbo 1/1` SIMD: `53.70 ms` | **`22.3×`** (`37.6×` vs 1/1) |
| **C / C++** | PNG (`14.25 MB`) | **57.65 ms** (zero FB) | `libpng 1.6.59` SIMD: `61.48 ms` | — | **`1.07×`** (zero FB) |
| **Swift / Apple** | Base JPEG | **1.98 ms** (`T=4`) | Apple `ImageIO` 112px+MMCQ: `5.55 ms` | Metal `CIKMeans` GPU: `21.92 ms` · Full: `14.91 ms` | **`2.80×`** (`11.1×` vs GPU) |
| **Swift / Apple** | Prog JPEG | **1.60 ms** (`T=1`) | Apple `ImageIO` 112px+MMCQ: `10.64 ms` | Metal `CIKMeans` GPU: `26.94 ms` · Full: `45.48 ms` | **`6.67×`** (`16.9×` vs GPU) |
| **Swift / Apple** | PNG | **59.72 ms** | Apple `ImageIO` 112px+MMCQ: `72.94 ms` | Metal `CIKMeans` GPU: `89.45 ms` · Full: `66.81 ms` | **`1.22×`** (`1.50×` vs GPU) |
| **Python 3** | Base JPEG | **2.01 ms** (`T=4`) | `Pillow 13 draft()+MMCQ`: `9.16 ms` | `Pillow Full`: `42.73 ms` · Rust `modern_colorthief`: `713.0 ms` | **`4.57×`** (`355×` vs Rust CT) |
| **Python 3** | Prog JPEG | **1.47 ms** (`T=4`) | `Pillow 13 draft()+MMCQ`: `31.88 ms` | `Pillow Full`: `64.78 ms` · Rust `modern_colorthief`: `721.8 ms` | **`21.7×`** (`491×` vs Rust CT) |
| **Python 3** | PNG | **62.28 ms** | `Pillow 13`+MMCQ: `72.55 ms` | `Pillow Full`: `99.63 ms` · Rust `modern_colorthief`: `734.0 ms` | **`1.16×`** (`11.8×` vs Rust CT) |
| **Node.js (N-API)** | Base JPEG | **2.02 ms** (`T=4`) | `sharp` (`libvips` SIMD)+q: `8.72 ms` | `colorthief`: `167.9 ms` · `node-vibrant v4`: `289.6 ms` | **`4.32×`** (`143×` vs Vibrant) |
| **Node.js (N-API)** | Prog JPEG | **1.46 ms** (`T=4`) | `sharp` (`libvips` SIMD)+q: `36.97 ms` | `colorthief`: `208.1 ms` · `node-vibrant v4`: `386.2 ms` | **`25.4×`** (`265×` vs Vibrant) |
| **Node.js (N-API)** | PNG | **61.42 ms** | `sharp` (`libvips` SIMD)+q: `76.72 ms` | `colorthief`: `224.5 ms` · `node-vibrant v4`: `342.5 ms` | **`1.25×`** (`5.58×` vs Vibrant) |
| **Java 24 / Android** | Base JPEG | **1.99 ms** (`T=4`) | Subsampled `ImageIO`+AOSP: `32.82 ms` | Full `ImageIO`+AOSP `ColorCutQuantizer`: `43.03 ms` | **`16.5×`** (`21.6×` vs Full) |
| **Java 24 / Android** | Prog JPEG | **1.55 ms** (`T=4`) | Subsampled `ImageIO`+AOSP: `257.51 ms` | Full `ImageIO`+AOSP `ColorCutQuantizer`: `335.52 ms` | **`166×`** (`217×` vs Full) |
| **Java 24 / Android** | PNG | **61.73 ms** | Subsampled `ImageIO`+AOSP: `192.38 ms` | Full `ImageIO`+AOSP `ColorCutQuantizer`: `201.76 ms` | **`3.12×`** (`3.27×` vs Full) |

#### Multi-Resolution Scaling Summary (C99 Native, `256px` → `4K`, Median ms)

| Resolution | Base JPEG (`FP` vs `turbo 1/8` / `1/1`) | Prog JPEG (`FP` vs `turbo 1/8` / `1/1`) | PNG (`FP` zero-FB vs `libpng 1.6.59`) |
|---|---:|---:|---:|
| `256px` | **0.061 ms** vs `0.076` / `0.206 ms` (`1.25×` / `3.4×`) | **0.038 ms** vs `0.189` / `0.324 ms` (`5.0×` / `8.5×`) | **0.462 ms** vs `0.494 ms` (`1.07×`) |
| `512px` | **0.147 ms** vs `0.216` / `0.572 ms` (`1.47×` / `3.9×`) | **0.066 ms** vs `0.893` / `1.285 ms` (`13.5×` / `19.5×`) | `1.639 ms` vs **1.452 ms** (`0.89×`) |
| `1024px` | **0.305 ms** vs `0.762` / `2.074 ms` (`2.50×` / `6.8×`) | **0.149 ms** vs `3.402` / `4.720 ms` (`22.8×` / `31.7×`) | `5.391 ms` vs **5.134 ms** (`0.95×`) |
| `1920px` (1080p) | **0.733 ms** vs `2.128` / `6.979 ms` (`2.90×` / `9.5×`) | **0.398 ms** vs `9.988` / `14.926 ms` (`25.1×` / `37.5×`) | `17.491 ms` vs **16.812 ms** (`0.96×`) |
| `3840px` (4K) | **1.992 ms** vs `6.438` / `28.945 ms` (`3.23×` / `14.5×`) | **1.431 ms** vs `31.911` / `53.703 ms` (`22.3×` / `37.5×`) | **57.650 ms** vs `61.475 ms` (`1.07×`) |

*(PNG candid note: because PNG compresses every pixel through sequential row-filtered DEFLATE, no compressed-domain DCT shortcut exists. Our streaming NEON unfilterer with `INF_FAST_BITS=11` and Direct-L1 fusion matches `libpng 1.6.59` within ±5–11% at intermediate sizes and edges it by `1.07×` at 4K where avoiding a `33 MB` RGBA framebuffer saves memory bandwidth, while beating higher-level ecosystem stacks by `1.16×–3.12×`.)*

---

## 7. Negative Results, Threats to Validity & Limitations

1. **Asymmetric `YCoCg-R` Lattices Lose:** Halving `Cg` degrades `ΔE₀₀` across all `K` (`+0.1110` to `+0.7301`, `p = 0.00098–0.02309`).
2. **Count-Only `16 KiB` GPU Histograms (`GPU TG Cnt`):** Omitting RGB accumulators degrades `ΔE₀₀` by `+0.54` to `+1.07` vs. `CIELAB` (`0/14` wins at `K=64, 128`).
3. **Our Own `Oklab-asinh`/`Oklab-CE` Lost to `DIN99d`:** Published `DIN99d` (2002) beats both in local `STRESS`, speed (`31.66 ns`), `CIEDE2000` RMSE, and `CAM16-UCS` RMSE.
4. **`SparseAC-DC` Is Statistically Neutral on Natural DSLR Photos:** Once double-counting is eliminated, `cap=32` shows `Δ = +0.0030 ΔE₀₀` (`p = 0.685`) on natural photos (benefits are concentrated on sub-8×8 synthetic/UI accents).
5. **Progressive `Al = 1` Midpoint Bias (`+1`) Tints Pure Grayscale:** Adding `+1` midpoint rounding to shifted `Cb/Cr` DC values introduced `+1.43 ΔE₀₀` tint on monochrome JPEGs; keeping `al_bias = 0` restored exact chromatic neutrality (`−0.018 ΔE₀₀`).
6. **`SyncDC-JPEG` Scope:** Grayscale (`[Y,Y,Y,Y]`, `P=4`) has flat mask autocorrelation (`0/7` blind hits, automatic exact single-thread fallback); multi-image offline batch throughput favors `T=1` decoders across cores.
7. **PNG Remains DEFLATE-Bound:** Unlike JPEG (where DC-only and `Al <= 1` scans skip AC coefficients), PNG requires sequential DEFLATE decompression of all scanlines; `libfastpalette` eliminates the framebuffer and beats ecosystem wrappers (`1.16×–3.12×`), but absolute 4K latency (`~58 ms`) remains bounded by zlib inflate speed.
8. **Single-Host Scope:** Timings reflect one Apple M3 macOS host; mobile big.LITTLE ARM SoCs and smart-TV Cortex-A53 cores will shift exact thread-scaling and GPU crossover thresholds.

---

## 8. Related Work & Reproducibility

**References:** Cui et al. (2002), *Uniform colour spaces based on the DIN99 colour-difference formula*, Color Res. Appl. 27(4); Sharma, Wu, & Dalal (2005), *The CIEDE2000 color-difference formula*, Color Res. Appl. 30(1); Ottosson (2020), *Oklab*; Safdar et al. (2017), *`JzAzBz`*, Optics Express; Li et al. (2017), *`CAM16-UCS`*, Color Res. Appl.; Klein & Wiseman (2003), *Parallel Huffman decoding with applications to JPEG files*, The Computer Journal; Celebi (2023), AI Review; Bounds et al. (2024), J. Electron. Imaging; Rodríguez-Corominas et al. (2025), Multimedia Systems.

**Reproduce & Inspect:**
- **Raw 5-Ecosystem Multi-Size Benchmark Data:** [`benchmarks/results_v020.json`](../benchmarks/results_v020.json)
- **Live Native TV Halo Studio:** `make && python3 demos/tv_halo_studio/server.py` (or static web build at [`docs/index.html`](../docs/index.html))
- **Core Correctness, Bit-Exactness, Sanitizers & Leaks:** `make clean all test asan node && leaks --atExit -- ./build/test_core`
