#!/usr/bin/env python3
"""
Deterministic corpus generator & SHA-256 manifest builder for libfastpalette peer-review audits.

Generates:
  1. Extended SyncDC audit JPEGs (4:2:2, grayscale, DRI restart markers, cjpeg -optimize,
     Q30/Q95, ffmpeg MJPEG, Apple sips ImageIO) from source photos in --corpus-root/raw.
  2. Multi-encoder / multi-scan-script Progressive JPEG variants (cjpeg default Al=1,
     cjpeg -optimize Al=1, custom Al=0, custom Al=2, non-interleaved ns=1, 4:4:4 Al=1,
     grayscale Al=1, Q50 Al=1, plus Pillow progressive if PIL is available).
  3. 5-resolution (256, 512, 1024, 1920, 3840) benchmark inputs (Base JPEG Q75,
     Progressive JPEG Q85, PNG) from s01_tokyo.jpg for cross-ecosystem competitor shootouts.
  4. Full auditable SHA-256 manifest CSV (paper/data/corpus_manifest.csv).
"""
import argparse
import csv
import hashlib
import os
import struct
import subprocess
import sys
from pathlib import Path

CJPEG = os.environ.get("CJPEG", "cjpeg")

SCANS_AL0 = """\
0,1,2: 0 0 0 0;
0: 1 5 0 2;
2: 1 63 0 1;
1: 1 63 0 1;
0: 6 63 0 2;
0: 1 63 2 1;
2: 1 63 1 0;
1: 1 63 1 0;
0: 1 63 1 0;
"""

SCANS_AL2 = """\
0,1,2: 0 0 0 2;
0: 1 5 0 2;
2: 1 63 0 1;
1: 1 63 0 1;
0: 6 63 0 2;
0: 1 63 2 1;
0,1,2: 0 0 2 1;
0,1,2: 0 0 1 0;
2: 1 63 1 0;
1: 1 63 1 0;
0: 1 63 1 0;
"""

SCANS_NONINTERLEAVED = """\
0: 0 0 0 1;
1: 0 0 0 1;
2: 0 0 0 1;
0: 1 5 0 2;
2: 1 63 0 1;
1: 1 63 0 1;
0: 6 63 0 2;
0: 1 63 2 1;
0: 0 0 1 0;
1: 0 0 1 0;
2: 0 0 1 0;
2: 1 63 1 0;
1: 1 63 1 0;
0: 1 63 1 0;
"""


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def inspect_image_header(path: Path):
    """Return (fmt, width, height, subsampling, dri) by parsing JPEG/PNG/WebP/FPRG headers directly."""
    data = path.read_bytes()
    if path.suffix.lower() == ".fprg" and len(data) >= 12 and data[:4] == b"FPRG":
        w, h = struct.unpack("<II", data[4:12])
        return ("FPRG_RGBA", w, h, "RGBA", 0)
    if path.suffix.lower() == ".nv12":
        if "1080p" in path.name:
            return ("NV12_120F", 1920, 1080, "4:2:0", 0)
        if "4k" in path.name:
            return ("NV12_16F", 3840, 2160, "4:2:0", 0)
        return ("NV12", 0, 0, "4:2:0", 0)
    if data[:8] == b"\x89PNG\r\n\x1a\n" and len(data) >= 24:
        w, h = struct.unpack(">II", data[16:24])
        ctype = data[25]
        sub = {0: "gray", 2: "RGB", 3: "indexed", 4: "gray+A", 6: "RGBA"}.get(ctype, str(ctype))
        return ("PNG", w, h, sub, 0)
    if data[:4] == b"RIFF" and data[8:12] == b"WEBP":
        return ("WEBP", 3840 if "4k" in path.name else 0, 2160 if "4k" in path.name else 0, "4:2:0", 0)
    if data[:2] == b"\xff\xd8":
        i = 2
        n = len(data)
        fmt = "JPEG"
        w = h = 0
        sub = "?"
        dri = 0
        while i + 2 <= n:
            if data[i] != 0xFF:
                break
            while i < n and data[i] == 0xFF:
                i += 1
            if i >= n:
                break
            m = data[i]
            i += 1
            if m in (0xD9, 0xDA):
                break
            if m == 0x01 or (0xD0 <= m <= 0xD7):
                continue
            if i + 2 > n:
                break
            seg = (data[i] << 8) | data[i + 1]
            sp = i + 2
            if m == 0xDD and seg >= 4:
                dri = (data[sp] << 8) | data[sp + 1]
            elif m in (0xC0, 0xC1, 0xC2) and seg >= 8:
                fmt = "JPEG_PROG" if m == 0xC2 else "JPEG_BASE"
                h = (data[sp + 1] << 8) | data[sp + 2]
                w = (data[sp + 3] << 8) | data[sp + 4]
                nc = data[sp + 5]
                if nc == 1:
                    sub = "gray"
                elif nc == 3 and seg >= 17:
                    s0 = data[sp + 7]
                    h0, v0 = s0 >> 4, s0 & 15
                    s1 = data[sp + 10]
                    h1, v1 = s1 >> 4, s1 & 15
                    if (h0, v0, h1, v1) == (2, 2, 1, 1):
                        sub = "4:2:0"
                    elif (h0, v0, h1, v1) == (2, 1, 1, 1):
                        sub = "4:2:2"
                    elif (h0, v0, h1, v1) == (1, 1, 1, 1):
                        sub = "4:4:4"
                    else:
                        sub = f"{h0}x{v0}/{h1}x{v1}"
                else:
                    sub = f"{nc}ch"
            i += seg
        return (fmt, w, h, sub, dri)
    return (path.suffix.lstrip(".").upper(), 0, 0, "?", 0)


