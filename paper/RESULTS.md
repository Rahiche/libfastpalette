# Verified Experimental Summary

Full methodology, ablation proofs, negative results, and statistical protocols live in [`CONFERENCE_PAPER.md`](./CONFERENCE_PAPER.md). Raw multi-size JSON data across all 5 ecosystems lives in [`../benchmarks/results_v020.json`](../benchmarks/results_v020.json).

---

## 1. 5-Ecosystem Head-to-Head Shootout (4K UHD `3840×2160`, `K = 16`, `DIN99d`)

All timings measure the **complete end-to-end pipeline** (`encoded_bytes -> 16-color palette`, median wall-clock ms after warmup on Apple M3):

| Ecosystem | Format | **`libfastpalette`** | Fastest Real Rival | Other Popular Rivals | Speedup vs Fastest Rival |
|---|---|---:|---:|---|---:|
| **C / C++** | Base JPEG (`757 KB`) | **1.99 ms** (`T=4`) | `libjpeg-turbo 1/8`: `6.44 ms` | `libjpeg-turbo 1/1`: `28.95 ms` | **`3.23×`** (`14.5×` vs 1/1) |
| **C / C++** | Prog JPEG (`957 KB`) | **1.43 ms** (`T=1/4`) | `libjpeg-turbo 1/8`: `31.91 ms` | `libjpeg-turbo 1/1`: `53.70 ms` | **`22.3×`** (`37.6×` vs 1/1) |
| **C / C++** | PNG (`14.25 MB`) | **57.65 ms** | `libpng 1.6.59`: `61.48 ms` | Zero framebuffer | **`1.07×`** |
| **Swift / Apple** | Base JPEG | **1.98 ms** (`T=4`) | `ImageIO` 112px+MMCQ: `5.55 ms` | Metal `CIKMeans` GPU: `21.92 ms` | **`2.80×`** (`11.1×` vs GPU) |
| **Swift / Apple** | Prog JPEG | **1.60 ms** (`T=1`) | `ImageIO` 112px+MMCQ: `10.64 ms` | Metal `CIKMeans` GPU: `26.94 ms` | **`6.67×`** (`16.9×` vs GPU) |
| **Swift / Apple** | PNG | **59.72 ms** | `ImageIO` 112px+MMCQ: `72.94 ms` | Metal `CIKMeans` GPU: `89.45 ms` | **`1.22×`** (`1.50×` vs GPU) |
| **Python 3** | Base JPEG | **2.01 ms** (`T=4`) | `Pillow draft+MMCQ`: `9.16 ms` | Rust `modern_colorthief`: `713.0 ms` | **`4.57×`** (`355×` vs Rust) |
| **Python 3** | Prog JPEG | **1.47 ms** (`T=4`) | `Pillow draft+MMCQ`: `31.88 ms` | Rust `modern_colorthief`: `721.8 ms` | **`21.7×`** (`491×` vs Rust) |
| **Python 3** | PNG | **62.28 ms** | `Pillow+MMCQ`: `72.55 ms` | Rust `modern_colorthief`: `734.0 ms` | **`1.16×`** (`11.8×` vs Rust) |
| **Node.js (N-API)** | Base JPEG | **2.02 ms** (`T=4`) | `sharp`+quantize: `8.72 ms` | `colorthief`: `167.9 ms` · `node-vibrant`: `289.6 ms` | **`4.32×`** (`143×` vs Vibrant) |
| **Node.js (N-API)** | Prog JPEG | **1.46 ms** (`T=4`) | `sharp`+quantize: `36.97 ms` | `colorthief`: `208.1 ms` · `node-vibrant`: `386.2 ms` | **`25.4×`** (`265×` vs Vibrant) |
| **Node.js (N-API)** | PNG | **61.42 ms** | `sharp`+quantize: `76.72 ms` | `colorthief`: `224.5 ms` · `node-vibrant`: `342.5 ms` | **`1.25×`** (`5.58×` vs Vibrant) |
| **Java 24 / Android** | Base JPEG | **1.99 ms** (`T=4`) | Subsampled+AOSP: `32.82 ms` | Full `ImageIO`+AOSP: `43.03 ms` | **`16.5×`** (`21.6×` vs Full) |
| **Java 24 / Android** | Prog JPEG | **1.55 ms** (`T=4`) | Subsampled+AOSP: `257.51 ms` | Full `ImageIO`+AOSP: `335.52 ms` | **`166×`** (`217×` vs Full) |
| **Java 24 / Android** | PNG | **61.73 ms** | Subsampled+AOSP: `192.38 ms` | Full `ImageIO`+AOSP: `201.76 ms` | **`3.12×`** (`3.27×` vs Full) |

