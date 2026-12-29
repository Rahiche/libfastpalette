import CFastPalette
import Foundation

/// Perceptual clustering color space.
public enum PaletteColorSpace: Sendable {
    /// Cui et al. (2002) DIN99d inside a 64 KiB L1 lattice (recommended: -0.57 dE00 vs Oklab at K=8).
    case din99d
    /// Ottosson (2020) Oklab inside a 64 KiB L1 lattice.
    case oklab
    /// 5-bit Wu + Oklab Jancey (842 KiB L2 lattice).
    case wu5Bit
}

/// Extracted palette swatch.
public struct PaletteColor: Sendable, Equatable {
    public let argb: UInt32
    public let population: UInt32
    public let L: Float
    public let a: Float
    public let b: Float
    public let chroma: Float

    public var red: UInt8 { UInt8((argb >> 16) & 0xFF) }
    public var green: UInt8 { UInt8((argb >> 8) & 0xFF) }
    public var blue: UInt8 { UInt8(argb & 0xFF) }

    public var hex: String {
        String(format: "#%02X%02X%02X", red, green, blue)
    }
}

/// Decoded image metadata.
public struct PaletteResult: Sendable {
    public let colors: [PaletteColor]
    public let width: UInt32
    public let height: UInt32
    public let sampledPixels: UInt32
    public let format: UInt8
    public let isGrayscale: Bool
    public let isExact: Bool
}

public enum FastPaletteError: Error, Equatable {
    case invalidArguments
    case unsupportedFormat
    case corruptData
    case allocationFailed
    case noPixels
    case unknown(Int32)

    init(code: Int32) {
        switch code {
        case FP_ERR_INVALID_ARGS: self = .invalidArguments
        case FP_ERR_UNSUPPORTED_FMT: self = .unsupportedFormat
        case FP_ERR_CORRUPT_DATA: self = .corruptData
        case FP_ERR_ALLOC: self = .allocationFailed
        case FP_ERR_NO_PIXELS: self = .noPixels
        default: self = .unknown(code)
        }
    }
}

/// High-performance compressed-domain color extraction (C99 core, zero dependencies).
public enum FastPalette {
    public static var version: String {
        String(cString: fp_version())
    }

    private static func buildFlags(
        space: PaletteColorSpace,
        parallelJpeg: Bool,
        sparseAc: Bool,
        ignoreTransparent: Bool
    ) -> UInt32 {
        var flags: UInt32 = 0
        switch space {
        case .din99d: flags |= UInt32(FP_FLAG_L1_PCA | FP_FLAG_DIN99D)
        case .oklab: flags |= UInt32(FP_FLAG_L1_PCA)
        case .wu5Bit: break
        }
        if parallelJpeg { flags |= UInt32(FP_FLAG_PARALLEL_JPEG) }
        if sparseAc { flags |= UInt32(FP_FLAG_SPARSE_AC) }
        if ignoreTransparent { flags |= UInt32(FP_FLAG_IGNORE_TRANSPARENT) }
        return flags
    }

    /// Extract palette directly from encoded JPEG, PNG, GIF, or BMP bytes (zero framebuffer decode).
    public static func extract(
        encoded data: Data,
        maxColors: Int = 16,
        space: PaletteColorSpace = .din99d,
        parallelJpeg: Bool = false,
        sparseAc: Bool = false,
        refineProgressiveDc: Bool = false,
        densePng: Bool = false,
        ignoreTransparent: Bool = true
    ) throws -> PaletteResult {
        let clampedK = max(1, min(Int(FP_MAX_COLORS), maxColors))
        var flags = buildFlags(
            space: space,
            parallelJpeg: parallelJpeg,
            sparseAc: sparseAc,
            ignoreTransparent: ignoreTransparent
        )
        if refineProgressiveDc { flags |= UInt32(FP_FLAG_REFINE_PROGRESSIVE_DC) }
        if densePng { flags |= UInt32(FP_FLAG_DENSE_PNG) }
        var rawColors = [FpColor](repeating: FpColor(), count: clampedK)
        var count: UInt32 = 0
        var info = FpImageInfo()

        let rc: Int32 = data.withUnsafeBytes { buf in
            guard let ptr = buf.baseAddress?.assumingMemoryBound(to: UInt8.self) else {
                return FP_ERR_INVALID_ARGS
            }
            return fp_quantize_encoded(
                ptr, buf.count, UInt32(clampedK), flags, &rawColors, &count, &info
            )
        }
        guard rc == FP_OK else { throw FastPaletteError(code: rc) }

        let colors = rawColors.prefix(Int(count)).map {
            PaletteColor(argb: $0.argb, population: $0.population, L: $0.L, a: $0.a, b: $0.b, chroma: $0.chroma)
        }
        return PaletteResult(
            colors: colors,
            width: info.width,
            height: info.height,
            sampledPixels: info.sampled_pixels,
            format: info.format,
            isGrayscale: info.is_grayscale != 0,
            isExact: info.is_exact != 0
        )
    }

