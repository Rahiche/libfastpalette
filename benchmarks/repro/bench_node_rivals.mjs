#!/usr/bin/env node
/**
 * Auditable Node.js Competitor Benchmark Driver
 *
 * Benchmarks libfastpalette (N-API T=1 & T=4) against:
 *   - sharp (libvips SIMD 112px thumbnail + 5-bit MMCQ)
 *   - colorthief (default K=16)
 *   - node-vibrant v4 (6-swatch vibrant palette — explicitly flagged in metadata)
 *
 * Usage: NODE_PATH=/tmp/fp_repro_node/node_modules node benchmarks/repro/bench_node_rivals.mjs <bench_sizes_dir>
 */
import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { performance } from 'node:perf_hooks';
import { createRequire } from 'node:module';
import { extractEncoded, shutdownPool } from '../../bindings/node/index.mjs';

const require = createRequire(import.meta.url);
const sharp = require('sharp');
const { getPalette } = require('colorthief');
const { Vibrant } = require('node-vibrant/node');

function pkgVersion(pkgName) {
  const roots = (process.env.NODE_PATH || '').split(':').filter(Boolean);
  for (const r of roots) {
    try {
      return JSON.parse(readFileSync(join(r, pkgName, 'package.json'), 'utf8')).version;
    } catch (_) {}
  }
  return 'unknown';
}

const benchDir = process.argv[2];
if (!benchDir) {
  console.error('Usage: node bench_node_rivals.mjs <bench_sizes_dir>');
  process.exit(2);
}

function mmcqRgb(buf, nPx, maxColors) {
  const hist = new Int32Array(32768);
  for (let i = 0; i < nPx; i++) {
    const o = i * 3;
    hist[((buf[o] >> 3) << 10) | ((buf[o + 1] >> 3) << 5) | (buf[o + 2] >> 3)]++;
  }
  const boxes = [{ r0: 0, r1: 31, g0: 0, g1: 31, b0: 0, b1: 31, count: nPx }];
  while (boxes.length < maxColors) {
    let best = -1, bestSc = -1;
    for (let i = 0; i < boxes.length; i++) {
      const b = boxes[i];
      const sp = Math.max(b.r1 - b.r0, b.g1 - b.g0, b.b1 - b.b0);
      if (sp > 0 && b.count > 1 && b.count * sp > bestSc) { bestSc = b.count * sp; best = i; }
    }
    if (best < 0) break;
    const b = boxes.splice(best, 1)[0];
    const dr = b.r1 - b.r0, dg = b.g1 - b.g0, db = b.b1 - b.b0;
    let axis = 0;
    if (dg >= dr && dg >= db) axis = 1; else if (db >= dr && db >= dg) axis = 2;
    let acc = 0; const target = b.count >> 1;
    if (axis === 0) {
      let sp = b.r0;
      for (let r = b.r0; r < b.r1; r++) {
        for (let g = b.g0; g <= b.g1; g++) {
          const base = (r << 10) | (g << 5);
          for (let bl = b.b0; bl <= b.b1; bl++) acc += hist[base | bl];
        }
        sp = r; if (acc >= target) break;
      }
      if (acc > 0) boxes.push({ r0: b.r0, r1: sp, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: acc });
      if (b.count - acc > 0) boxes.push({ r0: sp + 1, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc });
    } else if (axis === 1) {
      let sp = b.g0;
      for (let g = b.g0; g < b.g1; g++) {
        for (let r = b.r0; r <= b.r1; r++) {
          const base = (r << 10) | (g << 5);
          for (let bl = b.b0; bl <= b.b1; bl++) acc += hist[base | bl];
        }
        sp = g; if (acc >= target) break;
      }
      if (acc > 0) boxes.push({ r0: b.r0, r1: b.r1, g0: b.g0, g1: sp, b0: b.b0, b1: b.b1, count: acc });
      if (b.count - acc > 0) boxes.push({ r0: b.r0, r1: b.r1, g0: sp + 1, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc });
    } else {
      let sp = b.b0;
      for (let bl = b.b0; bl < b.b1; bl++) {
        for (let r = b.r0; r <= b.r1; r++) {
          for (let g = b.g0; g <= b.g1; g++) acc += hist[(r << 10) | (g << 5) | bl];
        }
        sp = bl; if (acc >= target) break;
      }
      if (acc > 0) boxes.push({ r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: sp, count: acc });
      if (b.count - acc > 0) boxes.push({ r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: sp + 1, b1: b.b1, count: b.count - acc });
    }
  }
  const out = [];
  for (const b of boxes) {
    let sr = 0, sg = 0, sb = 0, sw = 0;
    for (let r = b.r0; r <= b.r1; r++) {
      for (let g = b.g0; g <= b.g1; g++) {
        const base = (r << 10) | (g << 5);
        for (let bl = b.b0; bl <= b.b1; bl++) {
          const c = hist[base | bl];
          if (c > 0) { sr += (r * 8 + 4) * c; sg += (g * 8 + 4) * c; sb += (bl * 8 + 4) * c; sw += c; }
        }
      }
    }
    if (sw > 0) {
      const hex = '#' + [Math.round(sr / sw), Math.round(sg / sw), Math.round(sb / sw)]
        .map(v => Math.max(0, Math.min(255, v)).toString(16).padStart(2, '0')).join('');
      out.push(hex);
    }
  }
  return out;
}

