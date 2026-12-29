# libfastpalette

**Sub-2 ms 4K perceptual color palettes and 11,300 FPS ambient TV halos — in one zero-dependency C99 library.**

[![CI](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml/badge.svg)](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml)
[![Live Demo](https://img.shields.io/badge/Live%20Demo-TV%20Halo%20Studio-10B981.svg)](https://rahiche.github.io/libfastpalette/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C99](https://img.shields.io/badge/C-C99%20Zero--Dep-00599C.svg)](#build--reproducibility-verification)
[![Paper](https://img.shields.io/badge/Research-Conference%20Paper-6C5CE7.svg)](paper/CONFERENCE_PAPER.md)

### [▶ Launch the Live Interactive TV Halo Studio & 5-Ecosystem Benchmark Explorer →](https://rahiche.github.io/libfastpalette/)

<p align="center">
  <a href="https://rahiche.github.io/libfastpalette/">
    <img src="https://raw.githubusercontent.com/Rahiche/libfastpalette/main/docs/assets/preview_halo_letterbox.png" alt="libfastpalette Live TV Halo Studio — Split-Screen AmbiL1 vs Classic RGB during 2.39:1 Cinema Letterbox" width="900" />
  </a>
</p>

Extract perceptually uniform **DIN99d** color palettes directly from **encoded JPEG, PNG, GIF, and BMP bytes** — without decoding a full framebuffer — or drive **32-zone 120 Hz ambient TV halos** directly from planar **NV12** video frames with automatic `0.60 µs` 2.39:1 cinema letterbox detection.

Zero external dependencies. Portable C99 with ready-to-use bindings for **C/C++**, **Swift (iOS / macOS / tvOS)**, **Python**, **Node.js (N-API)**, **Deno**, **Java 24+ (Panama FFM)**, and integration guides for **Android / KMP**, **React Native**, and **Smart TVs / Hyperion**. *(Using Flutter? See the companion pub.dev package [`fast_palette`](https://github.com/Rahiche/fast_palette).)*

---

## Head-to-Head Across 5 Ecosystems (4K UHD `3840×2160`, `K = 16`)

Measured end-to-end (`in-memory encoded_bytes → 16-color palette`, median wall-clock ms and full-`1/1` `CIEDE2000` RMSE on Apple M3; raw per-run samples, IQRs, 95% CIs, SHA-256 input hashes, and exact rival versions in [`paper/data/competitor_benchmarks_raw.json`](paper/data/competitor_benchmarks_raw.json)). C/C++ rows are **matched-work** (identical `DIN99d` quantizer); ecosystem rows are **end-to-end product pipelines**:

| Ecosystem | Format | **`libfastpalette`** (`ΔE₀₀`) | Fastest Rival (`ΔE₀₀`) | Other Popular Rivals (`ΔE₀₀`) | Speedup |
|---|---|---:|---:|---|---:|
| **C / C++ (Matched)** | 4K Prog JPEG | **1.52 ms** (`6.67`) | `libjpeg-turbo 3.1.3 1/8` (`32.50 ms`, `6.64`) | `libjpeg-turbo 1/1` (`56.22 ms`, `6.60`) | **`21.4×`** (`37.0×` vs 1/1) |
| **C / C++ (Matched)** | 4K Base JPEG | **2.02 ms** (`6.60`) | `libjpeg-turbo 3.1.3 1/8` (`6.76 ms`, `6.61`) | `libjpeg-turbo 1/1` (`30.08 ms`, `6.60`) | **`3.35×`** (`14.9×` vs 1/1) |
| **Swift 6.1 / Apple** | 4K Prog JPEG | **1.53 ms** (`6.67`) | `ImageIO` 112px+MMCQ (`11.83 ms`, `7.31`) | Metal `CIKMeans` (`27.49 ms`, `20.54`) · Full (`62.49 ms`, `7.47`) | **`7.72×`** (`17.9×` vs GPU) |
| **Swift 6.1 / Apple** | 4K Base JPEG | **2.04 ms** (`6.60`) | `ImageIO` 112px+MMCQ (`5.52 ms`, `7.28`) | Metal `CIKMeans` (`21.93 ms`, `20.41`) | **`2.71×`** (`10.8×` vs GPU) |
| **Python 3.14** | 4K Prog JPEG | **1.45 ms** (`6.67`) | `Pillow 13 draft()+MMCQ` (`31.97 ms`, `8.51`) | Rust `modern_colorthief` (`1,131.6 ms`, `7.68`) | **`22.0×`** (`780×` vs Rust) |
| **Python 3.14** | 4K Base JPEG | **2.06 ms** (`6.60`) | `Pillow 13 draft()+MMCQ` (`9.71 ms`, `8.58`) | Rust `modern_colorthief` (`772.8 ms`, `7.70`) | **`4.70×`** (`374×` vs Rust) |
| **Node.js v25 (N-API)** | 4K Prog JPEG | **1.50 ms** (`6.67`) | `sharp` (`libvips`)+MMCQ (`35.29 ms`, `7.22`) | `colorthief` (`212.4 ms`, `8.41`) · `node-vibrant` (`K=6`, `379.7 ms`, `19.12`) | **`23.5×`** (`252×` vs Vibrant) |
| **Node.js v25 (N-API)** | 4K Base JPEG | **1.97 ms** (`6.60`) | `sharp` (`libvips`)+MMCQ (`7.54 ms`, `7.21`) | `colorthief` (`172.7 ms`, `8.39`) · `node-vibrant` (`K=6`, `283.0 ms`, `19.08`) | **`3.83×`** (`144×` vs Vibrant) |
| **Java 24 / Android** | 4K Prog JPEG | **1.62 ms** (`6.67`) | Subsampled `ImageIO`+AOSP (`256.2 ms`, `7.50`) | Full `ImageIO`+AOSP (`432.1 ms`, `7.48`) | **`158.6×`** (`267×` vs Full) |
| **Java 24 / Android** | 4K Base JPEG | **1.99 ms** (`6.60`) | Subsampled `ImageIO`+AOSP (`32.71 ms`, `7.49`) | Full `ImageIO`+AOSP (`135.5 ms`, `7.47`) | **`16.5×`** (`68.2×` vs Full) |
| **All 5 Ecosystems** | 4K PNG (`15.4 MB`) | **71.2–74.5 ms** (`6.61`) | `ImageIO` (`67.6 ms`, `7.36`) · `libpng` (`74.2 ms`, `6.57`) · `Pillow` (`88.1 ms`) · `sharp` (`96.4 ms`) · `AOSP` (`205.7 ms`) | Zero 33 MB RGBA framebuffer\* | **`0.93×–2.77×`** |

At **1080p**, Progressive JPEG finishes in **`0.42–0.49 ms`** across all 5 ecosystems (`7.2×–143×` faster than rivals) and Baseline JPEG finishes in **`0.69–0.87 ms`**.

<p align="center">
  <a href="https://rahiche.github.io/libfastpalette/">
    <img src="https://raw.githubusercontent.com/Rahiche/libfastpalette/main/docs/assets/preview_shootout.png" alt="Interactive 5-Ecosystem Speed Shootout and Multi-Size Scaling Table" width="900" />
  </a>
</p>

---

## Core Innovations

| Innovation | What It Does | Audited Result |
|---|---|---|
| **Direct-L1 64 KiB + `SyncDC-JPEG`** | Parallel 4-thread decoding of legacy **non-restart (`DRI=0`)** Baseline JPEGs straight into `64 KiB` thread-local L1 bins + NEON merge | **`2.02 ms`** 4K / **`0.70 ms`** 1080p (`3.35×` vs `libjpeg-turbo 1/8`); **`492/495` (`99.39%`) blind locks** + `3/495` exact fallbacks, **`202/202` `memcmp == 0` bit-exact**\* |
| **Single-Pass Progressive `Al <= 1` Early Exit** | When Scan 0 is interleaved DC (`Ss=0, Se=0, Ah=0, Al<=1, ns==num_comps`), decodes straight into `FpL1Hist` skipping `~88%–92%` of bytes; auto-falls back to `dc_grid` otherwise | **`1.52 ms`** 4K / **`0.42 ms`** 1080p (**`21.4×–24.3×`** vs `libjpeg-turbo 1/8`); `+0.039 ΔE₀₀` vs `Al=0` DC on default `Q85` (`138`-file multi-encoder audit)\* |
| **`DIN99d` 64 KiB L1 Lattice** | Empirical pipeline integration of Cui et al. (2002) `DIN99d` inside deterministic oblique-PCA + Jancey `k`-means (`64 KiB` L1 cube) | **`−0.57 ΔE₀₀`** (`K=8`) and **`−0.44 ΔE₀₀`** (`K=16`) vs `Oklab` on 33 unseen real DSLR photos (`holm_p ≤ 7.86×10⁻⁷`); TOST-equivalent to `847 KiB` 5-bit `CIELAB` within `±0.05 ΔE₀₀` at `K=16`\* |
| **Division-Free NEON `AmbiL1` + Auto-Letterbox** | Direct planar **NV12 → Oklab** 32-zone extraction + `0.60 µs` 2.39:1 cinema bar detection + deadband-EMA scene-cut snap | `88.4 µs` at 1080p (`11,310 FPS`, `1.06%` of 120 Hz) and `220.7 µs` at 4K (`4,531 FPS`); `1.45` vs `4.85 ΔE₀₀` for linear-RGB averaging *(author-reported on M3)* |
| **`SparseAC-DC`** | Opt-in zero-double-count selective 8×8 IDCT for high-chroma micro-accents (`FP_FLAG_SPARSE_AC`) | TOST-equivalent to `cap=0` within `±0.05 ΔE₀₀` (`p_TOST = 4.27×10⁻⁴`) on held-out DSLR photos (`24/24` exact area); `8.9×–34.7×` synthetic 3×3 accent recovery *(author-reported)* |

---

## Run the Live Local TV Halo Studio (Native C99 Backend)

Watch a real video play with live 32-LED wall halo telemetry, split-screen `AmbiL1` vs Classic RGB letterbox rescue, interactive 5-ecosystem speed charts, and upload any JPEG/PNG to run live C99 `DIN99d` vs `Oklab` vs `Wu` extraction locally:

```bash
make all && python3 demos/tv_halo_studio/server.py
# Open http://127.0.0.1:8765/
```

---

## Quick Start by Ecosystem

### C / C++
```bash
make all && make test
```
```c
#include "fast_palette.h"

FpColor colors[16];
uint32_t count = 0;
FpImageInfo info;

fp_quantize_encoded(
    jpeg_bytes, jpeg_len, 16,
    FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, // DIN99d Direct-L1 + SyncDC-JPEG
    colors, &count, &info);

// 120 Hz Ambient TV Halo directly from planar NV12 with 0.60 us auto-letterbox crop:
FpAmbiL1 *ambi = fp_ambil1_create(FP_AMBI_BT709, FP_AMBI_MODE_FAST_128K);
FpAmbiCrop crop;
fp_ambil1_detect_crop_nv12(nv12_bytes, nv12_len, width, height, &crop);
FpAmbiZone zones[FP_AMBI_ZONES];
fp_ambil1_extract_nv12_crop(ambi, nv12_bytes, nv12_len, width, height, 4, &crop, zones);
```

### Swift (iOS / macOS / tvOS — Swift Package Manager)
Add `https://github.com/Rahiche/libfastpalette.git` in Xcode or `Package.swift`:
```swift
import FastPalette

let result = try FastPalette.extract(
    encoded: jpegData,
    maxColors: 16,
    space: .din99d,
    parallelJpeg: true
)
print(result.colors.map(\.hex))

// 120 Hz Ambient TV Halo directly from planar NV12:
let ambi = try AmbiL1Extractor(matrix: .bt709, mode: .fast128K)
let zones = try ambi.extractNV12(nv12Frame, width: 1920, height: 1080)
```

### Python (Zero Dependencies — No Pillow or NumPy Required)
```bash
make all && python3 bindings/python/tests/test_fastpalette.py
```
```python
import fastpalette as fp

res = fp.extract_encoded(open("photo_4k.jpg", "rb").read(), max_colors=16, space="din99d", parallel_jpeg=True)
print([c.hex for c in res.colors[:5]])

# 120 Hz Ambient TV Halo with automatic 2.39:1 letterbox cropping:
with fp.AmbiL1(matrix="bt709", mode="fast128k") as ambi:
    zones = ambi.extract_nv12(nv12_bytes, 1920, 1080, auto_crop=True)
```

### Node.js (Native N-API Addon — Zero npm Dependencies)
```bash
make node && node bindings/node/test.mjs
```
```js
import { readFileSync } from "node:fs";
import { extractEncoded } from "./bindings/node/index.mjs";

const res = extractEncoded(readFileSync("photo_4k.jpg"), {
  maxColors: 16,
  space: "din99d",
  parallelJpeg: true,
});
```

### Deno / TypeScript (`Deno.dlopen`)
```bash
make all && deno test --allow-ffi --allow-read bindings/deno/mod_test.ts
```

### Java 24+ / Kotlin (Panama FFM — Zero JNI)
```bash
make all
javac bindings/java/FastPalette.java bindings/java/TestFastPalette.java
java --enable-native-access=ALL-UNNAMED -cp bindings/java TestFastPalette
```

### Android NDK, Kotlin Multiplatform (KMP), React Native & Smart TVs
See [`bindings/mobile_tv/README.md`](bindings/mobile_tv/README.md) for the Android JNI bridge (`fast_palette_jni.c`), Kotlin/Native `cinterop` definition (`fast_palette.def`), React Native JSI / TurboModule guide, and `AmbiL1` Smart TV / Hyperion integration.

---

## Build & Reproducibility Verification

```bash
# Shared + static C99 libraries (~140 KB)
make all

# Core unit tests covering all 9 checked-in fixtures (SyncDC 4:2:0/4:2:2/4:4:4/gray/DRI8, Progressive Al=1/Al=2/ns=1, PNG, AmbiL1)
make test

# Strict AddressSanitizer + UndefinedBehaviorSanitizer
make asan

# Regenerate all exact DP Wilcoxon, Holm-Bonferroni, effect size, bootstrap CI, and TOST tables from paper/data/
make stats

# Freestanding / embedded build (no POSIX threads)
cc -O3 -std=c99 -DFP_NO_PTHREADS=1 -Iinclude -Isrc src/*.c tests/test_core.c -lm -o build/test_core_nopthread && ./build/test_core_nopthread

# CMake build + test
cmake -B build && cmake --build build && ctest --test-dir build
```

---

## Research Paper & Auditable Data

Every table, statistical test, negative result, and benchmark driver is checked in under `paper/` and `benchmarks/repro/`:

- **[Conference Paper (`paper/CONFERENCE_PAPER.md`)](paper/CONFERENCE_PAPER.md)**
- **[Auditable Experimental Summary (`paper/RESULTS.md`)](paper/RESULTS.md)**
- **[Recalculated Statistical Report (`paper/data/stats_report.md`)](paper/data/stats_report.md)**
- **[Corpus Manifest (`paper/data/corpus_manifest.csv`)](paper/data/corpus_manifest.csv)** & **[Provenance Guide (`paper/data/CORPUS_PROVENANCE.md`)](paper/data/CORPUS_PROVENANCE.md)**
- **[Raw 5-Ecosystem Competitor Benchmark JSON (`paper/data/competitor_benchmarks_raw.json`)](paper/data/competitor_benchmarks_raw.json)**

---

\* **Methodological Notes & Trade-Offs:**
- `SyncDC-JPEG` optimizes **single-image tail latency**; offline batch indexing should parallelize across files with `T=1` decoders. Grayscale and `DRI != 0` JPEGs automatically fall back to exact sequential decoding; `3/495` audited interior seams used exact continuation fallback while maintaining `202/202` (`100%`) bit-exactness.
- Progressive JPEG `Al <= 1` early exit applies strictly when Scan 0 is interleaved DC (`Ss=0, Se=0, Ah=0, Al<=1, ns==num_comps`, `width>=256 || height>=256`); non-interleaved (`ns=1`) and `Al >= 2` streams fall back automatically to `dc_grid` (`~25.8%` bytes skipped). On coarse `Q50` progressive JPEGs, `Al=1` shift rises to `+0.327 ΔE₀₀` vs `Al=0` DC (`+0.443` vs `1/1`).
- `DIN99d` leads `CIEDE2000` RMSE at all tested `K` and leads all non-CAM16 spaces on `CAM16-UCS` RMSE, while `CAM16-UCS` wins `CAM16-UCS` RMSE and `Oklab` wins `Oklab` RMSE; at `K = 64, 128`, 4-bit `l1_din99d` trails 5-bit `CIELAB` by `+0.062–0.107 ΔE₀₀`.
- PNG is DEFLATE-bound (no DCT shortcut exists); `libfastpalette` stays near parity with `libpng` (`0.87×–1.04×`) and Apple `ImageIO` (`0.93×` at 4K PNG, with `−0.75 ΔE₀₀` lower RMSE), while eliminating the 33 MB RGBA framebuffer and beating Python/Node/Java stacks (`1.18×–2.77×`).
- See [`paper/CONFERENCE_PAPER.md`](paper/CONFERENCE_PAPER.md) §7 for all negative results and single-host scope caveats.

## License

MIT — see [LICENSE](LICENSE).