def generate_audit_variants(corpus_root: Path):
    raw_dir = corpus_root / "raw"
    extra_sync = corpus_root / "audit_extra" / "syncdc"
    extra_prog = corpus_root / "audit_extra" / "prog"
    extra_sync.mkdir(parents=True, exist_ok=True)
    extra_prog.mkdir(parents=True, exist_ok=True)

    scan_dir = corpus_root / "audit_extra" / "scan_scripts"
    scan_dir.mkdir(parents=True, exist_ok=True)
    p_al0 = scan_dir / "scans_al0.txt"
    p_al2 = scan_dir / "scans_al2.txt"
    p_ni = scan_dir / "scans_noninterleaved.txt"
    p_al0.write_text(SCANS_AL0)
    p_al2.write_text(SCANS_AL2)
    p_ni.write_text(SCANS_NONINTERLEAVED)

    sync_scenes_12 = [
        "s01_tokyo", "s02_wave", "s03_aurora", "s04_botanical", "s05_editorial", "s06_portrait",
        "r01_forest", "r02_desk", "r03_watches", "r04_mountains", "r05_cafe", "r06_macbook",
    ]
    gray_scenes_8 = [
        "s01_tokyo", "s02_wave", "s03_aurora", "s07_alpine",
        "r01_forest", "r04_mountains", "r08_road", "r12_laptop",
    ]
    dri_scenes_6 = ["s01_tokyo", "s07_alpine", "s10_butterfly", "r01_forest", "r04_mountains", "r13_classiccars"]
    enc_scenes_6 = ["s01_tokyo", "s07_alpine", "s09_dunes", "r01_forest", "r04_mountains", "r13_classiccars"]

    # 1. Extended SyncDC corpus (4:2:2, grayscale, DRI, varied encoders/qualities)
    print("[1/3] Generating extended SyncDC audit JPEGs...")
    all_sync = sorted(set(sync_scenes_12 + gray_scenes_8 + dri_scenes_6 + enc_scenes_6))
    for sc in all_sync:
        src = raw_dir / f"{sc}.jpg"
        ppm = Path(f"/tmp/fp_audit_{sc}.ppm")
        subprocess.check_call(["ffmpeg", "-v", "error", "-y", "-i", str(src), str(ppm)])
        if sc in sync_scenes_12:
            subprocess.check_call([CJPEG, "-quality", "75", "-sample", "2x1", "-outfile", str(extra_sync / f"{sc}_q75_422.jpg"), str(ppm)])
            subprocess.check_call([CJPEG, "-quality", "90", "-sample", "2x1", "-outfile", str(extra_sync / f"{sc}_q90_422.jpg"), str(ppm)])
        if sc in gray_scenes_8:
            subprocess.check_call([CJPEG, "-quality", "85", "-grayscale", "-outfile", str(extra_sync / f"{sc}_q85_gray.jpg"), str(ppm)])
        if sc in dri_scenes_6:
            subprocess.check_call([CJPEG, "-quality", "75", "-sample", "2x2", "-restart", "8B", "-outfile", str(extra_sync / f"{sc}_q75_420_dri8B.jpg"), str(ppm)])
            subprocess.check_call([CJPEG, "-quality", "75", "-sample", "2x2", "-restart", "1", "-outfile", str(extra_sync / f"{sc}_q75_420_dri1row.jpg"), str(ppm)])
        if sc in enc_scenes_6:
            subprocess.check_call([CJPEG, "-quality", "75", "-sample", "2x2", "-optimize", "-outfile", str(extra_sync / f"{sc}_q75_420_opt.jpg"), str(ppm)])
            subprocess.check_call([CJPEG, "-quality", "30", "-sample", "2x2", "-outfile", str(extra_sync / f"{sc}_q30_420.jpg"), str(ppm)])
            subprocess.check_call([CJPEG, "-quality", "95", "-sample", "2x2", "-outfile", str(extra_sync / f"{sc}_q95_420.jpg"), str(ppm)])
            subprocess.check_call([
                "ffmpeg", "-v", "error", "-y", "-i", str(ppm),
                "-c:v", "mjpeg", "-q:v", "4", "-pix_fmt", "yuvj420p",
                str(extra_sync / f"{sc}_ffmpeg_mjpeg_420.jpg"),
            ])
            if os.path.exists("/usr/bin/sips"):
                subprocess.check_call([
                    "/usr/bin/sips", "-s", "format", "jpeg", "-s", "formatOptions", "80",
                    str(src), "--out", str(extra_sync / f"{sc}_sips_q80.jpg"),
                ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        ppm.unlink(missing_ok=True)

    # 2. Multi-encoder & multi-scan-script Progressive JPEG audit (15 real photos incl. monochrome r12_laptop)
    print("[2/3] Generating multi-encoder / multi-scan-script Progressive JPEGs...")
    prog_scenes_15 = [
        "s01_tokyo", "s02_wave", "s03_aurora", "s06_portrait", "s07_alpine",
        "r01_forest", "r02_desk", "r03_watches", "r04_mountains", "r05_cafe",
        "r07_portrait2", "r08_road", "r12_laptop", "r13_classiccars", "r14_castle",
    ]
    has_pil = False
    try:
        from PIL import Image  # type: ignore
        has_pil = True
    except ImportError:
        pass

    for sc in prog_scenes_15:
        src = raw_dir / f"{sc}.jpg"
        ppm = Path(f"/tmp/fp_prog_{sc}.ppm")
        subprocess.check_call(["ffmpeg", "-v", "error", "-y", "-i", str(src), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-progressive", "-sample", "2x2", "-outfile", str(extra_prog / f"{sc}_cjpeg_def_al1.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-progressive", "-optimize", "-sample", "2x2", "-outfile", str(extra_prog / f"{sc}_cjpeg_opt_al1.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "50", "-progressive", "-sample", "2x2", "-outfile", str(extra_prog / f"{sc}_cjpeg_q50_al1.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-progressive", "-sample", "1x1", "-outfile", str(extra_prog / f"{sc}_cjpeg_444_al1.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-progressive", "-grayscale", "-outfile", str(extra_prog / f"{sc}_cjpeg_gray_al1.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-sample", "2x2", "-scans", str(p_al0), "-outfile", str(extra_prog / f"{sc}_cjpeg_scans_al0.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-sample", "2x2", "-scans", str(p_al2), "-outfile", str(extra_prog / f"{sc}_cjpeg_scans_al2.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-sample", "2x2", "-scans", str(p_ni), "-outfile", str(extra_prog / f"{sc}_cjpeg_scans_noninterleaved.jpg"), str(ppm)])
        if has_pil:
            im = Image.open(ppm).convert("RGB")
            im.save(extra_prog / f"{sc}_pillow_prog_q85.jpg", format="JPEG", quality=85, progressive=True, optimize=True)
        ppm.unlink(missing_ok=True)

    # 3. 5-resolution competitor benchmark suite from s01_tokyo.jpg (16:9: 256..3840)
    print("[3/3] Generating 5-resolution benchmark inputs (256..3840)...")
    generate_bench_sizes(raw_dir / "s01_tokyo.jpg", corpus_root / "audit_extra" / "bench_sizes")


def generate_bench_sizes(tokyo: Path, bench_dir: Path):
    """Generate only the inputs used by the C and ecosystem comparisons."""
    bench_dir.mkdir(parents=True, exist_ok=True)
    sizes = [(256, 144), (512, 288), (1024, 576), (1920, 1080), (3840, 2160)]
    for w, h in sizes:
        ppm = bench_dir / f"fp_bench_{w}.ppm"
        subprocess.check_call(["ffmpeg", "-v", "error", "-y", "-i", str(tokyo), "-vf", f"scale={w}:{h}:flags=lanczos", str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "75", "-sample", "2x2", "-outfile", str(bench_dir / f"s01_tokyo_{w}_base_q75.jpg"), str(ppm)])
        subprocess.check_call([CJPEG, "-quality", "85", "-progressive", "-sample", "2x2", "-outfile", str(bench_dir / f"s01_tokyo_{w}_prog_q85.jpg"), str(ppm)])
        subprocess.check_call(["ffmpeg", "-v", "error", "-y", "-i", str(ppm), "-pix_fmt", "rgba", str(bench_dir / f"s01_tokyo_{w}.png")])
        ppm.unlink(missing_ok=True)


def build_manifest(repo_root: Path, corpus_root: Path, out_csv: Path):
    rows = []

    def add_file(path: Path, rel_group: str, split: str, provenance: str, checked_in: bool):
        fmt, w, h, sub, dri = inspect_image_header(path)
        rows.append({
            "rel_path": f"{rel_group}/{path.name}",
            "checked_in": "yes" if checked_in else "no",
            "split": split,
            "format": fmt,
            "width": w,
            "height": h,
            "subsampling": sub,
            "dri": dri,
            "bytes": path.stat().st_size,
            "sha256": sha256_file(path),
            "provenance": provenance,
        })

    # Checked-in fixtures & docs assets
    for p in sorted((repo_root / "tests" / "fixtures").iterdir()):
        if p.is_file():
            add_file(p, "tests/fixtures", "fixture", "checked-in repo test fixture (derived from s01_tokyo / synthetic PNG)", True)
    for p in sorted((repo_root / "docs" / "assets").glob("scene_*.jpg")):
        add_file(p, "docs/assets", "demo", "checked-in interactive visual demo asset", True)

    # Research corpus directories
    groups = [
        ("raw", "source", "source photograph (s01..s10 dev/showcase; r01..r14 DSLR test)"),
        ("fprg", "perceptual_24", "1024x576 Lanczos RGBA extracted from raw/*.jpg"),
        ("fprg_ext", "test_dslr_ext20", "1024x576 Lanczos RGBA unseen full-color DSLR (Picsum IDs)"),
        ("jpeg_base", "syncdc_base", "cjpeg 3.1.3 baseline non-restart JPEGs (Q50/Q75/Q90 4:2:0, Q85 4:4:4, 4K gray)"),
        ("jpeg_prog", "prog_base", "cjpeg 3.1.3 -progressive Q85 4:2:0 JPEGs"),
        ("png", "codec_4k", "ffmpeg 7.1.1 4K RGBA PNGs"),
        ("webp", "codec_4k", "ffmpeg 7.1.1 libwebp Q85 4K WebPs"),
        ("synthetic", "synthetic", "synthetic accent & edge-case stress tests"),
        ("audit_extra/syncdc", "syncdc_extended", "extended SyncDC audit: 4:2:2, gray, DRI, cjpeg -opt/Q30/Q95, ffmpeg MJPEG, Apple sips"),
        ("audit_extra/prog", "prog_extended", "multi-encoder / multi-scan-script progressive audit"),
        ("audit_extra/bench_sizes", "bench_5sizes", "5-resolution (256..3840) competitor shootout inputs from s01_tokyo"),
    ]
    for sub, split_default, prov in groups:
        d = corpus_root / sub
        if not d.exists():
            continue
        for p in sorted(d.iterdir()):
            if not p.is_file() or p.suffix.lower() not in (".jpg", ".png", ".webp", ".fprg"):
                continue
            sp = split_default
            if sub in ("raw", "fprg"):
                sp = "dev_10" if p.name.startswith("s") else "test_dslr_14"
            add_file(p, f"corpus/{sub}", sp, prov, False)

    for nv in sorted(corpus_root.glob("tv_stream_*.nv12")):
        add_file(nv, "corpus", "ambil1_video", "ffmpeg synthetic panning/multi-scene planar NV12 clip from raw/*.jpg", False)

    out_csv.parent.mkdir(parents=True, exist_ok=True)
    with open(out_csv, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=[
            "rel_path", "checked_in", "split", "format", "width", "height",
            "subsampling", "dri", "bytes", "sha256", "provenance",
        ])
        w.writeheader()
        w.writerows(rows)
    print(f"Wrote {len(rows)} entries to {out_csv}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo-root", type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument("--corpus-root", type=Path, default=Path("corpus"),
                    help="Directory containing raw/, fprg/, fprg_ext/, jpeg_base/, etc.")
    ap.add_argument("--manifest-only", action="store_true")
    args = ap.parse_args()

    if not args.manifest_only:
        generate_audit_variants(args.corpus_root)
    build_manifest(args.repo_root, args.corpus_root, args.repo_root / "paper" / "data" / "corpus_manifest.csv")


if __name__ == "__main__":
    main()
