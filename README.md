# libfastpalette

**Sub-3 ms 4K perceptual color palettes and 120 Hz ambient TV lighting — in one ~134 KB zero-dependency C99 library.**

[![CI](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml/badge.svg)](https://github.com/Rahiche/libfastpalette/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![C99](https://img.shields.io/badge/C-C99%20Zero--Dep-00599C.svg)](#build-from-source)
[![Paper](https://img.shields.io/badge/Research-Conference%20Paper%20v2.1-6C5CE7.svg)](paper/CONFERENCE_PAPER.md)

Extract perceptually accurate color palettes directly from **encoded JPEG, PNG, GIF, and BMP bytes** — without decoding a full framebuffer — or compute **32-zone 120 Hz ambient TV halo colors** directly from planar **NV12** video frames.

Built in portable C99 with ready-to-use bindings for **C/C++**, **Swift (iOS / macOS / tvOS)**, **Python**, **Node.js (N-API)**, **Deno**, **Java 24+ (Panama FFM)**, and integration guides for **Android / KMP**, **React Native**, and **Smart TVs / Hyperion**. *(Looking for Flutter? See the companion pub.dev package [`fast_palette`](https://github.com/Rahiche/fast_palette).)*

---

## Why `libfastpalette`?

| Breakthrough | What It Does | Verified Result |
|---|---|---|
| **`SyncDC-JPEG`** | Bit-exact parallel decoding of legacy **non-restart (`DRI=0`)** Baseline JPEGs | **`2.7–2.9 ms`** on 4K JPEG across all 6 runtimes (`2.36×–2.81×` faster than SIMD `libjpeg-turbo 1/8 DCT`, `100/100` `memcmp == 0` bit-exact)\* |
| **`DIN99d` 64 KiB L1 Lattice** | Perceptual oblique-PCA clustering in Cui et al. (2002) `DIN99d` inside a 64 KiB L1 SIMD cube | **`−0.57 ΔE₀₀`** (`K=8`) and **`−0.44 ΔE₀₀`** (`K=16`) vs `Oklab` on 33 unseen real DSLR photos (`p ≤ 7.86×10⁻⁷`), tying an `847 KiB` 5-bit `CIELAB` lattice\* |
| **`SparseAC-DC`** | Zero-double-count selective 8×8 IDCT for high-chroma micro-accents | **`8.9×–34.7×`** tighter recovery on tiny 3×3 neon accents at `< 0.12 ms` overhead, statistically neutral on natural photos\* |
| **`AmbiL1`** | Direct planar **NV12 → Oklab** 32-zone extraction + deadband-EMA scene-cut snap | **`127 µs`** at 1080p (`1.52%` of a 120 Hz frame) — faster *and* `3.34×` more accurate than linear-RGB zone averaging (`1.45` vs `4.85 ΔE₀₀`)\* |
| **Zero Dependencies** | Self-contained C99 JPEG/PNG/GIF/BMP + quantizer + `AmbiL1` | **`134 KB`** shared library, `0` leaks (`leaks --atExit`), clean under `-fsanitize=address,undefined` |

---

## Cross-Ecosystem Performance (4K JPEG, `DIN99d`, `K = 16`)

Measured end-to-end (`encoded_bytes → 16-color DIN99d palette`) on identical **4K `3840×2160` JPEGs** (Apple M3, median of 15 runs after warmup):

| Ecosystem / Binding | 4K Baseline Q75 (`T=1`) | **4K Baseline Q75 (`SyncDC T=4`)** | **4K Progressive Q85** | Typical Ecosystem Baseline |
|---|---:|---:|---:|---|
| **C99 / C++** (`libfastpalette.a`) | 5.52 ms | **2.73 ms** | **3.76 ms** | `libjpeg-turbo 1/8 DCT`: `6.85 ms`\* |
| **Python 3** (`ctypes`, zero-dep) | 5.20 ms | **2.79 ms** | **3.72 ms** | Pillow decode + k-means: `~100–400 ms` |
| **Node.js** (native N-API addon) | 5.19 ms | **2.79 ms** | **3.65 ms** | `sharp`/`canvas` + JS quantizer |
| **Deno / TypeScript** (`Deno.dlopen`) | 4.95 ms | **2.87 ms** | **4.09 ms** | No external native runtime needed |
| **Java 24 / Kotlin** (Panama FFM, zero JNI) | 5.39 ms | **2.91 ms** | **3.90 ms** | `ImageIO.read`: `44.5 ms` / `355.3 ms` (`8.7×–94.3×`)\* |
| **Swift 6** (SwiftPM `iOS / macOS / tvOS`) | 6.85 ms | **2.85 ms** | **4.28 ms** | Apple `ImageIO` 112px thumb: `5.68 / 11.34 ms` (decode-only)\* |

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
    FP_FLAG_DEFAULT_FAST | FP_FLAG_PARALLEL_JPEG, // DIN99d + SyncDC-JPEG
    colors, &count, &info);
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

## Build from Source

```bash
# Shared + static C99 libraries (~134 KB)
make all

# Core unit tests (DIN99d round-trip, SyncDC bit-exactness, SparseAC area conservation, AmbiL1, PNG)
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

Every claim, negative result, statistical test (exact dynamic-programming Wilcoxon signed-rank with Holm–Bonferroni correction across 33 unseen real color DSLR photos), and ablation is documented in:

- **[Conference Paper v2.1 (`paper/CONFERENCE_PAPER.md`)](paper/CONFERENCE_PAPER.md)** — *Compressed-Domain Perceptual Color Extraction: Bit-Exact Parallel Non-Restart JPEG DC Decoding, Selective Micro-Accent IDCT, and Perceptual-Space Pareto Analysis*
- **[Verified Results Summary (`paper/RESULTS.md`)](paper/RESULTS.md)**

---

\* **Methodological Notes & Trade-Offs:**
- `SyncDC-JPEG` optimizes **single-image tail latency** (interactive image open, live theming); for bulk offline batches of many images, parallelize across images with `T=1` decoders (`libjpeg-turbo 8T` reaches `1.35 ms/img`). Grayscale and progressive JPEGs automatically fall back to exact single-thread decoding.
- `DIN99d`'s `0.50–0.58 ΔE₀₀` win over `Oklab` is visibly large (`> 0.5 JND`); its `0.04–0.06 ΔE₀₀` win over `CIELAB` is statistically overwhelming across `n = 33` real photos (`holm_p ≤ 3.41×10⁻⁵` at `K ≥ 16`) while also ranking #1 among non-CAM16 spaces on independent `CAM16-UCS` RMSE.
- `SparseAC-DC` is opt-in (`FP_FLAG_SPARSE_AC`): it recovers sub-8×8 micro-accents (`8.9×–34.7×`) while remaining statistically neutral (`p = 0.685`) on natural DSLR photography.
- See [`paper/CONFERENCE_PAPER.md`](paper/CONFERENCE_PAPER.md) §7 for all negative results and single-host scope caveats.

## License

MIT License — see [LICENSE](LICENSE).
