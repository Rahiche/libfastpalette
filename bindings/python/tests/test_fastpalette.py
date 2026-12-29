from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import fastpalette as fp  # noqa: E402


def main() -> None:
    assert fp.version() == "0.2.1"
    fixture = Path(__file__).resolve().parents[3] / "tests" / "fixtures" / "sample_nonrst.jpg"
    data = fixture.read_bytes()

    seq = fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=False)
    par = fp.extract_encoded(data, 16, space="din99d", parallel_jpeg=True)
    assert seq.colors == par.colors, "SyncDC-JPEG must be bit-identical to sequential!"
    assert par.format in (1, 7)  # sequential fallback on low-core hosts
    al1 = (fixture.parent / "sample_prog_al1.jpg").read_bytes()
    al2 = (fixture.parent / "sample_prog_al2.jpg").read_bytes()
    refined = fp.extract_encoded(al1, refine_progressive_dc=True)
    assert refined.colors == fp.extract_encoded(al2).colors
    assert refined.colors != fp.extract_encoded(al1).colors

    png = (fixture.parent / "grid_rgba.png").read_bytes()
    assert fp.extract_encoded(png).sampled_pixels == 1024 * 512 // 4
    assert fp.extract_encoded(png, dense_png=True).sampled_pixels == 1024 * 512

    sac = fp.extract_encoded(data, 16, space="din99d", sparse_ac=True)
    assert sac.format == 8
    assert sac.sampled_pixels == sac.width * sac.height

    w, h = 320, 180
    nv12 = bytearray(w * h * 3 // 2)
    nv12[: w * h // 2] = bytes([82]) * (w * h // 2)
    nv12[w * h // 2 : w * h] = bytes([41]) * (w * h // 2)
    uv_off = w * h
    for y in range(h // 2):
        u, v = (90, 240) if y < h // 4 else (240, 110)
        for x in range(0, w, 2):
            nv12[uv_off + y * w + x] = u
            nv12[uv_off + y * w + x + 1] = v

    with fp.AmbiL1(fp.FP_AMBI_BT601, fp.FP_AMBI_MODE_FAST_128K) as ambi:
        zones = ambi.extract_nv12(bytes(nv12), w, h, stride=2)
        assert len(zones) == 32
        assert ((zones[0].argb >> 16) & 0xFF) > 180
        assert (zones[10].argb & 0xFF) > 180

    fp.shutdown_pool()
    print(f"  [PASS] Python ctypes binding (v{fp.version()}, top={par.colors[0].hex}, 32 AmbiL1 zones)")


if __name__ == "__main__":
    main()
