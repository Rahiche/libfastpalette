/*
 * Auditable Swift / Apple Ecosystem Competitor Benchmark Driver
 *
 * Benchmarks libfastpalette (T=1, T=4 via Swift C FFI) against native Apple pipelines:
 *   - ImageIO 112px Thumbnail + MMCQ (product_pipeline)
 *   - CoreImage CIKMeans Metal GPU on 112px thumbnail (product_pipeline)
 *   - ImageIO Full Decode + MMCQ (product_pipeline)
 *
 * Emits raw per-run timing samples (ms) AND extracted 16-color hex palettes as JSON
 * so run_competitors.py can compute dispersion (IQR, 95% CI) and exact CIEDE2000 quality.
 */
import Foundation
import ImageIO
import CoreImage
import CoreGraphics

typealias FpQuantFn = @convention(c) (
    UnsafePointer<UInt8>, Int, UInt32, UInt32,
    UnsafeMutableRawPointer, UnsafeMutablePointer<UInt32>, UnsafeMutableRawPointer
) -> Int32
typealias FpShutdownFn = @convention(c) () -> Void

func nowMs() -> Double {
    var ts = timespec()
    clock_gettime(CLOCK_MONOTONIC, &ts)
    return Double(ts.tv_sec) * 1e3 + Double(ts.tv_nsec) * 1e-6
}

/* Compact 5-bit RGB Median-Cut (MMCQ) matching typical Swift/iOS UIImageColors pipelines */
struct Box {
    var r0: Int, r1: Int, g0: Int, g1: Int, b0: Int, b1: Int
    var count: Int
}

func mmcqRGBA(_ pixels: UnsafePointer<UInt8>, count n: Int, maxColors: Int) -> [UInt32] {
    var hist = [Int](repeating: 0, count: 32768)
    for i in 0..<n {
        let o = i * 4
        let idx = ((Int(pixels[o]) >> 3) << 10) | ((Int(pixels[o + 1]) >> 3) << 5) | (Int(pixels[o + 2]) >> 3)
        hist[idx] += 1
    }
    func boxCount(_ b: Box) -> Int {
        var s = 0
        for r in b.r0...b.r1 {
            for g in b.g0...b.g1 {
                let base = (r << 10) | (g << 5)
                for bl in b.b0...b.b1 { s += hist[base | bl] }
            }
        }
        return s
    }
    var boxes = [Box(r0: 0, r1: 31, g0: 0, g1: 31, b0: 0, b1: 31, count: n)]
    while boxes.count < maxColors {
        var bestIdx = -1, bestScore = -1
        for i in 0..<boxes.count {
            let b = boxes[i]
            let span = max(b.r1 - b.r0, max(b.g1 - b.g0, b.b1 - b.b0))
            if span > 0 && b.count > 1 {
                let sc = b.count * span
                if sc > bestScore { bestScore = sc; bestIdx = i }
            }
        }
        if bestIdx < 0 { break }
        let b = boxes.remove(at: bestIdx)
        let dr = b.r1 - b.r0, dg = b.g1 - b.g0, db = b.b1 - b.b0
        var axis = 0
        if dg >= dr && dg >= db { axis = 1 } else if db >= dr && db >= dg { axis = 2 }
        var acc = 0, target = b.count / 2
        if axis == 0 {
            var split = b.r0
            for r in b.r0..<b.r1 {
                for g in b.g0...b.g1 {
                    let base = (r << 10) | (g << 5)
                    for bl in b.b0...b.b1 { acc += hist[base | bl] }
                }
                split = r
                if acc >= target { break }
            }
            let b1 = Box(r0: b.r0, r1: split, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: acc)
            let b2 = Box(r0: split + 1, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc)
            if b1.count > 0 { boxes.append(b1) }
            if b2.count > 0 { boxes.append(b2) }
        } else if axis == 1 {
            var split = b.g0
            for g in b.g0..<b.g1 {
                for r in b.r0...b.r1 {
                    let base = (r << 10) | (g << 5)
                    for bl in b.b0...b.b1 { acc += hist[base | bl] }
                }
                split = g
                if acc >= target { break }
            }
            let b1 = Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: split, b0: b.b0, b1: b.b1, count: acc)
            let b2 = Box(r0: b.r0, r1: b.r1, g0: split + 1, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc)
            if b1.count > 0 { boxes.append(b1) }
            if b2.count > 0 { boxes.append(b2) }
        } else {
            var split = b.b0
            for bl in b.b0..<b.b1 {
                for r in b.r0...b.r1 {
                    for g in b.g0...b.g1 { acc += hist[(r << 10) | (g << 5) | bl] }
                }
                split = bl
                if acc >= target { break }
            }
            let b1 = Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: split, count: acc)
            let b2 = Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: split + 1, b1: b.b1, count: b.count - acc)
            if b1.count > 0 { boxes.append(b1) }
            if b2.count > 0 { boxes.append(b2) }
        }
        _ = boxCount
    }
    var out: [UInt32] = []
    for b in boxes {
        var sr = 0, sg = 0, sb = 0, sw = 0
        for r in b.r0...b.r1 {
            for g in b.g0...b.g1 {
                let base = (r << 10) | (g << 5)
                for bl in b.b0...b.b1 {
                    let c = hist[base | bl]
                    if c > 0 {
                        sr += (r * 8 + 4) * c; sg += (g * 8 + 4) * c; sb += (bl * 8 + 4) * c; sw += c
                    }
                }
            }
        }
        if sw > 0 {
            let argb = (UInt32(sr / sw) << 16) | (UInt32(sg / sw) << 8) | UInt32(sb / sw)
            out.append(argb)
        }
    }
    return out
}

