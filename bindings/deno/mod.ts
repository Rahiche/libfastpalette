/**
 * Zero-dependency Deno FFI binding for libfastpalette.
 */

export const FP_FLAG_IGNORE_TRANSPARENT = 1 << 0;
export const FP_FLAG_L1_PCA = 1 << 4;
export const FP_FLAG_DIN99D = 1 << 5;
export const FP_FLAG_PARALLEL_JPEG = 1 << 6;
export const FP_FLAG_SPARSE_AC = 1 << 7;
export const FP_FLAG_REFINE_PROGRESSIVE_DC = 1 << 8;
export const FP_FLAG_DENSE_PNG = 1 << 9;
export const FP_FLAG_DEFAULT_FAST = FP_FLAG_L1_PCA | FP_FLAG_DIN99D;

export interface PaletteColor {
  argb: number;
  hex: string;
  population: number;
  L: number;
  a: number;
  b: number;
  chroma: number;
}

export interface PaletteResult {
  colors: PaletteColor[];
  width: number;
  height: number;
  sampledPixels: number;
  format: number;
}

export interface ExtractOptions {
  maxColors?: number;
  space?: "din99d" | "oklab" | "wu5bit";
  parallelJpeg?: boolean;
  sparseAc?: boolean;
  refineProgressiveDc?: boolean;
  densePng?: boolean;
}

const SYMBOLS = {
  fp_quantize_encoded: {
    parameters: ["buffer", "usize", "u32", "u32", "buffer", "buffer", "buffer"],
    result: "i32",
  },
  fp_jpeg_pool_shutdown: {
    parameters: [],
    result: "void",
  },
} as const;

export class FastPalette {
  #lib: Deno.DynamicLibrary<typeof SYMBOLS>;

  constructor(libPath?: string) {
    const ext = Deno.build.os === "darwin" ? "dylib" : Deno.build.os === "windows" ? "dll" : "so";
    const resolved = libPath ?? new URL(`../../build/libfastpalette.${ext}`, import.meta.url).pathname;
    this.#lib = Deno.dlopen(resolved, SYMBOLS);
  }

  extractEncoded(data: Uint8Array<ArrayBuffer>, opts: ExtractOptions = {}): PaletteResult {
    const k = Math.max(1, Math.min(256, opts.maxColors ?? 16));
    const space = opts.space ?? "din99d";
    let flags = 0;
    if (space === "din99d") flags |= FP_FLAG_L1_PCA | FP_FLAG_DIN99D;
    else if (space === "oklab") flags |= FP_FLAG_L1_PCA;
    if (opts.parallelJpeg) flags |= FP_FLAG_PARALLEL_JPEG;
    if (opts.sparseAc) flags |= FP_FLAG_SPARSE_AC;
    if (opts.refineProgressiveDc) flags |= FP_FLAG_REFINE_PROGRESSIVE_DC;
    if (opts.densePng) flags |= FP_FLAG_DENSE_PNG;

    const colorsBuf = new Uint8Array(k * 24);
    const countBuf = new Uint32Array(1);
    const infoBuf = new Uint8Array(20);

    const rc = this.#lib.symbols.fp_quantize_encoded(
      data,
      BigInt(data.byteLength),
      k,
      flags,
      colorsBuf,
      countBuf,
      infoBuf,
    );
    if (rc !== 0) {
      throw new Error(`fp_quantize_encoded failed with code ${rc}`);
    }

    const cnt = countBuf[0];
    const dv = new DataView(colorsBuf.buffer);
    const colors: PaletteColor[] = [];
    for (let i = 0; i < cnt; i++) {
      const off = i * 24;
      const argb = dv.getUint32(off, true);
      const hex = "#" + (argb & 0xffffff).toString(16).padStart(6, "0").toUpperCase();
      colors.push({
        argb,
        hex,
        population: dv.getUint32(off + 4, true),
        L: dv.getFloat32(off + 8, true),
        a: dv.getFloat32(off + 12, true),
        b: dv.getFloat32(off + 16, true),
        chroma: dv.getFloat32(off + 20, true),
      });
    }

    const iv = new DataView(infoBuf.buffer);
    return {
      colors,
      width: iv.getUint32(0, true),
      height: iv.getUint32(4, true),
      sampledPixels: iv.getUint32(8, true),
      format: iv.getUint8(16),
    };
  }

  close(): void {
    this.#lib.symbols.fp_jpeg_pool_shutdown();
    this.#lib.close();
  }
}
