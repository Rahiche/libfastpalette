import { createRequire } from "node:module";

const require = createRequire(import.meta.url);
const native = require("./fastpalette.node");

export const FP_FLAG_L1_PCA = 1 << 4;
export const FP_FLAG_DIN99D = 1 << 5;
export const FP_FLAG_PARALLEL_JPEG = 1 << 6;
export const FP_FLAG_SPARSE_AC = 1 << 7;
export const FP_FLAG_REFINE_PROGRESSIVE_DC = 1 << 8;
export const FP_FLAG_DENSE_PNG = 1 << 9;
export const FP_FLAG_DEFAULT_FAST = FP_FLAG_L1_PCA | FP_FLAG_DIN99D;

export function version() {
  return native.version();
}

export function extractEncoded(buffer, opts = {}) {
  const maxColors = opts.maxColors ?? 16;
  const space = opts.space ?? "din99d";
  let flags = 0;
  if (space === "din99d") flags |= FP_FLAG_L1_PCA | FP_FLAG_DIN99D;
  else if (space === "oklab") flags |= FP_FLAG_L1_PCA;
  if (opts.parallelJpeg) flags |= FP_FLAG_PARALLEL_JPEG;
  if (opts.sparseAc) flags |= FP_FLAG_SPARSE_AC;
  if (opts.refineProgressiveDc) flags |= FP_FLAG_REFINE_PROGRESSIVE_DC;
  if (opts.densePng) flags |= FP_FLAG_DENSE_PNG;
  return native.extractEncodedRaw(buffer, maxColors, flags);
}

export function shutdownPool() {
  native.shutdownPool();
}
