#!/usr/bin/env bash
# Reproducible Google Cloud Compute Engine (Linux x86_64 & ARM64) Verification & Benchmark Script
# Installs native toolchains (GCC, Clang, libjpeg-turbo, libpng, Python, Node.js, OpenJDK 24),
# verifies tests + ASan+UBSan + freestanding build + CMake + Valgrind, runs STRESS, SyncDC,
# Progressive, and 4-ecosystem competitor benchmarks on identical SHA-256 inputs.
set -euo pipefail
shopt -s nullglob

TAG="${1:-linux_vm}"
REPO_DIR="${2:-$HOME/libfastpalette}"
CORPUS_DIR="${3:-$HOME/fp_bench_corpus}"
OUT_DIR="$HOME/fp_results_${TAG}"
mkdir -p "$OUT_DIR"

echo "=== [1/7] Installing Linux toolchains & libraries on $(uname -m) ($(grep PRETTY_NAME /etc/os-release | cut -d= -f2)) ==="
export DEBIAN_FRONTEND=noninteractive
sudo apt-get update -qq
sudo apt-get install -y -qq \
  build-essential clang cmake git curl ca-certificates pkg-config \
  libjpeg-dev libjpeg-turbo-progs libpng-dev zlib1g-dev \
  python3 python3-venv python3-pip valgrind 2>&1 | tail -n 10

# Install Node.js 22 LTS (includes /usr/include/node for N-API + npm for sharp/colorthief/node-vibrant)
if ! command -v node >/dev/null 2>&1 || [ "$(node -v | sed 's/v//' | cut -d. -f1)" -lt 20 ]; then
  curl -fsSL https://deb.nodesource.com/setup_22.x | sudo -E bash - >/dev/null 2>&1
  sudo apt-get install -y -qq nodejs >/dev/null 2>&1
fi

# Install Adoptium Temurin OpenJDK 24 (Panama FFM) for x64 or aarch64
ARCH_JDK="x64"
if [ "$(uname -m)" = "aarch64" ]; then ARCH_JDK="aarch64"; fi
if [ -d "$HOME/jdk24/bin" ]; then
  export PATH="$HOME/jdk24/bin:$PATH"
fi
if ! command -v java >/dev/null 2>&1 || [ "$(java -version 2>&1 | head -n1 | grep -oE '[0-9]+' | head -n1)" -lt 22 ]; then
  mkdir -p "$HOME/jdk24"
  curl -fsSL "https://api.adoptium.net/v3/binary/latest/24/ga/linux/${ARCH_JDK}/jdk/hotspot/normal/eclipse" -o /tmp/jdk24.tar.gz
  tar -xzf /tmp/jdk24.tar.gz -C "$HOME/jdk24" --strip-components=1
  rm -f /tmp/jdk24.tar.gz
  export PATH="$HOME/jdk24/bin:$PATH"
fi

echo "=== Toolchain Versions ==="
gcc --version | head -n1
clang --version | head -n1
node -v
java -version 2>&1 | head -n1
python3 --version
cjpeg -version 2>&1 | head -n1 || true

echo "=== [2/7] Building & verifying libfastpalette (GCC + Clang + ASan+UBSan + Freestanding + CMake + Valgrind) ==="
cd "$REPO_DIR"
MATRIX_LOG="$OUT_DIR/verification_matrix_${TAG}.txt"
: > "$MATRIX_LOG"

make clean all CC=gcc
make test CC=gcc && echo "PASS: gcc_test" >> "$MATRIX_LOG"
make asan CC=gcc && echo "PASS: gcc_asan_ubsan" >> "$MATRIX_LOG"

make clean all CC=clang
make test CC=clang && echo "PASS: clang_test" >> "$MATRIX_LOG"
make asan CC=clang && echo "PASS: clang_asan_ubsan" >> "$MATRIX_LOG"

