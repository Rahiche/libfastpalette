/**
 * Fast in-browser Oklab perceptual quantizer & 32-zone perimeter halo sampler
 * mirroring libfastpalette's C99 SIMD algorithms for live 60 FPS video halos
 * and instant custom photo quantization.
 */
(function (global) {
  const SRGB_LIN = new Float32Array(257);
  for (let i = 0; i < 256; i++) {
    const v = i / 255;
    SRGB_LIN[i] = v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
  }
  SRGB_LIN[256] = 1;

  function srgbToLin(v) {
    if (v <= 0) return 0;
    if (v >= 255) return 1;
    const idx = v | 0;
    return SRGB_LIN[idx] + (v - idx) * (SRGB_LIN[idx + 1] - SRGB_LIN[idx]);
  }

  function linToSrgb8(v) {
    if (v <= 0) return 0;
    if (v >= 1) return 255;
    const s = v <= 0.0031308 ? 12.92 * v : 1.055 * Math.pow(v, 1 / 2.4) - 0.055;
    const iv = (s * 255 + 0.5) | 0;
    return iv < 0 ? 0 : iv > 255 ? 255 : iv;
  }

  function rgbToOklab(r8, g8, b8) {
    const r = srgbToLin(r8), g = srgbToLin(g8), b = srgbToLin(b8);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return [
      0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
      1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
      0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s,
    ];
  }

  function oklabToRgb(L, a, b) {
    const l_ = L + 0.3963377774 * a + 0.2158037573 * b;
    const m_ = L - 0.1055613458 * a - 0.0638541728 * b;
    const s_ = L - 0.0894841775 * a - 1.2914855480 * b;
    const l = l_ * l_ * l_, m = m_ * m_ * m_, s = s_ * s_ * s_;
    return [
      linToSrgb8(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
      linToSrgb8(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
      linToSrgb8(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s),
    ];
  }

  function rgbToHex(r, g, b) {
    return '#' + ((1 << 24) | (r << 16) | (g << 8) | b).toString(16).slice(1).toUpperCase();
  }

  function hexToRgb(hex) {
    const n = parseInt(hex.slice(1), 16);
    return [(n >> 16) & 255, (n >> 8) & 255, n & 255];
  }

  function boostOklabChroma(r, g, b, chromaMult = 1.22, minL = 0.26) {
    let [L, a, ob] = rgbToOklab(r, g, b);
    L = Math.max(minL, Math.min(0.84, L * 1.06 + 0.03));
    a *= chromaMult;
    ob *= chromaMult;
    return [L, a, ob];
  }

  // Reusable 5-bit scratch buffers for zero-GC live extraction
  const BIN_COUNT = 32 * 32 * 32;
  const wt = new Uint32Array(BIN_COUNT);
  const mr = new Uint32Array(BIN_COUNT);
  const mg = new Uint32Array(BIN_COUNT);
  const mb = new Uint32Array(BIN_COUNT);
  const touched = new Int32Array(BIN_COUNT);

  function extractOklabPalette(rgba, maxColors = 8, stride = 1) {
    let touchedLen = 0;
    const step = Math.max(1, stride) * 4;
    for (let i = 0; i < rgba.length; i += step) {
      if (rgba[i + 3] < 128) continue;
      const r = rgba[i], g = rgba[i + 1], b = rgba[i + 2];
      const idx = ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3);
      if (wt[idx] === 0) touched[touchedLen++] = idx;
      wt[idx]++;
      mr[idx] += r;
      mg[idx] += g;
      mb[idx] += b;
    }
    if (touchedLen === 0) return [];

    const m = touchedLen;
    const pL = new Float32Array(m);
    const pa = new Float32Array(m);
    const pb = new Float32Array(m);
    const pw = new Float32Array(m);

    for (let i = 0; i < m; i++) {
      const idx = touched[i];
      const w = wt[idx];
      const inv = 1 / w;
      const lab = rgbToOklab(mr[idx] * inv, mg[idx] * inv, mb[idx] * inv);
      pL[i] = lab[0]; pa[i] = lab[1]; pb[i] = lab[2]; pw[i] = w;
      wt[idx] = 0; mr[idx] = 0; mg[idx] = 0; mb[idx] = 0;
    }

    const k = Math.min(maxColors, m);
    const cL = new Float32Array(k);
    const ca = new Float32Array(k);
    const cb = new Float32Array(k);

    let first = 0;
    for (let i = 1; i < m; i++) if (pw[i] > pw[first]) first = i;
    cL[0] = pL[first]; ca[0] = pa[first]; cb[0] = pb[first];

    const minDist = new Float32Array(m).fill(1e30);
    for (let c = 1; c < k; c++) {
      let bestIdx = 0, bestScore = -1;
      const prevL = cL[c - 1], prevA = ca[c - 1], prevB = cb[c - 1];
      for (let i = 0; i < m; i++) {
        const dL = pL[i] - prevL, da = pa[i] - prevA, db = pb[i] - prevB;
        const d2 = dL * dL + da * da + db * db;
        if (d2 < minDist[i]) minDist[i] = d2;
        const score = minDist[i] * Math.sqrt(pw[i]);
        if (score > bestScore) { bestScore = score; bestIdx = i; }
      }
      cL[c] = pL[bestIdx]; ca[c] = pa[bestIdx]; cb[c] = pb[bestIdx];
    }

    const sumL = new Float64Array(k), suma = new Float64Array(k), sumb = new Float64Array(k), pop = new Float64Array(k);
    const iters = 7;
    for (let it = 0; it < iters; it++) {
      sumL.fill(0); suma.fill(0); sumb.fill(0); pop.fill(0);
      for (let i = 0; i < m; i++) {
        const L = pL[i], a = pa[i], b = pb[i];
        let bestK = 0, bestD2 = 1e30;
        for (let j = 0; j < k; j++) {
          const dL = L - cL[j], da = a - ca[j], db = b - cb[j];
          const d2 = dL * dL + da * da + db * db;
          if (d2 < bestD2) { bestD2 = d2; bestK = j; }
        }
        const w = pw[i];
        sumL[bestK] += L * w; suma[bestK] += a * w; sumb[bestK] += b * w; pop[bestK] += w;
      }
      const alpha = it < iters - 2 ? 1.45 : 1.0;
      for (let j = 0; j < k; j++) {
        if (pop[j] <= 0) continue;
        const inv = 1 / pop[j];
        cL[j] = Math.min(1, Math.max(0, cL[j] + alpha * (sumL[j] * inv - cL[j])));
        ca[j] = ca[j] + alpha * (suma[j] * inv - ca[j]);
        cb[j] = cb[j] + alpha * (sumb[j] * inv - cb[j]);
      }
    }

    const out = [];
    for (let j = 0; j < k; j++) {
      if (pop[j] <= 0) continue;
      const [r, g, b] = oklabToRgb(cL[j], ca[j], cb[j]);
      out.push({ hex: rgbToHex(r, g, b), r, g, b, pop: pop[j], L: cL[j], a: ca[j], ob: cb[j], chroma: Math.hypot(ca[j], cb[j]) });
    }
    out.sort((x, y) => y.pop - x.pop);
    return out;
  }

  /**
   * Auto-letterbox probe (mirrors fp_ambil1_detect_crop_nv12): detects dark top/bottom
   * widescreen cinema bars in sub-microsecond logic.
   */
  function detectLetterbox(rgba, w, h) {
    const maxCrop = Math.floor(h * 0.24);
    let top = 0;
    for (let y = 0; y < maxCrop; y++) {
      let lumSum = 0, n = 0;
      for (let x = Math.floor(w * 0.15); x < Math.floor(w * 0.85); x += 4) {
        const off = (y * w + x) * 4;
        lumSum += 0.299 * rgba[off] + 0.587 * rgba[off + 1] + 0.114 * rgba[off + 2];
        n++;
      }
      if (lumSum / Math.max(1, n) < 16) top = y + 1;
      else break;
    }
    let bottom = h;
    for (let y = h - 1; y >= h - maxCrop; y--) {
      let lumSum = 0, n = 0;
      for (let x = Math.floor(w * 0.15); x < Math.floor(w * 0.85); x += 4) {
        const off = (y * w + x) * 4;
        lumSum += 0.299 * rgba[off] + 0.587 * rgba[off + 1] + 0.114 * rgba[off + 2];
        n++;
      }
      if (lumSum / Math.max(1, n) < 16) bottom = y;
      else break;
    }
    if (bottom - top < h * 0.45) return { top: 0, bottom: h, active: false };
    return { top, bottom, active: top >= 3 || (h - bottom) >= 3 };
  }

  /**
   * Samples 32 perimeter zones (10 top, 10 bottom, 6 left, 6 right) in perceptual Oklab
   * matching libfastpalette's AmbiL1 32-zone perimeter layout.
   */
  function sampleAmbi32(rgba, w, h, useCrop = true) {
    const crop = useCrop ? detectLetterbox(rgba, w, h) : { top: 0, bottom: h, active: false };
    const y0 = crop.top;
    const y1 = crop.bottom;
    const activeH = Math.max(8, y1 - y0);
    const bandY = Math.max(4, Math.floor(activeH * 0.18));
    const bandX = Math.max(4, Math.floor(w * 0.16));

    function avgRectOklab(rx0, ry0, rx1, ry1, chromaWeight = true) {
      let sumL = 0, sumA = 0, sumB = 0, sumW = 0;
      for (let y = ry0; y < ry1; y += 2) {
        for (let x = rx0; x < rx1; x += 2) {
          const off = (y * w + x) * 4;
          const r = rgba[off], g = rgba[off + 1], b = rgba[off + 2];
          const [L, a, ob] = rgbToOklab(r, g, b);
          const chroma = Math.hypot(a, ob);
          const wtPx = chromaWeight ? (0.35 + chroma * 7.5 + L * 0.5) : 1.0;
          sumL += L * wtPx;
          sumA += a * wtPx;
          sumB += ob * wtPx;
          sumW += wtPx;
        }
      }
      if (sumW <= 0) return [0.18, 0, 0];
      return [sumL / sumW, sumA / sumW, sumB / sumW];
    }

    const zones = new Array(32);
    // 0..9 Top (left -> right)
    for (let i = 0; i < 10; i++) {
      zones[i] = avgRectOklab(Math.floor(i * w / 10), y0, Math.floor((i + 1) * w / 10), Math.min(y1, y0 + bandY), true);
    }
    // 10..19 Bottom (left -> right)
    for (let i = 0; i < 10; i++) {
      zones[10 + i] = avgRectOklab(Math.floor(i * w / 10), Math.max(y0, y1 - bandY), Math.floor((i + 1) * w / 10), y1, true);
    }
    // 20..25 Left (top -> bottom)
    for (let i = 0; i < 6; i++) {
      zones[20 + i] = avgRectOklab(0, y0 + Math.floor(i * activeH / 6), bandX, y0 + Math.floor((i + 1) * activeH / 6), true);
    }
    // 26..31 Right (top -> bottom)
    for (let i = 0; i < 6; i++) {
      zones[26 + i] = avgRectOklab(w - bandX, y0 + Math.floor(i * activeH / 6), w, y0 + Math.floor((i + 1) * activeH / 6), true);
    }
    return { zones, crop };
  }

  /**
   * Classic uncropped linear-RGB 32-zone sampler (no letterbox crop, duller on dark cinema bars).
   */
  function sampleClassicRgb32(rgba, w, h) {
    const bandY = Math.max(4, Math.floor(h * 0.14));
    const bandX = Math.max(4, Math.floor(w * 0.14));
    function avgRectRgb(rx0, ry0, rx1, ry1) {
      let sr = 0, sg = 0, sb = 0, n = 0;
      for (let y = ry0; y < ry1; y += 2) {
        for (let x = rx0; x < rx1; x += 2) {
          const off = (y * w + x) * 4;
          sr += rgba[off]; sg += rgba[off + 1]; sb += rgba[off + 2]; n++;
        }
      }
      if (!n) return [18, 18, 22];
      return [Math.round(sr / n), Math.round(sg / n), Math.round(sb / n)];
    }
    const zones = new Array(32);
    for (let i = 0; i < 10; i++) zones[i] = avgRectRgb(Math.floor(i * w / 10), 0, Math.floor((i + 1) * w / 10), bandY);
    for (let i = 0; i < 10; i++) zones[10 + i] = avgRectRgb(Math.floor(i * w / 10), h - bandY, Math.floor((i + 1) * w / 10), h);
    for (let i = 0; i < 6; i++) zones[20 + i] = avgRectRgb(0, Math.floor(i * h / 6), bandX, Math.floor((i + 1) * h / 6));
    for (let i = 0; i < 6; i++) zones[26 + i] = avgRectRgb(w - bandX, Math.floor(i * h / 6), w, Math.floor((i + 1) * h / 6));
    return zones;
  }

  global.FastPaletteJS = {
    extractOklabPalette,
    sampleAmbi32,
    sampleClassicRgb32,
    detectLetterbox,
    boostOklabChroma,
    rgbToOklab,
    oklabToRgb,
    hexToRgb,
    rgbToHex,
  };
})(window);
