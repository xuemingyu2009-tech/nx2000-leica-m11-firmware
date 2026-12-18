#!/usr/bin/env python3
"""Interactive local playground server for the Chinese Leica FOTOS Web App.

Serves web-fotos/index.html alongside a live in-memory NX2000 / LEICA M11 HTTP API
(/api/info, /api/photos, /api/thumb/*, /api/file/*, /api/exif/*, /api/looks,
/api/looks/install, /api/looks/delete, /api/zip) backed by real sample JPEGs so
every screen, transfer bar, Look installer, EXIF map, and color grader works live.
"""

import io
import json
import os
import sys
import time
import zipfile
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEB_INDEX = os.path.join(ROOT, "web-fotos", "index.html")
DEMO_DIR = "/tmp/demo_photos"
FALLBACK_SCENE = os.path.join(ROOT, "sim", "scene.jpg")

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8088

PLAYGROUND_WIDGET = """
<style>
@media(min-width:780px){
  body{gap:28px;padding:0 24px}
  #app{margin:0;flex-shrink:0}
}
.pg-dock{display:flex;flex-direction:column;gap:8px;width:248px;flex-shrink:0;font-family:"PingFang SC",-apple-system,sans-serif}
.pg-badge{background:rgba(20,20,22,0.92);border:1px solid rgba(255,255,255,0.16);border-radius:12px;padding:12px 14px;color:#b8b8be;font-size:12px;line-height:1.55}
.pg-badge b{color:#fff}
.pg-btn{height:40px;padding:0 14px;border-radius:10px;border:1px solid rgba(255,255,255,0.22);background:rgba(22,22,24,0.94);color:#fff;font-size:12.5px;font-weight:500;cursor:pointer;display:flex;align-items:center;justify-content:center;gap:7px;transition:.15s}
.pg-btn:hover{background:#242428;border-color:rgba(255,255,255,0.38)}
.pg-btn.red{background:#e30613;border-color:#e30613}
.pg-btn.red:hover{background:#f01724}
@media(max-width:779px){.pg-dock{display:none}}
</style>
<div class="pg-dock" id="pgDock">
  <div class="pg-badge"><b>Leica FOTOS 互动体验版</b><br>已连接模拟 LEICA M11（11 张实拍样张 · 2 卷暗房胶卷 · 实时校时定位）<br><span style="color:#7e7e84">点击左侧手机界面图库筛选、胶卷分卷、徕卡色彩或传图面板即可体验全部功能。</span></div>
  <button class="pg-btn red" onclick="pgShootNew()">● 模拟按快门拍一张（测试静默传图）</button>
  <button class="pg-btn" onclick="openLooksLibrary()">打开徕卡色彩（胶片盒风格）</button>
  <button class="pg-btn" onclick="setGalleryFilter('film')">查看暗房胶卷分卷视图</button>
  <button class="pg-btn" onclick="syncPhoneGeoToCamera(true)">同步手机时间与定位到相机</button>
  <button class="pg-btn" id="pgOffBtn" onclick="pgToggleOffline()">模拟相机离线（测试5秒重连）</button>
  <button class="pg-btn" onclick="openTransferSheet()">打开相机传图面板</button>
  <button class="pg-btn" onclick="pgReset()">重置演示状态</button>
</div>
<script>
let _pgOffline = false;
async function pgToggleOffline(){
  try{
    const r = await fetch('/api/playground/offline', {method:'POST'});
    const j = await r.json();
    _pgOffline = !!j.offline;
    document.getElementById('pgOffBtn').textContent = _pgOffline ? '恢复相机在线（等待5秒自动连回）' : '模拟相机离线（测试5秒重连）';
    if(_pgOffline){
      toast('模拟相机已离线 · 将每 5 秒自动尝试重连');
      pollCamera(false);
    }else{
      toast('模拟相机已恢复在线 · 最迟 5 秒内自动连回');
    }
  }catch(e){}
}
async function pgShootNew(){
  try{
    const r = await fetch('/api/playground/shoot', {method:'POST'});
    const j = await r.json();
    if(j.ok){
      toast('相机已拍摄 ' + j.photo.name + ' · 正在自动同步');
      openTransferSheet();
      await pollCamera(false);
    }
  }catch(e){ toast('模拟拍摄失败'); }
}
async function pgReset(){
  try{
    await fetch('/api/playground/reset', {method:'POST'});
    if(db){
      await new Promise(res=>{
        const tx = db.transaction('photos','readwrite');
        tx.objectStore('photos').clear();
        tx.oncomplete = () => res();
        tx.onerror = () => res();
      });
    }
    S.localPhotos = [];
    S.initializedPoll = false;
    S.knownIDs.clear();
    S.lastLatestID = '';
    S.lastFilmID = '';
    await pollCamera(false);
    renderAll();
    toast('已重置模拟相机状态（11 张样张 · 2 卷胶卷）');
  }catch(e){}
}
</script>
"""


