import { FastPalette } from "./mod.ts";

Deno.test("Deno FFI SyncDC bit-exact DIN99d extraction", async () => {
  const fp = new FastPalette();
  try {
    const jpg = await Deno.readFile(new URL("../../tests/fixtures/sample_nonrst.jpg", import.meta.url));
    const seq = fp.extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: false });
    const par = fp.extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: true });
    if (par.format !== 7 && par.format !== 1) throw new Error(`Expected SyncDC or sequential DC, got ${par.format}`);
    if (JSON.stringify(seq.colors) !== JSON.stringify(par.colors)) {
      throw new Error("SyncDC palette did not match sequential DC bit-for-bit");
    }
    const al1 = await Deno.readFile(new URL("../../tests/fixtures/sample_prog_al1.jpg", import.meta.url));
    const al2 = await Deno.readFile(new URL("../../tests/fixtures/sample_prog_al2.jpg", import.meta.url));
    const refined = fp.extractEncoded(al1, { refineProgressiveDc: true });
    if (JSON.stringify(refined.colors) !== JSON.stringify(fp.extractEncoded(al2).colors)) {
      throw new Error("Progressive refinement mismatch");
    }
    const png = await Deno.readFile(new URL("../../tests/fixtures/grid_rgba.png", import.meta.url));
    if (fp.extractEncoded(png).sampledPixels !== 1024 * 512 / 4 ||
        fp.extractEncoded(png, { densePng: true }).sampledPixels !== 1024 * 512) {
      throw new Error("PNG sampling mismatch");
    }
    console.log(`  [PASS] Deno FFI binding (cnt=${par.colors.length}, top=${par.colors[0].hex}, format=${par.format})`);
  } finally {
    fp.close();
  }
});
