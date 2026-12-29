# Verified Experimental Summary

Full methodology, ablation proofs, negative results, and statistical protocols live in [`CONFERENCE_PAPER.md`](./CONFERENCE_PAPER.md) (v2.1).

## 1. `SyncDC-JPEG` — Bit-Exact Parallel Non-Restart Baseline JPEG Decoding

All timings cover the **complete end-to-end pipeline** (`encoded_bytes -> header/DHT/DQT parse -> EOI scan -> decode -> YCbCr->RGB -> FpHist -> 16-color palette`, Apple M3, 25 timed runs after warmup):

| 4K Non-RST JPEG (`DRI=0`) | `libjpeg-turbo 3.1.3` `1/8 DCT` | `SyncDC T=1` | **`SyncDC T=4` (cond-pool)** | Speedup vs `lj-t` | Bit-Exact |
|---|---:|---:|---:|---:|---:|
| `s01_tokyo` Q75 4:2:0 (`739 KB`) | 6.852 ms | 5.335 ms | **2.905 ms** | **`2.36×`** | 25/25 |
| `r01_forest` Q90 4:2:0 (`1290 KB`) | 9.712 ms | 7.194 ms | **3.577 ms** | **`2.72×`** | 25/25 |
| `s01_tokyo` Q85 4:4:4 (`1184 KB`) | 11.477 ms | 8.992 ms | **4.487 ms** | **`2.56×`** | 25/25 |
| `s07_alpine` Q90 4:2:0 (`1313 KB`) | 9.954 ms | 7.260 ms | **3.547 ms** | **`2.81×`** | 25/25 |

- **All-slice bit-exact audit (`100` real non-RST Baseline JPEGs across `4:2:0`, `4:2:2`, `4:4:4`):** **`300 / 300` (`100.0%`)** blind seam lock-in at `512 B` burn-in, **`0 / 100` `memcmp` failures**.
- **Paired balanced-4T `DRI=8` oracle (`17` segments `4/4/4/5`):** `2.600 ms` oracle vs `2.956 ms` `SyncDC T=4` (`+0.356 ms`, `+13.7%` without restart markers).
- **Throughput note:** `SyncDC-JPEG` targets single-image interactive tail latency; for multi-image offline batches, parallelize across images with `T=1` decoders.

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

## 3. `SparseAC-DC` & `AmbiL1`

- **`SparseAC-DC` (`cap=32`):** Recovers 3×3 cyan neon micro-accents **`8.9×–34.7×`** (`67.40 → 1.94 ΔE₀₀` on 4:4:4; `72.86 → 8.22 ΔE₀₀` on 4:2:0) at `< 0.12 ms` overhead, while remaining strictly statistically neutral (`Δ = +0.0030 ΔE₀₀`, `p = 0.685`) on full-frame real DSLR photography.
- **`AmbiL1` (32-zone NV12 TV Halo):** `127.0 µs` at 1080p (`1.52%` of 120 Hz budget, `1.453 ΔE₀₀`) vs `171.5 µs` (`4.854 ΔE₀₀`) for linear-RGB zone averaging; `38.4 KiB` pure-int trilinear hits **`0.442 ΔE₀₀`** in `377.5 µs`.
