#!/usr/bin/env python3
"""Generate verified ISO/IEC 18004 QR code bitmasks (via macOS CoreImage CIQRCodeGenerator + CIDetector)
and embedded Leica FOTOS mobile web app into src/leica_fotos_assets.h."""

import os
import re
import subprocess
import tempfile
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HTML_PATH = os.path.join(ROOT, "tools", "fotos_webapp.html")
OUT_H = os.path.join(ROOT, "src", "leica_fotos_assets.h")

WIFI_STR = "WIFI:T:WPA;S:NX2000-ESP32;P:NxEsp32-783264;;"
URL_STR  = "http://192.168.0.1"

SWIFT_QR = r'''
import Foundation
import CoreImage
import AppKit

let args = CommandLine.arguments
let text = args[1]
let outPath = args[2]

let filter = CIFilter(name: "CIQRCodeGenerator")!
filter.setValue(text.data(using: .utf8)!, forKey: "inputMessage")
filter.setValue("M", forKey: "inputCorrectionLevel")
let img = filter.outputImage!
let ctx = CIContext()
let cg = ctx.createCGImage(img, from: img.extent)!
let rep = NSBitmapImageRep(cgImage: cg)
let png = rep.representation(using: .png, properties: [:])!
try! png.write(to: URL(fileURLWithPath: outPath))

// Scale up 8x with 4-module white border and verify with Apple's CIDetectorTypeQRCode
let w = cg.width, h = cg.height
let scale = 8, pad = 32
let bw = w * scale + pad * 2, bh = h * scale + pad * 2
let cs = CGColorSpaceCreateDeviceRGB()
let bm = CGContext(data: nil, width: bw, height: bh, bitsPerComponent: 8, bytesPerRow: 0, space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
bm.setFillColor(red: 1, green: 1, blue: 1, alpha: 1)
bm.fill(CGRect(x: 0, y: 0, width: bw, height: bh))
bm.interpolationQuality = .none
bm.draw(cg, in: CGRect(x: pad, y: pad, width: w * scale, height: h * scale))
let testCG = bm.makeImage()!
let det = CIDetector(ofType: CIDetectorTypeQRCode, context: ctx, options: [CIDetectorAccuracy: CIDetectorAccuracyHigh])!
let feats = det.features(in: CIImage(cgImage: testCG))
var decoded = ""
for f in feats {
    if let q = f as? CIQRCodeFeature, let s = q.messageString {
        decoded = s
    }
}
if decoded != text {
    fputs("QR VERIFY FAILED: expected=\(text) got=\(decoded)\n", stderr)
    exit(2)
}
print("VERIFIED \(w)x\(h): \(decoded)")
'''

def gen_qr_matrix(text):
    with tempfile.TemporaryDirectory() as td:
        sw = os.path.join(td, "qr.swift")
        png = os.path.join(td, "qr.png")
        with open(sw, "w") as f:
            f.write(SWIFT_QR)
        res = subprocess.run(["swift", sw, text, png], check=True, capture_output=True, text=True)
        print(res.stdout.strip())
        im = Image.open(png).convert("L")
        w, h = im.size
        assert w == h
        px = im.load()
        # Trim any white quiet zone emitted by CIQRCodeGenerator (typically 1px border)
        xs = [x for y in range(h) for x in range(w) if px[x, y] < 128]
        ys = [y for y in range(h) for x in range(w) if px[x, y] < 128]
        x0, x1 = min(xs), max(xs)
        y0, y1 = min(ys), max(ys)
        n = x1 - x0 + 1
        assert n == (y1 - y0 + 1), f"non-square trimmed QR: {x1-x0+1}x{y1-y0+1}"
        rows = []
        for y in range(y0, y1 + 1):
            bits = 0
            for x in range(x0, x1 + 1):
                if px[x, y] < 128:
                    bits |= (1 << (x - x0))
            rows.append(bits)
        return n, rows

