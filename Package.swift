// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "FastPalette",
    platforms: [
        .iOS(.v13),
        .macOS(.v11),
        .tvOS(.v13),
        .watchOS(.v7),
        .visionOS(.v1),
    ],
    products: [
        .library(name: "FastPalette", targets: ["FastPalette"]),
        .library(name: "CFastPalette", targets: ["CFastPalette"]),
    ],
    targets: [
        .target(
            name: "CFastPalette",
            path: ".",
            exclude: [
                "bindings",
                "tests",
                "benchmarks",
                "paper",
                "build",
                "Makefile",
                "CMakeLists.txt",
                "README.md",
                "LICENSE",
                ".github",
            ],
            sources: [
                "src/fast_palette.c",
                "src/fp_quantize.c",
                "src/fp_oklab_pca.c",
                "src/fp_jpeg.c",
                "src/fp_syncdc.c",
                "src/fp_png.c",
                "src/fp_extra_formats.c",
                "src/fp_ambil1.c",
            ],
            publicHeadersPath: "include",
            cSettings: [
                .headerSearchPath("src"),
                .define("_POSIX_C_SOURCE", to: "200112L"),
            ]
        ),
        .target(
            name: "FastPalette",
            dependencies: ["CFastPalette"],
            path: "bindings/swift/Sources/FastPalette"
        ),
        .testTarget(
            name: "FastPaletteTests",
            dependencies: ["FastPalette"],
            path: "bindings/swift/Tests/FastPaletteTests"
        ),
    ]
)
