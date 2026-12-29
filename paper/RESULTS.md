# Auditable Experimental Summary

Full methodology, exact preconditions, negative results, and statistical protocols live in [`CONFERENCE_PAPER.md`](./CONFERENCE_PAPER.md). All raw per-image CSVs, per-run JSON samples, input manifests, and recalculated statistical tables live in [`paper/data/`](./data/) and can be regenerated with `make stats` (`python3 benchmarks/repro/analyze_stats.py`).

**Primary Host & Verification Fleet (10 Hardware Environments):** Primary analysis on Apple M3 (8 cores, macOS 26.3 `arm64`, Apple Clang 17.0.0 `-O3`, Swift 6.1.2, Python 3.14.3, Node.js v25.2.1, OpenJDK 24.0.1, `libjpeg-turbo 3.1.3`, `libpng 1.6.59`). Externally verified on **4 GCE Linux VMs** (Intel Sapphire Rapids, AMD EPYC Genoa, Google Axion Neoverse-V2, Ampere Altra; GCC 12/13, Clang 14/18, Valgrind `0` leaks) and **5 physical smartphones** on Firebase Test Lab (iPhone 16 Pro, iPhone SE 3, Galaxy S24, Pixel 9 Pro, Galaxy A05s). Raw external artifacts live in [`paper/data/cloud/`](./data/cloud/) and [`paper/data/mobile/`](./data/mobile/).

---

## 1. 5-Ecosystem Shootout (4K UHD `3840×2160`, `K = 16`)

Raw per-run timings, dispersion (`IQR` & 95% bootstrap CIs), SHA-256 input hashes, versions, and full-`1/1` `CIEDE2000` RMSE live in [`paper/data/competitor_benchmarks_raw.json`](./data/competitor_benchmarks_raw.json).

### 1A. Matched-Work Comparisons (C/C++ Native — Identical `DIN99d` `K = 16` Quantizer)

Timed boundary: in-memory `encoded_bytes → 16-color DIN99d palette` (`n = 15` runs after 3 warmups; decode + allocation + pixel conversion + quantization included; startup/disk I/O excluded).

| Format (`4K UHD`) | **`libfastpalette` Best** (Median ± IQR, `ΔE₀₀`) | `libjpeg-turbo 1/8` / `libpng` + `DIN99d` | `libjpeg-turbo 1/1` + `DIN99d` | Speedup vs. Fastest Rival |
|---|---|---:|---:|---:|
| Base JPEG (`757 KB`) | **2.015 ms** (`0.036`, `6.604`) (`T=4`) | `6.757 ms` (`0.057`, `6.606`) | `30.078 ms` (`0.452`, `6.596`) | **`3.35×`** (`14.9×` vs 1/1) |
| Prog JPEG (`957 KB`) | **1.518 ms** (`0.016`, `6.671`) (`T=1`) | `32.498 ms` (`1.063`, `6.643`) | `56.219 ms` (`0.982`, `6.598`) | **`21.4×`** (`37.0×` vs 1/1) |
| PNG (`15.37 MB`) | **71.159 ms** (`1.466`, `6.610`) (zero-FB) | `74.184 ms` (`0.575`, `6.574`) | — | `1.04×` *(near parity; zero FB)* |

### 1B. End-to-End Product-Pipeline Comparisons (Swift, Python, Node.js, Java 24)

Each rival runs its idiomatic decode + downscale/subsample + quantizer pipeline (`node-vibrant` emits `K = 6` semantic swatches; all others emit `K = 16`).