    /// Extract palette from raw RGBA8888 pixels.
    public static func extract(
        rgba data: Data,
        width: Int,
        height: Int,
        maxColors: Int = 16,
        space: PaletteColorSpace = .din99d,
        ignoreTransparent: Bool = true
    ) throws -> PaletteResult {
        let clampedK = max(1, min(Int(FP_MAX_COLORS), maxColors))
        let flags = buildFlags(
            space: space,
            parallelJpeg: false,
            sparseAc: false,
            ignoreTransparent: ignoreTransparent
        )
        var rawColors = [FpColor](repeating: FpColor(), count: clampedK)
        var count: UInt32 = 0
        var info = FpImageInfo()

        let rc: Int32 = data.withUnsafeBytes { buf in
            guard let ptr = buf.baseAddress?.assumingMemoryBound(to: UInt8.self) else {
                return FP_ERR_INVALID_ARGS
            }
            return fp_quantize_rgba(
                ptr, buf.count, UInt32(width), UInt32(height), UInt32(clampedK), flags, &rawColors, &count, &info
            )
        }
        guard rc == FP_OK else { throw FastPaletteError(code: rc) }

        let colors = rawColors.prefix(Int(count)).map {
            PaletteColor(argb: $0.argb, population: $0.population, L: $0.L, a: $0.a, b: $0.b, chroma: $0.chroma)
        }
        return PaletteResult(
            colors: colors,
            width: info.width,
            height: info.height,
            sampledPixels: info.sampled_pixels,
            format: info.format,
            isGrayscale: info.is_grayscale != 0,
            isExact: info.is_exact != 0
        )
    }

    /// Optionally shut down the idle-safe SyncDC-JPEG worker pool before exit.
    public static func shutdownPool() {
        fp_jpeg_pool_shutdown()
    }
}

/// Real-time 120 Hz planar NV12 -> 32-zone Oklab extractor for tvOS / macOS ambient TV lighting.
public final class AmbiL1Extractor {
    public enum ColorMatrix {
        case bt601
        case bt709
    }

    public enum Mode {
        /// 128 KiB direct 16x32x32 LUT (~127 us at 1080p, 1.45 dE00).
        case fast128K
        /// 38.4 KiB pure-int trilinear LUT (~378 us at 1080p, 0.44 dE00).
        case trilinear38K
    }

    public struct Zone: Sendable, Equatable {
        public let argb: UInt32
        public let L: Float
        public let a: Float
        public let b: Float
    }

    private let handle: OpaquePointer

    public init(matrix: ColorMatrix = .bt709, mode: Mode = .fast128K) throws {
        let cs: UInt32 = (matrix == .bt709) ? UInt32(FP_AMBI_BT709) : UInt32(FP_AMBI_BT601)
        let md: UInt32 = (mode == .trilinear38K) ? UInt32(FP_AMBI_MODE_TRILINEAR_38K) : UInt32(FP_AMBI_MODE_FAST_128K)
        guard let h = fp_ambil1_create(cs, md) else {
            throw FastPaletteError.allocationFailed
        }
        self.handle = h
    }

    deinit {
        fp_ambil1_destroy(handle)
    }

    public func extractNV12(
        _ nv12: Data,
        width: Int,
        height: Int,
        stride: Int = 4
    ) throws -> [Zone] {
        var raw = [FpAmbiZone](repeating: FpAmbiZone(), count: Int(FP_AMBI_ZONES))
        let rc: Int32 = nv12.withUnsafeBytes { buf in
            guard let ptr = buf.baseAddress?.assumingMemoryBound(to: UInt8.self) else {
                return FP_ERR_INVALID_ARGS
            }
            return fp_ambil1_extract_nv12(
                handle, ptr, buf.count, UInt32(width), UInt32(height), UInt32(stride), &raw
            )
        }
        guard rc == FP_OK else { throw FastPaletteError(code: rc) }
        return raw.map { Zone(argb: $0.argb, L: $0.L, a: $0.a, b: $0.b) }
    }
}