const sizes = [256, 512, 1024, 1920, 3840];
const fmts = ['base', 'prog', 'png'];
const WARMUP = 3;
const RUNS = 15;
const SLOW_RUNS = 9; // for >150ms rivals at 4K

const out = {
  node_version: process.version,
  versions: {
    sharp: pkgVersion('sharp'),
    libvips: sharp.versions?.vips || 'unknown',
    colorthief: pkgVersion('colorthief'),
    node_vibrant: pkgVersion('node-vibrant'),
  },
  cases: [],
};

for (const sz of sizes) {
  for (const fmt of fmts) {
    const path = fmt === 'base' ? `${benchDir}/s01_tokyo_${sz}_base_q75.jpg`
               : fmt === 'prog' ? `${benchDir}/s01_tokyo_${sz}_prog_q85.jpg`
               : `${benchDir}/s01_tokyo_${sz}.png`;
    const buf = readFileSync(path);
    const methods = {};

    // 1. libfastpalette T=1 & T=4
    for (const [k, par] of [['fp_t1', false], ['fp_t4', true]]) {
      const opts = { maxColors: 16, space: 'din99d', parallelJpeg: par };
      for (let i = 0; i < WARMUP; i++) extractEncoded(buf, opts);
      const samples = [];
      let res;
      for (let i = 0; i < RUNS; i++) {
        const t0 = performance.now();
        res = extractEncoded(buf, opts);
        samples.push(Number((performance.now() - t0).toFixed(4)));
      }
      methods[k] = { samples_ms: samples, palette_hex: res.colors.map(c => c.hex) };
    }

    // 2. sharp (libvips SIMD resize 112px + MMCQ)
    {
      for (let i = 0; i < WARMUP; i++) {
        await sharp(buf).resize(112, 112, { fit: 'inside' }).removeAlpha().raw().toBuffer({ resolveWithObject: true });
      }
      const samples = [];
      let pal = [];
      for (let i = 0; i < RUNS; i++) {
        const t0 = performance.now();
        const { data, info } = await sharp(buf).resize(112, 112, { fit: 'inside' }).removeAlpha().raw().toBuffer({ resolveWithObject: true });
        pal = mmcqRgb(data, info.width * info.height, 16);
        samples.push(Number((performance.now() - t0).toFixed(4)));
      }
      methods.sharp_112px_mmcq = { samples_ms: samples, palette_hex: pal };
    }

    // 3. colorthief (K=16)
    {
      const nr = sz >= 1920 ? SLOW_RUNS : RUNS;
      for (let i = 0; i < 2; i++) await getPalette(buf, { colorCount: 16, quality: 10 });
      const samples = [];
      let pal = [];
      for (let i = 0; i < nr; i++) {
        const t0 = performance.now();
        const res = await getPalette(buf, { colorCount: 16, quality: 10 });
        samples.push(Number((performance.now() - t0).toFixed(4)));
        if (i === nr - 1 && Array.isArray(res)) {
          pal = res.map(c => typeof c.hex === 'function' ? c.hex() : ('#' + c.map(v => v.toString(16).padStart(2, '0')).join('')));
        }
      }
      methods.colorthief = { samples_ms: samples, palette_hex: pal };
    }

    // 4. node-vibrant v4 (6 swatches)
    {
      const nr = sz >= 1920 ? SLOW_RUNS : RUNS;
      for (let i = 0; i < 2; i++) await Vibrant.from(buf).getPalette();
      const samples = [];
      let pal = [];
      for (let i = 0; i < nr; i++) {
        const t0 = performance.now();
        const res = await Vibrant.from(buf).getPalette();
        samples.push(Number((performance.now() - t0).toFixed(4)));
        if (i === nr - 1 && res) {
          pal = Object.values(res).filter(Boolean).map(sw => sw.hex);
        }
      }
      methods.node_vibrant_6swatch = { samples_ms: samples, palette_hex: pal };
    }

    out.cases.push({ size: sz, fmt, bytes: buf.length, methods });
  }
}

shutdownPool();
console.log(JSON.stringify(out, null, 2));
