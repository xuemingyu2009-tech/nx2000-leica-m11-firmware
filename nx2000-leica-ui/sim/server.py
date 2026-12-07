#!/usr/bin/env python3
"""Local HTTP server for the Samsung NX2000 + Leica M11-P Interactive Simulator.
Executes the REAL C code (src/leica_m11.c) via sim/libm11_sim.dylib for pixel-exact rendering.
"""

from __future__ import annotations

import ctypes
import os
import threading
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

SIM_DIR = Path(__file__).resolve().parent
DYLIB_PATH = SIM_DIR / "libm11_sim.dylib"
HTML_PATH = SIM_DIR / "index.html"
SCENE_PATH = SIM_DIR / "scene.jpg"

LW, LH = 800, 480
FRAME_BYTES = LW * LH * 4

lib = ctypes.CDLL(str(DYLIB_PATH))
lib.sim_init.argtypes = []
lib.sim_init.restype = None
lib.sim_touch.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int]
lib.sim_touch.restype = None
lib.sim_key.argtypes = [ctypes.c_int]
lib.sim_key.restype = None
lib.sim_dial.argtypes = [ctypes.c_int]
lib.sim_dial.restype = None
lib.sim_render_rgba.argtypes = [ctypes.POINTER(ctypes.c_uint8)]
lib.sim_render_rgba.restype = None
lib.sim_get_state_json.argtypes = [ctypes.c_char_p, ctypes.c_int]
lib.sim_get_state_json.restype = ctypes.c_int
lib.sim_stamp_jpeg.argtypes = [ctypes.POINTER(ctypes.c_uint8), ctypes.c_int, ctypes.c_int]
lib.sim_stamp_jpeg.restype = ctypes.c_int


def build_base_nx2000_jpeg() -> bytes:
    """Wrap sim/scene.jpg with a minimal NX2000-like EXIF APP1 block (FNumber=0, FocalLength=0) for real C EXIF testing."""
    import struct
    raw = SCENE_PATH.read_bytes()
    if not raw.startswith(b"\xff\xd8"):
        return raw
    # Minimal little-endian TIFF with IFD0 (Make, Model, ExifIFDPointer) + ExifIFD (FNumber=0/10, FocalLength=0/10, Focal35=0)
    make = b"SAMSUNG\x00"
    model = b"NX2000\x00\x00"
    # Offsets from TIFF start:
    # 0..7: II*\0 + ifd0_off=8
    # 8..49: IFD0 (3 entries: 2 + 36 + 4 = 42 bytes -> ends at 50)
    # 50..57: make (8B), 58..65: model (8B)
    # 66..107: ExifIFD (3 entries: 2 + 36 + 4 = 42 bytes -> ends at 108)
    # 108..115: FNumber rational (0/10), 116..123: FocalLength rational (0/10)
    tiff = bytearray()
    tiff += b"II" + struct.pack("<HI", 42, 8)
    tiff += struct.pack("<H", 3)
    tiff += struct.pack("<HHII", 0x010F, 2, len(make), 50)
    tiff += struct.pack("<HHII", 0x0110, 2, len(model), 58)
    tiff += struct.pack("<HHII", 0x8769, 4, 1, 66)
    tiff += struct.pack("<I", 0)
    tiff += make + model
    tiff += struct.pack("<H", 3)
    tiff += struct.pack("<HHII", 0x829D, 5, 1, 108)
    tiff += struct.pack("<HHII", 0x920A, 5, 1, 116)
    tiff += struct.pack("<HHII", 0xA405, 3, 1, 0)
    tiff += struct.pack("<I", 0)
    tiff += struct.pack("<II", 0, 10)
    tiff += struct.pack("<II", 0, 10)
    app1_payload = b"Exif\x00\x00" + bytes(tiff)
    app1 = b"\xff\xe1" + struct.pack(">H", len(app1_payload) + 2) + app1_payload
    return b"\xff\xd8" + app1 + raw[2:]


BASE_EXIF_JPEG = build_base_nx2000_jpeg()

lock = threading.Lock()
frame_buf = (ctypes.c_uint8 * FRAME_BYTES)()
state_buf = ctypes.create_string_buffer(2048)

lib.sim_init()


def render_packet() -> tuple[bytes, str]:
    lib.sim_render_rgba(frame_buf)
    lib.sim_get_state_json(state_buf, len(state_buf))
    return bytes(frame_buf), state_buf.value.decode("utf-8", errors="replace")


class SimHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args) -> None:
        return

    def _send_frame(self, raw: bytes, state_json: str) -> None:
        safe_state = state_json.encode("ascii", "replace").decode("ascii")
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("X-Sim-State", safe_state)
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def do_GET(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        if parsed.path in ("/", "/index.html"):
            data = HTML_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)
        elif parsed.path == "/scene.jpg":
            data = SCENE_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        elif parsed.path == "/api/frame":
            with lock:
                raw, st = render_packet()
            self._send_frame(raw, st)
        elif parsed.path == "/api/sample.jpg":
            with lock:
                cap = len(BASE_EXIF_JPEG) + 4096
                buf = (ctypes.c_uint8 * cap)()
                ctypes.memmove(buf, BASE_EXIF_JPEG, len(BASE_EXIF_JPEG))
                new_len = lib.sim_stamp_jpeg(buf, len(BASE_EXIF_JPEG), cap)
                jpg = bytes(buf[:new_len])
            self.send_response(200)
            self.send_header("Content-Type", "image/jpeg")
            self.send_header("Content-Disposition", 'attachment; filename="NX2000_M11_EXIF.jpg"')
            self.send_header("Content-Length", str(len(jpg)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(jpg)
        else:
            self.send_error(404)

    def do_POST(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)
        with lock:
            if parsed.path == "/api/touch":
                t = int(qs.get("t", ["4"])[0])
                x = int(qs.get("x", ["0"])[0])
                y = int(qs.get("y", ["0"])[0])
                lib.sim_touch(t, x, y)
            elif parsed.path == "/api/key":
                k = int(qs.get("k", ["0"])[0])
                lib.sim_key(k)
            elif parsed.path == "/api/dial":
                p = int(qs.get("p", ["0"])[0])
                lib.sim_dial(p)
            elif parsed.path == "/api/reset":
                lib.sim_init()
            else:
                self.send_error(404)
                return
            raw, st = render_packet()
        self._send_frame(raw, st)


def main() -> None:
    port = int(os.environ.get("SIM_PORT", "8765"))
    srv = ThreadingHTTPServer(("127.0.0.1", port), SimHandler)
    print(f"NX2000 Leica M11-P Simulator running at http://127.0.0.1:{port}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