| Ecosystem | Format | **`libfastpalette` Best** (Median, IQR, `ΔE₀₀`) | Fastest Idiomatic Rival (Median, IQR, `ΔE₀₀`) | Other Popular Rivals (Median, `ΔE₀₀`) | Speedup vs. Fastest Rival |
|---|---|---|---|---|---:|
| **Swift 6.1** | Base JPEG | **2.035 ms** (`0.053`, **`6.604`**) | `ImageIO` 112px+MMCQ: `5.523 ms` (`0.352`, `7.285`) | Metal `CIKMeans`: `21.925 ms` (`20.41`) | **`2.71×`** (`10.8×` vs GPU) |
| **Swift 6.1** | Prog JPEG | **1.533 ms** (`0.060`, **`6.671`**) | `ImageIO` 112px+MMCQ: `11.828 ms` (`1.408`, `7.311`) | Metal `CIKMeans`: `27.489 ms` (`20.54`) | **`7.72×`** (`17.9×` vs GPU) |
| **Swift 6.1** | PNG | `73.022 ms` (`1.261`, **`6.610`**) | **`ImageIO` 112px+MMCQ: `67.603 ms`** (`1.181`, `7.363`) | Metal `CIKMeans`: `84.913 ms` (`20.23`) | `0.93×` *(near parity; `−0.75 ΔE₀₀`)* |
| **Python 3.14** | Base JPEG | **2.064 ms** (`0.034`, **`6.604`**) | `Pillow 13 draft()+MMCQ`: `9.707 ms` (`0.175`, `8.576`) | Rust `modern_colorthief`: `772.8 ms` (`7.702`) | **`4.70×`** (`374×` vs Rust) |
| **Python 3.14** | Prog JPEG | **1.451 ms** (`0.048`, **`6.671`**) | `Pillow 13 draft()+MMCQ`: `31.969 ms` (`0.313`, `8.512`) | Rust `modern_colorthief`: `1,131.6 ms` (`7.683`) | **`22.0×`** (`780×` vs Rust) |
| **Python 3.14** | PNG | **74.511 ms** (`0.522`, **`6.610`**) | `Pillow 13`+MMCQ: `88.132 ms` (`0.384`, `8.546`) | Rust `modern_colorthief`: `2,104.8 ms` (`7.672`) | **`1.18×`** (`28.2×` vs Rust) |
| **Node.js v25** | Base JPEG | **1.970 ms** (`0.033`, **`6.604`**) | `sharp` (`libvips`)+MMCQ: `7.536 ms` (`0.160`, `7.210`) | `colorthief`: `172.7 ms` (`8.391`) · `node-vibrant` (`K=6`): `283.0 ms` (`19.08`) | **`3.83×`** (`144×` vs Vibrant) |
| **Node.js v25** | Prog JPEG | **1.504 ms** (`0.161`, **`6.671`**) | `sharp` (`libvips`)+MMCQ: `35.287 ms` (`1.914`, `7.217`) | `colorthief`: `212.4 ms` (`8.413`) · `node-vibrant` (`K=6`): `379.7 ms` (`19.12`) | **`23.5×`** (`252×` vs Vibrant) |
| **Node.js v25** | PNG | **74.243 ms** (`0.541`, **`6.610`**) | `sharp` (`libvips`)+MMCQ: `96.392 ms` (`0.353`, `7.376`) | `colorthief`: `243.1 ms` (`8.108`) · `node-vibrant` (`K=6`): `385.7 ms` (`19.29`) | **`1.30×`** (`5.19×` vs Vibrant) |
| **Java 24 / AOSP** | Base JPEG | **1.987 ms** (`0.029`, **`6.604`**) | Subsampled+AOSP: `32.712 ms` (`0.241`, `7.491`) | Full+AOSP: `135.5 ms` (`7.467`) | **`16.5×`** (`68.2×` vs Full) |
| **Java 24 / AOSP** | Prog JPEG | **1.616 ms** (`0.036`, **`6.671`**) | Subsampled+AOSP: `256.236 ms` (`2.822`, `7.503`) | Full+AOSP: `432.1 ms` (`7.475`) | **`158.6×`** (`267×` vs Full) |
| **Java 24 / AOSP** | PNG | **74.180 ms** (`0.462`, **`6.610`**) | Subsampled+AOSP: `205.717 ms` (`1.557`, `7.467`) | Full+AOSP: `342.6 ms` (`7.493`) | **`2.77×`** (`4.62×` vs Full) |

- **1080p Highlights:** Progressive JPEG **`0.420–0.489 ms`** across all 5 ecosystems (`24.3×` vs `libjpeg-turbo 1/8`, `7.2×` vs Apple `ImageIO`, `28.9×` vs `Pillow+draft`, `26.6×` vs `sharp`, `142.8×` vs AOSP); Baseline JPEG **`0.685–0.869 ms`**.