def _load_image_bytes(filename: str) -> bytes:
    cand = os.path.join(DEMO_DIR, filename)
    if os.path.isfile(cand):
        with open(cand, "rb") as f:
            return f.read()
    if os.path.isfile(FALLBACK_SCENE):
        with open(FALLBACK_SCENE, "rb") as f:
            return f.read()
    return b""


def _initial_slots():
    return [
        {"slot": 0, "used": True, "code": "BRS", "name": "Leica Brass", "desc": "Warm golden analog look", "mono": False},
        {"slot": 1, "used": True, "code": "CLS", "name": "Leica Classic", "desc": "Analog cinema green shadows", "mono": False},
        {"slot": 2, "used": True, "code": "SEL", "name": "Leica Selenium", "desc": "Selenium-toned monochrome", "mono": True},
        {"slot": 3, "used": False, "code": "", "name": "", "desc": "", "mono": False},
        {"slot": 4, "used": False, "code": "", "name": "", "desc": "", "mono": False},
        {"slot": 5, "used": False, "code": "", "name": "", "desc": "", "mono": False},
    ]


PHOTO_SPECS = [
    ("104PHOTO/L1000811.JPG", "hero_mountain.jpg", 0, "Leica Classic", "Summilux-M 28mm f/1.4", "2026-12-18 09:42", "f/2.0", "1/1000s", "100", "28mm", "中国 · 川西雪山", "104PHOTO/L1000811.SRW"),
    ("104PHOTO/L1000810.JPG", "nx_house.jpg", 0, "Leica Brass", "Summicron-M 35mm f/2", "2026-12-18 09:18", "f/2.8", "1/500s", "200", "35mm", "中国 · 上海武康路", "104PHOTO/L1000810.SRW"),
    ("100MFILM/R018_009.JPG", "gal_01.jpg", 18, "Kodak Gold 200", "Summilux-M 28mm f/1.4", "2026-12-17 17:45", "f/1.4", "1/250s", "200", "28mm", "中国 · 上海外滩", ""),
    ("100MFILM/R018_008.JPG", "gal_02.jpg", 18, "Kodak Gold 200", "Noctilux-M 50mm f/1.2", "2026-12-17 20:15", "f/1.2", "1/60s", "200", "50mm", "中国 · 上海武康路", ""),
    ("100MFILM/R018_007.JPG", "gal_03.jpg", 18, "Kodak Gold 200", "Summicron-M 35mm f/2", "2026-12-17 16:30", "f/4.0", "1/500s", "200", "35mm", "中国 · 杭州西湖", ""),
    ("104PHOTO/L1000806.JPG", "gal_04.jpg", 0, "Leica Contemporary", "Summilux-M 28mm f/1.4", "2026-12-17 15:10", "f/2.0", "1/640s", "100", "28mm", "中国 · 上海静安", "104PHOTO/L1000806.SRW"),
    ("100MFILM/R017_003.JPG", "gal_05.jpg", 17, "CineStill 800T", "Noctilux-M 50mm f/1.2", "2026-12-16 21:22", "f/1.4", "1/60s", "800", "50mm", "日本 · 东京涩谷", ""),
    ("104PHOTO/L1000804.JPG", "gal_06.jpg", 0, "Leica Chrome", "Elmarit-M 90mm f/2.8", "2026-12-16 11:08", "f/2.8", "1/1000s", "100", "90mm", "中国 · 苏州平江路", ""),
    ("104PHOTO/L1000803.JPG", "gal_07.jpg", 0, "Leica Eternal", "Summicron-M 35mm f/2", "2026-12-15 18:05", "f/2.0", "1/125s", "400", "35mm", "中国 · 成都宽窄巷子", ""),
    ("100MFILM/R017_002.JPG", "gal_08.jpg", 17, "CineStill 800T", "Summilux-M 28mm f/1.4", "2026-12-16 20:40", "f/2.0", "1/125s", "800", "28mm", "日本 · 京都鸭川", ""),
    ("100MFILM/R017_001.JPG", "gal_09.jpg", 17, "CineStill 800T", "Summicron-M 35mm f/2", "2026-12-16 19:55", "f/2.8", "1/125s", "800", "35mm", "日本 · 大阪道顿堀", ""),
]


