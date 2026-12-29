#!/usr/bin/env python3
"""
libfastpalette — Native C99 TV Halo & Palette Studio Server
Zero external Python dependencies: uses stdlib http.server + libfastpalette C99 ctypes binding.
Run from repo root:
    make && python3 demos/tv_halo_studio/server.py
"""

from __future__ import annotations

import http.server
import json
import os
import socketserver
import sys
import time
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
DOCS_DIR = REPO_ROOT / "docs"
sys.path.insert(0, str(REPO_ROOT / "bindings" / "python"))

import fastpalette as fp  # noqa: E402


class StudioHandler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(DOCS_DIR), **kwargs)

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_GET(self):
        if self.path == "/api/health":
            payload = json.dumps({"ok": True, "backend": "native_c99", "version": fp.version()}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
            return
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith("/api/extract"):
            length = int(self.headers.get("Content-Length", "0"))
            if length <= 0 or length > 50 * 1024 * 1024:
                self.send_error(400, "Invalid payload size")
                return
            raw = self.rfile.read(length)
            t0 = time.perf_counter()
            r_din = fp.extract_encoded(raw, 16, space="din99d", parallel_jpeg=True)
            t_din = (time.perf_counter() - t0) * 1000.0

            t1 = time.perf_counter()
            r_ok = fp.extract_encoded(raw, 16, space="oklab", parallel_jpeg=True)
            t_ok = (time.perf_counter() - t1) * 1000.0

            t2 = time.perf_counter()
            r_wu = fp.extract_encoded(raw, 16, space="wu5bit", parallel_jpeg=False)
            t_wu = (time.perf_counter() - t2) * 1000.0

            def ser(res, ms):
                return {
                    "ms": round(ms, 3),
                    "width": res.width,
                    "height": res.height,
                    "sampled_pixels": res.sampled_pixels,
                    "format": res.format,
                    "colors": [
                        {"hex": c.hex, "rgb": list(c.rgb), "population": c.population, "chroma": round(c.chroma, 4)}
                        for c in res.colors
                    ],
                }

            payload = json.dumps({
                "backend": "native_c99",
                "version": fp.version(),
                "din99d": ser(r_din, t_din),
                "oklab": ser(r_ok, t_ok),
                "wu5bit": ser(r_wu, t_wu),
            }).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
            return
        self.send_error(404, "Not found")


def main() -> None:
    port = int(os.environ.get("PORT", "8765"))
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", port), StudioHandler) as httpd:
        print(f"libfastpalette v{fp.version()} Native C99 TV Halo Studio -> http://127.0.0.1:{port}/")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass
        finally:
            fp.shutdown_pool()


if __name__ == "__main__":
    main()