### 1C. External Cross-Architecture Cloud & Physical Mobile Verification (4K UHD `3840×2160`)

All 4 cloud Linux VMs passed `12/12` checks (`gcc`/`clang` unit tests + ASan/UBSan, freestanding `-DFP_NO_PTHREADS=1`, Valgrind `0` leaks, Python/Node/Java24 bindings, `audit_colorspace`, `audit_syncdc` `82/82` bit-exact, `audit_progressive`). All 5 physical phones passed `5/5` SyncDC bit-exactness and produced **`0/75` hex swatch mismatches** across iOS and Android (`ΔE₀₀ = 6.60` Base, `6.67` Prog, `6.61` PNG).

| Hardware Environment | Arch / OS | 4K Base Best (`Speedup vs Rival`) | 4K Prog FP (`Speedup vs Rival`) | 4K PNG FP (`Speedup vs Rival`) |
|---|---|---:|---:|---:|
| **Google Axion** (`c4a-standard-8`, Neoverse-V2, 8 vCPU) | ARM64 / Ubuntu 24.04 | **2.56 ms** (`3.44×` vs `ljt 1/8`) | **2.19 ms** (`16.5×` vs `ljt 1/8`) | **75.95 ms** (`1.79×` vs `libpng`) |
| **AMD EPYC Genoa** (`c3d-standard-8`, 9B14, 8 vCPU) | x86\_64 / Debian 12 | **3.12 ms** (`2.93×` vs `ljt 1/8`) | **2.52 ms** (`19.2×` vs `ljt 1/8`) | **92.85 ms** (`1.68×` vs `libpng`) |
| **Intel Sapphire Rapids** (`c3-standard-8`, Xeon 8481C, 8 vCPU) | x86\_64 / Ubuntu 24.04 | **3.94 ms** (`2.72×` vs `ljt 1/8`) | **3.15 ms** (`17.3×` vs `ljt 1/8`) | **118.65 ms** (`1.79×` vs `libpng`) |
| **Ampere Altra** (`t2a-standard-2`, Neoverse-N1, 2 vCPU) | ARM64 / Ubuntu 24.04 | **6.95 ms** (`T=1`, `1.72×` vs `ljt 1/8`) | **2.77 ms** (`19.9×` vs `ljt 1/8`) | **110.89 ms** (`1.58×` vs `libpng`) |
| **iPhone 16 Pro** (`iPhone17,1`, Apple A18 Pro, 6c) | ARM64 / iOS 18.3.2 | **3.38 ms** (`1.71×` `ImageIO` / `9.7×` GPU) | **1.35 ms** (`6.80×` `ImageIO` / `27.3×` GPU) | `70.87 ms` (`0.95×` `ImageIO`, `−0.75 ΔE₀₀`) |
| **iPhone SE 3** (`iPhone14,6`, Apple A15 Bionic, 6c) | ARM64 / iOS 18.4 | **4.50 ms** (`1.48×` `ImageIO` / `8.4×` GPU) | **2.10 ms** (`5.87×` `ImageIO` / `21.4×` GPU) | `95.08 ms` (`0.89×` `ImageIO`, `−0.75 ΔE₀₀`) |
| **Samsung Galaxy S24** (`SC-51E`, Snapdragon 8 Gen 3, 8c) | ARM64 / Android 16 | **2.89 ms** (`3.07×` `androidx` / `8.14×` Full) | **2.54 ms** (`17.3×` `androidx` / `22.6×` Full) | **89.12 ms** (`1.29×` `androidx`, `−1.77 ΔE₀₀`) |
| **Google Pixel 9 Pro** (`caiman`, Tensor G4, 8c) | ARM64 / Android 15 | **6.51 ms** (`1.62×` `androidx` / `6.32×` Full) | **3.09 ms** (`19.2×` `androidx` / `27.8×` Full) | **110.46 ms** (`1.25×` `androidx`, `−1.77 ΔE₀₀`) |
| **Samsung Galaxy A05s** (`SM-A057G`, Snapdragon 680, 8c) | ARM64 / Android 15 | **14.08 ms** (`1.68×` `androidx` / `5.79×` Full) | **5.85 ms** (`21.9×` `androidx` / `30.1×` Full) | **194.62 ms** (`1.09×` `androidx`, `−1.77 ΔE₀₀`) |