def pack_rows(n, rows):
    # Each row fits in uint32_t if n <= 32, or uint64_t / byte-packed; let's use uint32_t array if n <= 32,
    # or exact byte-packed rows ((n+7)//8 bytes per row) so ANY QR size works!
    bpr = (n + 7) // 8
    out = bytearray()
    for bits in rows:
        for b in range(bpr):
            out.append((bits >> (b * 8)) & 0xFF)
    return bpr, bytes(out)

def minify_html(html):
    # Safe light minification preserving JS semantics (never strip inside inline scripts!)
    lines = [ln.strip() for ln in html.splitlines() if ln.strip()]
    return "\n".join(lines).encode("utf-8")

def load_inline_png_uri(path, target_w=None, colors=128):
    import io, base64
    im = Image.open(path).convert("RGBA")
    if target_w and im.width > target_w:
        im = im.resize((target_w, int(round(target_w * im.height / im.width))), Image.LANCZOS)
    q = im.quantize(colors=colors, method=Image.Quantize.FASTOCTREE)
    buf = io.BytesIO()
    q.save(buf, "PNG", optimize=True)
    b64 = base64.b64encode(buf.getvalue()).decode("ascii")
    return "data:image/png;base64," + b64

def fmt_c_bytes(name, data):
    lines = [f"static const uint8_t {name}[{len(data)}] = {{"]
    for i in range(0, len(data), 16):
        chunk = ",".join(f"0x{b:02X}" for b in data[i:i+16])
        lines.append(f"    {chunk},")
    lines.append("};")
    return "\n".join(lines)

def main():
    n_wifi, rows_wifi = gen_qr_matrix(WIFI_STR)
    bpr_wifi, bytes_wifi = pack_rows(n_wifi, rows_wifi)
    n_url, rows_url = gen_qr_matrix(URL_STR)
    bpr_url, bytes_url = pack_rows(n_url, rows_url)

    m11_uri = load_inline_png_uri(os.path.join(ROOT, "tools", "web_assets", "LeicaM11Body.png"), target_w=320, colors=128)
    dot_uri = load_inline_png_uri(os.path.join(ROOT, "tools", "web_assets", "LeicaRedLogo.png"), target_w=128, colors=64)

    with open(HTML_PATH, "r", encoding="utf-8") as f:
        html_raw = f.read()
    html_resolved = html_raw.replace("{{M11_IMG}}", m11_uri).replace("{{DOT_IMG}}", dot_uri)

    # Also write standalone single-file real-connecting web app under web-fotos/index.html
    web_dir = os.path.join(ROOT, "web-fotos")
    os.makedirs(web_dir, exist_ok=True)
    web_out = os.path.join(web_dir, "index.html")
    with open(web_out, "w", encoding="utf-8") as f:
        f.write(html_resolved)
    print(f"Wrote standalone Web App: {web_out} ({len(html_resolved.encode('utf-8'))}B)")

    html_bytes = minify_html(html_resolved)

    out = [
        "/* Auto-generated by tools/gen_fotos_assets.py — Apple CoreImage verified QR codes + Leica FOTOS SPA */",
        "#ifndef LEICA_FOTOS_ASSETS_H",
        "#define LEICA_FOTOS_ASSETS_H",
        "",
        f"#define FOTOS_QR_WIFI_N   {n_wifi}",
        f"#define FOTOS_QR_WIFI_BPR {bpr_wifi}",
        fmt_c_bytes("FOTOS_QR_WIFI_BITS", bytes_wifi),
        "",
        f"#define FOTOS_QR_URL_N    {n_url}",
        f"#define FOTOS_QR_URL_BPR  {bpr_url}",
        fmt_c_bytes("FOTOS_QR_URL_BITS", bytes_url),
        "",
        "#ifndef FOTOS_UI_ONLY",
        f"#define FOTOS_HTML_LEN {len(html_bytes)}u",
        fmt_c_bytes("FOTOS_HTML_DATA", html_bytes),
        "#endif",
        "",
        "#endif",
        "",
    ]
    with open(OUT_H, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print(f"Wrote {OUT_H}: QR_WIFI={n_wifi}x{n_wifi} ({len(bytes_wifi)}B), QR_URL={n_url}x{n_url} ({len(bytes_url)}B), HTML={len(html_bytes)}B")

if __name__ == "__main__":
    main()
