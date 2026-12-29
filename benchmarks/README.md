# Reproducing the speed comparisons

## Encoded images

Run from the root of this repository with Python 3, ffmpeg, cjpeg, development headers for libjpeg-turbo and libpng, and a C compiler. The image is [the Tokyo source in fast_palette](https://github.com/Rahiche/fast_palette/blob/336ec9bd947798f9a06b024ca2b418fffd2eaa89/web_demo/assets/tokyo.jpg). Supply its local path.

```sh
make bench SOURCE=../fast_palette/web_demo/assets/tokyo.jpg
```

This uses the original 1600×900 photo, including **upscaling** for the 1920 and 3840 cases. It checks the original and all 15 generated SHA-256 hashes against the archived [manifest](../paper/data/corpus_manifest.csv). The reference tools were ffmpeg 7.1.1 and libjpeg-turbo 3.1.3. Different tool versions may generate different bytes. The command stops on a mismatch and leaves the generated files in `build/bench_sizes/`. To measure a different encoding explicitly, run `build/bench_c_rivals build/bench_sizes` and label the inputs separately.

The benchmark measures in-memory encoded bytes through a DIN99d palette of up to 16 colors. It includes decoder allocation, conversion and quantization. Each method gets four warmups and 20 measured calls per input in rotating order. It checks API status, dimensions, nonempty palettes and equality of sequential and parallel-requested outputs on every round. `build/c_bench.json` contains samples, actual decoder paths, palette values and pixel counts. Use `make clean` before changing compiler flags.

### Apple M3 rerun

Apple Clang 17, `-O3`, arm64 macOS 26.3, libjpeg-turbo 3.1.3 and libpng 1.6.59. [Raw results across five sizes](c_m3.json). The following rows use a fixed parallel request, including when the library falls back to one thread. Times are medians in milliseconds with nearest-rank p95 in parentheses. Ratios use unrounded medians. A ratio above 1 favors libfastpalette. In C, `FP_FLAG_DEFAULT_FAST` alone selects the serial path. Add `FP_FLAG_PARALLEL_JPEG` to request parallel decoding.

| 3840×2160 input | Serial | Parallel requested | Reference | Reference / requested | Sampled ΔE₀₀ RMSE, requested / reference |
|---|---:|---:|---:|---:|---:|
| Baseline JPEG Q75, 4:2:0 | 4.32 (4.55) | 2.15 (2.50) | 6.94 (7.60) | 3.23× | 6.604 / 6.606 |
| Progressive JPEG Q85, 4:2:0 | 1.53 (1.67) | 1.51 (1.67) | 34.11 (35.14) | 22.64× | 6.671 / 6.643 |
| RGBA PNG, default sampling | 75.15 (75.76) | 74.27 (75.61) | 75.61 (76.93) | 1.02× | 6.575 / 6.574 |

* **Baseline JPEG** uses four workers including the caller. A single-thread comparison against libjpeg-turbo at ⅛ scale gives 1.61×. JPEG reference paths use one thread. Both ⅛-scale and DC paths quantize 129,600 samples, but their chroma reconstruction can differ.
* **Progressive JPEG** uses one thread. The default can finish after the first DC scan, omitting one refinement bit and all AC detail. Reading the remaining DC bits with `FP_FLAG_REFINE_PROGRESSIVE_DC` took 3.51 ms with RMSE 6.665. The ⅛-scale reference still processes the progressive scans. Compressed-domain palettes can miss small accents.
* **PNG** requires inflating the entire stream. The default chooses one pixel per 4×4 tile here. It rotates sample positions to avoid always selecting the same color in repeating patterns. That gives 518,400 samples. The libpng reference quantizes all 8,294,400 pixels. With `FP_FLAG_DENSE_PNG`, libfastpalette quantized the same 8,294,400 pixels in **94.73 ms vs 75.61 ms** (0.80×). Both returned identical palettes on all five PNGs with dense sampling.
* **Quality** uses the nearest palette color in CIEDE2000 for a stride sample of a full-resolution reference decode. The stride is 97 above 600,000 pixels and 19 otherwise. Lower RMSE is better. This measures reconstruction error, leaving theme preference and readability to separate tests.

These results describe one scene on one machine. For the archived five-ecosystem data, `make stats` checks raw timing medians and generates [a fixed-setting table](../paper/data/stats_report.md#5-archived-4k-results-with-parallel-jpeg-requested).

## Four photos at their original size

The 4K test above uses one upscaled scene and different JPEG quality settings. This second test takes the four original 1600×900 baseline JPEGs from the [Flutter demo](https://github.com/Rahiche/fast_palette/tree/336ec9bd947798f9a06b024ca2b418fffd2eaa89/web_demo/assets). It rewrites the same coefficients as progressive JPEG using `jpegtran` and creates a PNG from `djpeg` output. It checks that all three files decode to identical RGB bytes before measuring.

```sh
make bench-scenes SCENES=../fast_palette/web_demo/assets
```

Each cell shows **libfastpalette / reference** in median milliseconds, followed by the speed ratio. Settings and reference codecs match the preceding table. Default PNG samples 360,000 of 1,440,000 pixels. [Raw timings and quality scores](c_scenes_m3.json) include dense PNG and refined progressive DC. New runs write `build/c_scenes.json`.

| Apple M3 | Baseline JPEG | Progressive JPEG | RGBA PNG |
|---|---:|---:|---:|
| Aurora | 0.58 / 1.71 (2.93×) | 0.31 / 6.78 (21.92×) | 13.94 / 14.03 (1.01×) |
| Botanical | 1.18 / 3.20 (2.72×) | 0.36 / 11.54 (32.11×) | 19.63 / 17.60 (0.90×) |
| Tokyo | 0.82 / 2.08 (2.55×) | 0.42 / 9.39 (22.54×) | 17.30 / 16.59 (0.96×) |
| Wave | 0.82 / 2.15 (2.61×) | 0.35 / 8.80 (25.37×) | 15.91 / 15.54 (0.98×) |

For all four photos, reading the refinement scans returned the same ordered palette colors as baseline JPEG and took 0.72–0.91 ms. Refinements preserve the block averages more precisely, but can move a palette away from the best pixel-level match. For example, on Tokyo the sampled ΔE₀₀ RMSE was 6.678 with the early exit and 6.717 after refinement.

## Check parallel decoding

`make audit-jpeg` compares serial and parallel-requested palettes on the included JPEGs. It also compares the L1 bins when the parallel decoder runs. Fallback files only count toward palette equality. The CSV in `build/audit.csv` contains a row for each parallel cut or one row per fallback file.

For a broader check, run `make bench` as above and generate the [Flutter test corpus](https://github.com/Rahiche/fast_palette/blob/main/benchmark/tools/generate_corpus.py) in the adjacent checkout, then use

```sh
make audit-jpeg JPEG_INPUTS='tests/fixtures/*.jpg ../fast_palette/benchmark/corpus/*.jpg ../fast_palette/test/fixtures/*.jpg build/bench_sizes/*.jpg'
```

On the M3, 31 inputs used the four-thread path and 41 fell back to serial. All 31 histograms and 72 palettes matched. The count is by file path, including the two copies of the two-gray regression fixture.

## NV12 halo processing

```sh
make bench-video
```

This target uses only the C library. It cycles through 16 synthetic decoded BT.709 frames and measures 128 calls after 16 warmups, alternating which operation goes first. Both cases use 32 zones, fast lookup mode and stride 4. The second also runs black-bar detection and the temporal smoother. The pattern contains no bars. Separate unit tests cover cropping.

| Apple M3 | Extraction median / p95 | Detection + extraction + smoothing median / p95 |
|---|---:|---:|
| 1920×1080 | 35 / 101 µs | 36 / 97 µs |
| 3840×2160 | 280.5 / 496 µs | 293.5 / 500 µs |

[Raw samples](nv12_m3.csv) use nearest-rank p95. New runs write `build/nv12.csv`. The 120 Hz frame budget is 8,333 µs. This measures CPU processing of resident buffers only. Camera capture, video decoding, frame transfer, rendering and LED output are outside the timer.

The browser demo uses the same 96×54 RGBA sample for both JavaScript halos. Its output illustrates how cropping and color averaging affect the result. Use the native target above to measure NV12 performance.