class PlaygroundState:
    def __init__(self):
        self.reset()

    def reset(self):
        self.offline = False
        self.slots = _initial_slots()
        self.photos = []
        self.exif_map = {}
        self.file_map = {}
        self.shot_seq = 812
        for pid, src_fn, roll, film, lens, dt, ap, ss, iso, focal, gps, raw in PHOTO_SPECS:
            raw_bytes = _load_image_bytes(src_fn)
            name = pid.split("/")[-1]
            # Report realistic Leica M11 JPEG sizes for display while serving real fast JPEGs
            self.photos.append({
                "id": pid,
                "name": name,
                "size": max(len(raw_bytes), 4_200_000),
                "roll": roll,
                "film": film,
                "date": dt,
                "lens": lens,
                "raw": raw,
            })
            self.file_map[pid] = raw_bytes
            if raw:
                self.file_map[raw] = raw_bytes
            self.exif_map[pid] = {
                "shutter": ss,
                "aperture": ap,
                "iso": iso,
                "focal": focal,
                "lens": lens,
                "date": dt,
                "gps": gps,
            }

    def shoot_new(self):
        idx = (self.shot_seq - 812) % len(PHOTO_SPECS)
        _, src_fn, _, film, lens, _, ap, ss, iso, focal, gps, _ = PHOTO_SPECS[idx]
        pid = f"104PHOTO/L1000{self.shot_seq}.JPG"
        name = f"L1000{self.shot_seq}.JPG"
        self.shot_seq += 1
        now = datetime.now().strftime("%Y-%m-%d %H:%M")
        raw_bytes = _load_image_bytes(src_fn)
        item = {
            "id": pid,
            "name": name,
            "size": max(len(raw_bytes), 4_650_000),
            "roll": 0,
            "film": film,
            "date": now,
            "lens": lens,
            "raw": "",
        }
        self.photos.insert(0, item)
        self.file_map[pid] = raw_bytes
        self.exif_map[pid] = {
            "shutter": ss,
            "aperture": ap,
            "iso": iso,
            "focal": focal,
            "lens": lens,
            "date": now,
            "gps": gps,
        }
        return item


