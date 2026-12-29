"""Generate the four-color PNG sampling fixtures using only Python 3."""
from pathlib import Path
import struct
import zlib


def chunk(kind, data):
    return (struct.pack(">I", len(data)) + kind + data
            + struct.pack(">I", zlib.crc32(kind + data)))


def generate(name, width, height, indexed=False):
    colors = bytes.fromhex("ff0000ff 00ff00ff 0000ffff ffff00ff")
    pixels = bytes(range(4)) if indexed else colors
    pair = len(pixels) // 2
    rows = b"".join(b"\0" + pixels[i:i+pair] * (width // 2) for i in (0, pair))
    header = struct.pack(">IIBBBBB", width, height, 8, 3 if indexed else 6, 0, 0, 0)
    image = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
    if indexed:
        image += chunk(b"PLTE", bytes.fromhex("ff0000 00ff00 0000ff ffff00"))
    image += chunk(b"IDAT", zlib.compress(rows * (height // 2), 9)) + chunk(b"IEND", b"")
    Path(__file__).with_name(name).write_bytes(image)


if __name__ == "__main__":
    generate("grid_rgba.png", 1024, 512)
    generate("grid_large.png", 2048, 1152)
    generate("grid_indexed.png", 1024, 512, indexed=True)
