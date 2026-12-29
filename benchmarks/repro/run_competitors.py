#!/usr/bin/env python3
"""
Auditable 5-Ecosystem Competitor Benchmark Orchestrator for libfastpalette.

Runs C/C++, Swift/Apple, Python 3, Node.js (N-API), and Java 24 (Panama FFM)
competitor pipelines on identical 5-resolution (256..3840) x 3-format (Base JPEG Q75,
Progressive JPEG Q85, PNG) inputs, recording:
  - Full host & toolchain versions, thread policies, and input SHA-256 hashes
  - Explicit timing boundaries (in-memory encoded bytes -> palette; startup & disk I/O
    excluded; decode, allocation, conversion, and palette quantization included)
  - Explicit comparison class ('matched_work' vs 'product_pipeline')
  - All raw timing samples (ms), median, IQR (Q3-Q1), and 95% bootstrap CI of the median
  - Exact palette CIEDE2000 RMSE vs full 1/1 decoded reference pixels for EVERY method.

Writes paper/data/competitor_benchmarks_raw.json.
"""
import argparse
import hashlib
import io
import json
import os
import platform
import random
import statistics
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "bindings" / "python"))
import fastpalette as fp  # noqa: E402


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for ch in iter(lambda: f.read(65536), b""):
            h.update(ch)
    return h.hexdigest()