- **1080p Highlights:** Progressive JPEG **`0.40–0.46 ms`** across all 5 ecosystems (`25.1×` vs `libjpeg-turbo 1/8`, `8.0×` vs Apple `ImageIO`, `27.5×` vs `Pillow+draft`, `28.2×` vs `sharp`, `156×` vs AOSP); Baseline JPEG **`0.71–0.82 ms`**.
- **All-slice bit-exact audit (`100` real non-RST Baseline JPEGs across `4:2:0`, `4:2:2`, `4:4:4`):** **`300 / 300` (`100.0%`)** blind seam lock-in at `512 B` burn-in, **`100 / 100` `memcmp == 0` bit-exact passes**.
- **Progressive `Al <= 1` Early-Exit Fidelity (`15` real photos):** `+0.073 ΔE₀₀` mean difference (`14×` below JND), `−0.018 ΔE₀₀` on pure grayscale (`al_bias = 0`).

---

## 2. `DIN99d` vs Modern Perceptual Spaces (`n = 33` Unseen Real Color DSLR Photos)

Exact DP Wilcoxon signed-rank tests with Holm–Bonferroni correction (coprime dense stride `st=19`, verified within `±0.0042 ΔE₀₀` of all `589,824 px`):

| Clustering Space | Local `[0.5..5.0]` `STRESS` | Speed (`ns/color`) | `K=8` `ΔE₀₀` / `CAM16` | `K=16` `ΔE₀₀` / `CAM16` | `K=64` `ΔE₀₀` / `CAM16` |
|---|---:|---:|---:|---:|---:|
| **`DIN99d` (Cui 2002)** | **12.14** | 31.66 ns | **5.5158** / 14.15 | **4.0230** / 10.58 | **2.5092** / 6.82 |
| `Oklab` (2020) | 26.03 | 11.87 ns | 6.0941 / 15.58 | 4.5282 / 11.70 | 2.7378 / 7.40 |
| `CIELAB` (D65) | 31.28 | 12.69 ns | 5.5247 / 14.40 | 4.0836 / 10.91 | 2.5518 / 7.19 |
| `JzAzBz@203` (2017) | 27.73 | 80.42 ns | 5.5934 / 14.36 | 4.0972 / 10.82 | 2.5868 / 7.04 |
| `CAM16-UCS` (2017) | 34.65 | 188.15 ns | 6.4241 / **12.24** | 4.6430 / **9.42** | 2.7931 / **6.16** |

Inside our **64 KiB 4-bit L1 lattice**, `l1_din99d` cuts `l1_ok`'s error by **`−0.5670 ΔE₀₀` at `K=8` (`holm_p = 7.86×10⁻⁷`)** and **`−0.4373 ΔE₀₀` at `K=16` (`holm_p = 8.15×10⁻⁸`)** — statistically tying the **`847 KiB` 5-bit `CIELAB` lattice** at `K=8, 16` (`holm_p = 0.363`).

---

## 3. Division-Free NEON `AmbiL1` & `SparseAC-DC`

- **`AmbiL1` (32-zone NV12 TV Halo, NEON):**
  - **1080p (`120f`):** `FAST_128K` = **`88.42 µs/f` (`11,310 FPS`, `1.06%` of 120 Hz)** (`1.453 ΔE₀₀` vs `4.854` for linear-RGB); `TRILIN_38K` = **`152.28 µs/f` (`6,567 FPS`, `0.442 ΔE₀₀`)**; Auto-Letterbox probe = **`0.60 µs/f`**.
  - **4K UHD (`16f`):** `FAST_128K` = **`220.69 µs/f` (`4,531 FPS`)**; `TRILIN_38K` = **`464.44 µs/f` (`2,153 FPS`)**; Auto-Letterbox probe = **`0.50 µs/f`**.
- **`SparseAC-DC` (`cap=32`):** Recovers 3×3 cyan neon micro-accents **`8.9×–34.7×`** (`67.40 → 1.94 ΔE₀₀` on 4:4:4; `72.86 → 8.22 ΔE₀₀` on 4:2:0) at `< 0.12 ms` overhead, while remaining strictly statistically neutral (`Δ = +0.0030 ΔE₀₀`, `p = 0.685`) on full-frame real DSLR photography.
