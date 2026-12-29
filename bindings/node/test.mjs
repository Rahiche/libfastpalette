import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { extractEncoded, shutdownPool, version } from "./index.mjs";

assert.equal(version(), "0.2.0");
const jpg = readFileSync(fileURLToPath(new URL("../../tests/fixtures/sample_nonrst.jpg", import.meta.url)));

const seq = extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: false });
const par = extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: true });
assert.ok(par.format === 7 || par.format === 1);
assert.deepEqual(seq.colors, par.colors);
const al1 = readFileSync(new URL("../../tests/fixtures/sample_prog_al1.jpg", import.meta.url));
const al2 = readFileSync(new URL("../../tests/fixtures/sample_prog_al2.jpg", import.meta.url));
assert.deepEqual(extractEncoded(al1, { refineProgressiveDc: true }).colors, extractEncoded(al2).colors);
const png = readFileSync(new URL("../../tests/fixtures/grid_rgba.png", import.meta.url));
assert.equal(extractEncoded(png).sampledPixels, 1024 * 512 / 4);
assert.equal(extractEncoded(png, { densePng: true }).sampledPixels, 1024 * 512);
shutdownPool();
console.log(`  [PASS] Node.js N-API native addon (v${version()}, cnt=${par.colors.length}, top=${par.colors[0].hex}, format=${par.format})`);
