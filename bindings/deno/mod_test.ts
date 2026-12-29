import { FastPalette } from "./mod.ts";

Deno.test("Deno FFI SyncDC bit-exact DIN99d extraction", async () => {
  const fp = new FastPalette();
  try {
    const jpg = await Deno.readFile(new URL("../../tests/fixtures/sample_nonrst.jpg", import.meta.url));
    const seq = fp.extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: false });
    const par = fp.extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: true });
    if (par.format !== 7) throw new Error(`Expected SyncDC format 7, got ${par.format}`);
    if (JSON.stringify(seq.colors) !== JSON.stringify(par.colors)) {
      throw new Error("SyncDC palette did not match sequential DC bit-for-bit");
    }
    console.log(`  [PASS] Deno FFI binding (cnt=${par.colors.length}, top=${par.colors[0].hex}, format=SyncDC)`);
  } finally {
    fp.close();
  }
});
