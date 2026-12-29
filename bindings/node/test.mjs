import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { extractEncoded, shutdownPool, version } from "./index.mjs";

assert.equal(version(), "0.2.0");
const jpg = readFileSync(fileURLToPath(new URL("../../tests/fixtures/sample_nonrst.jpg", import.meta.url)));

const seq = extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: false });
const par = extractEncoded(jpg, { maxColors: 16, space: "din99d", parallelJpeg: true });
assert.equal(par.format, 7);
assert.deepEqual(seq.colors, par.colors);
shutdownPool();
console.log(`  [PASS] Node.js N-API native addon (v${version()}, cnt=${par.colors.length}, top=${par.colors[0].hex}, format=SyncDC)`);
