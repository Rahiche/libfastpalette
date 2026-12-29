#!/usr/bin/env bash
# Zero-Gradle reproducible builder for libfastpalette physical Android instrumentation APKs
# Compiles libfpbench_jni.so for arm64-v8a & armeabi-v7a using Android NDK clang,
# bundles real androidx.palette:palette:1.0.0 + exact 15 benchmark images, and produces app.apk + test.apk.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
SDK="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
BT="$SDK/build-tools/35.0.0"
PLATFORM="$SDK/platforms/android-35/android.jar"
NDK="$SDK/ndk/27.0.12077973/toolchains/llvm/prebuilt/darwin-x86_64/bin"
DEPS="/tmp/fp_android_deps"
CORPUS="${1:-$HOME/.gemini/antigravity/scratch/fast_palette/research_lab/corpus/audit_extra/bench_sizes}"
OUT="/tmp/fp_android_build"
rm -rf "$OUT"
mkdir -p "$DEPS" "$OUT/jni/arm64-v8a" "$OUT/jni/armeabi-v7a" "$OUT/app_cls" "$OUT/test_cls" "$OUT/app_dex" "$OUT/test_dex" "$OUT/assets/bench_sizes"

# Fetch official AndroidX Palette & Instrumentation Runner deps if not cached
fetch_aar_jar() {
  local name="$1" url="$2"
  if [ ! -f "$DEPS/$name.jar" ]; then
    curl -fsSL -o "$DEPS/$name.aar" "$url"
    unzip -oq -p "$DEPS/$name.aar" classes.jar > "$DEPS/$name.jar"
  fi
}
fetch_jar() {
  local name="$1" url="$2"
  if [ ! -f "$DEPS/$name.jar" ]; then
    curl -fsSL -o "$DEPS/$name.jar" "$url"
  fi
}
fetch_aar_jar palette   "https://dl.google.com/dl/android/maven2/androidx/palette/palette/1.0.0/palette-1.0.0.aar"
fetch_aar_jar core      "https://dl.google.com/dl/android/maven2/androidx/core/core/1.9.0/core-1.9.0.aar"
fetch_jar     collection "https://dl.google.com/dl/android/maven2/androidx/collection/collection/1.2.0/collection-1.2.0.jar"
fetch_jar     annotation "https://dl.google.com/dl/android/maven2/androidx/annotation/annotation/1.6.0/annotation-1.6.0.jar"
fetch_aar_jar runner    "https://dl.google.com/dl/android/maven2/androidx/test/runner/1.5.2/runner-1.5.2.aar"
fetch_aar_jar monitor   "https://dl.google.com/dl/android/maven2/androidx/test/monitor/1.6.1/monitor-1.6.1.aar"
fetch_aar_jar tracing   "https://dl.google.com/dl/android/maven2/androidx/tracing/tracing/1.1.0/tracing-1.1.0.aar"
fetch_aar_jar storage   "https://dl.google.com/dl/android/maven2/androidx/test/services/storage/1.4.2/storage-1.4.2.aar"
fetch_jar     junit     "https://repo1.maven.org/maven2/junit/junit/4.13.2/junit-4.13.2.jar"
fetch_jar     hamcrest  "https://repo1.maven.org/maven2/org/hamcrest/hamcrest-core/1.3/hamcrest-core-1.3.jar"
fetch_jar     kotlin-stdlib "https://repo1.maven.org/maven2/org/jetbrains/kotlin/kotlin-stdlib/1.9.24/kotlin-stdlib-1.9.24.jar"

SRCS=(
  "$REPO_ROOT/src/fast_palette.c"
  "$REPO_ROOT/src/fp_quantize.c"
  "$REPO_ROOT/src/fp_oklab_pca.c"
  "$REPO_ROOT/src/fp_jpeg.c"
  "$REPO_ROOT/src/fp_syncdc.c"
  "$REPO_ROOT/src/fp_png.c"
  "$REPO_ROOT/src/fp_extra_formats.c"
  "$REPO_ROOT/src/fp_ambil1.c"
  "$REPO_ROOT/benchmarks/mobile/android/fp_jni.c"
)

echo "[1/5] Compiling libfpbench_jni.so for arm64-v8a & armeabi-v7a (NDK 27 clang -O3)..."
"$NDK/aarch64-linux-android24-clang" -O3 -std=c99 -fPIC -shared -Wall -Wextra \
  -I"$REPO_ROOT/include" -I"$REPO_ROOT/src" "${SRCS[@]}" -lm -o "$OUT/jni/arm64-v8a/libfpbench_jni.so"
