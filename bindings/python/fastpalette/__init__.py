"""Zero-dependency Python ctypes bindings for libfastpalette."""

from __future__ import annotations

import ctypes
import os
import platform
from dataclasses import dataclass
from pathlib import Path
from typing import List, Optional

FP_OK = 0
FP_FLAG_IGNORE_TRANSPARENT = 1 << 0
FP_FLAG_FORCE_FULL_DECODE = 1 << 1
FP_FLAG_WU_ONLY = 1 << 2
FP_FLAG_USE_LLOYD = 1 << 3
FP_FLAG_L1_PCA = 1 << 4
FP_FLAG_DIN99D = 1 << 5
FP_FLAG_PARALLEL_JPEG = 1 << 6
FP_FLAG_SPARSE_AC = 1 << 7
FP_FLAG_REFINE_PROGRESSIVE_DC = 1 << 8
FP_FLAG_DENSE_PNG = 1 << 9
FP_FLAG_DEFAULT_FAST = FP_FLAG_L1_PCA | FP_FLAG_DIN99D

FP_AMBI_ZONES = 32
FP_AMBI_BT601 = 0
FP_AMBI_BT709 = 1
FP_AMBI_MODE_FAST_128K = 0
FP_AMBI_MODE_TRILINEAR_38K = 1


class _FpColor(ctypes.Structure):
    _fields_ = [
        ("argb", ctypes.c_uint32),
        ("population", ctypes.c_uint32),
        ("L", ctypes.c_float),
        ("a", ctypes.c_float),
        ("b", ctypes.c_float),
        ("chroma", ctypes.c_float),
    ]


class _FpImageInfo(ctypes.Structure):
    _fields_ = [
        ("width", ctypes.c_uint32),
        ("height", ctypes.c_uint32),
        ("sampled_pixels", ctypes.c_uint32),
        ("unique_bins", ctypes.c_uint32),
        ("format", ctypes.c_uint8),
        ("is_grayscale", ctypes.c_uint8),
        ("is_exact", ctypes.c_uint8),
        ("iterations", ctypes.c_uint8),
    ]


class _FpAmbiCrop(ctypes.Structure):
    _fields_ = [
        ("top", ctypes.c_uint32),
        ("bottom", ctypes.c_uint32),
        ("left", ctypes.c_uint32),
        ("right", ctypes.c_uint32),
    ]


class _FpAmbiZone(ctypes.Structure):
    _fields_ = [
        ("argb", ctypes.c_uint32),
        ("L", ctypes.c_float),
        ("a", ctypes.c_float),
        ("b", ctypes.c_float),
    ]


@dataclass(frozen=True)
class PaletteColor:
    argb: int
    population: int
    L: float
    a: float
    b: float
    chroma: float

    @property
    def rgb(self) -> tuple[int, int, int]:
        return ((self.argb >> 16) & 0xFF, (self.argb >> 8) & 0xFF, self.argb & 0xFF)

    @property
    def hex(self) -> str:
        r, g, b = self.rgb
        return f"#{r:02X}{g:02X}{b:02X}"


@dataclass(frozen=True)
class PaletteResult:
    colors: List[PaletteColor]
    width: int
    height: int
    sampled_pixels: int
    format: int
    is_grayscale: bool
    is_exact: bool


@dataclass(frozen=True)
class AmbiZone:
    argb: int
    L: float
    a: float
    b: float


def _find_library(lib_path: Optional[str] = None) -> ctypes.CDLL:
    if lib_path:
        return ctypes.CDLL(lib_path)
    env_path = os.environ.get("LIBFASTPALETTE_PATH")
    if env_path:
        return ctypes.CDLL(env_path)

    sys_name = platform.system()
    fname = (
        "libfastpalette.dylib"
        if sys_name == "Darwin"
        else ("fastpalette.dll" if sys_name == "Windows" else "libfastpalette.so")
    )
    repo_root = Path(__file__).resolve().parents[3]
    candidates = [
        repo_root / "build" / fname,
        Path(__file__).resolve().parent / fname,
        Path(fname),
    ]
    for cand in candidates:
        if cand.exists():
            return ctypes.CDLL(str(cand))
    return ctypes.CDLL(fname)