def summarize_samples(samples, reps=10000, seed=42):
    s = sorted(float(x) for x in samples)
    n = len(s)
    med = statistics.median(s)
    q1 = s[n // 4]
    q3 = s[(3 * n) // 4]
    rng = random.Random(seed)
    boot = []
    for _ in range(reps):
        draw = sorted(s[rng.randrange(n)] for _ in range(n))
        boot.append(draw[n // 2] if n % 2 == 1 else 0.5 * (draw[n // 2 - 1] + draw[n // 2]))
    boot.sort()
    return {
        "n_runs": n,
        "median_ms": round(med, 4),
        "p25_ms": round(q1, 4),
        "p75_ms": round(q3, 4),
        "iqr_ms": round(q3 - q1, 4),
        "min_ms": round(s[0], 4),
        "max_ms": round(s[-1], 4),
        "ci95_median_ms": [round(boot[int(0.025 * reps)], 4), round(boot[int(0.975 * reps)], 4)],
        "samples_ms": [round(float(x), 4) for x in samples],
    }


def eval_palettes_de00(eval_bin: Path, img_path: Path, palettes: list[list[str]]) -> list[float]:
    args = [str(eval_bin), str(img_path)] + [",".join(p) for p in palettes]
    out = subprocess.check_output(args, text=True).strip().splitlines()
    return [round(float(line), 4) for line in out]


def run_python_suite(bench_dir: Path):
    from PIL import Image  # type: ignore
    import modern_colorthief as mct  # type: ignore

    sizes = [256, 512, 1024, 1920, 3840]
    fmts = ["base", "prog", "png"]
    WARMUP, RUNS, SLOW_RUNS = 3, 15, 7

    def pil_palette_hex(im_q):
        pal = im_q.getpalette() or []
        counts = sorted(im_q.getcolors() or [], reverse=True)
        out = []
        for _, idx in counts[:16]:
            r, g, b = pal[idx * 3 : idx * 3 + 3]
            out.append(f"#{r:02x}{g:02x}{b:02x}")
        return out

    cases = []
    for sz in sizes:
        for fmt in fmts:
            path = (
                bench_dir / f"s01_tokyo_{sz}_base_q75.jpg" if fmt == "base"
                else bench_dir / f"s01_tokyo_{sz}_prog_q85.jpg" if fmt == "prog"
                else bench_dir / f"s01_tokyo_{sz}.png"
            )
            data = path.read_bytes()
            methods = {}

            for k, par in [("fp_t1", False), ("fp_t4", True)]:
                for _ in range(WARMUP):
                    fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=par)
                ts = []
                res = None
                for _ in range(RUNS):
                    t0 = time.perf_counter()
                    res = fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=par)
                    ts.append((time.perf_counter() - t0) * 1e3)
                methods[k] = {"samples_ms": ts, "palette_hex": [c.hex for c in res.colors]}

            # Pillow draft() + thumbnail(112) + MMCQ (MEDIANCUT)
            for _ in range(WARMUP):
                im = Image.open(io.BytesIO(data))
                if fmt in ("base", "prog"):
                    im.draft("RGB", (112, 112))
                im.thumbnail((112, 112))
                im.convert("RGB").quantize(colors=16, method=Image.Quantize.MEDIANCUT)
            ts, pal = [], []
            for r in range(RUNS):
                t0 = time.perf_counter()
                im = Image.open(io.BytesIO(data))
                if fmt in ("base", "prog"):
                    im.draft("RGB", (112, 112))
                im.thumbnail((112, 112))
                q = im.convert("RGB").quantize(colors=16, method=Image.Quantize.MEDIANCUT)
                ts.append((time.perf_counter() - t0) * 1e3)
                if r == RUNS - 1:
                    pal = pil_palette_hex(q)
            methods["pillow_draft_mmcq"] = {"samples_ms": ts, "palette_hex": pal}

            # Pillow Full Decode + MMCQ (MEDIANCUT)
            nr = SLOW_RUNS if sz >= 1920 else RUNS
            for _ in range(2):
                im = Image.open(io.BytesIO(data)).convert("RGB")
                im.quantize(colors=16, method=Image.Quantize.MEDIANCUT)
            ts, pal = [], []
            for r in range(nr):
                t0 = time.perf_counter()
                im = Image.open(io.BytesIO(data)).convert("RGB")
                q = im.quantize(colors=16, method=Image.Quantize.MEDIANCUT)
                ts.append((time.perf_counter() - t0) * 1e3)
                if r == nr - 1:
                    pal = pil_palette_hex(q)
            methods["pillow_full_mmcq"] = {"samples_ms": ts, "palette_hex": pal}

            # Rust modern_colorthief (quality=10, color_count=16; takes path or BytesIO? Check!)
            # Note: modern_colorthief.get_palette expects file path; to keep I/O comparable, file is OS page-cached
            nr_mct = 5 if sz >= 1920 else 9
            for _ in range(1):
                mct.get_palette(str(path), color_count=16, quality=10)
            ts, pal = [], []
            for r in range(nr_mct):
                t0 = time.perf_counter()
                p = mct.get_palette(str(path), color_count=16, quality=10)
                ts.append((time.perf_counter() - t0) * 1e3)
                if r == nr_mct - 1:
                    pal = [f"#{c[0]:02x}{c[1]:02x}{c[2]:02x}" for c in p]
            methods["modern_colorthief_rust"] = {"samples_ms": ts, "palette_hex": pal}

            cases.append({"size": sz, "fmt": fmt, "bytes": len(data), "methods": methods})
    fp.shutdown_pool()
    import PIL
    return {"python_version": platform.python_version(), "pillow_version": PIL.__version__, "cases": cases}


METHOD_METADATA = {
    "c": {
        "fp_t1": {"class": "matched_work", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Single-thread compressed-domain JPEG DC / progressive Al<=1 / streaming PNG -> 64 KiB L1 -> DIN99d"},
        "fp_t4": {"class": "matched_work", "threads": "4 (SyncDC pool)", "palette_k": 16, "space": "DIN99d", "notes": "4-thread SyncDC on non-RST Baseline JPEG; T=1 on Progressive & PNG"},
        "libjpeg_turbo_1_8_din99d": {"class": "matched_work", "threads": "1 (NEON SIMD)", "palette_k": 16, "space": "DIN99d", "notes": "libjpeg-turbo 3.1.3 1/8 DCT decode -> identical fp_quantize_rgb (DIN99d, K=16)"},
        "libjpeg_turbo_1_1_din99d": {"class": "matched_work", "threads": "1 (NEON SIMD)", "palette_k": 16, "space": "DIN99d", "notes": "libjpeg-turbo 3.1.3 full 1/1 IDCT decode -> identical fp_quantize_rgb (DIN99d, K=16); quality reference"},
        "fp_png_full": {"class": "matched_work", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Full PNG sampling for direct comparison with libpng"},
        "fp_refined_dc": {"class": "matched_work", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Read available progressive JPEG DC refinement scans"},
        "libpng_1_1_din99d": {"class": "matched_work", "threads": "1 (NEON SIMD)", "palette_k": 16, "space": "DIN99d", "notes": "libpng 1.6.59 full RGBA decode -> identical fp_quantize_rgba (DIN99d, K=16)"},
    },
    "swift": {
        "fp_t1": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Swift C FFI -> libfastpalette T=1"},
        "fp_t4": {"class": "product_pipeline", "threads": "4 (SyncDC pool)", "palette_k": 16, "space": "DIN99d", "notes": "Swift C FFI -> libfastpalette T=4 SyncDC"},
        "imageio_112px_mmcq": {"class": "product_pipeline", "threads": "Apple ImageIO default", "palette_k": 16, "space": "RGB5", "notes": "CGImageSource 112px thumbnail + 5-bit RGB MMCQ"},
        "coreimage_cikmeans_gpu": {"class": "product_pipeline", "threads": "Metal GPU", "palette_k": 16, "space": "perceptual CI", "notes": "CGImageSource 112px thumbnail + CoreImage CIKMeans (5 passes, perceptual=true, GPU render readback)"},
        "imageio_full_mmcq": {"class": "product_pipeline", "threads": "Apple ImageIO default", "palette_k": 16, "space": "RGB5", "notes": "CGImageSource full decode + 5-bit RGB MMCQ"},
    },
    "python": {
        "fp_t1": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Python ctypes -> libfastpalette T=1"},
        "fp_t4": {"class": "product_pipeline", "threads": "4 (SyncDC pool)", "palette_k": 16, "space": "DIN99d", "notes": "Python ctypes -> libfastpalette T=4 SyncDC"},
        "pillow_draft_mmcq": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "RGB", "notes": "Pillow 13 draft(112) + thumbnail(112) + MEDIANCUT"},
        "pillow_full_mmcq": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "RGB", "notes": "Pillow 13 full decode + MEDIANCUT"},
        "modern_colorthief_rust": {"class": "product_pipeline", "threads": "Rust default", "palette_k": 16, "space": "RGB MMCQ", "notes": "modern_colorthief Rust binding (quality=10, K=16; reads OS page-cached file path)"},
    },
    "node": {
        "fp_t1": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "Node.js N-API -> libfastpalette T=1"},
        "fp_t4": {"class": "product_pipeline", "threads": "4 (SyncDC pool)", "palette_k": 16, "space": "DIN99d", "notes": "Node.js N-API -> libfastpalette T=4 SyncDC"},
        "sharp_112px_mmcq": {"class": "product_pipeline", "threads": "libvips default pool", "palette_k": 16, "space": "RGB5", "notes": "sharp (libvips SIMD) 112px resize + JS 5-bit MMCQ"},
        "colorthief": {"class": "product_pipeline", "threads": "1 + libvips/sharp", "palette_k": 16, "space": "RGB MMCQ", "notes": "colorthief npm package (colorCount=16, quality=10)"},
        "node_vibrant_6swatch": {"class": "product_pipeline", "threads": "1", "palette_k": 6, "space": "HSL/RGB MMCQ", "notes": "node-vibrant v4 (outputs 6 semantic swatches, NOT 16 — quality not directly comparable to K=16)"},
    },
    "java": {
        "fp_t1": {"class": "product_pipeline", "threads": "1", "palette_k": 16, "space": "DIN99d", "notes": "OpenJDK 24 Panama FFM -> libfastpalette T=1"},
        "fp_t4": {"class": "product_pipeline", "threads": "4 (SyncDC pool)", "palette_k": 16, "space": "DIN99d", "notes": "OpenJDK 24 Panama FFM -> libfastpalette T=4 SyncDC"},
        "imageio_subsampled_aosp": {"class": "product_pipeline", "threads": "1 (JIT)", "palette_k": 16, "space": "RGB5", "notes": "javax.imageio subsampled (~112px) + AOSP-style 5-bit ColorCutQuantizer"},
        "imageio_full_aosp": {"class": "product_pipeline", "threads": "1 (JIT)", "palette_k": 16, "space": "RGB5", "notes": "javax.imageio full decode + AOSP-style 5-bit ColorCutQuantizer"},
    },
}


def detect_native_toolchain():
    cc = os.environ.get("CC") or ("clang" if sys.platform == "darwin" else "cc")
    if sys.platform == "darwin":
        shlib = ROOT / "build" / "libfastpalette.dylib"
        inc_flags = ["-I/opt/homebrew/opt/jpeg-turbo/include", "-I/opt/homebrew/opt/libpng/include"]
        lib_flags = [
            "/opt/homebrew/opt/jpeg-turbo/lib/libjpeg.a",
            "/opt/homebrew/opt/libpng/lib/libpng.a",
            "-lz", "-lm",
        ]
    else:
        shlib = ROOT / "build" / "libfastpalette.so"
        inc_flags = []
        lib_flags = ["-ljpeg", "-lpng", "-lz", "-lm"]
    return cc, shlib, inc_flags, lib_flags


def gce_meta(path: str):
    try:
        import urllib.request
        req = urllib.request.Request(
            f"http://metadata.google.internal/computeMetadata/v1/{path}",
            headers={"Metadata-Flavor": "Google"},
        )
        with urllib.request.urlopen(req, timeout=1.0) as resp:
            return resp.read().decode("utf-8").strip()
    except Exception:
        return None


def detect_host_info(c_raw, py_raw, node_raw, java_raw, cc: str):
    def cmd_out(cmd):
        try:
            return subprocess.check_output(cmd, text=True, stderr=subprocess.STDOUT).strip().splitlines()[0]
        except Exception:
            return "unknown"

    if sys.platform == "darwin":
        cpu = cmd_out(["sysctl", "-n", "machdep.cpu.brand_string"])
        pcores = cmd_out(["sysctl", "-n", "hw.physicalcpu"])
        lcores = cmd_out(["sysctl", "-n", "hw.logicalcpu"])
        os_pretty = platform.platform()
        jpeg_ver = cmd_out(["/opt/homebrew/opt/jpeg-turbo/bin/cjpeg", "-version"])
    else:
        cpu = "unknown"
        try:
            out = subprocess.check_output(["lscpu"], text=True, stderr=subprocess.DEVNULL)
            for line in out.splitlines():
                if line.startswith("Model name:"):
                    cpu = line.split(":", 1)[1].strip()
                    break
        except Exception:
            pass
        lcores = str(os.cpu_count() or "unknown")
        pcores = lcores
        os_pretty = platform.platform()
        try:
            for line in Path("/etc/os-release").read_text().splitlines():
                if line.startswith("PRETTY_NAME="):
                    os_pretty = line.split("=", 1)[1].strip().strip('"')
                    break
        except Exception:
            pass
        jpeg_ver = cmd_out(["cjpeg", "-version"])
        if jpeg_ver == "unknown":
            jpeg_ver = cmd_out(["dpkg-query", "-W", "-f=${Package} ${Version}", "libjpeg-turbo8-dev"])
        if jpeg_ver == "unknown":
            jpeg_ver = cmd_out(["dpkg-query", "-W", "-f=${Package} ${Version}", "libjpeg62-turbo-dev"])

    info = {
        "platform": platform.platform(),
        "os_pretty": os_pretty,
        "machine": platform.machine(),
        "cpu": cpu,
        "physical_cores": pcores,
        "logical_cores": lcores,
        "compiler": cmd_out([cc, "--version"]),
        "python": py_raw["python_version"],
        "pillow": py_raw["pillow_version"],
        "node": node_raw["node_version"],
        "node_packages": node_raw["versions"],
        "libfastpalette": c_raw["libfastpalette_version"],
        "libjpeg_turbo": jpeg_ver,
        "libpng": c_raw["libpng_version"],
    }
    if sys.platform == "darwin":
        info["swift"] = cmd_out(["swiftc", "--version"])
    if java_raw is not None:
        info["java"] = java_raw["java_version"]

    # Record GCE instance metadata if running on Google Cloud Compute Engine
    mt = gce_meta("instance/machine-type")
    if mt:
        info["cloud_provider"] = "Google Cloud Compute Engine"
        info["gce_machine_type"] = mt.rsplit("/", 1)[-1]
        zone = gce_meta("instance/zone")
        if zone:
            info["gce_zone"] = zone.rsplit("/", 1)[-1]
        img = gce_meta("instance/image")
        if img:
            info["gce_image"] = img.rsplit("/", 1)[-1]
        cpu_plat = gce_meta("instance/cpu-platform")
        if cpu_plat:
            info["gce_cpu_platform"] = cpu_plat
    return info


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bench-dir", type=Path, required=True)
    ap.add_argument("--node-path", type=str, default="/tmp/fp_repro_node/node_modules")
    ap.add_argument("--out", type=Path, default=ROOT / "paper" / "data" / "competitor_benchmarks_raw.json")
    ap.add_argument("--skip-swift", action="store_true", default=(sys.platform != "darwin"))
    ap.add_argument("--skip-java", action="store_true", default=False)
    args = ap.parse_args()

    cc, shlib, inc_flags, lib_flags = detect_native_toolchain()

    # Ensure core library & Node addon are built
    subprocess.check_call(["make", f"CC={cc}", "all", "node"], cwd=ROOT, stdout=subprocess.DEVNULL)

    # Compile C drivers
    eval_bin = ROOT / "build" / "eval_palette_quality"
    c_bin = ROOT / "build" / "bench_c_rivals"
    swift_bin = ROOT / "build" / "bench_swift_rivals"
    java_dir = ROOT / "build" / "java_repro"
    java_dir.mkdir(parents=True, exist_ok=True)

    print(f"[1/6] Compiling native harnesses with {cc} ({platform.system()} {platform.machine()})...")
    subprocess.check_call([
        cc, "-O3", "-std=c99", "-Wall", "-Wextra",
        *inc_flags,
        str(ROOT / "benchmarks/repro/eval_palette_quality.c"),
        *lib_flags, "-o", str(eval_bin),
    ])
    subprocess.check_call([
        cc, "-O3", "-std=c99", "-Wall", "-Wextra",
        f"-I{ROOT / 'include'}",
        *inc_flags,
        str(ROOT / "benchmarks/repro/bench_c_rivals.c"),
        str(ROOT / "build/libfastpalette.a"),
        *lib_flags, "-lpthread", "-o", str(c_bin),
    ])
    if not args.skip_swift:
        subprocess.check_call([
            "swiftc", "-O", str(ROOT / "benchmarks/repro/bench_swift_rivals.swift"),
            "-o", str(swift_bin),
        ])
    if not args.skip_java:
        subprocess.check_call([
            "javac", "-d", str(java_dir), str(ROOT / "benchmarks/repro/BenchJavaRivals.java"),
        ])

    # Record input hashes
    inputs = {}
    for sz in [256, 512, 1024, 1920, 3840]:
        for fmt, fname in [("base", f"s01_tokyo_{sz}_base_q75.jpg"),
                           ("prog", f"s01_tokyo_{sz}_prog_q85.jpg"),
                           ("png", f"s01_tokyo_{sz}.png")]:
            p = args.bench_dir / fname
            inputs[f"{sz}_{fmt}"] = {"file": fname, "bytes": p.stat().st_size, "sha256": sha256_file(p)}

    print("[2/6] Running C/C++ matched-work benchmark (libfastpalette vs libjpeg-turbo & libpng)...")
    c_raw = json.loads(subprocess.check_output([str(c_bin), str(args.bench_dir)], text=True))

    swift_raw = None
    if not args.skip_swift:
        print("[3/6] Running Swift / Apple ecosystem benchmark...")
        swift_raw = json.loads(subprocess.check_output([
            str(swift_bin), str(shlib), str(args.bench_dir),
        ], text=True))
    else:
        print("[3/6] Skipping Swift / Apple ImageIO benchmark (non-macOS host).")

    print("[4/6] Running Python 3 ecosystem benchmark (Pillow + Rust modern_colorthief)...")
    py_raw = run_python_suite(args.bench_dir)

    print("[5/6] Running Node.js ecosystem benchmark (N-API + sharp + colorthief + node-vibrant)...")
    env = os.environ.copy()
    env["NODE_PATH"] = args.node_path
    node_raw = json.loads(subprocess.check_output([
        "node", str(ROOT / "benchmarks/repro/bench_node_rivals.mjs"), str(args.bench_dir),
    ], text=True, env=env, cwd=ROOT))

    java_raw = None
    if not args.skip_java:
        print("[6/6] Running Java Panama FFM / Android AOSP ecosystem benchmark...")
        java_raw = json.loads(subprocess.check_output([
            "java", "--enable-native-access=ALL-UNNAMED",
            "-cp", str(java_dir), "BenchJavaRivals",
            str(shlib), str(args.bench_dir),
        ], text=True))
    else:
        print("[6/6] Skipping Java Panama FFM benchmark (--skip-java).")

    # Post-process: add dispersion stats (median, IQR, 95% CI) + exact CIEDE2000 RMSE for every method!
    ecosystems_raw = {"c": c_raw["cases"]}
    if swift_raw is not None:
        ecosystems_raw["swift"] = swift_raw["cases"]
    ecosystems_raw["python"] = py_raw["cases"]
    ecosystems_raw["node"] = node_raw["cases"]
    if java_raw is not None:
        ecosystems_raw["java"] = java_raw["cases"]

    ecosystems_out = {}
    for eco, cases in ecosystems_raw.items():
        eco_cases = []
        for c in cases:
            sz, fmt = c["size"], c["fmt"]
            img_path = args.bench_dir / inputs[f"{sz}_{fmt}"]["file"]
            m_names = list(c["methods"].keys())
            pals = [c["methods"][m]["palette_hex"] for m in m_names]
            de_vals = eval_palettes_de00(eval_bin, img_path, pals)

            out_methods = {}
            for m, de00 in zip(m_names, de_vals):
                stats = summarize_samples(c["methods"][m]["samples_ms"])
                meta = METHOD_METADATA[eco][m]
                out_methods[m] = {
                    **meta,
                    **stats,
                    "de00_rmse": de00,
                    "palette_hex": c["methods"][m]["palette_hex"],
                }
            eco_cases.append({
                "size": sz,
                "fmt": fmt,
                "input_key": f"{sz}_{fmt}",
                "bytes": c["bytes"],
                "methods": out_methods,
            })
        ecosystems_out[eco] = eco_cases

    report = {
        "host": detect_host_info(c_raw, py_raw, node_raw, java_raw, cc),
        "methodology": {
            "timing_boundary": "in_memory_encoded_bytes_to_palette (process startup and disk I/O excluded, except modern_colorthief which reads OS page-cached path; decode, buffer allocation, pixel conversion, and palette extraction included)",
            "comparison_classes": {
                "matched_work": "C/C++ rivals (libjpeg-turbo 1/8, libjpeg-turbo 1/1, libpng) run the exact same fp_quantize_rgb/rgba (DIN99d, K=16) quantizer as libfastpalette.",
                "product_pipeline": "Ecosystem rivals (Apple ImageIO+MMCQ, CoreImage CIKMeans, Pillow+MMCQ, modern_colorthief, sharp+MMCQ, colorthief, node-vibrant, Java ImageIO+AOSP) run their idiomatic decoding + quantization stack; palette CIEDE2000 RMSE is reported alongside timing for every pipeline.",
            },
            "quality_reference": "Full 1/1 decoded reference pixels (libjpeg-turbo 1/1 or libpng 1/1), exact CIEDE2000 RMSE at coprime dense stride (st=97 for >=1080p, st=19 for <=1024px).",
            "dispersion": "Median, IQR (Q3-Q1), and 10,000-resample 95% bootstrap CI of the median across all raw runs.",
        },
        "inputs": inputs,
        "ecosystems": ecosystems_out,
    }

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2))
    print(f"Wrote complete auditable competitor benchmark report to {args.out}")


if __name__ == "__main__":
    main()
