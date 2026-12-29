#!/usr/bin/env python3
"""
Cross-binding latency smoke benchmark for libfastpalette on user-supplied JPEG inputs.
Measures encoded_bytes -> DIN99d 16-color palette (both T=1 sequential DC and T=4 SyncDC-JPEG)
across Python (ctypes), Node.js (N-API), Deno (dlopen), and Java 24 (Panama FFM).

For the full auditable 5-ecosystem competitor shootout (matched-work C/C++ + product-pipeline
Swift/Python/Node/Java with raw timing samples, dispersion, and CIEDE2000 RMSE), use:
  python3 benchmarks/repro/run_competitors.py
"""
import json
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "bindings" / "python"))
import fastpalette as fp  # noqa: E402


def bench_python(data: bytes, parallel: bool, runs: int = 15) -> float:
    for _ in range(3):
        fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=parallel)
    ts = []
    for _ in range(runs):
        t0 = time.perf_counter()
        fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=parallel)
        ts.append((time.perf_counter() - t0) * 1e3)
    return statistics.median(ts)


def bench_node(jpg_path: Path, parallel: bool, runs: int = 15) -> float:
    code = f"""
    import {{ readFileSync }} from 'node:fs';
    import {{ performance }} from 'node:perf_hooks';
    import {{ extractEncoded, shutdownPool }} from './bindings/node/index.mjs';
    const buf = readFileSync({str(jpg_path)!r});
    const opts = {{ maxColors: 16, space: 'din99d', parallelJpeg: {'true' if parallel else 'false'} }};
    for (let i = 0; i < 3; i++) extractEncoded(buf, opts);
    const ts = [];
    for (let i = 0; i < {runs}; i++) {{
      const t0 = performance.now();
      extractEncoded(buf, opts);
      ts.push(performance.now() - t0);
    }}
    shutdownPool();
    ts.sort((a, b) => a - b);
    console.log(ts[Math.floor(ts.length / 2)].toFixed(3));
    """
    out = subprocess.check_output(["node", "--input-type=module", "-e", code], cwd=ROOT, text=True)
    return float(out.strip())


def bench_deno(jpg_path: Path, parallel: bool, runs: int = 15) -> float:
    code = f"""
    import {{ FastPalette }} from './bindings/deno/mod.ts';
    const fp = new FastPalette();
    const buf = await Deno.readFile({str(jpg_path)!r});
    const opts = {{ maxColors: 16, space: 'din99d' as const, parallelJpeg: {'true' if parallel else 'false'} }};
    for (let i = 0; i < 3; i++) fp.extractEncoded(buf, opts);
    const ts: number[] = [];
    for (let i = 0; i < {runs}; i++) {{
      const t0 = performance.now();
      fp.extractEncoded(buf, opts);
      ts.push(performance.now() - t0);
    }}
    fp.close();
    ts.sort((a, b) => a - b);
    console.log(ts[Math.floor(ts.length / 2)].toFixed(3));
    """
    out = subprocess.check_output(["deno", "eval", code], cwd=ROOT, text=True)
    return float(out.strip())


def bench_java(jpg_path: Path, parallel: bool, runs: int = 15) -> float:
    with tempfile.TemporaryDirectory() as td:
        src = Path(td) / "BenchJava.java"
        flags = "FastPalette.FP_FLAG_DEFAULT_FAST" + (" | FastPalette.FP_FLAG_PARALLEL_JPEG" if parallel else "")
        src.write_text(f"""
import java.nio.file.*;
import java.util.*;
public class BenchJava {{
  public static void main(String[] args) throws Exception {{
    String os = System.getProperty("os.name").toLowerCase();
    String lib = os.contains("mac") ? "libfastpalette.dylib" : "libfastpalette.so";
    FastPalette fp = new FastPalette(Path.of("build", lib).toAbsolutePath());
    byte[] data = Files.readAllBytes(Path.of({json.dumps(str(jpg_path))}));
    int flags = {flags};
    for (int i = 0; i < 3; i++) fp.extractEncoded(data, 16, flags);
    double[] ts = new double[{runs}];
    for (int i = 0; i < {runs}; i++) {{
      long t0 = System.nanoTime();
      fp.extractEncoded(data, 16, flags);
      ts[i] = (System.nanoTime() - t0) / 1e6;
    }}
    fp.shutdownPool();
    Arrays.sort(ts);
    System.out.printf(Locale.US, "%.3f%n", ts[ts.length / 2]);
  }}
}}
""")
        subprocess.check_call(["javac", "-cp", "bindings/java", str(src)], cwd=ROOT)
        out = subprocess.check_output(
            ["java", "--enable-native-access=ALL-UNNAMED", "-cp", f"bindings/java:{td}", "BenchJava"],
            cwd=ROOT,
            text=True,
        )
        return float(out.strip())


def main() -> None:
    if len(sys.argv) < 2:
        print("Usage: python3 benchmarks/bench_ecosystems.py <4k_base.jpg> [4k_prog.jpg]")
        sys.exit(1)
    base_jpg = Path(sys.argv[1]).resolve()
    prog_jpg = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else None
    base_bytes = base_jpg.read_bytes()
    prog_bytes = prog_jpg.read_bytes() if prog_jpg else None

    print(f"Benchmarking libfastpalette v{fp.version()} (DIN99d 64 KiB L1, K=16, median of 15 runs)")
    print(f"  Base 4K: {base_jpg.name} ({len(base_bytes)//1024} KB)")
    if prog_jpg:
        print(f"  Prog 4K: {prog_jpg.name} ({len(prog_bytes)//1024} KB)")
    print()
    print(f"{'Runtime':<22} | {'Base T=1':>9} | {'Base SyncDC T=4':>15} | {'Prog 4K':>9}")
    print("-" * 65)

    rows = [
        ("Python 3 (ctypes)", lambda p, par: bench_python(p.read_bytes(), par)),
        ("Node.js (N-API)", bench_node),
        ("Deno (Deno.dlopen)", bench_deno),
        ("Java 24 (Panama FFM)", bench_java),
    ]
    for name, fn in rows:
        t_b1 = fn(base_jpg, False)
        t_b4 = fn(base_jpg, True)
        t_pr = fn(prog_jpg, False) if prog_jpg else 0.0
        pr_str = f"{t_pr:6.2f} ms" if prog_jpg else "      n/a"
        print(f"{name:<22} | {t_b1:6.2f} ms | {t_b4:12.2f} ms | {pr_str}")
    fp.shutdown_pool()


if __name__ == "__main__":
    main()