*Portability & scheduling bugs caught by this multi-device run and fixed in `src/`: (1) AArch64-only NEON guard in `src/fp_quantize.c` and `src/fp_oklab_pca.c` caught by 32-bit Android `armeabi-v7a` builds; (2) 2-vCPU / `big.LITTLE` SyncDC spin-wait contention caught on `t2a-standard-2` and Android EAS, fixed via `sysconf(_SC_NPROCESSORS_ONLN) < 4` guard, bounded spin-then-`sched_yield()` waits, and a `40 KiB` minimum scan threshold in `src/fp_syncdc.c`.*

---

## 2. Reproducible Compressed-Domain Audits (`SyncDC-JPEG` & Progressive JPEG)

- **`SyncDC-JPEG` Seam Audit (`paper/data/syncdc_seam_audit.csv`, `202` JPEGs across `4:2:0`, `4:2:2`, `4:4:4`, grayscale, `DRI != 0`, `cjpeg`, `-optimize`, `Q30–Q95`, `ffmpeg MJPEG`, Apple `sips`):**
  - **`492 / 495` (`99.39%`) blind seam locks** across `165` eligible files + **`3 / 495` (`0.61%`) exact continuation fallbacks**, plus `37 / 37` clean sequential fallbacks (`15` grayscale, `16` `DRI != 0`, `6` progressive).
  - **165/165 eligible L1 histograms and 202/202 output palettes** matched sequential decoding. The other 37 files used serial fallback.
- **Multi-Encoder Progressive JPEG Audit (`paper/data/progressive_audit.csv`, `138` files across 9 variants):**
  - `100%` fast-path qualification on default `cjpeg Q85`, `cjpeg -optimize`, `Pillow 13`, `4:4:4`, grayscale, `Q50`, and custom interleaved `Al=0` (`88.2%–92.3%` bytes skipped).
  - Default `Q85 4:2:0` (`cjpeg`/`Pillow`): **`~24.8×–25.1×`** vs. `libjpeg-turbo 1/8` at `+0.0387 ΔE₀₀` vs. exact `Al = 0` DC (`+0.1266 ΔE₀₀` vs. full `1/1` IDCT); grayscale `+0.0041 ΔE₀₀`.
  - Low-quality `Q50` caveat: larger `q0` raises the `Al = 1` shift to `+0.3265 ΔE₀₀` vs. `Al = 0` DC (`+0.4427` vs. `1/1`).
  - Non-interleaved (`ns = 1`) and `Al = 2` scripts: **`100%` automatic `dc_grid` fallback** (`25.7%–25.9%` skipped, `9.2×–12.8×` vs. `libjpeg-turbo 1/8`, `−0.0001 ΔE₀₀` vs. `Al = 0` DC).

---

## 3. Empirical Perceptual-Space Pipeline Evaluation (`n = 33` Unseen Real Color DSLR Photos)

Recalculated from [`paper/data/colorspace_n33_per_image.csv`](./data/colorspace_n33_per_image.csv) and [`paper/data/colorspace_stress_summary.json`](./data/colorspace_stress_summary.json) (exact two-sided DP Wilcoxon + Holm–Bonferroni + TOST in [`paper/data/stats_report.md`](./data/stats_report.md)):

