import XCTest
import Foundation
import ImageIO
import CoreGraphics
import CoreImage
import CryptoKit
import UIKit

final class FastPaletteiOSBenchTests: XCTestCase {

    private func hardwareModel() -> String {
        var size = 0
        sysctlbyname("hw.machine", nil, &size, nil, 0)
        var machine = [CChar](repeating: 0, count: max(size, 1))
        sysctlbyname("hw.machine", &machine, &size, nil, 0)
        return String(cString: machine)
    }

    private func sha256Hex(_ data: Data) -> String {
        let digest = SHA256.hash(data: data)
        return digest.map { String(format: "%02x", $0) }.joined()
    }

    private func median(_ arr: [Double]) -> Double {
        let s = arr.sorted()
        let n = s.count
        return n % 2 == 1 ? s[n / 2] : 0.5 * (s[n / 2 - 1] + s[n / 2])
    }

    private func mmcqRGB(cgImage: CGImage, maxColors: Int = 16) -> [String] {
        let w = cgImage.width, h = cgImage.height
        var rgba = [UInt8](repeating: 0, count: w * h * 4)
        let cs = CGColorSpaceCreateDeviceRGB()
        guard let ctx = CGContext(
            data: &rgba, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
            space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue
        ) else { return [] }
        ctx.draw(cgImage, in: CGRect(x: 0, y: 0, width: w, height: h))

        var hist = [Int32](repeating: 0, count: 32768)
        let nPx = w * h
        for i in 0..<nPx {
            let o = i * 4
            let idx = ((Int(rgba[o]) >> 3) << 10) | ((Int(rgba[o + 1]) >> 3) << 5) | (Int(rgba[o + 2]) >> 3)
            hist[idx] &+= 1
        }
        struct Box { var r0, r1, g0, g1, b0, b1, count: Int }
        var boxes = [Box(r0: 0, r1: 31, g0: 0, g1: 31, b0: 0, b1: 31, count: nPx)]
        while boxes.count < maxColors {
            var best = -1, bestSc = -1
            for i in 0..<boxes.count {
                let b = boxes[i]
                let sp = max(b.r1 - b.r0, max(b.g1 - b.g0, b.b1 - b.b0))
                if sp > 0 && b.count > 1 && b.count * sp > bestSc { bestSc = b.count * sp; best = i }
            }
            if best < 0 { break }
            let b = boxes.remove(at: best)
            let dr = b.r1 - b.r0, dg = b.g1 - b.g0, db = b.b1 - b.b0
            let axis = (dg >= dr && dg >= db) ? 1 : ((db >= dr && db >= dg) ? 2 : 0)
            var acc = 0
            let target = b.count >> 1
            if axis == 0 {
                var sp = b.r0
                for r in b.r0..<b.r1 {
                    for g in b.g0...b.g1 {
                        let base = (r << 10) | (g << 5)
                        for bl in b.b0...b.b1 { acc += Int(hist[base | bl]) }
                    }
                    sp = r; if acc >= target { break }
                }
                if acc > 0 { boxes.append(Box(r0: b.r0, r1: sp, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: acc)) }
                if b.count - acc > 0 { boxes.append(Box(r0: sp + 1, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc)) }
            } else if axis == 1 {
                var sp = b.g0
                for g in b.g0..<b.g1 {
                    for r in b.r0...b.r1 {
                        let base = (r << 10) | (g << 5)
                        for bl in b.b0...b.b1 { acc += Int(hist[base | bl]) }
                    }
                    sp = g; if acc >= target { break }
                }
                if acc > 0 { boxes.append(Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: sp, b0: b.b0, b1: b.b1, count: acc)) }
                if b.count - acc > 0 { boxes.append(Box(r0: b.r0, r1: b.r1, g0: sp + 1, g1: b.g1, b0: b.b0, b1: b.b1, count: b.count - acc)) }
            } else {
                var sp = b.b0
                for bl in b.b0..<b.b1 {
                    for r in b.r0...b.r1 {
                        for g in b.g0...b.g1 { acc += Int(hist[(r << 10) | (g << 5) | bl]) }
                    }
                    sp = bl; if acc >= target { break }
                }
                if acc > 0 { boxes.append(Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: b.b0, b1: sp, count: acc)) }
                if b.count - acc > 0 { boxes.append(Box(r0: b.r0, r1: b.r1, g0: b.g0, g1: b.g1, b0: sp + 1, b1: b.b1, count: b.count - acc)) }
            }
        }
        var res: [(Int, String)] = []
        for b in boxes {
            var sr = 0, sg = 0, sb = 0, sw = 0
            for r in b.r0...b.r1 {
                for g in b.g0...b.g1 {
                    let base = (r << 10) | (g << 5)
                    for bl in b.b0...b.b1 {
                        let c = Int(hist[base | bl])
                        if c > 0 { sr += ((r << 3) + 4) * c; sg += ((g << 3) + 4) * c; sb += ((bl << 3) + 4) * c; sw += c }
                    }
                }
            }
            if sw > 0 {
                res.append((sw, String(format: "#%02x%02x%02x", sr / sw, sg / sw, sb / sw)))
            }
        }
        res.sort { $0.0 > $1.0 }
        return res.map { $0.1 }
    }

    private func runFP(_ data: Data, flags: UInt32) -> (Int32, [String], [UInt32], UInt8) {
        var colors = [FpColor](repeating: FpColor(), count: 16)
        var count: UInt32 = 0
        var info = FpImageInfo()
        let rc: Int32 = data.withUnsafeBytes { ptr in
            guard let base = ptr.baseAddress?.assumingMemoryBound(to: UInt8.self) else { return -1 }
            return fp_quantize_encoded(base, data.count, 16, flags, &colors, &count, &info)
        }
        let n = Int(count)
        var hexes: [String] = []
        var pops: [UInt32] = []
        for i in 0..<n {
            let c = colors[i].argb
            hexes.append(String(format: "#%02x%02x%02x", (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF))
            pops.append(colors[i].population)
        }
        return (rc, hexes, pops, info.format)
    }

    func testPhysicaliOSBenchmark() throws {
        let bundle = Bundle(for: FastPaletteiOSBenchTests.self)
        let ciCtx = CIContext(options: nil)
        let sizes = [256, 512, 1024, 1920, 3840]
        let fmts = ["base", "prog", "png"]

        let fpDefault = UInt32(FP_FLAG_L1_PCA | FP_FLAG_DIN99D)
        let fpPar = fpDefault | UInt32(FP_FLAG_PARALLEL_JPEG)

        var casesArr: [[String: Any]] = []
        var syncdcChecked = 0
        var syncdcExact = 0

        for sz in sizes {
            for fmt in fmts {
                let name = fmt == "base" ? "s01_tokyo_\(sz)_base_q75"
                         : fmt == "prog" ? "s01_tokyo_\(sz)_prog_q85"
                         : "s01_tokyo_\(sz)"
                let ext = fmt == "png" ? "png" : "jpg"
                guard let url = bundle.url(forResource: name, withExtension: ext, subdirectory: "bench_sizes")
                    ?? bundle.url(forResource: name, withExtension: ext) else {
                    XCTFail("Missing bundled image \(name).\(ext)")
                    return
                }
                let data = try Data(contentsOf: url)
                let sha = sha256Hex(data)
                let runs = 15
                let slowRuns = sz >= 1920 ? 7 : 15

                // 1. libfastpalette T=1
                for _ in 0..<3 { _ = runFP(data, flags: fpDefault) }
                var t1Ms: [Double] = []
                var pal1: [String] = []
                var pop1: [UInt32] = []
                for r in 0..<runs {
                    let t0 = CACurrentMediaTime()
                    let res = runFP(data, flags: fpDefault)
                    t1Ms.append((CACurrentMediaTime() - t0) * 1e3)
                    XCTAssertEqual(res.0, 0)
                    if r == runs - 1 { pal1 = res.1; pop1 = res.2 }
                }

                // 2. libfastpalette T=4 SyncDC
                for _ in 0..<3 { _ = runFP(data, flags: fpPar) }
                var t4Ms: [Double] = []
                var pal4: [String] = []
                var pop4: [UInt32] = []
                var fmt4: UInt8 = 0
                for r in 0..<runs {
                    let t0 = CACurrentMediaTime()
                    let res = runFP(data, flags: fpPar)
                    t4Ms.append((CACurrentMediaTime() - t0) * 1e3)
                    XCTAssertEqual(res.0, 0)
                    if r == runs - 1 { pal4 = res.1; pop4 = res.2; fmt4 = res.3 }
                }

                if fmt == "base" {
                    syncdcChecked += 1
                    XCTAssertEqual(pal1, pal4, "SyncDC T=4 mismatch vs T=1 on \(name)")
                    XCTAssertEqual(pop1, pop4, "SyncDC T=4 pop mismatch on \(name)")
                    if pal1 == pal4 && pop1 == pop4 { syncdcExact += 1 }
                }

                // 3. ImageIO 112px thumbnail + 5-bit RGB MMCQ
                let thumbOpts: [CFString: Any] = [
                    kCGImageSourceCreateThumbnailFromImageAlways: true,
                    kCGImageSourceThumbnailMaxPixelSize: 112,
                    kCGImageSourceCreateThumbnailWithTransform: false,
                    kCGImageSourceShouldCacheImmediately: true
                ]
                for _ in 0..<3 {
                    if let src = CGImageSourceCreateWithData(data as CFData, nil),
                       let cg = CGImageSourceCreateThumbnailAtIndex(src, 0, thumbOpts as CFDictionary) {
                        _ = mmcqRGB(cgImage: cg)
                    }
                }
                var subMs: [Double] = []
                var palSub: [String] = []
                for r in 0..<runs {
                    let t0 = CACurrentMediaTime()
                    let src = CGImageSourceCreateWithData(data as CFData, nil)!
                    let cg = CGImageSourceCreateThumbnailAtIndex(src, 0, thumbOpts as CFDictionary)!
                    let p = mmcqRGB(cgImage: cg)
                    subMs.append((CACurrentMediaTime() - t0) * 1e3)
                    if r == runs - 1 { palSub = p }
                }

                // 4. CoreImage CIKMeans (iPhone Metal GPU, 112px thumbnail)
                var gpuMs: [Double] = []
                var palGpu: [String] = []
                let runGpu: () -> [String] = {
                    let src = CGImageSourceCreateWithData(data as CFData, nil)!
                    let cg = CGImageSourceCreateThumbnailAtIndex(src, 0, thumbOpts as CFDictionary)!
                    let ci = CIImage(cgImage: cg)
                    let filter = CIFilter(name: "CIKMeans")!
                    filter.setValue(ci, forKey: kCIInputImageKey)
                    filter.setValue(CIVector(cgRect: ci.extent), forKey: "inputExtent")
                    filter.setValue(16, forKey: "inputCount")
                    filter.setValue(5, forKey: "inputPasses")
                    filter.setValue(true, forKey: "inputPerceptual")
                    guard let out = filter.outputImage else { return [] }
                    var px = [UInt8](repeating: 0, count: 16 * 4)
                    ciCtx.render(out, toBitmap: &px, rowBytes: 16 * 4,
                                 bounds: CGRect(x: 0, y: 0, width: 16, height: 1),
                                 format: .RGBA8, colorSpace: CGColorSpaceCreateDeviceRGB())
                    return (0..<16).map { i in String(format: "#%02x%02x%02x", px[i*4], px[i*4+1], px[i*4+2]) }
                }
                for _ in 0..<2 { _ = runGpu() }
                for r in 0..<runs {
                    let t0 = CACurrentMediaTime()
                    let p = runGpu()
                    gpuMs.append((CACurrentMediaTime() - t0) * 1e3)
                    if r == runs - 1 { palGpu = p }
                }

                // 5. ImageIO full decode + 5-bit RGB MMCQ
                let fullOpts: [CFString: Any] = [kCGImageSourceShouldCacheImmediately: true]
                for _ in 0..<2 {
                    let src = CGImageSourceCreateWithData(data as CFData, nil)!
                    let cg = CGImageSourceCreateImageAtIndex(src, 0, fullOpts as CFDictionary)!
                    _ = mmcqRGB(cgImage: cg)
                }
                var fullMs: [Double] = []
                var palFull: [String] = []
                for r in 0..<slowRuns {
                    let t0 = CACurrentMediaTime()
                    let src = CGImageSourceCreateWithData(data as CFData, nil)!
                    let cg = CGImageSourceCreateImageAtIndex(src, 0, fullOpts as CFDictionary)!
                    let p = mmcqRGB(cgImage: cg)
                    fullMs.append((CACurrentMediaTime() - t0) * 1e3)
                    if r == slowRuns - 1 { palFull = p }
                }

                casesArr.append([
                    "size": sz,
                    "fmt": fmt,
                    "file": "\(name).\(ext)",
                    "bytes": data.count,
                    "sha256": sha,
                    "fp_t4_format": Int(fmt4),
                    "methods": [
                        "fp_t1": ["median_ms": median(t1Ms), "samples_ms": t1Ms, "palette_hex": pal1],
                        "fp_t4": ["median_ms": median(t4Ms), "samples_ms": t4Ms, "palette_hex": pal4],
                        "imageio_112px_mmcq": ["median_ms": median(subMs), "samples_ms": subMs, "palette_hex": palSub],
                        "coreimage_cikmeans_gpu": ["median_ms": median(gpuMs), "samples_ms": gpuMs, "palette_hex": palGpu],
                        "imageio_full_mmcq": ["median_ms": median(fullMs), "samples_ms": fullMs, "palette_hex": palFull]
                    ]
                ])
            }
        }

        fp_jpeg_pool_shutdown()

        let report: [String: Any] = [
            "host": [
                "platform": "iOS",
                "hw_machine": hardwareModel(),
                "device_model": UIDevice.current.model,
                "system_name": UIDevice.current.systemName,
                "system_version": UIDevice.current.systemVersion,
                "processor_count": ProcessInfo.processInfo.processorCount,
                "physical_memory_bytes": ProcessInfo.processInfo.physicalMemory,
                "libfastpalette": String(cString: fp_version())
            ],
            "syncdc_exact_passes": syncdcExact,
            "syncdc_checked": syncdcChecked,
            "cases": casesArr
        ]

        let jsonData = try JSONSerialization.data(withJSONObject: report, options: [.prettyPrinted, .sortedKeys])
        let jsonStr = String(data: jsonData, encoding: .utf8)!

        let att = XCTAttachment(data: jsonData, uniformTypeIdentifier: "public.json")
        att.name = "fp_ios_bench.json"
        att.lifetime = .keepAlways
        add(att)

        // Also print framed JSON chunks to stdout so Firebase Test Lab xcodebuild_output.log captures it directly
        print("FP_IOS_BENCH_JSON_BEGIN")
        for line in jsonStr.components(separatedBy: "\n") {
            print(line)
        }
        print("FP_IOS_BENCH_JSON_END")
    }
}
