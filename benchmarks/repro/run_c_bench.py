"""Reproduce the C table independently of the private corpus and other bindings."""
import csv
import json
import math
import platform
import statistics
import subprocess
import sys
from pathlib import Path

from build_corpus import generate_bench_sizes, sha256_file


def measure(inputs, hashes):
    report = json.loads(subprocess.check_output(["build/bench_c_rivals", *inputs]))
    report["input_sha256"] = hashes
    report["platform"] = platform.platform()
    if sys.platform == "darwin":
        report["cpu"] = subprocess.check_output(["sysctl", "-n", "machdep.cpu.brand_string"], text=True).strip()
    return report


def paired_scenes(assets):
    """Keep dimensions, DCT coefficients and decoded RGB identical across codecs."""
    output = Path("build/scenes")
    output.mkdir(parents=True, exist_ok=True)
    reports = {}
    for name in ("aurora", "botanical", "tokyo", "wave"):
        baseline = assets / f"{name}.jpg"
        if not baseline.is_file():
            sys.exit(f"Missing {baseline}. Set SCENES to the fast_palette web_demo/assets directory.")
        progressive = output / f"{name}_prog.jpg"
        png = output / f"{name}.png"
        subprocess.run(["jpegtran", "-progressive", "-outfile", progressive, baseline], check=True)
        ppm = subprocess.check_output(["djpeg", "-rgb", baseline])
        if ppm != subprocess.check_output(["djpeg", "-rgb", progressive]):
            sys.exit(f"JPEG reference pixels differ for {name}")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", "-", "-pix_fmt", "rgba", png],
                       input=ppm, check=True)
        rgb = subprocess.check_output(["ffmpeg", "-v", "error", "-i", png, "-pix_fmt", "rgb24",
                                       "-f", "rawvideo", "-"])
        if len(rgb) != 1600 * 900 * 3 or not ppm.endswith(rgb):
            sys.exit(f"PNG reference pixels differ for {name}")
        files = (baseline, progressive, png)
        report = measure(files, {f.name: sha256_file(f) for f in files})
        base, prog, full = (case["methods"] for case in report["cases"])
        if base["fp_t1"]["palette_hex"] != prog["fp_refined_dc"]["palette_hex"]:
            sys.exit(f"Refined progressive palette mismatch for {name}")
        reference = base["libjpeg_turbo_1_1_din99d"]["palette_hex"]
        if reference != full["libpng_1_1_din99d"]["palette_hex"]:
            sys.exit(f"Full-resolution reference palettes differ for {name}")
        print(name)
        summarize(report, [1600])
        reports[name] = report
    path = Path("build/c_scenes.json")
    path.write_text(json.dumps(reports, indent=2, allow_nan=False) + "\n")
    print(f"Saved matched-scene results to {path}")


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "--scenes":
        return paired_scenes(Path(sys.argv[2]))
    if len(sys.argv) != 2 or not Path(sys.argv[1]).is_file():
        sys.exit("Usage: make bench SOURCE=/path/to/fast_palette/web_demo/assets/tokyo.jpg")
    photo = Path(sys.argv[1])
    bench_dir = Path("build/bench_sizes")
    with open("paper/data/corpus_manifest.csv", newline="") as f:
        hashes = {Path(r["rel_path"]).name: r["sha256"] for r in csv.DictReader(f)
                  if r["split"] == "bench_5sizes" or r["rel_path"] == "corpus/raw/s01_tokyo.jpg"}
    if sha256_file(photo) != hashes.pop("s01_tokyo.jpg"):
        sys.exit("Source image differs from the published Tokyo input.")
    if len(hashes) != 15:
        sys.exit("Expected 15 encoded inputs in the published manifest.")
    generate_bench_sizes(photo, bench_dir)
    actual = {name: sha256_file(bench_dir / name) for name in hashes}
    mismatches = [name for name in hashes if hashes[name] != actual[name]]
    if mismatches:
        sys.exit(f"Input hashes differ for {mismatches}. Check ffmpeg and cjpeg versions.")
    print(f"Verified {len(actual)} encoded inputs against corpus_manifest.csv.", flush=True)

    report = measure([bench_dir], actual)
    summarize(report)
    path = Path("build/c_bench.json")
    path.write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")
    print(f"Raw samples and palettes saved to {path}")


def summarize(report, widths=(256, 512, 1024, 1920, 3840)):
    expected = {(w, fmt) for w in widths for fmt in ("base", "prog", "png")}
    if len(report["cases"]) != len(expected) or {(c["size"], c["fmt"]) for c in report["cases"]} != expected:
        sys.exit(f"Expected all {len(expected)} workloads exactly once")
    print("Medians (ms) and sampled CIEDE2000 RMSE. Ratio = codec / parallel requested.")
    print("Size  Format  Path       T1    Auto  Codec    Ratio   RMSE(auto/codec)")
    for case in report["cases"]:
        methods = case["methods"]
        codec = "libpng_1_1_din99d" if case["fmt"] == "png" else "libjpeg_turbo_1_8_din99d"
        for m in methods.values():
            samples = m["samples_ms"]
            if len(samples) != report["runs"] or not all(math.isfinite(t) and t > 0 for t in samples):
                sys.exit("Missing or invalid timing samples")
            m["median_ms"] = statistics.median(samples)
        t1, auto, rival = (methods[k] for k in ("fp_t1", "fp_t4", codec))
        ratio = rival["median_ms"] / auto["median_ms"]
        print(f'{case["size"]:4}  {case["fmt"]:6}  {case["decoder"]:8} '
              f'{t1["median_ms"]:6.2f}  {auto["median_ms"]:6.2f} {rival["median_ms"]:6.2f}  '
              f'{ratio:6.2f}x    {auto["de00_rmse"]:.3f}/{rival["de00_rmse"]:.3f}')
        if case["size"] == 3840:
            for name, method in methods.items():
                times = sorted(method["samples_ms"])
                p95 = times[math.ceil(0.95 * len(times)) - 1]
                print(f'    {name:25} median {method["median_ms"]:6.2f} ms  p95 {p95:6.2f} ms  '
                      f'{method["sampled_pixels"]:9,} pixels  RMSE {method["de00_rmse"]:.3f}')


if __name__ == "__main__":
    main()