func cgImageToRGBA(_ img: CGImage) -> [UInt8] {
    let w = img.width, h = img.height
    var buf = [UInt8](repeating: 0, count: w * h * 4)
    let cs = CGColorSpaceCreateDeviceRGB()
    buf.withUnsafeMutableBytes { ptr in
        if let ctx = CGContext(data: ptr.baseAddress, width: w, height: h, bitsPerComponent: 8,
                               bytesPerRow: w * 4, space: cs,
                               bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) {
            ctx.draw(img, in: CGRect(x: 0, y: 0, width: w, height: h))
        }
    }
    return buf
}

let args = CommandLine.arguments
guard args.count >= 3 else {
    fputs("Usage: bench_swift_rivals <libfastpalette.dylib> <bench_sizes_dir>\n", stderr)
    exit(2)
}
let dylibPath = args[1]
let benchDir = args[2]
guard let handle = dlopen(dylibPath, RTLD_NOW),
      let sym = dlsym(handle, "fp_quantize_encoded"),
      let symShut = dlsym(handle, "fp_jpeg_pool_shutdown") else {
    fputs("Failed to load libfastpalette.dylib\n", stderr)
    exit(1)
}
let fpQuant = unsafeBitCast(sym, to: FpQuantFn.self)
let fpShutdown = unsafeBitCast(symShut, to: FpShutdownFn.self)
let ciCtx = CIContext(options: [.useSoftwareRenderer: false])

let sizes = [256, 512, 1024, 1920, 3840]
let fmts = ["base", "prog", "png"]
let WARMUP = 3
let RUNS = 15

func hexList(_ pal: [UInt32]) -> String {
    return "[" + pal.map { String(format: "\"#%06x\"", $0 & 0xFFFFFF) }.joined(separator: ", ") + "]"
}
func dblList(_ arr: [Double]) -> String {
    return "[" + arr.map { String(format: "%.4f", $0) }.joined(separator: ", ") + "]"
}