_LIB: Optional[ctypes.CDLL] = None


def _lib() -> ctypes.CDLL:
    global _LIB
    if _LIB is None:
        lib = _find_library()
        lib.fp_version.restype = ctypes.c_char_p
        lib.fp_quantize_encoded.argtypes = [
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.POINTER(_FpColor),
            ctypes.POINTER(ctypes.c_uint32),
            ctypes.POINTER(_FpImageInfo),
        ]
        lib.fp_quantize_encoded.restype = ctypes.c_int32
        lib.fp_quantize_rgba.argtypes = [
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.POINTER(_FpColor),
            ctypes.POINTER(ctypes.c_uint32),
            ctypes.POINTER(_FpImageInfo),
        ]
        lib.fp_quantize_rgba.restype = ctypes.c_int32
        lib.fp_jpeg_pool_shutdown.argtypes = []
        lib.fp_jpeg_pool_shutdown.restype = None
        lib.fp_ambil1_create.argtypes = [ctypes.c_uint32, ctypes.c_uint32]
        lib.fp_ambil1_create.restype = ctypes.c_void_p
        lib.fp_ambil1_destroy.argtypes = [ctypes.c_void_p]
        lib.fp_ambil1_destroy.restype = None
        lib.fp_ambil1_detect_crop_nv12.argtypes = [
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.POINTER(_FpAmbiCrop),
        ]
        lib.fp_ambil1_detect_crop_nv12.restype = ctypes.c_int32
        lib.fp_ambil1_extract_nv12_crop.argtypes = [
            ctypes.c_void_p,
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.POINTER(_FpAmbiCrop),
            ctypes.POINTER(_FpAmbiZone),
        ]
        lib.fp_ambil1_extract_nv12_crop.restype = ctypes.c_int32
        lib.fp_ambil1_extract_nv12.argtypes = [
            ctypes.c_void_p,
            ctypes.c_char_p,
            ctypes.c_size_t,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.c_uint32,
            ctypes.POINTER(_FpAmbiZone),
        ]
        lib.fp_ambil1_extract_nv12.restype = ctypes.c_int32
        _LIB = lib
    return _LIB


def version() -> str:
    return _lib().fp_version().decode("ascii")


def _flags(space: str, parallel_jpeg: bool, sparse_ac: bool, ignore_transparent: bool) -> int:
    f = 0
    if space == "din99d":
        f |= FP_FLAG_L1_PCA | FP_FLAG_DIN99D
    elif space == "oklab":
        f |= FP_FLAG_L1_PCA
    elif space != "wu5bit":
        raise ValueError(f"Unknown color space: {space!r}")
    if parallel_jpeg:
        f |= FP_FLAG_PARALLEL_JPEG
    if sparse_ac:
        f |= FP_FLAG_SPARSE_AC
    if ignore_transparent:
        f |= FP_FLAG_IGNORE_TRANSPARENT
    return f


def extract_encoded(
    data: bytes,
    max_colors: int = 16,
    *,
    space: str = "din99d",
    parallel_jpeg: bool = False,
    sparse_ac: bool = False,
    refine_progressive_dc: bool = False,
    dense_png: bool = False,
    ignore_transparent: bool = True,
) -> PaletteResult:
    """Extract a perceptual palette directly from JPEG, PNG, GIF, or BMP bytes."""
    k = max(1, min(256, int(max_colors)))
    buf = (_FpColor * k)()
    out_cnt = ctypes.c_uint32(0)
    info = _FpImageInfo()
    flags = _flags(space, parallel_jpeg, sparse_ac, ignore_transparent)
    if refine_progressive_dc:
        flags |= FP_FLAG_REFINE_PROGRESSIVE_DC
    if dense_png:
        flags |= FP_FLAG_DENSE_PNG
    rc = _lib().fp_quantize_encoded(data, len(data), k, flags, buf, ctypes.byref(out_cnt), ctypes.byref(info))
    if rc != FP_OK:
        raise RuntimeError(f"fp_quantize_encoded failed with code {rc}")
    colors = [
        PaletteColor(buf[i].argb, buf[i].population, buf[i].L, buf[i].a, buf[i].b, buf[i].chroma)
        for i in range(out_cnt.value)
    ]
    return PaletteResult(
        colors=colors,
        width=info.width,
        height=info.height,
        sampled_pixels=info.sampled_pixels,
        format=info.format,
        is_grayscale=bool(info.is_grayscale),
        is_exact=bool(info.is_exact),
    )


