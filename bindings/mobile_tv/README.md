# Android NDK, Kotlin Multiplatform (KMP), React Native & Smart TV Integration

> **Note:** The files in this directory are ready-to-compile integration scaffolds for toolchains not bundled in our macOS CI runner (Android NDK / Gradle, React Native JSI / Nitro, Tizen / webOS / Raspberry Pi Hyperion). The underlying C99 core they call (`../../src/`) is compiled, sanitized (ASan/UBSan), and leak-checked on every commit.

## 1. Android / Kotlin (JNI via CMake)

Add `libfastpalette` as a subdirectory in your Android `CMakeLists.txt`:

```cmake
add_subdirectory(path/to/libfastpalette libfastpalette_build)
add_library(fastpalette_jni SHARED path/to/libfastpalette/bindings/mobile_tv/fast_palette_jni.c)
target_link_libraries(fastpalette_jni PRIVATE fastpalette_static log)
```

Unlike `androidx.palette` (which requires a full `BitmapFactory.decodeByteArray` decode before running Java MMCQ), `fast_palette_jni.c` accepts raw JPEG/PNG `ByteArray` directly and extracts a `DIN99d` perceptual palette without allocating a full-resolution `Bitmap`.

## 2. Kotlin Multiplatform (KMP)

- **Android target:** Link `fastpalette_jni` via CMake as above.
- **iOS / macOS / tvOS targets:** Use `fast_palette.def` with Kotlin/Native `cinterop` (or depend directly on this repo's `Package.swift` SwiftPM target).
- **JVM / Desktop target:** Use `bindings/java/FastPalette.java` (zero-JNI OpenJDK 24+ Panama FFM).

## 3. React Native (JSI / Nitro / TurboModules)

Drop `include/fast_palette.h` and `src/*.c` directly into your native C++ TurboModule / Nitro module (`~90 KB` compiled binary, zero `react-native-skia` or `Bitmap`/`UIImage` dependency) and call `fp_quantize_encoded` directly on an `ArrayBuffer`.

## 4. Smart TVs & Ambient LED Halos (Android TV, Tizen, webOS, Hyperion / WLED)

Use the `AmbiL1` C99 API (`fp_ambil1_create`, `fp_ambil1_extract_nv12`, `fp_ambil1_smoother_step`) directly on hardware-decoded planar `NV12` frames (`MediaCodec` / `V4L2` / `CVPixelBuffer` / HDMI grabber):

- **`FP_AMBI_MODE_FAST_128K`:** `127 µs` at 1080p (`1.52%` of a 120 Hz frame budget), `1.45 ΔE₀₀` — both faster and `3.34×` more accurate than linear-RGB zone averaging (`171.5 µs`, `4.85 ΔE₀₀`).
- **`FP_AMBI_MODE_TRILINEAR_38K`:** `378 µs` at 1080p, `0.44 ΔE₀₀` in `38.4 KiB` of pure-integer LUTs (fits inside L1 data cache on low-power Cortex-A53 smart-TV SoCs).
- For freestanding/embedded builds without POSIX threads, compile with `-DFP_NO_PTHREADS`.
