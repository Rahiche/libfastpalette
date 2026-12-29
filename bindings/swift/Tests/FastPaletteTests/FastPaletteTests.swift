import Foundation
import XCTest
@testable import FastPalette

final class FastPaletteTests: XCTestCase {
    func testVersionAndRawExact() throws {
        XCTAssertEqual(FastPalette.version, "0.2.1")
        var rgba = Data(count: 16 * 16 * 4)
        for i in 0..<256 {
            let base = i * 4
            if i % 2 == 0 {
                rgba[base] = 230; rgba[base + 1] = 57; rgba[base + 2] = 70; rgba[base + 3] = 255
            } else {
                rgba[base] = 29; rgba[base + 1] = 53; rgba[base + 2] = 87; rgba[base + 3] = 255
            }
        }
        let res = try FastPalette.extract(rgba: rgba, width: 16, height: 16, maxColors: 8, space: .din99d)
        XCTAssertEqual(res.colors.count, 2)
        XCTAssertTrue(res.isExact)
        XCTAssertEqual(res.colors[0].population, 128)
    }

    func testEncodedJpegSyncDcBitExact() throws {
        let root = URL(fileURLWithPath: #filePath)
            .deletingLastPathComponent()
            .deletingLastPathComponent()
            .deletingLastPathComponent()
            .deletingLastPathComponent()
            .deletingLastPathComponent()
        let jpgUrl = root.appendingPathComponent("tests/fixtures/sample_nonrst.jpg")
        let data = try Data(contentsOf: jpgUrl)

        let seq = try FastPalette.extract(encoded: data, maxColors: 16, space: .din99d, parallelJpeg: false)
        let par = try FastPalette.extract(encoded: data, maxColors: 16, space: .din99d, parallelJpeg: true)
        XCTAssertEqual(seq.colors, par.colors)
        XCTAssertTrue(par.format == 7 || par.format == 1) // Low-core hosts use sequential DC.
        let al1 = try Data(contentsOf: root.appendingPathComponent("tests/fixtures/sample_prog_al1.jpg"))
        let al2 = try Data(contentsOf: root.appendingPathComponent("tests/fixtures/sample_prog_al2.jpg"))
        let refined = try FastPalette.extract(encoded: al1, refineProgressiveDc: true)
        let grid = try FastPalette.extract(encoded: al2)
        XCTAssertEqual(refined.colors, grid.colors)
        let png = try Data(contentsOf: root.appendingPathComponent("tests/fixtures/grid_rgba.png"))
        XCTAssertEqual(try FastPalette.extract(encoded: png).sampledPixels, 1024 * 512 / 4)
        XCTAssertEqual(try FastPalette.extract(encoded: png, densePng: true).sampledPixels, 1024 * 512)
        FastPalette.shutdownPool()
    }

    func testAmbiL1NV12() throws {
        let w = 320, h = 180
        var nv12 = Data(count: w * h * 3 / 2)
        nv12.withUnsafeMutableBytes { raw in
            let ptr = raw.baseAddress!.assumingMemoryBound(to: UInt8.self)
            memset(ptr, 82, w * h / 2)
            memset(ptr + w * h / 2, 41, w * h / 2)
            let uv = ptr + w * h
            for y in 0..<(h / 2) {
                let u: UInt8 = (y < h / 4) ? 90 : 240
                let v: UInt8 = (y < h / 4) ? 240 : 110
                for x in stride(from: 0, to: w, by: 2) {
                    uv[y * w + x] = u
                    uv[y * w + x + 1] = v
                }
            }
        }
        let ext = try AmbiL1Extractor(matrix: .bt601, mode: .fast128K)
        let zones = try ext.extractNV12(nv12, width: w, height: h, stride: 2)
        XCTAssertEqual(zones.count, 32)
        XCTAssertGreaterThan((zones[0].argb >> 16) & 0xFF, 180)
        XCTAssertGreaterThan(zones[10].argb & 0xFF, 180)
    }
}