"$NDK/armv7a-linux-androideabi24-clang" -O3 -std=c99 -fPIC -shared -Wall -Wextra \
  -I"$REPO_ROOT/include" -I"$REPO_ROOT/src" "${SRCS[@]}" -lm -o "$OUT/jni/armeabi-v7a/libfpbench_jni.so"

echo "[2/5] Compiling Java sources (host app + AndroidX Palette test)..."
javac --release 11 -cp "$PLATFORM" -d "$OUT/app_cls" \
  "$REPO_ROOT/benchmarks/mobile/android/FastPaletteJNI.java"

javac --release 11 -cp "$PLATFORM:$OUT/app_cls:$DEPS/palette.jar:$DEPS/core.jar:$DEPS/collection.jar:$DEPS/annotation.jar:$DEPS/runner.jar:$DEPS/monitor.jar:$DEPS/junit.jar:$DEPS/hamcrest.jar:$DEPS/tracing.jar" \
  -d "$OUT/test_cls" "$REPO_ROOT/benchmarks/mobile/android/FastPaletteBenchTest.java"

echo "[3/5] Dexing bytecode with d8..."
"$BT/d8" --min-api 24 --lib "$PLATFORM" --output "$OUT/app_dex" $(find "$OUT/app_cls" -name '*.class')
"$BT/d8" --min-api 24 --lib "$PLATFORM" --classpath "$OUT/app_cls" --output "$OUT/test_dex" \
  $(find "$OUT/test_cls" -name '*.class') \
  "$DEPS/palette.jar" "$DEPS/core.jar" "$DEPS/collection.jar" "$DEPS/annotation.jar" \
  "$DEPS/runner.jar" "$DEPS/monitor.jar" "$DEPS/junit.jar" "$DEPS/hamcrest.jar" \
  "$DEPS/tracing.jar" "$DEPS/storage.jar" "$DEPS/kotlin-stdlib.jar"

echo "[4/5] Packaging app.apk & test.apk (embedding exact 15 benchmark images)..."
cp "$CORPUS"/s01_tokyo_*.jpg "$CORPUS"/s01_tokyo_*.png "$OUT/assets/bench_sizes/"

# Link minimal APKs via aapt2
"$BT/aapt2" link -o "$OUT/app_unaligned.apk" -I "$PLATFORM" \
  --manifest "$REPO_ROOT/benchmarks/mobile/android/AppManifest.xml"
"$BT/aapt2" link -o "$OUT/test_unaligned.apk" -I "$PLATFORM" \
  --manifest "$REPO_ROOT/benchmarks/mobile/android/TestManifest.xml" \
  -A "$OUT/assets"

# Add classes.dex and native libs into app.apk
(cd "$OUT/app_dex" && zip -q "$OUT/app_unaligned.apk" classes*.dex)
(cd "$OUT" && mkdir -p lib && cp -r jni/* lib/ && zip -q -0 "$OUT/app_unaligned.apk" lib/arm64-v8a/libfpbench_jni.so lib/armeabi-v7a/libfpbench_jni.so)
(cd "$OUT/test_dex" && zip -q "$OUT/test_unaligned.apk" classes*.dex)

echo "[5/5] Aligning & signing debug APKs..."
if [ ! -f "$OUT/debug.keystore" ]; then
  keytool -genkeypair -v -keystore "$OUT/debug.keystore" -storepass android -alias androiddebugkey \
    -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Android Debug,O=Android,C=US" >/dev/null 2>&1
fi

"$BT/zipalign" -f -p 4 "$OUT/app_unaligned.apk" "$OUT/app.apk"
"$BT/zipalign" -f -p 4 "$OUT/test_unaligned.apk" "$OUT/test.apk"
"$BT/apksigner" sign --ks "$OUT/debug.keystore" --ks-pass pass:android --key-pass pass:android "$OUT/app.apk"
"$BT/apksigner" sign --ks "$OUT/debug.keystore" --ks-pass pass:android --key-pass pass:android "$OUT/test.apk"

ls -lh "$OUT/app.apk" "$OUT/test.apk"
echo "ANDROID APKS READY: $OUT/app.apk & $OUT/test.apk"