STATE = PlaygroundState()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def _send_bytes(self, code, ctype, data, extra_headers=None):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Access-Control-Allow-Origin", "*")
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.end_headers()
        self.wfile.write(data)

    def _send_json(self, obj, code=200):
        raw = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self._send_bytes(code, "application/json; charset=utf-8", raw)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "*")
        self.end_headers()

    def do_GET(self):
        u = urlparse(self.path)
        path = unquote(u.path)
        qs = parse_qs(u.query)

        if path in ("/", "/index.html"):
            with open(WEB_INDEX, "r", encoding="utf-8") as f:
                html = f.read()
            if "</body>" in html:
                html = html.replace("</body>", PLAYGROUND_WIDGET + "\n</body>", 1)
            self._send_bytes(200, "text/html; charset=utf-8", html.encode("utf-8"))
            return

        if path == "/api/info":
            if STATE.offline:
                self._send_bytes(503, "application/json", b'{"ok":false,"error":"offline"}')
                return
            used = sum(1 for s in STATE.slots if s["used"])
            self._send_json({
                "camera": "LEICA M11",
                "body": "NX2000",
                "ssid": "NX2000-ESP32",
                "lens": "Summilux-M 28mm f/1.4",
                "film": "Leica Classic",
                "mode": "A",
                "battery": 92,
                "free_shots": 711,
                "installed_looks": used,
            })
            return

        if path == "/api/photos":
            since = (qs.get("since") or [""])[0]
            since_film = (qs.get("since_film") or [""])[0]
            roll_param = int((qs.get("roll") or ["0"])[0] or "0")
            offset = int((qs.get("offset") or ["0"])[0] or "0")
            limit = int((qs.get("limit") or ["240"])[0] or "240")
            if roll_param > 0:
                out = [p for p in STATE.photos if p["roll"] == roll_param]
                has_more = False
                next_off = len(out)
                offset = 0
            elif since or since_film:
                out = []
                if since:
                    for p in STATE.photos:
                        if p["roll"] > 0:
                            continue
                        if p["id"] == since:
                            break
                        out.append(p)
                if since_film:
                    for p in STATE.photos:
                        if p["roll"] == 0:
                            continue
                        if p["id"] == since_film:
                            break
                        out.append(p)
                has_more = False
                next_off = len(out)
                offset = 0
            else:
                out = STATE.photos[offset : offset + limit]
                next_off = offset + len(out)
                has_more = next_off < len(STATE.photos)
            rolls = [] if offset > 0 else [
                {
                    "roll": 18,
                    "count": sum(1 for p in STATE.photos if p["roll"] == 18),
                    "film": "Kodak Gold 200",
                    "date": "2026-12-17",
                    "lens": "Summilux-M 28mm f/1.4",
                    "cover": "100MFILM/R018_009.JPG",
                },
                {
                    "roll": 17,
                    "count": sum(1 for p in STATE.photos if p["roll"] == 17),
                    "film": "CineStill 800T",
                    "date": "2026-12-16",
                    "lens": "Noctilux-M 50mm f/1.2",
                    "cover": "100MFILM/R017_003.JPG",
                },
            ]
            self._send_json({
                "total": len(STATE.photos),
                "offset": offset,
                "limit": limit,
                "has_more": has_more,
                "next_offset": next_off,
                "photos": out,
                "rolls": rolls,
            })
            return

        if path == "/api/looks":
            self._send_json({"slots": STATE.slots})
            return

        if path.startswith("/api/thumb/"):
            pid = path[len("/api/thumb/"):]
            data = STATE.file_map.get(pid)
            if not data:
                self._send_bytes(404, "text/plain", b"Not found")
                return
            self._send_bytes(200, "image/jpeg", data)
            return

        if path.startswith("/api/file/"):
            pid = path[len("/api/file/"):]
            data = STATE.file_map.get(pid)
            if not data:
                self._send_bytes(404, "text/plain", b"Not found")
                return
            hdrs = {}
            if (qs.get("dl") or [""])[0] == "1":
                fn = pid.split("/")[-1]
                hdrs["Content-Disposition"] = f'attachment; filename="{fn}"'
            self._send_bytes(200, "image/jpeg", data, hdrs)
            return

        if path.startswith("/api/exif/"):
            pid = path[len("/api/exif/"):]
            ex = STATE.exif_map.get(pid) or {
                "shutter": "1/250s",
                "aperture": "f/1.4",
                "iso": "200",
                "focal": "28mm",
                "lens": "Summilux-M 28mm f/1.4",
                "date": "2026-12-18 09:42",
                "gps": "中国 · 上海",
            }
            self._send_json(ex)
            return

        if path == "/api/zip":
            raw_f = (qs.get("f") or [""])[0]
            ids = [x.strip() for x in raw_f.split(",") if x.strip()]
            buf = io.BytesIO()
            with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_STORED) as zf:
                for pid in ids:
                    data = STATE.file_map.get(pid)
                    if data:
                        zf.writestr(pid.split("/")[-1], data)
            zbytes = buf.getvalue()
            self._send_bytes(
                200,
                "application/zip",
                zbytes,
                {"Content-Disposition": 'attachment; filename="Leica_M11_Photos.zip"'},
            )
            return

        self._send_bytes(404, "text/plain; charset=utf-8", b"Not found")

    def do_POST(self):
        u = urlparse(self.path)
        path = unquote(u.path)
        length = int(self.headers.get("Content-Length") or "0")
        body = self.rfile.read(length).decode("utf-8", errors="ignore") if length > 0 else ""
        qs = parse_qs(u.query or body)

        if path == "/api/sync_geo":
            ts = (qs.get("ts") or [""])[0]
            lat = (qs.get("lat") or [""])[0]
            lon = (qs.get("lon") or [""])[0]
            self._send_json({
                "ok": True,
                "time_synced": bool(ts),
                "gps_synced": bool(lat and lon),
            })
            return

        if path == "/api/looks/install":
            try:
                slot = int((qs.get("slot") or ["0"])[0])
            except ValueError:
                slot = 0
            if 0 <= slot < 6:
                code = (qs.get("code") or ["CST"])[0][:6].upper()
                name = (qs.get("name") or ["Custom Look"])[0][:32]
                desc = (qs.get("desc") or [""])[0][:48]
                p_csv = (qs.get("p") or [""])[0]
                parts = p_csv.split(",")
                is_mono = len(parts) > 23 and parts[23].strip() == "1"
                STATE.slots[slot] = {
                    "slot": slot,
                    "used": True,
                    "code": code,
                    "name": name,
                    "desc": desc,
                    "mono": is_mono,
                }
                self._send_json({"ok": True, "slot": slot})
                return
            self._send_json({"ok": False, "error": "invalid slot"}, code=400)
            return

        if path == "/api/looks/delete":
            try:
                slot = int((qs.get("slot") or ["0"])[0])
            except ValueError:
                slot = 0
            if 0 <= slot < 6:
                STATE.slots[slot] = {
                    "slot": slot,
                    "used": False,
                    "code": "",
                    "name": "",
                    "desc": "",
                    "mono": False,
                }
                self._send_json({"ok": True, "slot": slot})
                return
            self._send_json({"ok": False, "error": "invalid slot"}, code=400)
            return

        if path == "/api/playground/shoot":
            item = STATE.shoot_new()
            self._send_json({"ok": True, "photo": item})
            return

        if path == "/api/playground/reset":
            STATE.reset()
            self._send_json({"ok": True})
            return

        if path == "/api/playground/offline":
            STATE.offline = not STATE.offline
            self._send_json({"ok": True, "offline": STATE.offline})
            return

        self._send_bytes(404, "text/plain; charset=utf-8", b"Not found")


def main():
    srv = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"Leica FOTOS Chinese Playground running at http://127.0.0.1:{PORT}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