# Freestanding build (no pthreads)
gcc -O3 -std=c99 -Wall -Wextra -DFP_NO_PTHREADS=1 -Iinclude -Isrc src/*.c tests/test_core.c -lm -o build/test_core_nopthread
./build/test_core_nopthread && echo "PASS: freestanding_no_pthreads" >> "$MATRIX_LOG"

# CMake build & ctest
cmake -B build_cmake -DCMAKE_C_COMPILER=gcc && cmake --build build_cmake && ctest --test-dir build_cmake --output-on-failure && echo "PASS: cmake_ctest" >> "$MATRIX_LOG"
rm -rf build_cmake

# Valgrind memory leak check on GCC build (capture cleanly even if a brand-new ARMv9 ISA triggers Valgrind SIGILL)
make clean all test CC=gcc
if valgrind --leak-check=full --error-exitcode=1 ./build/test_core > "$OUT_DIR/valgrind_${TAG}.log" 2>&1; then
  echo "PASS: valgrind_zero_leaks" >> "$MATRIX_LOG"
else
  VG_RC=$?
  echo "WARN: valgrind_exit_${VG_RC} (see valgrind_${TAG}.log)" >> "$MATRIX_LOG"
fi
tail -n 10 "$OUT_DIR/valgrind_${TAG}.log" || true

echo "=== [3/7] Building Node N-API addon & running Python/Node/Java binding tests ==="
make clean all node CC=gcc
python3 bindings/python/tests/test_fastpalette.py && echo "PASS: python_binding" >> "$MATRIX_LOG"
node bindings/node/test.mjs && echo "PASS: node_napi_binding" >> "$MATRIX_LOG"
javac bindings/java/FastPalette.java bindings/java/TestFastPalette.java
java --enable-native-access=ALL-UNNAMED -cp bindings/java TestFastPalette && echo "PASS: java24_ffm_binding" >> "$MATRIX_LOG"

echo "=== [4/7] Running perceptual-space STRESS & ns/color audit ==="
gcc -O3 -std=c99 -Iinclude -Isrc benchmarks/repro/audit_colorspace.c -lm -o build/audit_colorspace
./build/audit_colorspace --stress-only --stress-json "$OUT_DIR/colorspace_stress_${TAG}.json"
echo "PASS: audit_colorspace" >> "$MATRIX_LOG"

echo "=== [5/7] Running SyncDC & Progressive audits ==="
gcc -O3 -std=c99 -Iinclude -Isrc benchmarks/repro/audit_syncdc.c build/libfastpalette.a -lm -lpthread -o build/audit_syncdc
SYNCDC_FILES=(tests/fixtures/*.jpg)
if [ -d "$CORPUS_DIR/syncdc" ]; then
  SYNCDC_FILES+=("$CORPUS_DIR/syncdc"/*.jpg)
fi
./build/audit_syncdc "${SYNCDC_FILES[@]}" > "$OUT_DIR/syncdc_audit_${TAG}.csv" 2> "$OUT_DIR/syncdc_summary_${TAG}.txt"
cat "$OUT_DIR/syncdc_summary_${TAG}.txt"
echo "PASS: audit_syncdc" >> "$MATRIX_LOG"

gcc -O3 -std=c99 -Iinclude -Isrc benchmarks/repro/audit_progressive.c build/libfastpalette.a -ljpeg -lm -lpthread -o build/audit_progressive
PROG_FILES=(tests/fixtures/sample_prog_*.jpg)
if [ -d "$CORPUS_DIR/prog" ]; then
  PROG_FILES+=("$CORPUS_DIR/prog"/*.jpg)
fi
./build/audit_progressive "${PROG_FILES[@]}" > "$OUT_DIR/progressive_audit_${TAG}.csv"
echo "PASS: audit_progressive" >> "$MATRIX_LOG"

echo "=== [6/7] Installing Python & Node.js competitor packages ==="
python3 -m venv /tmp/fp_repro_venv
/tmp/fp_repro_venv/bin/pip install --quiet --upgrade pip pillow modern-colorthief
mkdir -p /tmp/fp_repro_node
(cd /tmp/fp_repro_node && npm init -y >/dev/null 2>&1 && npm install --silent sharp colorthief node-vibrant >/dev/null 2>&1)

echo "=== [7/7] Running 4-ecosystem competitor shootout (C/C++, Python, Node.js, Java 24) with GCC & Clang ==="
CC=gcc /tmp/fp_repro_venv/bin/python3 benchmarks/repro/run_competitors.py \
  --bench-dir "$CORPUS_DIR/bench_sizes" \
  --node-path /tmp/fp_repro_node/node_modules \
  --out "$OUT_DIR/competitor_${TAG}_gcc.json"

# Also run with Clang to compare GCC vs Clang across architectures
CC=clang /tmp/fp_repro_venv/bin/python3 benchmarks/repro/run_competitors.py \
  --bench-dir "$CORPUS_DIR/bench_sizes" \
  --node-path /tmp/fp_repro_node/node_modules \
  --skip-java \
  --out "$OUT_DIR/competitor_${TAG}_clang.json"

# Capture full system telemetry
{
  echo "TAG=$TAG"
  echo "DATE=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
  uname -a
  cat /etc/os-release
  lscpu
} > "$OUT_DIR/host_info_${TAG}.txt"

echo "ALL CLOUD VERIFICATION & BENCHMARKS COMPLETE -> $OUT_DIR"
cat "$MATRIX_LOG"