print("{")
print("  \"cases\": [")
var ci = 0
for sz in sizes {
    for fi in 0..<3 {
        let fmt = fmts[fi]
        let path: String
        if fi == 0 { path = "\(benchDir)/s01_tokyo_\(sz)_base_q75.jpg" }
        else if fi == 1 { path = "\(benchDir)/s01_tokyo_\(sz)_prog_q85.jpg" }
        else { path = "\(benchDir)/s01_tokyo_\(sz).png" }
        let data = try Data(contentsOf: URL(fileURLWithPath: path))

        var outColors = [UInt8](repeating: 0, count: 16 * 24)
        var outCount: UInt32 = 0
        var outInfo = [UInt8](repeating: 0, count: 24)

        func readFpPal(_ cnt: Int) -> [UInt32] {
            var res: [UInt32] = []
            outColors.withUnsafeBytes { raw in
                for i in 0..<cnt {
                    res.append(raw.load(fromByteOffset: i * 24, as: UInt32.self) & 0xFFFFFF)
                }
            }
            return res
        }

        var tFp1: [Double] = [], tFp4: [Double] = [], tThumb: [Double] = [], tGpu: [Double] = [], tFull: [Double] = []
        var pFp1: [UInt32] = [], pFp4: [UInt32] = [], pThumb: [UInt32] = [], pGpu: [UInt32] = [], pFull: [UInt32] = []

        for r in -WARMUP..<RUNS {
            let t0 = nowMs()
            _ = data.withUnsafeBytes { raw in
                fpQuant(raw.bindMemory(to: UInt8.self).baseAddress!, raw.count, 16, 48, &outColors, &outCount, &outInfo)
            }
            let dt = nowMs() - t0
            if r >= 0 { tFp1.append(dt) }
            if r == RUNS - 1 { pFp1 = readFpPal(Int(outCount)) }
        }
        for r in -WARMUP..<RUNS {
            let t0 = nowMs()
            _ = data.withUnsafeBytes { raw in
                fpQuant(raw.bindMemory(to: UInt8.self).baseAddress!, raw.count, 16, 48 | 64, &outColors, &outCount, &outInfo)
            }
            let dt = nowMs() - t0
            if r >= 0 { tFp4.append(dt) }
            if r == RUNS - 1 { pFp4 = readFpPal(Int(outCount)) }
        }
        for r in -WARMUP..<RUNS {
            let t0 = nowMs()
            let src = CGImageSourceCreateWithData(data as CFData, nil)!
            let opts: [CFString: Any] = [
                kCGImageSourceCreateThumbnailFromImageAlways: true,
                kCGImageSourceThumbnailMaxPixelSize: 112,
                kCGImageSourceShouldCache: false,
            ]
            let thumb = CGImageSourceCreateThumbnailAtIndex(src, 0, opts as CFDictionary)!
            let rgba = cgImageToRGBA(thumb)
            let pal = rgba.withUnsafeBufferPointer { mmcqRGBA($0.baseAddress!, count: thumb.width * thumb.height, maxColors: 16) }
            let dt = nowMs() - t0
            if r >= 0 { tThumb.append(dt) }
            if r == RUNS - 1 { pThumb = pal }
        }
        for r in -WARMUP..<RUNS {
            let t0 = nowMs()
            let src = CGImageSourceCreateWithData(data as CFData, nil)!
            let opts: [CFString: Any] = [
                kCGImageSourceCreateThumbnailFromImageAlways: true,
                kCGImageSourceThumbnailMaxPixelSize: 112,
                kCGImageSourceShouldCache: false,
            ]
            let thumb = CGImageSourceCreateThumbnailAtIndex(src, 0, opts as CFDictionary)!
            let ciImg = CIImage(cgImage: thumb)
            let flt = CIFilter(name: "CIKMeans", parameters: [
                kCIInputImageKey: ciImg,
                kCIInputExtentKey: CIVector(cgRect: ciImg.extent),
                "inputCount": 16,
                "inputPasses": 5,
                "inputPerceptual": true,
            ])!
            let outImg = flt.outputImage!
            var palBytes = [UInt8](repeating: 0, count: 16 * 4)
            ciCtx.render(outImg, toBitmap: &palBytes, rowBytes: 16 * 4,
                         bounds: CGRect(x: 0, y: 0, width: 16, height: 1),
                         format: .RGBA8, colorSpace: CGColorSpaceCreateDeviceRGB())
            let dt = nowMs() - t0
            if r >= 0 { tGpu.append(dt) }
            if r == RUNS - 1 {
                var pal: [UInt32] = []
                for k in 0..<16 {
                    pal.append((UInt32(palBytes[k*4]) << 16) | (UInt32(palBytes[k*4+1]) << 8) | UInt32(palBytes[k*4+2]))
                }
                pGpu = pal
            }
        }
        for r in -WARMUP..<RUNS {
            let t0 = nowMs()
            let src = CGImageSourceCreateWithData(data as CFData, nil)!
            let cg = CGImageSourceCreateImageAtIndex(src, 0, [kCGImageSourceShouldCache: false] as CFDictionary)!
            let rgba = cgImageToRGBA(cg)
            let pal = rgba.withUnsafeBufferPointer { mmcqRGBA($0.baseAddress!, count: cg.width * cg.height, maxColors: 16) }
            let dt = nowMs() - t0
            if r >= 0 { tFull.append(dt) }
            if r == RUNS - 1 { pFull = pal }
        }

        ci += 1
        let comma = (ci < 15) ? "," : ""
        print("    {")
        print("      \"size\": \(sz), \"fmt\": \"\(fmt)\", \"bytes\": \(data.count),")
        print("      \"methods\": {")
        print("        \"fp_t1\": {\"samples_ms\": \(dblList(tFp1)), \"palette_hex\": \(hexList(pFp1))},")
        print("        \"fp_t4\": {\"samples_ms\": \(dblList(tFp4)), \"palette_hex\": \(hexList(pFp4))},")
        print("        \"imageio_112px_mmcq\": {\"samples_ms\": \(dblList(tThumb)), \"palette_hex\": \(hexList(pThumb))},")
        print("        \"coreimage_cikmeans_gpu\": {\"samples_ms\": \(dblList(tGpu)), \"palette_hex\": \(hexList(pGpu))},")
        print("        \"imageio_full_mmcq\": {\"samples_ms\": \(dblList(tFull)), \"palette_hex\": \(hexList(pFull))}")
        print("      }")
        print("    }\(comma)")
    }
}
print("  ]")
print("}")
fpShutdown()
