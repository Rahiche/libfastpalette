# libfastpalette

**Sub-2 ms 4K perceptual color palettes and 11,300 FPS ambient TV halos — in one zero-dependency C99 library.**

[![CI](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml/badge.svg)](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml)
[![Live Demo](https://img.shields.io/badge/Live%20Demo-TV%20Halo%20Studio-10B981.svg)](https://rahiche.github.io/libfastpalette/)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C99](https://img.shields.io/badge/C-C99%20Zero--Dep-00599C.svg)](#build-from-source)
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

Measured end-to-end (`encoded_bytes → 16-color DIN99d palette`, median wall-clock ms on Apple M3) against the **fastest real libraries** in each ecosystem ([full 256px → 4K raw JSON](benchmarks/results_v020.json)):

| Ecosystem | Format | **`libfastpalette`** | Fastest Real Rival | Popular Ecosystem Rivals | Speedup |
|---|---|---:|---:|---|---:|
| **Swift / Apple** | 4K Prog JPEG | **1.60 ms** | Apple `ImageIO` 112px+MMCQ (`10.64 ms`) | Metal `CIKMeans` GPU (`26.94 ms`) · Full (`45.48 ms`) | **`6.7×`** (`16.9×` vs GPU) |
| **Swift / Apple** | 4K Base JPEG | **1.98 ms** | Apple `ImageIO` 112px+MMCQ (`5.55 ms`) | Metal `CIKMeans` GPU (`21.92 ms`) | **`2.8×`** (`11.1×` vs GPU) |
| **Python 3** | 4K Prog JPEG | **1.47 ms** | `Pillow draft()+MMCQ` (`31.88 ms`) | `Pillow Full` (`64.78 ms`) · Rust `modern_colorthief` (`721.8 ms`) | **`21.7×`** (`491×` vs Rust CT) |
| **Python 3** | 4K Base JPEG | **2.01 ms** | `Pillow draft()+MMCQ` (`9.16 ms`) | Rust `modern_colorthief` (`713.0 ms`) | **`4.6×`** (`355×` vs Rust CT) |
| **Node.js** | 4K Prog JPEG | **1.46 ms** | `sharp` (`libvips`)+quantize (`36.97 ms`) | `colorthief` (`208.1 ms`) · `node-vibrant` (`386.2 ms`) | **`25.4×`** (`265×` vs Vibrant) |
| **Node.js** | 4K Base JPEG | **2.02 ms** | `sharp` (`libvips`)+quantize (`8.72 ms`) | `colorthief` (`167.9 ms`) · `node-vibrant` (`289.6 ms`) | **`4.3×`** (`143×` vs Vibrant) |
| **Java 24 / Android** | 4K Prog JPEG | **1.55 ms** | Subsampled `ImageIO`+AOSP (`257.5 ms`) | Full `ImageIO`+AOSP `Palette` (`335.5 ms`) | **`166×`** (`217×` vs Full) |
| **Java 24 / Android** | 4K Base JPEG | **1.99 ms** | Subsampled `ImageIO`+AOSP (`32.82 ms`) | Full `ImageIO`+AOSP `Palette` (`43.03 ms`) | **`16.5×`** (`21.6×` vs Full) |
| **C / C++ Native** | 4K Prog JPEG | **1.43 ms** | `libjpeg-turbo 3.1.3 1/8` (`31.91 ms`) | `libjpeg-turbo 1/1` (`53.70 ms`) | **`22.3×`** (`37.6×` vs 1/1) |
| **C / C++ Native** | 4K Base JPEG | **1.99 ms** | `libjpeg-turbo 3.1.3 1/8` (`6.44 ms`) | `libjpeg-turbo 1/1` (`28.95 ms`) | **`3.2×`** (`14.5×` vs 1/1) |
| **All 5 Ecosystems** | 4K PNG (`14 MB`) | **57.6–62.3 ms** | `libpng` (`61.5 ms`) · `ImageIO` (`72.9 ms`) · `Pillow` (`72.6 ms`) · `sharp` (`76.7 ms`) · `AOSP` (`192.4 ms`) | Zero RGBA framebuffer\* | **`1.07×–3.12×`** |

At **1080p**, Progressive JPEG finishes in **`0.40–0.46 ms`** across all 5 ecosystems (`8×–156×` faster than rivals) and Baseline JPEG finishes in **`0.71–0.82 ms`**.

<p align="center">
  <a href="https://rahiche.github.io/libfastpalette/">
    <img src="https://raw.githubusercontent.com/Rahiche/libfastpalette/main/docs/assets/preview_shootout.png" alt="Interactive 5-Ecosystem Speed Shootout and Multi-Size Scaling Table" width="900" />
  </a>
</p>

---

## Core Innovations

| Innovation | What It Does | Verified Result |
|---|---|---|
| **Direct-L1 64 KiB + `SyncDC-JPEG`** | Parallel 4-thread decoding of legacy **non-restart (`DRI=0`)** Baseline JPEGs straight into `64 KiB` thread-local L1 bins + NEON merge | **`1.99 ms`** 4K / **`0.73 ms`** 1080p (`3.2×` vs SIMD `libjpeg-turbo 1/8`, **`100/100` `memcmp == 0` bit-exact**)\* |
| **Single-Pass Progressive `Al <= 1` Early Exit** | Decodes Scan 0 DC directly into `FpL1Hist` with zero `dc_grid` allocation and skips `~87%` of AC/refinement bytes (`al_bias = 0` keeps grayscale exact) | **`1.43 ms`** 4K / **`0.40 ms`** 1080p (**`22.3×`** vs `libjpeg-turbo 1/8`) at only **`+0.073 ΔE₀₀`** across 15 photos\* |
| **`DIN99d` 64 KiB L1 Lattice** | Perceptual oblique-PCA clustering in Cui et al. (2002) `DIN99d` inside a 64 KiB L1 SIMD cube | **`−0.57 ΔE₀₀`** (`K=8`) and **`−0.44 ΔE₀₀`** (`K=16`) vs `Oklab` on 33 unseen real DSLR photos (`p ≤ 7.86×10⁻⁷`), tying an `847 KiB` 5-bit `CIELAB` lattice\* |
| **Division-Free NEON `AmbiL1` + Auto-Letterbox** | Direct planar **NV12 → Oklab** 32-zone extraction + `0.60 µs` 2.39:1 cinema bar detection + deadband-EMA scene-cut snap | **`88.4 µs`** at 1080p (**`11,310 FPS`**, `1.06%` of 120 Hz) and **`220.7 µs`** at 4K (**`4,531 FPS`**); `3.34×` more accurate than linear-RGB averaging (`1.45` vs `4.85 ΔE₀₀`)\* |
| **`SparseAC-DC`** | Zero-double-count selective 8×8 IDCT for high-chroma micro-accents (`FP_FLAG_SPARSE_AC`) | **`8.9×–34.7×`** tighter recovery on 3×3 neon accents at `< 0.12 ms`, statistically neutral on natural photos\* |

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
FpAmbiL1 *ambi = fp_ambil1_create(FP_YUV_BT709_LIMITED, FP_AMBI_FAST_128K);
FpCropRect crop;
fp_ambil1_detect_crop_nv12(y_plane, width, height, y_stride, &crop);
FpRgb8 zones[32];
fp_ambil1_extract_nv12_crop(ambi, y_plane, uv_plane, width, height,
                            y_stride, uv_stride, 4, &crop, zones);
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

## Build & Safety Verification

```bash
# Shared + static C99 libraries (~140 KB)
make all

# Core unit tests (DIN99d, Direct-L1, SyncDC bit-exactness, Progressive Al<=1, SparseAC, AmbiL1 + Auto-Crop, PNG)
make test

# Strict AddressSanitizer + UndefinedBehaviorSanitizer
make asan

# Freestanding / embedded build (no POSIX threads)
cc -O3 -std=c99 -DFP_NO_PTHREADS=1 -Iinclude -Isrc src/*.c -c

# CMake build
cmake -B build && cmake --build build && ctest --test-dir build
```

---

## Research Paper & Full Methodology

Every claim, negative result, statistical test (exact dynamic-programming Wilcoxon signed-rank with Holm–Bonferroni correction across 33 unseen real color DSLR photos), and 5-ecosystem shootout is documented in:

- **[Conference Paper (`paper/CONFERENCE_PAPER.md`)](paper/CONFERENCE_PAPER.md)**
- **[Verified Results Summary (`paper/RESULTS.md`)](paper/RESULTS.md)**
- **[Raw Multi-Size Benchmark JSON (`benchmarks/results_v020.json`)](benchmarks/results_v020.json)**

---

\* **Methodological Notes & Trade-Offs:**
- `SyncDC-JPEG` optimizes **single-image tail latency** (interactive image open, live theming); for bulk offline batches of many images, parallelize across images with `T=1` decoders (`libjpeg-turbo 8T` reaches `1.35 ms/img`). Grayscale Baseline JPEGs automatically fall back to exact single-thread decoding.
- Progressive JPEG `Al <= 1` early exit applies when Scan 0 carries all components' DC (`Ss=0, Se=0, Ah=0, Al<=1`), trading `+0.073 ΔE₀₀` (`14×` below JND, exact grayscale neutrality) for a `22.3×` speedup over `libjpeg-turbo 1/8`; non-interleaved or `Al > 1` progressive streams automatically fall back to full multi-scan DC accumulation.
- PNG is inherently DEFLATE-bound (no DCT shortcut exists); `libfastpalette` eliminates the full RGBA framebuffer and uses NEON row unfiltering, beating higher-level stacks by `1.16×–3.12×` and edging `libpng` by `1.07×` at 4K (`57.65` vs `61.48 ms`).
- `SparseAC-DC` is opt-in (`FP_FLAG_SPARSE_AC`): it recovers sub-8×8 micro-accents (`8.9×–34.7×`) while remaining statistically neutral (`p = 0.685`) on natural DSLR photography.
- See [`paper/CONFERENCE_PAPER.md`](paper/CONFERENCE_PAPER.md) §7 for all negative results and single-host scope caveats.

## License

MIT — see [LICENSE](LICENSE).