| Clustering Space (5-bit, `iters=8`) | Local `STRESS` | `ns/color` (IQR) | `K=8` (`ΔE₀₀` / `CAM16` / `Ok`) | `K=16` (`ΔE₀₀` / `CAM16` / `Ok`) | `K=64` (`ΔE₀₀` / `CAM16` / `Ok`) |
|---|---:|---:|---:|---:|---:|
| **`DIN99d` (Cui 2002)** | **12.14** | 28.49 (0.32) | **5.5158** / 14.15 / 0.03917 | **4.0230** / 10.58 / 0.02714 | **2.5092** / 6.82 / 0.01483 |
| `Oklab` (2020) | 26.03 | **10.68 (0.33)** | 6.0941 / 15.58 / **0.03617** | 4.5282 / 11.70 / **0.02490** | 2.7378 / 7.40 / **0.01372** |
| `CIELAB` (D65) | 31.28 | 12.58 (1.71) | 5.5247 / 14.40 / 0.03994 | 4.0836 / 10.91 / 0.02727 | 2.5518 / 7.19 / 0.01511 |
| `JzAzBz@203` (2017) | 27.73 | 72.67 (0.49) | 5.5934 / 14.36 / 0.03881 | 4.0972 / 10.82 / 0.02683 | 2.5868 / 7.04 / 0.01461 |
| `CAM16-UCS` (2017) | 34.65 | 169.77 (1.58) | 6.4241 / **12.24** / 0.05121 | 4.6430 / **9.42** / 0.03441 | 2.7931 / **6.16** / 0.01775 |

- **Metric-Qualified Summary:** `DIN99d` wins `CIEDE2000` RMSE at all `K` (significant vs. `CIELAB` at `K ≥ 16`, `holm_p ≤ 3.41×10⁻⁵`, and vs. `Oklab`/`JzAzBz@203`/`CAM16-UCS` at all `K`) and leads all non-CAM16 spaces on `CAM16-UCS` RMSE, while `CAM16-UCS` wins `CAM16-UCS` RMSE and `Oklab` wins `Oklab` RMSE.
- **64 KiB 4-bit L1 Lattice:** `l1_din99d` reduces `l1_ok`'s `CIEDE2000` RMSE by **`−0.5670` (`K=8`, `holm_p = 7.86×10⁻⁷`)** and **`−0.4373` (`K=16`, `holm_p = 8.15×10⁻⁸`)**. Against the `847 KiB` 5-bit `CIELAB` lattice, no significant difference is detected at `K = 16` (`+0.0145`, `holm_p = 0.363`, TOST-equivalent within `±0.05 ΔE₀₀` at `p_TOST = 0.0232`) or `K = 8` (`+0.0512`, `holm_p = 0.363`, TOST-equivalent within `±0.10 ΔE₀₀` at `p_TOST = 0.0104`); at `K = 64, 128`, 5-bit `CIELAB` is slightly lower (`+0.0621` / `+0.1067 ΔE₀₀`) while `l1_din99d` still beats 4-bit `l1_lab` (`holm_p ≤ 4.63×10⁻⁶`).

---

## 4. `SparseAC-DC` & Division-Free NEON `AmbiL1`

- **`SparseAC-DC` (`paper/data/sparse_ac_24_per_image.csv`, full-frame `589,824 px`, `st = 1`):** On held-out DSLR photos (`n = 14`), `cap = 32` shows no significant difference detected vs. `cap = 0` (`+0.0030 ΔE₀₀`, 95% CI `[-0.0112, +0.0202]`, `exact p = 0.6848`) and **TOST equivalence within `±0.05 ΔE₀₀` (`p_TOST = 4.27×10⁻⁴`)**, with `24/24` exact area conservation (`weight_exact = 1`). On synthetic 3×3 cyan neon accents *(author-reported)*, error drops `8.9×–34.7×` (`67.40 → 1.94 ΔE₀₀` on `4:4:4`; `72.86 → 8.22 ΔE₀₀` on `4:2:0`).
- **`AmbiL1` (32-zone NV12 TV Halo, NEON, *author-reported on Apple M3*):**
  - **1080p (`120f`):** `FAST_128K` = `88.42 µs/f` (`11,310 FPS`, `1.06%` of 120 Hz, `1.453 ΔE₀₀` vs. `4.854` for linear-RGB); `TRILIN_38K` = `152.28 µs/f` (`6,567 FPS`, `0.442 ΔE₀₀`); Auto-Letterbox probe = `0.60 µs/f`.
  - **4K UHD (`16f`):** `FAST_128K` = `220.69 µs/f` (`4,531 FPS`); `TRILIN_38K` = `464.44 µs/f` (`2,153 FPS`); Auto-Letterbox probe = `0.50 µs/f`.