def extract_rgba(
    rgba: bytes,
    width: int,
    height: int,
    max_colors: int = 16,
    *,
    space: str = "din99d",
    ignore_transparent: bool = True,
) -> PaletteResult:
    """Extract a perceptual palette from raw RGBA8888 pixels."""
    k = max(1, min(256, int(max_colors)))
    buf = (_FpColor * k)()
    out_cnt = ctypes.c_uint32(0)
    info = _FpImageInfo()
    flags = _flags(space, False, False, ignore_transparent)
    rc = _lib().fp_quantize_rgba(
        rgba, len(rgba), width, height, k, flags, buf, ctypes.byref(out_cnt), ctypes.byref(info)
    )
    if rc != FP_OK:
        raise RuntimeError(f"fp_quantize_rgba failed with code {rc}")
    colors = [
        PaletteColor(buf[i].argb, buf[i].population, buf[i].L, buf[i].a, buf[i].b, buf[i].chroma)
        for i in range(out_cnt.value)
    ]
    return PaletteResult(
        colors=colors,
        width=info.width,
        height=info.height,
        sampled_pixels=info.sampled_pixels,
        format=info.format,
        is_grayscale=bool(info.is_grayscale),
        is_exact=bool(info.is_exact),
    )


def shutdown_pool() -> None:
    _lib().fp_jpeg_pool_shutdown()


class AmbiL1:
    """120 Hz planar NV12 -> 32-zone Oklab ambient lighting extractor."""

    def __init__(self, colorspace: int = FP_AMBI_BT709, mode: int = FP_AMBI_MODE_FAST_128K) -> None:
        self._ctx = _lib().fp_ambil1_create(colorspace, mode)
        if not self._ctx:
            raise MemoryError("Failed to allocate AmbiL1 context")

    def close(self) -> None:
        if self._ctx:
            _lib().fp_ambil1_destroy(self._ctx)
            self._ctx = None

    def __enter__(self) -> "AmbiL1":
        return self

    def __exit__(self, *args: object) -> None:
        self.close()

    def __del__(self) -> None:
        self.close()

    def detect_crop_nv12(self, nv12: bytes, width: int, height: int) -> tuple[int, int, int, int]:
        crop = _FpAmbiCrop()
        rc = _lib().fp_ambil1_detect_crop_nv12(nv12, len(nv12), width, height, ctypes.byref(crop))
        if rc != FP_OK:
            raise RuntimeError(f"fp_ambil1_detect_crop_nv12 failed with code {rc}")
        return (crop.top, crop.bottom, crop.left, crop.right)

    def extract_nv12(
        self,
        nv12: bytes,
        width: int,
        height: int,
        stride: int = 4,
        auto_crop: bool = False,
    ) -> List[AmbiZone]:
        zones = (_FpAmbiZone * FP_AMBI_ZONES)()
        if auto_crop:
            crop = _FpAmbiCrop()
            rc = _lib().fp_ambil1_detect_crop_nv12(nv12, len(nv12), width, height, ctypes.byref(crop))
            if rc != FP_OK:
                raise RuntimeError(f"fp_ambil1_detect_crop_nv12 failed with code {rc}")
            rc = _lib().fp_ambil1_extract_nv12_crop(
                self._ctx, nv12, len(nv12), width, height, stride, ctypes.byref(crop), zones
            )
        else:
            rc = _lib().fp_ambil1_extract_nv12(self._ctx, nv12, len(nv12), width, height, stride, zones)
        if rc != FP_OK:
            raise RuntimeError(f"fp_ambil1_extract_nv12 failed with code {rc}")
        return [AmbiZone(zones[i].argb, zones[i].L, zones[i].a, zones[i].b) for i in range(FP_AMBI_ZONES)]
