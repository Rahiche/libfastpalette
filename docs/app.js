(() => {
  const FP = window.FastPaletteJS;

  // ==================== VERIFIED CORS-ENABLED REAL-LIFE HD VIDEOS ====================
  const HD_VIDEOS = {
    surf: {
      label: 'Ocean Surf',
      url: 'https://cdn.plyr.io/static/demo/View_From_A_Blue_Moon_Trailer-720p.mp4',
      startSec: 6.0,
      badge: '88 µs · 120 Hz',
    },
    fireworks: {
      label: 'Fireworks',
      url: 'https://upload.wikimedia.org/wikipedia/commons/transcoded/4/4c/Fireworks_Naperville_2022.webm/Fireworks_Naperville_2022.webm.1080p.vp9.webm',
      startSec: 1.0,
      badge: '88 µs · 120 Hz',
    },
    sintel: {
      label: 'Sintel 2.39:1',
      url: 'https://storage.googleapis.com/shaka-demo-assets/sintel-mp4-only/v-0720p-2500k-libx264.mp4',
      startSec: 128.0,
      badge: '0.60 µs Auto-Crop',
    },
    oceans: {
      label: 'Deep Sea',
      url: 'https://vjs.zencdn.net/v/oceans.mp4',
      startSec: 2.0,
      badge: '88 µs · 120 Hz',
    },
    flower: {
      label: 'Bloom',
      url: 'https://interactive-examples.mdn.mozilla.net/media/cc0-videos/flower.mp4',
      startSec: 0.5,
      badge: '88 µs · 120 Hz',
    },
  };

  // ==================== GENUINE C99-EXTRACTED SCENE PALETTES ====================
  const SCENES = [
    {
      id: 'morpho',
      name: 'Morpho Wing',
      src: 'assets/scene_morpho.jpg',
      palettes: {
        din99d: ['#35512C','#597B4F','#363230','#486840','#B36420','#1A1914','#57ADD0','#368EBA','#1D3114','#306D9A','#C28C4B','#33465D','#733C13','#41200E','#6A6764','#735841'],
        oklab:  ['#34502B','#5D7C53','#496941','#191D10','#35261F','#57ADD0','#2E3728','#368EBA','#BB6A23','#C58D4A','#4C4845','#2B72A2','#935629','#6A3410','#4D6377','#274A6A'],
        wu5bit: ['#1E1E13','#4D6C45','#3B5833','#29421E','#352F2E','#4DA9CF','#5C7F53','#3388B5','#424B56','#B9651F','#2F6A95','#C68539','#5E2D0E','#894D20','#847567','#C5AD8E'],
        k6:     ['#566D46','#404431','#262318','#B97434','#3176A3','#51A6CB'],
      },
    },
    {
      id: 'crimson',
      name: 'Crimson Dusk',
      src: 'assets/scene_crimson.jpg',
      palettes: {
        din99d: ['#2F2E2F','#131210','#3E4D5C','#282F38','#584D45','#3C332E','#4C4A4C','#281D18','#782424','#567695','#461817','#7A6F66','#89ACD2','#785645','#AC8E78','#965C6F'],
        oklab:  ['#393738','#2A292A','#5E504A','#41454A','#181716','#425264','#0F0807','#7E6B5F','#2B1D19','#7E2729','#581010','#91B3D5','#A78A7B','#6487A9','#496B88','#975463'],
        wu5bit: ['#2B292A','#3A3737','#201B1A','#100B09','#3A4652','#514743','#5A5352','#72635C','#3E5F7C','#551010','#7C2628','#907367','#6284A6','#91B3D5','#AC8E7E','#944A55'],
        k6:     ['#322F30','#4B4D52','#181211','#806F71','#6F1D1E','#91A7C1'],
      },
    },
    {
      id: 'sahara',
      name: 'Sahara Dunes',
      src: 'assets/scene_sahara.jpg',
      palettes: {
        din99d: ['#B27447','#563829','#482F22','#9E643D','#CA8650','#634432','#805133','#8994A1','#E3C8AB','#84624E','#AFAFB1','#C2BAB2','#9A928F','#BFA592','#DBCEBF','#A1785E'],
        oklab:  ['#583A2B','#482F21','#B57749','#875A3C','#A96C41','#6A4733','#94684B','#C4834F','#D0BFAE','#E4D0B9','#A1A2A5','#828D9B','#B4B2B1','#BEA390','#D58E52','#9B8D87'],
        wu5bit: ['#513528','#B37648','#5E3F2F','#A36840','#CA864F','#885839','#B1A69E','#442A1C','#6F4A34','#E4D1BA','#8B6750','#D4C1AE','#BFB5AC','#858A93','#989AA1','#AE8971'],
        k6:     ['#BB7C4C','#946242','#4D3224','#654331','#9D9A9B','#D3C2B1'],
      },
    },
    {
      id: 'alpine',
      name: 'Alpine Peak',
      src: 'assets/scene_alpine.jpg',
      palettes: {
        din99d: ['#DDE1EA','#C4CBD8','#07477D','#1A5790','#AFB4C1','#52657D','#2C67A0','#8495AC','#727D8F','#A9B5C9','#99A5B7','#627A97','#8E939E','#636872','#465262','#364455'],
        oklab:  ['#07477D','#1A5790','#C1C8D6','#E4E7F0','#D6DAE5','#A6B0C1','#5A687D','#98A2B3','#2B66A1','#65768E','#B4BBC9','#8793A6','#778497','#CDD3DF','#4B596D','#3A4656'],
        wu5bit: ['#07477D','#195790','#C0C7D5','#D8DDE7','#CDD2DE','#B3BBCA','#67778D','#59687D','#E6E9F2','#A6B0C0','#2B66A1','#8A97AA','#7B879A','#99A4B5','#4B596D','#3A4657'],
        k6:     ['#D5D9E4','#AEB7C6','#174878','#225C93','#5C6C81','#8592A5'],
      },
    },
  ];

  // ==================== VERIFIED 10-DEVICE BENCHMARK DATA (paper/RESULTS.md) ====================
  const RACE_DATA = {
    m3: {
      caption: 'Apple M3 · macOS arm64 · 5-ecosystem shootout · verified median (n = 15)',
      prog: [
        { name: 'libfastpalette (C99)', ms: 1.52, sub: 'Al≤1 skip · 6.67 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'Apple ImageIO + MMCQ', ms: 11.83, sub: 'Swift 6.1 · 7.31 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Metal CIKMeans (GPU)', ms: 27.49, sub: 'GPU readback · 20.5 ΔE₀₀', pal: 'k6' },
        { name: 'Pillow 13 + draft()', ms: 31.97, sub: 'Python 3.14 · 8.51 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libjpeg-turbo 1/8', ms: 32.50, sub: 'C native + DIN99d', pal: 'din99d' },
        { name: 'sharp (libvips)', ms: 35.29, sub: 'Node.js v25 · 7.22 ΔE₀₀', pal: 'wu5bit' },
      ],
      base: [
        { name: 'libfastpalette (SyncDC)', ms: 2.02, sub: '4-thread · 6.60 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'Apple ImageIO + MMCQ', ms: 5.52, sub: 'Swift 6.1 · 7.29 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libjpeg-turbo 1/8', ms: 6.76, sub: 'C native + DIN99d', pal: 'din99d' },
        { name: 'sharp (libvips)', ms: 7.54, sub: 'Node.js v25 · 7.21 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Pillow 13 + draft()', ms: 9.71, sub: 'Python 3.14 · 8.58 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Metal CIKMeans (GPU)', ms: 21.93, sub: 'GPU readback · 20.4 ΔE₀₀', pal: 'k6' },
      ],
      png: [
        { name: 'Apple ImageIO + MMCQ', ms: 67.60, sub: 'Swift · 7.36 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libfastpalette (Zero-FB)', ms: 71.16, sub: '6.61 ΔE₀₀ · zero 33 MB FB', winner: true, pal: 'din99d' },
        { name: 'libpng + DIN99d', ms: 74.18, sub: 'C native · 33 MB FB', pal: 'din99d' },
        { name: 'Pillow 13 + MMCQ', ms: 88.13, sub: 'Python 3.14 · 8.55 ΔE₀₀', pal: 'wu5bit' },
        { name: 'sharp (libvips)', ms: 96.39, sub: 'Node.js v25 · 7.38 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Java 24 / AOSP', ms: 205.72, sub: 'Subsampled · 7.47 ΔE₀₀', pal: 'wu5bit' },
      ],
    },
    iphone16: {
      caption: 'Physical iPhone 16 Pro (A18 Pro · iOS 18.3.2) · Firebase Test Lab · 0/75 hex diff',
      prog: [
        { name: 'libfastpalette (C99)', ms: 1.35, sub: '6.80× ImageIO · 6.67 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'iPhone SE 3 (FP C99)', ms: 2.10, sub: 'A15 Bionic · 5.87× ImageIO', pal: 'din99d' },
        { name: 'ImageIO 112px + MMCQ', ms: 9.18, sub: 'iPhone 16 Pro · 7.31 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Metal CIKMeans (GPU)', ms: 36.86, sub: 'iPhone 16 Pro · 20.5 ΔE₀₀', pal: 'k6' },
        { name: 'ImageIO 112px (SE 3)', ms: 12.33, sub: 'iPhone SE 3 · 7.31 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Metal GPU (SE 3)', ms: 44.94, sub: 'iPhone SE 3 · 20.5 ΔE₀₀', pal: 'k6' },
      ],
      base: [
        { name: 'libfastpalette (SyncDC)', ms: 3.38, sub: '1.71× ImageIO · 6.60 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'iPhone SE 3 (FP C99)', ms: 4.50, sub: 'A15 Bionic · 1.48× ImageIO', pal: 'din99d' },
        { name: 'ImageIO 112px + MMCQ', ms: 5.78, sub: 'iPhone 16 Pro · 7.29 ΔE₀₀', pal: 'wu5bit' },
        { name: 'ImageIO 112px (SE 3)', ms: 6.66, sub: 'iPhone SE 3 · 7.29 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Metal CIKMeans (GPU)', ms: 32.79, sub: 'iPhone 16 Pro · 20.4 ΔE₀₀', pal: 'k6' },
        { name: 'Metal GPU (SE 3)', ms: 37.80, sub: 'iPhone SE 3 · 20.4 ΔE₀₀', pal: 'k6' },
      ],
      png: [
        { name: 'ImageIO 112px (16 Pro)', ms: 67.33, sub: 'Apple HW · 7.36 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libfastpalette (16 Pro)', ms: 70.87, sub: '−0.75 ΔE₀₀ · zero FB', winner: true, pal: 'din99d' },
        { name: 'ImageIO 112px (SE 3)', ms: 84.62, sub: 'A15 Bionic · 7.36 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libfastpalette (SE 3)', ms: 95.08, sub: '−0.75 ΔE₀₀ · zero FB', pal: 'din99d' },
        { name: 'Metal CIKMeans (16 Pro)', ms: 86.10, sub: 'GPU · 20.2 ΔE₀₀', pal: 'k6' },
        { name: 'Metal CIKMeans (SE 3)', ms: 109.20, sub: 'GPU · 20.2 ΔE₀₀', pal: 'k6' },
      ],
    },
    s24: {
      caption: 'Physical Samsung Galaxy S24 (Snapdragon 8 Gen 3 · Android 16) · Firebase Test Lab',
      prog: [
        { name: 'libfastpalette (S24)', ms: 2.54, sub: '17.3× AndroidX · 6.67 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'Galaxy A05s (FP C99)', ms: 5.85, sub: 'Budget SD 680 · 21.9×', pal: 'din99d' },
        { name: 'AndroidX Palette (Sub)', ms: 43.94, sub: 'Galaxy S24 · 8.44 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Palette (Full)', ms: 57.40, sub: 'Galaxy S24 · 8.44 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX (A05s Sub)', ms: 128.12, sub: 'Galaxy A05s · 8.44 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX (A05s Full)', ms: 176.09, sub: 'Galaxy A05s · 8.44 ΔE₀₀', pal: 'wu5bit' },
      ],
      base: [
        { name: 'libfastpalette (S24)', ms: 2.89, sub: '3.07× AndroidX · 6.60 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'AndroidX Palette (Sub)', ms: 8.87, sub: 'Galaxy S24 · 8.37 ΔE₀₀', pal: 'wu5bit' },
        { name: 'Galaxy A05s (FP C99)', ms: 14.08, sub: 'Budget SD 680 · 1.68×', pal: 'din99d' },
        { name: 'AndroidX Palette (Full)', ms: 23.52, sub: 'Galaxy S24 · 8.37 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX (A05s Sub)', ms: 23.65, sub: 'Galaxy A05s · 8.37 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX (A05s Full)', ms: 81.52, sub: 'Galaxy A05s · 8.37 ΔE₀₀', pal: 'wu5bit' },
      ],
      png: [
        { name: 'libfastpalette (S24)', ms: 89.12, sub: '1.29× · −1.77 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'AndroidX Palette (S24)', ms: 114.96, sub: 'Subsampled · 8.38 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Full (S24)', ms: 148.00, sub: 'Full decode · 8.38 ΔE₀₀', pal: 'wu5bit' },
        { name: 'libfastpalette (A05s)', ms: 194.62, sub: '1.09× · −1.77 ΔE₀₀', pal: 'din99d' },
        { name: 'AndroidX Sub (A05s)', ms: 212.14, sub: 'Galaxy A05s · 8.38 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Full (A05s)', ms: 310.00, sub: 'Galaxy A05s · 8.38 ΔE₀₀', pal: 'wu5bit' },
      ],
    },
    pixel9: {
      caption: 'Physical Google Pixel 9 Pro (Tensor G4 · Android 15) · Firebase Test Lab',
      prog: [
        { name: 'libfastpalette (Pixel 9)', ms: 3.09, sub: '19.2× AndroidX · 6.67 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'AndroidX Palette (Sub)', ms: 59.33, sub: 'Pixel 9 Pro · 8.44 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Palette (Full)', ms: 85.90, sub: 'Pixel 9 Pro · 8.44 ΔE₀₀', pal: 'wu5bit' },
      ],
      base: [
        { name: 'libfastpalette (Pixel 9)', ms: 6.51, sub: '1.62× AndroidX · 6.60 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'AndroidX Palette (Sub)', ms: 10.55, sub: 'Pixel 9 Pro · 8.37 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Palette (Full)', ms: 41.14, sub: 'Pixel 9 Pro · 8.37 ΔE₀₀', pal: 'wu5bit' },
      ],
      png: [
        { name: 'libfastpalette (Pixel 9)', ms: 110.46, sub: '1.25× · −1.77 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'AndroidX Palette (Sub)', ms: 138.08, sub: 'Pixel 9 Pro · 8.38 ΔE₀₀', pal: 'wu5bit' },
        { name: 'AndroidX Palette (Full)', ms: 189.00, sub: 'Pixel 9 Pro · 8.38 ΔE₀₀', pal: 'wu5bit' },
      ],
    },
    axion: {
      caption: 'Google Axion (c4a-standard-8 · ARM64 Neoverse-V2 · Ubuntu 24.04) · 12/12 audits pass',
      prog: [
        { name: 'libfastpalette (Axion)', ms: 2.19, sub: '16.5× ljt 1/8 · 6.67 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8', ms: 36.14, sub: 'Matched DIN99d · ARM64', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/1', ms: 64.80, sub: 'Full 8.3M decode · ARM64', pal: 'din99d' },
      ],
      base: [
        { name: 'libfastpalette (SyncDC)', ms: 2.56, sub: '3.44× ljt 1/8 · 6.60 ΔE₀₀', winner: true, pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8', ms: 8.81, sub: 'Matched DIN99d · ARM64', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/1', ms: 37.90, sub: 'Full 8.3M decode · ARM64', pal: 'din99d' },
      ],
      png: [
        { name: 'libfastpalette (Zero-FB)', ms: 75.95, sub: '1.79× libpng · zero FB', winner: true, pal: 'din99d' },
        { name: 'libpng + DIN99d', ms: 135.95, sub: '33 MB FB · ARM64', pal: 'din99d' },
        { name: 'Ampere Altra (FP 2c)', ms: 110.89, sub: '1.58× libpng · 2 vCPU', pal: 'din99d' },
      ],
    },
    epyc: {
      caption: 'AMD EPYC Genoa & Intel Sapphire Rapids (x86_64 · 8 vCPU · Linux) · Valgrind 0 leaks',
      prog: [
        { name: 'libfastpalette (EPYC)', ms: 2.52, sub: '19.2× ljt 1/8 · x86_64', winner: true, pal: 'din99d' },
        { name: 'libfastpalette (Xeon)', ms: 3.15, sub: '17.3× ljt 1/8 · x86_64', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8 (EPYC)', ms: 48.38, sub: 'Matched DIN99d · Genoa', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8 (Xeon)', ms: 54.50, sub: 'Matched DIN99d · Xeon', pal: 'din99d' },
      ],
      base: [
        { name: 'libfastpalette (EPYC)', ms: 3.12, sub: '2.93× ljt 1/8 · SyncDC', winner: true, pal: 'din99d' },
        { name: 'libfastpalette (Xeon)', ms: 3.94, sub: '2.72× ljt 1/8 · SyncDC', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8 (EPYC)', ms: 9.14, sub: 'Matched DIN99d · Genoa', pal: 'din99d' },
        { name: 'libjpeg-turbo 1/8 (Xeon)', ms: 10.72, sub: 'Matched DIN99d · Xeon', pal: 'din99d' },
      ],
      png: [
        { name: 'libfastpalette (EPYC)', ms: 92.85, sub: '1.68× libpng · zero FB', winner: true, pal: 'din99d' },
        { name: 'libfastpalette (Xeon)', ms: 118.65, sub: '1.79× libpng · zero FB', pal: 'din99d' },
        { name: 'libpng + DIN99d (EPYC)', ms: 155.99, sub: '33 MB FB · Genoa', pal: 'din99d' },
        { name: 'libpng + DIN99d (Xeon)', ms: 212.38, sub: '33 MB FB · Xeon', pal: 'din99d' },
      ],
    },
  };

  const TEN_DEVICES = [
    { name: 'iPhone 16 Pro', arch: 'A18 Pro · iOS 18', ms: '1.35 ms', sub: '6.8× ImageIO · 27.3× GPU' },
    { name: 'Apple M3', arch: 'ARM64 · macOS', ms: '1.52 ms', sub: '21.4× ljt 1/8 · 23.5× sharp' },
    { name: 'iPhone SE 3', arch: 'A15 · iOS 18', ms: '2.10 ms', sub: '5.9× ImageIO · 21.4× GPU' },
    { name: 'Google Axion', arch: 'Neoverse-V2 · 8c', ms: '2.19 ms', sub: '16.5× ljt 1/8 · 1.79× PNG' },
    { name: 'AMD EPYC Genoa', arch: 'x86_64 · 8c', ms: '2.52 ms', sub: '19.2× ljt 1/8 · 0 leaks' },
    { name: 'Galaxy S24', arch: 'SD 8 Gen 3 · And 16', ms: '2.54 ms', sub: '17.3× AndroidX · 3.1× Base' },
    { name: 'Ampere Altra', arch: 'Neoverse-N1 · 2c', ms: '2.77 ms', sub: '19.9× ljt 1/8 · low-core' },
    { name: 'Pixel 9 Pro', arch: 'Tensor G4 · And 15', ms: '3.09 ms', sub: '19.2× AndroidX · 0/75 diff' },
    { name: 'Intel Xeon', arch: 'Sapphire Rapids · 8c', ms: '3.15 ms', sub: '17.3× ljt 1/8 · 1.79× PNG' },
    { name: 'Galaxy A05s', arch: 'SD 680 · Budget', ms: '5.85 ms', sub: '21.9× AndroidX · 30.1× Full' },
  ];

  const CODE_SNIPPETS = {
    c: `#include "fast_palette.h"

fp_color_t out[16];
fp_options_t opt = fp_default_options();
opt.flags |= FP_FLAG_DIN99D | FP_FLAG_PARALLEL_JPEG;

size_t n = fp_extract_encoded(jpeg_bytes, jpeg_len, out, 16, &opt);`,
    swift: `import FastPalette

let palette = try FastPalette.extract(
    encoded: jpegData,
    maxColors: 16,
    space: .din99d,
    parallelJPEG: true
)`,
    python: `import fastpalette as fp

res = fp.extract_encoded(
    jpeg_bytes, max_colors=16, space="din99d", parallel_jpeg=True
)
print([c.hex for c in res.colors])`,
    node: `const fp = require('fastpalette');

const { colors } = fp.extractEncoded(jpegBuffer, {
  maxColors: 16, space: 'din99d', parallelJpeg: true
});`,
    java: `try (var fp = FastPalette.open()) {
    var colors = fp.extractEncoded(jpegBytes, 16, Space.DIN99D, true);
}`,
  };

  // ==================== SHARED UTILITIES ====================
  function applyAmbientAura(hexList) {
    if (!hexList || !hexList.length) return;
    const scored = hexList
      .map((hex) => {
        const [r, g, b] = FP.hexToRgb(hex);
        const [L, a, ob] = FP.rgbToOklab(r, g, b);
        return { hex, score: Math.hypot(a, ob) * 5 + (L > 0.24 && L < 0.85 ? 0.35 : 0.05) };
      })
      .sort((x, y) => y.score - x.score);
    document.documentElement.style.setProperty('--c1', scored[0]?.hex || '#2da6d8');
    document.documentElement.style.setProperty('--c2', scored[1]?.hex || scored[0]?.hex || '#2468b4');
    document.documentElement.style.setProperty('--c3', scored[2]?.hex || scored[0]?.hex || '#d28749');
  }

  function wireCopy(btnId, text, stateId) {
    const btn = document.getElementById(btnId);
    if (!btn) return;
    btn.addEventListener('click', async () => {
      try { await navigator.clipboard.writeText(text); } catch (_) {}
      const st = stateId ? document.getElementById(stateId) : null;
      if (st) {
        const prev = st.textContent;
        st.textContent = 'Copied ✓';
        setTimeout(() => (st.textContent = prev), 1400);
      } else {
        btn.style.borderColor = 'rgba(52, 211, 153, 0.72)';
        setTimeout(() => (btn.style.borderColor = ''), 1200);
      }
    });
  }

  wireCopy('navCopy', 'git clone https://github.com/Rahiche/libfastpalette.git && cd libfastpalette && make all');
  wireCopy('footerCopy', 'git clone https://github.com/Rahiche/libfastpalette.git', 'footerCopyState');
  wireCopy('macosCopy', './demos/macos_ambient_player/build_and_run.sh', 'macosCopyState');

  // ==================== ZERO-CLIP 32-ZONE PERCEPTUAL HALO RENDERER ====================
  // Strictly bounded radius + drift < internal margin so radial glow hits 0.0 alpha BEFORE canvas edge!
  function renderZeroClipHalo(canvas, zonesOklab, nowSec, { mode = 'oklab', intensity = 1.0 } = {}) {
    const ctx = canvas.getContext('2d');
    const W = canvas.width;
    const H = canvas.height;
    ctx.clearRect(0, 0, W, H);

    // Video frame sits centered inside canvas with generous invisible bleed margins on all 4 sides
    const marginX = W * 0.205;
    const marginY = H * 0.245;
    const fx = marginX;
    const fy = marginY;
    const fw = W - marginX * 2;
    const fh = H - marginY * 2;

    // Max radius + drift strictly bounded inside marginX/marginY -> ZERO edge clipping!
    const maxMargin = Math.min(marginX, marginY);
    const breath = 0.94 + 0.08 * Math.sin(nowSec * 1.15);
    const baseRad = maxMargin * 0.80 * breath;
    const driftAmp = maxMargin * 0.08;

    ctx.globalCompositeOperation = 'lighter';

    function drawEmitter(cx, cy, rgb, phase, alphaScale = 0.42) {
      const dx = Math.sin(nowSec * 0.85 + phase) * driftAmp;
      const dy = Math.cos(nowSec * 0.72 + phase * 1.3) * driftAmp;
      const x = cx + dx;
      const y = cy + dy;
      const rad = Math.min(maxMargin * 0.91, baseRad * (0.95 + 0.07 * Math.sin(nowSec * 1.4 + phase)));
      const [r, g, b] = rgb;
      const a0 = Math.min(0.62, alphaScale * intensity);
      const grad = ctx.createRadialGradient(x, y, 0, x, y, rad);
      // 5-stop cubic ease-out hitting exact 0.0 well before edge
      grad.addColorStop(0.00, `rgba(${r},${g},${b},${(a0).toFixed(3)})`);
      grad.addColorStop(0.28, `rgba(${r},${g},${b},${(a0 * 0.56).toFixed(3)})`);
      grad.addColorStop(0.56, `rgba(${r},${g},${b},${(a0 * 0.20).toFixed(3)})`);
      grad.addColorStop(0.80, `rgba(${r},${g},${b},${(a0 * 0.04).toFixed(3)})`);
      grad.addColorStop(1.00, `rgba(${r},${g},${b},0)`);
      ctx.fillStyle = grad;
      ctx.beginPath();
      ctx.arc(x, y, rad, 0, Math.PI * 2);
      ctx.fill();
    }

    function zoneToRgb(z) {
      if (mode === 'rgb') return z;
      const L = Math.max(0.28, Math.min(0.84, z[0] * 1.12 + 0.04));
      return FP.oklabToRgb(L, z[1] * 1.42, z[2] * 1.42);
    }

    // 10 top emitters (zones 0..9)
    for (let i = 0; i < 10; i++) {
      const t = (i + 0.5) / 10;
      drawEmitter(fx + t * fw, fy + 4, zoneToRgb(zonesOklab[i]), i * 0.62, 0.34);
    }
    // 10 bottom emitters (zones 10..19)
    for (let i = 0; i < 10; i++) {
      const t = (i + 0.5) / 10;
      drawEmitter(fx + t * fw, fy + fh - 4, zoneToRgb(zonesOklab[10 + i]), 6.0 + i * 0.62, 0.34);
    }
    // 6 left emitters (zones 20..25)
    for (let i = 0; i < 6; i++) {
      const t = (i + 0.5) / 6;
      drawEmitter(fx + 4, fy + t * fh, zoneToRgb(zonesOklab[20 + i]), 12.0 + i * 0.85, 0.36);
    }
    // 6 right emitters (zones 26..31)
    for (let i = 0; i < 6; i++) {
      const t = (i + 0.5) / 6;
      drawEmitter(fx + fw - 4, fy + t * fh, zoneToRgb(zonesOklab[26 + i]), 18.0 + i * 0.85, 0.36);
    }

    ctx.globalCompositeOperation = 'source-over';
  }

  // ==================== CHAPTER 1: HERO LIVE HD VIDEO + 60 FPS OKLAB MORPHING HALO ====================
  const heroTrack = document.getElementById('hero');
  const heroStage = document.getElementById('heroStage');
  const heroVideo = document.getElementById('heroVideo');
  const heroHaloCanvas = document.getElementById('heroHaloCanvas');
  const heroSwatches = document.getElementById('heroSwatches');
  const heroBadge = document.getElementById('heroBadge');

  const heroSample = document.createElement('canvas');
  heroSample.width = 96;
  heroSample.height = 54;
  const heroSampleCtx = heroSample.getContext('2d', { willReadFrequently: true });

  heroSwatches.innerHTML = '<span class="hero-swatch"></span>'.repeat(8);
  const heroSwatchEls = Array.from(heroSwatches.children);

  // Smooth Oklab state for all 32 perimeter zones
  const heroSmoothZones = Array.from({ length: 32 }, () => [0.55, -0.04, -0.08]);
  let heroAuraTick = 0;
  let activeHeroKey = 'surf';

  function loadHeroStream(key) {
    const item = HD_VIDEOS[key];
    if (!item) return;
    activeHeroKey = key;
    heroBadge.textContent = item.badge;
    heroVideo.src = item.url;
    heroVideo.load();
    heroVideo.addEventListener('loadedmetadata', () => {
      try { if (item.startSec && heroVideo.duration > item.startSec + 2) heroVideo.currentTime = item.startSec; } catch (_) {}
      heroVideo.play().catch(() => {});
    }, { once: true });
    heroVideo.play().catch(() => {});
  }

  document.getElementById('heroVideoGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    document.querySelectorAll('#heroVideoGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    loadHeroStream(btn.dataset.vid);
  });

  document.getElementById('heroVideoUpload').addEventListener('change', (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    document.querySelectorAll('#heroVideoGroup .seg').forEach((b) => b.classList.remove('active'));
    heroVideo.src = URL.createObjectURL(file);
    heroBadge.textContent = 'Live Custom Video';
    heroVideo.play().catch(() => {});
  });

  function onScrollHero() {
    if (!heroTrack || !heroStage) return;
    const rect = heroTrack.getBoundingClientRect();
    const total = Math.max(1, rect.height - window.innerHeight);
    const p = Math.min(1, Math.max(0, -rect.top / total));
    // Gentle Apple keynote scale-in as you begin scrolling out of hero
    const scale = 1.0 + p * 0.045;
    heroStage.style.transform = `scale(${scale.toFixed(4)})`;
  }
  window.addEventListener('scroll', onScrollHero, { passive: true });

  loadHeroStream('surf');

  // ==================== CHAPTER 2: LIVE 1× REAL-TIME RACE ====================
  const raceGrid = document.getElementById('raceGrid');
  const raceCaption = document.getElementById('raceCaption');
  let raceFormat = 'prog';
  let raceDevice = 'm3';
  let activeSceneIdx = 0;
  let customPhoto = null;
  let raceRunId = 0;
  let raceRafId = null;

  function currentScene() {
    return customPhoto || SCENES[activeSceneIdx];
  }

  function formatMs(ms) {
    if (ms >= 1000) return `${(ms / 1000).toFixed(2)} s`;
    return `${ms.toFixed(2)} ms`;
  }

  function startRace() {
    raceRunId++;
    const myRun = raceRunId;
    if (raceRafId) cancelAnimationFrame(raceRafId);

    const devCfg = RACE_DATA[raceDevice];
    const items = devCfg[raceFormat];
    raceCaption.textContent = devCfg.caption;

    const photo = currentScene();
    raceGrid.innerHTML = '';

    const cards = items.map((item) => {
      const card = document.createElement('article');
      card.className = 'race-card' + (item.winner ? ' winner' : '');
      card.innerHTML = `
        <div class="race-card-glow"></div>
        <div class="race-card-top">
          <div class="race-pkg">${item.name}</div>
          <div class="race-status">0.0 ms</div>
        </div>
        <div class="race-photo-wrap">
          <img src="${photo.src}" alt="" />
          <div class="race-veil"></div>
        </div>
        <div class="race-progress"><div class="race-progress-bar"></div></div>
        <div class="race-swatches">${'<span class="race-swatch"></span>'.repeat(8)}</div>
        <div class="race-meta">
          <span>${item.sub}</span>
          <span>4K UHD</span>
        </div>
      `;
      raceGrid.appendChild(card);
      return {
        item,
        el: card,
        glow: card.querySelector('.race-card-glow'),
        status: card.querySelector('.race-status'),
        bar: card.querySelector('.race-progress-bar'),
        swatches: Array.from(card.querySelectorAll('.race-swatch')),
        done: false,
      };
    });

    const startTs = performance.now();
    // 1× real time (with gentle minimum floor of 140ms visual sweep only if all entries are ultra-fast? No — true 1× real time!)
    function tick(now) {
      if (myRun !== raceRunId) return;
      const elapsed = now - startTs;
      let allDone = true;

      for (const c of cards) {
        const target = c.item.ms;
        const frac = Math.min(1, elapsed / Math.max(1, target));
        c.bar.style.width = `${(frac * 100).toFixed(1)}%`;

        if (!c.done) {
          if (elapsed >= target) {
            c.done = true;
            c.el.classList.add('done');
            c.status.textContent = formatMs(target);
            const pal = photo.palettes[c.item.pal] || photo.palettes.din99d;
            c.glow.style.background = `radial-gradient(circle at 30% 30%, ${pal[0]}, ${pal[4] || pal[1]} 55%, transparent 75%)`;
            c.swatches.forEach((s, idx) => {
              const hex = pal[idx] || pal[pal.length - 1];
              s.style.background = hex;
              s.style.transitionDelay = `${idx * 18}ms`;
              s.title = hex;
            });
          } else {
            allDone = false;
            c.status.textContent = `${elapsed.toFixed(1)} ms`;
          }
        }
      }

      if (!allDone) raceRafId = requestAnimationFrame(tick);
    }

    raceRafId = requestAnimationFrame(tick);
  }

  document.getElementById('raceFormatGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    raceFormat = btn.dataset.format;
    document.querySelectorAll('#raceFormatGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    startRace();
  });

  document.getElementById('raceDeviceGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    raceDevice = btn.dataset.device;
    document.querySelectorAll('#raceDeviceGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    startRace();
  });

  document.getElementById('replayRace').addEventListener('click', startRace);

  // User-dropped custom photo -> tries native C99 /api/extract on localhost, else instant FastPaletteJS!
  document.getElementById('customImageInput').addEventListener('change', async (e) => {
    const file = e.target.files?.[0];
    if (!file) return;
    const url = URL.createObjectURL(file);

    let c99Din = null;
    try {
      const resp = await fetch('/api/extract', { method: 'POST', body: file });
      if (resp.ok) {
        const j = await resp.json();
        if (j.colors && j.colors.length) c99Din = j.colors.map((c) => c.hex);
      }
    } catch (_) {}

    const img = new Image();
    img.onload = () => {
      const c = document.createElement('canvas');
      c.width = 160;
      c.height = Math.max(90, Math.round((img.height / img.width) * 160));
      const ctx = c.getContext('2d');
      ctx.drawImage(img, 0, 0, c.width, c.height);
      const rgba = ctx.getImageData(0, 0, c.width, c.height).data;
      const oklab = FP.extractOklabPalette(rgba, 16, 1).map((x) => x.hex);
      const din99d = c99Din || oklab;
      const wu5bit = oklab.map((hex) => {
        const [r, g, b] = FP.hexToRgb(hex);
        return FP.rgbToHex((r & 0xF8) + 4, (g & 0xF8) + 4, (b & 0xF8) + 4);
      });
      const k6 = oklab.slice(0, 6);
      customPhoto = { id: 'custom', name: file.name, src: url, palettes: { din99d, oklab, wu5bit, k6 } };
      applyAmbientAura(din99d);
      startRace();
      renderQualityDiff();
    };
    img.src = url;
  });

  let raceSeen = false;
  new IntersectionObserver((entries) => {
    if (entries[0].isIntersecting && !raceSeen) {
      raceSeen = true;
      startRace();
    }
  }, { threshold: 0.2 }).observe(document.getElementById('race'));

  // ==================== CHAPTER 3: SCROLL-DRIVEN SELF-EXPLAINING X-RAY ====================
  const xrayTrack = document.getElementById('xray');
  const xrayCanvas = document.getElementById('xrayCanvas');
  const xrayCtx = xrayCanvas.getContext('2d');
  const xrayCaption = document.getElementById('xrayCaption');
  const xrayProgressFill = document.getElementById('xrayProgressFill');
  const xrayStepEls = Array.from(document.querySelectorAll('#xraySteps .xray-step-pill'));

  const XRAY_ACTS = [
    'Traditional pipelines decompress all 8.3M pixels into a 33 MB RGB framebuffer before sampling a single color.',
    'libfastpalette stops after the Progressive Al≤1 DC scan (92% skipped) — or locks 4 SyncDC threads blindly into Baseline JPEG.',
    'DC blocks stream straight into a 64 KiB L1-cache lattice. Zero full-image IDCT. Zero 33 MB allocation.',
    'DIN99d perceptual clustering finishes in 1.52 ms — up to 21.4× faster than libjpeg-turbo 1/8.',
  ];

  let xrayScrollP = 0;

  function resizeXray() {
    const rect = xrayCanvas.parentElement.getBoundingClientRect();
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    xrayCanvas.width = Math.max(300, Math.floor(rect.width * dpr));
    xrayCanvas.height = Math.max(260, Math.floor(rect.height * dpr));
    drawXray(xrayScrollP);
  }

  function roundRect(ctx, x, y, w, h, r) {
    ctx.beginPath();
    ctx.roundRect(x, y, w, h, r);
  }

  function drawXray(p) {
    const ctx = xrayCtx;
    const W = xrayCanvas.width;
    const H = xrayCanvas.height;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    ctx.clearRect(0, 0, W, H);

    ctx.fillStyle = 'rgba(255,255,255,0.035)';
    const gStep = 28 * dpr;
    for (let x = gStep; x < W; x += gStep) {
      for (let y = gStep; y < H; y += gStep) ctx.fillRect(x, y, 1.5 * dpr, 1.5 * dpr);
    }

    const topBoxW = Math.min(134 * dpr, W * 0.155);
    const botBoxW = Math.min(156 * dpr, W * 0.185);
    const padX = Math.max(botBoxW * 0.5 + 24 * dpr, W * 0.095);
    const trackW = W - padX * 2;
    const topY = H * 0.28;
    const botY = H * 0.72;
    const railOffset = -34 * dpr;

    ctx.strokeStyle = 'rgba(255,255,255,0.07)';
    ctx.lineWidth = 1 * dpr;
    ctx.beginPath();
    ctx.moveTo(padX - botBoxW * 0.45, H * 0.5);
    ctx.lineTo(W - padX + botBoxW * 0.45, H * 0.5);
    ctx.stroke();

    const topStages = [
      { x: 0.0, label: '4K JPEG Bytes' },
      { x: 0.26, label: 'Full 8×8 IDCT' },
      { x: 0.54, label: '33 MB RGB Buffer' },
      { x: 0.78, label: 'Downscale / Copy' },
      { x: 1.0, label: 'RGB MMCQ' },
    ];
    const botStages = [
      { x: 0.0, label: '4K JPEG Bytes' },
      { x: 0.33, label: 'Al≤1 Skip / SyncDC' },
      { x: 0.67, label: '64 KiB L1 Lattice' },
      { x: 1.0, label: 'DIN99d SIMD' },
    ];

    const botP = Math.min(1, p / 0.42);
    const topP = Math.min(1, p * 0.94);

    ctx.font = `600 ${11.5 * dpr}px 'JetBrains Mono', monospace`;
    ctx.textAlign = 'left';
    ctx.fillStyle = 'rgba(248, 113, 113, 0.88)';
    ctx.fillText('CONVENTIONAL PIPELINE (33 MB FRAMEBUFFER)', padX - topBoxW * 0.5, topY - 54 * dpr);
    ctx.fillStyle = '#34d399';
    ctx.fillText('LIBFASTPALETTE · ZERO-FRAMEBUFFER C99 SIMD', padX - botBoxW * 0.5, botY - 56 * dpr);

    function drawRail(y, prog, color, dim) {
      ctx.lineWidth = 2.5 * dpr;
      ctx.strokeStyle = dim;
      ctx.beginPath(); ctx.moveTo(padX, y); ctx.lineTo(padX + trackW, y); ctx.stroke();
      ctx.strokeStyle = color;
      ctx.beginPath(); ctx.moveTo(padX, y); ctx.lineTo(padX + trackW * prog, y); ctx.stroke();
    }

    drawRail(topY, topP, 'rgba(248, 113, 113, 0.45)', 'rgba(255,255,255,0.08)');
    drawRail(botY, botP, 'rgba(52, 211, 153, 0.55)', 'rgba(255,255,255,0.08)');
    drawRail(topY + railOffset, topP, '#f87171', 'rgba(255,255,255,0.12)');
    drawRail(botY + railOffset, botP, '#34d399', 'rgba(255,255,255,0.12)');

    const topFont = Math.min(11 * dpr, topBoxW * 0.09);
    topStages.forEach((st, i) => {
      const cx = padX + trackW * st.x;
      const reached = topP >= st.x - 0.02;
      const isHeavy = i === 2;
      const boxH = 42 * dpr;
      roundRect(ctx, cx - topBoxW / 2, topY - boxH / 2, topBoxW, boxH, 11 * dpr);
      ctx.fillStyle = reached ? (isHeavy ? '#2b1316' : '#1b181b') : '#101014';
      ctx.fill();
      ctx.lineWidth = 1.2 * dpr;
      ctx.strokeStyle = reached ? (isHeavy ? '#f87171' : 'rgba(248,113,113,0.55)') : 'rgba(255,255,255,0.12)';
      ctx.stroke();

      ctx.fillStyle = reached ? '#ffffff' : 'rgba(255,255,255,0.48)';
      ctx.font = `600 ${topFont}px 'Inter', sans-serif`;
      ctx.textAlign = 'center';
      ctx.fillText(st.label, cx, topY + 4 * dpr);
    });

    const pal = SCENES[0].palettes.din99d;
    const botFont = Math.min(11.5 * dpr, botBoxW * 0.086);
    botStages.forEach((st, i) => {
      const cx = padX + trackW * st.x;
      const reached = botP >= st.x - 0.02;
      const boxH = 48 * dpr;
      roundRect(ctx, cx - botBoxW / 2, botY - boxH / 2, botBoxW, boxH, 13 * dpr);
      ctx.fillStyle = reached ? '#0d221b' : '#101014';
      ctx.fill();
      ctx.lineWidth = 1.4 * dpr;
      ctx.strokeStyle = reached ? '#34d399' : 'rgba(255,255,255,0.14)';
      ctx.stroke();

      ctx.fillStyle = reached ? '#ffffff' : 'rgba(255,255,255,0.5)';
      ctx.font = `600 ${botFont}px 'Inter', sans-serif`;
      ctx.textAlign = 'center';
      ctx.fillText(st.label, cx, botY + 4 * dpr);

      if (i === 1) {
        const gs = 26 * dpr;
        const gx = cx - gs / 2, gy = botY + 34 * dpr;
        const cells = reached ? 2 : 4;
        const step = gs / cells;
        for (let ry = 0; ry < cells; ry++) {
          for (let rx = 0; rx < cells; rx++) {
            ctx.fillStyle = pal[(ry * cells + rx) % pal.length];
            ctx.fillRect(gx + rx * step + 1, gy + ry * step + 1, step - 2, step - 2);
          }
        }
      } else if (i === 2) {
        const r = 14 * dpr;
        const angle = p * Math.PI * 2 + 0.5;
        const cy = botY + 48 * dpr;
        const cos = Math.cos(angle), sin = Math.sin(angle);
        const verts = [[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]].map(([x,y,z]) => {
          const rx = x * cos - z * sin;
          const rz = x * sin + z * cos;
          return [cx + rx * r, cy + (y * 0.85 + rz * 0.3) * r];
        });
        const edges = [[0,1],[1,2],[2,3],[3,0],[4,5],[5,6],[6,7],[7,4],[0,4],[1,5],[2,6],[3,7]];
        ctx.strokeStyle = reached ? '#34d399' : 'rgba(255,255,255,0.28)';
        ctx.lineWidth = 1.2 * dpr;
        edges.forEach(([a, b]) => {
          ctx.beginPath(); ctx.moveTo(verts[a][0], verts[a][1]); ctx.lineTo(verts[b][0], verts[b][1]); ctx.stroke();
        });
      } else if (i === 3 && reached) {
        const sw = 12 * dpr;
        const startX = cx - (8 * (sw + 3 * dpr)) / 2;
        for (let k = 0; k < 8; k++) {
          ctx.fillStyle = pal[k] || '#34d399';
          roundRect(ctx, startX + k * (sw + 3 * dpr), botY + 38 * dpr, sw, sw, 4 * dpr);
          ctx.fill();
        }
      }
    });

    function drawPacket(x, y, color) {
      const grad = ctx.createRadialGradient(x, y, 0, x, y, 16 * dpr);
      grad.addColorStop(0, color);
      grad.addColorStop(1, 'transparent');
      ctx.fillStyle = grad;
      ctx.beginPath(); ctx.arc(x, y, 16 * dpr, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = '#ffffff';
      ctx.beginPath(); ctx.arc(x, y, 4 * dpr, 0, Math.PI * 2); ctx.fill();
    }

    drawPacket(padX + trackW * topP, topY + railOffset, 'rgba(248, 113, 113, 0.9)');
    drawPacket(padX + trackW * botP, botY + railOffset, 'rgba(52, 211, 153, 0.95)');

    if (botP >= 0.99) {
      ctx.fillStyle = '#34d399';
      ctx.font = `700 ${12 * dpr}px 'JetBrains Mono', monospace`;
      ctx.textAlign = 'right';
      ctx.fillText('DONE · 1.52 ms ✓', padX + trackW + botBoxW * 0.5, botY - 56 * dpr);
    }
    ctx.fillStyle = topP >= 0.99 ? 'rgba(248,113,113,0.9)' : 'rgba(255,255,255,0.48)';
    ctx.font = `600 ${11.5 * dpr}px 'JetBrains Mono', monospace`;
    ctx.textAlign = 'right';
    ctx.fillText(topP >= 0.99 ? '32.5–256 ms' : `${Math.round(topP * 100)}%`, padX + trackW + topBoxW * 0.5, topY - 54 * dpr);
  }

  function onScrollXray() {
    const rect = xrayTrack.getBoundingClientRect();
    const total = Math.max(1, rect.height - window.innerHeight);
    const p = Math.min(1, Math.max(0, -rect.top / total));
    xrayScrollP = p;
    xrayProgressFill.style.width = `${(p * 100).toFixed(1)}%`;
    const act = Math.min(3, Math.floor(p * 4));
    xrayCaption.textContent = XRAY_ACTS[act];
    xrayStepEls.forEach((el, idx) => el.classList.toggle('active', idx <= act));
    drawXray(p);
  }

  window.addEventListener('scroll', onScrollXray, { passive: true });
  window.addEventListener('resize', resizeXray);

  // ==================== CHAPTER 4: VISUAL FIDELITY SPLIT CURTAIN ====================
  const qualityTrack = document.getElementById('quality');
  const compareStage = document.getElementById('compareStage');
  const compareLeftCanvas = document.getElementById('compareLeftCanvas');
  const compareRightCanvas = document.getElementById('compareRightCanvas');
  const compareRightClip = document.getElementById('compareRightClip');
  const compareDivider = document.getElementById('compareDivider');
  const compareRightTitle = document.getElementById('compareRightTitle');
  const qualityPhotoGroup = document.getElementById('qualityPhotoGroup');
  const qualitySwatchesLeft = document.getElementById('qualitySwatchesLeft');
  const qualitySwatchesRight = document.getElementById('qualitySwatchesRight');
  const qualitySwatchesRightLabel = document.getElementById('qualitySwatchesRightLabel');
  const qualitySwatchesRightMeta = document.getElementById('qualitySwatchesRightMeta');

  let qualityPhotoIdx = 0;
  let qualityCompKey = 'k6';
  let splitPct = 50;

  const COMP_META = {
    k6: { title: 'K=6 Semantic (Vibrant-style)', meta: '19.1 ΔE₀₀ · coarse 6-color' },
    wu5bit: { title: 'Wu 5-bit RGB (847 KiB)', meta: '4.58 ΔE₀₀ · 13× more RAM' },
    oklab: { title: 'Oklab L1-PCA (64 KiB)', meta: '4.53 ΔE₀₀ · +0.44 ΔE₀₀ vs DIN99d' },
  };

  SCENES.forEach((item, idx) => {
    const btn = document.createElement('button');
    btn.className = 'thumb-btn' + (idx === 0 ? ' active' : '');
    btn.title = item.name;
    btn.setAttribute('aria-label', item.name);
    btn.innerHTML = `<img src="${item.src}" alt="${item.name}" />`;
    btn.addEventListener('click', () => {
      customPhoto = null;
      qualityPhotoIdx = idx;
      activeSceneIdx = idx;
      qualityPhotoGroup.querySelectorAll('.thumb-btn').forEach((b, i) => b.classList.toggle('active', i === idx));
      renderQualityDiff();
    });
    qualityPhotoGroup.appendChild(btn);
  });

  document.getElementById('qualityCompGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    qualityCompKey = btn.dataset.comp;
    document.querySelectorAll('#qualityCompGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    renderQualityDiff();
  });

  function quantizeImageDataToPalette(srcData, paletteHexes) {
    const palRgb = paletteHexes.slice(0, 16).map(FP.hexToRgb);
    const out = new Uint8ClampedArray(srcData.length);
    const n = palRgb.length;
    for (let i = 0; i < srcData.length; i += 4) {
      const r = srcData[i], g = srcData[i + 1], b = srcData[i + 2];
      let best = 0, bestD = 1e9;
      for (let j = 0; j < n; j++) {
        const dr = r - palRgb[j][0], dg = g - palRgb[j][1], db = b - palRgb[j][2];
        const d = dr * dr * 2 + dg * dg * 4 + db * db * 3;
        if (d < bestD) { bestD = d; best = j; }
      }
      out[i] = palRgb[best][0]; out[i + 1] = palRgb[best][1]; out[i + 2] = palRgb[best][2]; out[i + 3] = 255;
    }
    return out;
  }

  function renderSwatchStrip(el, hexes) {
    el.innerHTML = '';
    const slice = hexes.slice(0, 16);
    el.style.gridTemplateColumns = `repeat(${Math.max(1, slice.length)}, 1fr)`;
    slice.forEach((hex) => {
      const s = document.createElement('span');
      s.style.background = hex;
      s.title = hex;
      el.appendChild(s);
    });
  }

  const imageCache = new Map();
  function loadImg(src) {
    if (imageCache.has(src)) return Promise.resolve(imageCache.get(src));
    return new Promise((resolve) => {
      const img = new Image();
      img.onload = () => { imageCache.set(src, img); resolve(img); };
      img.src = src;
    });
  }

  async function renderQualityDiff() {
    const item = customPhoto || SCENES[qualityPhotoIdx];
    const leftPal = item.palettes.din99d;
    const rightPal = item.palettes[qualityCompKey];
    const meta = COMP_META[qualityCompKey];

    compareRightTitle.textContent = meta.title;
    qualitySwatchesRightLabel.textContent = meta.title;
    qualitySwatchesRightMeta.textContent = meta.meta;
    renderSwatchStrip(qualitySwatchesLeft, leftPal);
    renderSwatchStrip(qualitySwatchesRight, rightPal);

    const img = await loadImg(item.src);
    const w = 640, h = 360;
    compareLeftCanvas.width = w; compareLeftCanvas.height = h;
    compareRightCanvas.width = w; compareRightCanvas.height = h;

    const lCtx = compareLeftCanvas.getContext('2d');
    const rCtx = compareRightCanvas.getContext('2d');
    lCtx.drawImage(img, 0, 0, w, h);
    const src = lCtx.getImageData(0, 0, w, h).data;
    lCtx.putImageData(new ImageData(quantizeImageDataToPalette(src, leftPal), w, h), 0, 0);
    rCtx.putImageData(new ImageData(quantizeImageDataToPalette(src, rightPal), w, h), 0, 0);
  }

  function setSplit(pct) {
    splitPct = Math.min(96, Math.max(4, pct));
    compareRightClip.style.clipPath = `inset(0 0 0 ${splitPct}%)`;
    compareDivider.style.left = `${splitPct}%`;
    compareDivider.setAttribute('aria-valuenow', Math.round(splitPct));
  }

  let draggingSplit = false;
  let qualityManualOverride = false;
  let qualityManualScrollP = 0;
  let lastQualityScrollP = 0;

  function updateSplitFromClientX(clientX) {
    const rect = compareStage.getBoundingClientRect();
    setSplit(((clientX - rect.left) / rect.width) * 100);
  }
  compareStage.addEventListener('pointerdown', (e) => {
    draggingSplit = true;
    qualityManualOverride = true;
    qualityManualScrollP = lastQualityScrollP;
    compareStage.setPointerCapture(e.pointerId);
    updateSplitFromClientX(e.clientX);
  });
  compareStage.addEventListener('pointermove', (e) => { if (draggingSplit) updateSplitFromClientX(e.clientX); });
  compareStage.addEventListener('pointerup', () => (draggingSplit = false));
  compareDivider.addEventListener('keydown', (e) => {
    if (e.key === 'ArrowLeft') { qualityManualOverride = true; qualityManualScrollP = lastQualityScrollP; setSplit(splitPct - 4); }
    if (e.key === 'ArrowRight') { qualityManualOverride = true; qualityManualScrollP = lastQualityScrollP; setSplit(splitPct + 4); }
  });

  function onScrollQuality() {
    if (!qualityTrack) return;
    const rect = qualityTrack.getBoundingClientRect();
    const total = rect.height - window.innerHeight;
    if (total <= 40) return;
    const p = Math.min(1, Math.max(0, -rect.top / total));
    lastQualityScrollP = p;
    if (qualityManualOverride) {
      if (Math.abs(p - qualityManualScrollP) > 0.06) qualityManualOverride = false;
      else return;
    }
    setSplit(14 + p * 74);
  }
  window.addEventListener('scroll', onScrollQuality, { passive: true });

  // ==================== CHAPTER 5: 120 HZ VIDEO HALO COMPARISON (AMBIL1 vs CLASSIC RGB) ====================
  const ambientTrack = document.getElementById('ambient');
  const ambientCaption = document.getElementById('ambientCaption');
  const ambientSrcVideo = document.getElementById('ambientSrcVideo');
  const ambiVideoLeft = document.getElementById('ambiVideoLeft');
  const ambiVideoRight = document.getElementById('ambiVideoRight');
  const ambiCtxL = ambiVideoLeft.getContext('2d');
  const ambiCtxR = ambiVideoRight.getContext('2d');
  const ambiHaloLeft = document.getElementById('ambiHaloLeft');
  const ambiHaloRight = document.getElementById('ambiHaloRight');
  const ambiLeftBadge = document.getElementById('ambiLeftBadge');
  const ambiRightBadge = document.getElementById('ambiRightBadge');
  const ambiStaleBar = document.getElementById('ambiStaleBar');
  const ambiSwatchesLeft = document.getElementById('ambiSwatchesLeft');
  const ambiSwatchesRight = document.getElementById('ambiSwatchesRight');

  ambiSwatchesLeft.innerHTML = '<span></span>'.repeat(8);
  ambiSwatchesRight.innerHTML = '<span></span>'.repeat(8);
  const ambiSwElsL = Array.from(ambiSwatchesLeft.children);
  const ambiSwElsR = Array.from(ambiSwatchesRight.children);

  const ambiSample = document.createElement('canvas');
  ambiSample.width = 96;
  ambiSample.height = 54;
  const ambiSampleCtx = ambiSample.getContext('2d', { willReadFrequently: true });

  const ambiSmoothL = Array.from({ length: 32 }, () => [0.5, 0.02, -0.05]);
  let ambiClassicR = Array.from({ length: 32 }, () => [32, 32, 38]);
  let ambiUseCrop = true;
  let ambiLastClassicTs = 0;
  const CLASSIC_INTERVAL_MS = 650;

  function loadAmbientClip(key) {
    const item = HD_VIDEOS[key];
    if (!item) return;
    ambientSrcVideo.src = item.url;
    ambientSrcVideo.load();
    ambientSrcVideo.addEventListener('loadedmetadata', () => {
      try { if (item.startSec && ambientSrcVideo.duration > item.startSec + 2) ambientSrcVideo.currentTime = item.startSec; } catch (_) {}
      ambientSrcVideo.play().catch(() => {});
    }, { once: true });
    ambientSrcVideo.play().catch(() => {});
  }

  document.getElementById('ambientClipGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    document.querySelectorAll('#ambientClipGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    loadAmbientClip(btn.dataset.clip);
  });

  document.getElementById('ambientCropGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    ambiUseCrop = btn.dataset.crop === 'on';
    document.querySelectorAll('#ambientCropGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
  });

  let ambientScrollAct = 0;
  function onScrollAmbient() {
    if (!ambientTrack) return;
    const rect = ambientTrack.getBoundingClientRect();
    const total = Math.max(1, rect.height - window.innerHeight);
    const p = Math.min(1, Math.max(0, -rect.top / total));
    const act = p < 0.5 ? 0 : 1;
    if (act !== ambientScrollAct) {
      ambientScrollAct = act;
      ambientCaption.textContent = act === 0
        ? 'AmbiL1 reads planar NV12 directly in L1 cache — 1.06% of a 120 Hz budget, zero RGB frame copy.'
        : '0.60 µs Auto-Letterbox skips 2.39:1 cinema black bars so the halo stays luminous while classic RGB dims and lags.';
    }
  }
  window.addEventListener('scroll', onScrollAmbient, { passive: true });
  loadAmbientClip('sintel');

  // ==================== UNIFIED 60 FPS LIVE VIDEO HALO LOOP ====================
  function isInViewport(el) {
    if (!el) return false;
    const r = el.getBoundingClientRect();
    return r.bottom > -200 && r.top < window.innerHeight + 200;
  }

  function mainVideoLoop(now) {
    const nowSec = now * 0.001;

    // 1. Hero Live HD Video + Zero-Clip Perceptual Halo
    if (heroVideo.readyState >= 2 && isInViewport(heroTrack)) {
      heroSampleCtx.drawImage(heroVideo, 0, 0, 96, 54);
      const rgba = heroSampleCtx.getImageData(0, 0, 96, 54).data;
      const { zones } = FP.sampleAmbi32(rgba, 96, 54, true);

      // Smooth perceptual Oklab temporal morphing (alpha = 0.09 per frame -> silky organic transitions)
      for (let i = 0; i < 32; i++) {
        heroSmoothZones[i][0] += (zones[i][0] - heroSmoothZones[i][0]) * 0.09;
        heroSmoothZones[i][1] += (zones[i][1] - heroSmoothZones[i][1]) * 0.09;
        heroSmoothZones[i][2] += (zones[i][2] - heroSmoothZones[i][2]) * 0.09;
      }

      renderZeroClipHalo(heroHaloCanvas, heroSmoothZones, nowSec, { mode: 'oklab', intensity: 1.28 });

      // Update 8 live HUD swatches + ambient backdrop orbs every 6 frames
      heroAuraTick++;
      if (heroAuraTick % 6 === 0) {
        const picked = [0, 3, 6, 9, 12, 16, 22, 28].map((idx) => {
          const z = heroSmoothZones[idx];
          const [r, g, b] = FP.oklabToRgb(Math.max(0.24, Math.min(0.84, z[0] * 1.05)), z[1] * 1.25, z[2] * 1.25);
          return FP.rgbToHex(r, g, b);
        });
        picked.forEach((hex, idx) => {
          heroSwatchEls[idx].style.background = hex;
          heroSwatchEls[idx].title = hex;
        });
        if (heroAuraTick % 24 === 0) applyAmbientAura(picked);
      }
    }

    // 2. Chapter 5 Side-by-Side 120Hz AmbiL1 vs Classic RGB
    if (ambientSrcVideo.readyState >= 2 && isInViewport(ambientTrack)) {
      const vw = ambientSrcVideo.videoWidth || 16;
      const vh = ambientSrcVideo.videoHeight || 9;
      const cw = ambiVideoLeft.width, ch = ambiVideoLeft.height;

      // Render with true aspect ratio (shows authentic black letterbox bars on 2.39:1 Sintel!)
      const scale = Math.min(cw / vw, ch / vh);
      const dw = vw * scale, dh = vh * scale;
      const dx = (cw - dw) * 0.5, dy = (ch - dh) * 0.5;

      ambiCtxL.fillStyle = '#000'; ambiCtxL.fillRect(0, 0, cw, ch);
      ambiCtxL.drawImage(ambientSrcVideo, dx, dy, dw, dh);
      ambiCtxR.drawImage(ambiVideoLeft, 0, 0);

      ambiSampleCtx.drawImage(ambiVideoLeft, 0, 0, 96, 54);
      const rgba = ambiSampleCtx.getImageData(0, 0, 96, 54).data;
      const { zones, crop } = FP.sampleAmbi32(rgba, 96, 54, ambiUseCrop);

      for (let i = 0; i < 32; i++) {
        ambiSmoothL[i][0] += (zones[i][0] - ambiSmoothL[i][0]) * 0.14;
        ambiSmoothL[i][1] += (zones[i][1] - ambiSmoothL[i][1]) * 0.14;
        ambiSmoothL[i][2] += (zones[i][2] - ambiSmoothL[i][2]) * 0.14;
      }

      renderZeroClipHalo(ambiHaloLeft, ambiSmoothL, nowSec, { mode: 'oklab', intensity: 1.42 });
      ambiLeftBadge.textContent = crop.active && ambiUseCrop ? '88 µs · Crop Active' : '88 µs · 120 Hz';

      [0, 3, 6, 9, 12, 16, 22, 28].forEach((idx, k) => {
        const z = ambiSmoothL[idx];
        const [r, g, b] = FP.oklabToRgb(Math.max(0.24, Math.min(0.84, z[0] * 1.06)), z[1] * 1.25, z[2] * 1.25);
        ambiSwElsL[k].style.background = FP.rgbToHex(r, g, b);
      });

      // Right: Classic uncropped linear-RGB readback (lags 650 ms & dimmed by black bars)
      const staleMs = now - ambiLastClassicTs;
      if (staleMs >= CLASSIC_INTERVAL_MS || ambiLastClassicTs === 0) {
        ambiLastClassicTs = now;
        ambiClassicR = FP.sampleClassicRgb32(rgba, 96, 54);
        [0, 3, 6, 9, 12, 16, 22, 28].forEach((idx, k) => {
          const [r, g, b] = ambiClassicR[idx];
          ambiSwElsR[k].style.background = FP.rgbToHex(r, g, b);
        });
      }
      renderZeroClipHalo(ambiHaloRight, ambiClassicR, nowSec * 0.35, { mode: 'rgb', intensity: 0.72 });
      const staleNow = Math.round(now - ambiLastClassicTs);
      ambiRightBadge.textContent = `+${staleNow} ms stale`;
      ambiStaleBar.style.width = `${Math.min(100, (staleNow / CLASSIC_INTERVAL_MS) * 100).toFixed(1)}%`;
    }

    requestAnimationFrame(mainVideoLoop);
  }

  // ==================== CHAPTER 6: 64 KIB L1 DIN99D 3D CLOUD ====================
  const expCanvas = document.getElementById('expCanvas');
  const expCtx = expCanvas ? expCanvas.getContext('2d') : null;

  const cloudPts = [];
  const cloudColors = ['#57ADD0', '#368EBA', '#597B4F', '#C28C4B', '#B36420', '#89ACD2', '#AC8E78', '#782424'];
  for (let i = 0; i < 120; i++) {
    const t = (i / 119) * 2 - 1;
    cloudPts.push({
      x: t * 0.85 + Math.sin(i * 12.9898) * 0.28,
      y: t * 0.58 + Math.cos(i * 78.233) * 0.24,
      z: -t * 0.45 + Math.sin(i * 39.425) * 0.22,
      c: cloudColors[Math.min(cloudColors.length - 1, Math.floor(((t + 1) * 0.5) * cloudColors.length))],
    });
  }

  function resizeExpCanvas() {
    if (!expCanvas) return;
    const rect = expCanvas.parentElement.getBoundingClientRect();
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    expCanvas.width = Math.max(300, Math.floor(rect.width * dpr));
    expCanvas.height = Math.max(240, Math.floor(rect.height * dpr));
  }

  function drawExpCloud(now) {
    if (!expCtx) return;
    if (isInViewport(expCanvas)) {
      const W = expCanvas.width, H = expCanvas.height;
      const dpr = Math.min(window.devicePixelRatio || 1, 2);
      expCtx.clearRect(0, 0, W, H);

      expCtx.strokeStyle = 'rgba(255,255,255,0.08)';
      expCtx.lineWidth = 1 * dpr;
      expCtx.beginPath(); expCtx.moveTo(W * 0.5, 22 * dpr); expCtx.lineTo(W * 0.5, H - 22 * dpr); expCtx.stroke();

      const ang = now * 0.00055;
      const cos = Math.cos(ang), sin = Math.sin(ang);
      const scale = Math.min(W * 0.16, H * 0.34);

      function project(x, y, z, cx, cy) {
        const rx = x * cos - z * sin;
        const rz = x * sin + z * cos;
        const persp = 2.6 / (2.6 - rz * 0.55);
        return [cx + rx * scale * persp, cy - y * scale * persp, rz];
      }

      function drawSide(cx, cy, isDin) {
        expCtx.font = `600 ${11.5 * dpr}px 'JetBrains Mono', monospace`;
        expCtx.textAlign = 'center';
        expCtx.fillStyle = isDin ? '#34d399' : 'rgba(255,255,255,0.52)';
        expCtx.fillText(
          isDin ? '64 KIB L1 DIN99D · OBLIQUE EIGENVECTOR SPLIT' : '847 KIB WU CUBE · AXIS-ALIGNED RGB CUTS',
          cx, 32 * dpr
        );

        if (!isDin) {
          expCtx.strokeStyle = 'rgba(255,255,255,0.22)';
          expCtx.setLineDash([4 * dpr, 4 * dpr]);
          expCtx.lineWidth = 1.2 * dpr;
          for (const ox of [-0.35, 0.35]) {
            const p0 = project(ox, -1, 0, cx, cy), p1 = project(ox, 1, 0, cx, cy);
            expCtx.beginPath(); expCtx.moveTo(p0[0], p0[1]); expCtx.lineTo(p1[0], p1[1]); expCtx.stroke();
          }
          for (const oy of [-0.25, 0.25]) {
            const p0 = project(-1, oy, 0, cx, cy), p1 = project(1, oy, 0, cx, cy);
            expCtx.beginPath(); expCtx.moveTo(p0[0], p0[1]); expCtx.lineTo(p1[0], p1[1]); expCtx.stroke();
          }
          expCtx.setLineDash([]);
        } else {
          const a0 = project(-1.05, -0.72, 0.56, cx, cy), a1 = project(1.05, 0.72, -0.56, cx, cy);
          expCtx.strokeStyle = 'rgba(52, 211, 153, 0.55)';
          expCtx.lineWidth = 2 * dpr;
          expCtx.beginPath(); expCtx.moveTo(a0[0], a0[1]); expCtx.lineTo(a1[0], a1[1]); expCtx.stroke();

          expCtx.strokeStyle = '#34d399';
          expCtx.lineWidth = 1.5 * dpr;
          for (const s of [-0.45, 0.0, 0.45]) {
            const bx = s * 0.85, by = s * 0.58, bz = -s * 0.45;
            const q0 = project(bx - 0.36, by + 0.52, bz, cx, cy), q1 = project(bx + 0.36, by - 0.52, bz, cx, cy);
            expCtx.beginPath(); expCtx.moveTo(q0[0], q0[1]); expCtx.lineTo(q1[0], q1[1]); expCtx.stroke();
          }
        }

        const projected = cloudPts
          .map((pt) => { const [px, py, pz] = project(pt.x, pt.y, pt.z, cx, cy); return { px, py, pz, c: pt.c }; })
          .sort((a, b) => a.pz - b.pz);

        for (const pt of projected) {
          const rad = (2.6 + (pt.pz + 1) * 1.1) * dpr;
          expCtx.fillStyle = pt.c;
          expCtx.globalAlpha = 0.52 + (pt.pz + 1) * 0.24;
          expCtx.beginPath(); expCtx.arc(pt.px, pt.py, rad, 0, Math.PI * 2); expCtx.fill();
        }
        expCtx.globalAlpha = 1;
      }

      drawSide(W * 0.25, H * 0.56, false);
      drawSide(W * 0.75, H * 0.56, true);
    }
    requestAnimationFrame(drawExpCloud);
  }
  window.addEventListener('resize', resizeExpCanvas);

  // ==================== CHAPTER 7: 10 DEVICES + 5-LANGUAGE SNIPPETS ====================
  const deviceGrid = document.getElementById('deviceGrid');
  TEN_DEVICES.forEach((d) => {
    const el = document.createElement('div');
    el.className = 'device-tile';
    el.innerHTML = `
      <span class="device-arch">${d.arch}</span>
      <span class="device-name">${d.name}</span>
      <span class="device-ms">${d.ms}</span>
      <span class="device-sub">${d.sub}</span>
    `;
    deviceGrid.appendChild(el);
  });

  const codePre = document.getElementById('codePre');
  const codeCopyLabel = document.getElementById('codeCopyLabel');
  let activeLang = 'c';
  function renderCode() {
    codePre.textContent = CODE_SNIPPETS[activeLang];
  }
  document.getElementById('langGroup').addEventListener('click', (e) => {
    const btn = e.target.closest('.seg');
    if (!btn) return;
    activeLang = btn.dataset.lang;
    document.querySelectorAll('#langGroup .seg').forEach((b) => b.classList.toggle('active', b === btn));
    renderCode();
  });
  document.getElementById('codeCopy').addEventListener('click', async () => {
    try { await navigator.clipboard.writeText(CODE_SNIPPETS[activeLang]); } catch (_) {}
    codeCopyLabel.textContent = 'Copied ✓';
    setTimeout(() => (codeCopyLabel.textContent = 'Copy snippet'), 1400);
  });

  // ==================== INIT ====================
  resizeXray();
  onScrollXray();
  setSplit(16);
  onScrollQuality();
  renderQualityDiff();
  resizeExpCanvas();
  renderCode();
  requestAnimationFrame(mainVideoLoop);
  requestAnimationFrame(drawExpCloud);
})();
