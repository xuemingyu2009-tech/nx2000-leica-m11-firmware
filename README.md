# Samsung NX2000 × Leica M11-P Custom UI & ESP32-S3 Shutter Dial + GPS Remote

A freestanding ARMv7 Leica M11-P–inspired camera OS overlay for the **Samsung NX2000 (v1.18)** paired with an **ESP32-S3 wireless 8421 mechanical shutter dial + ATGM336H GPS/BeiDou remote**.

> **Zero NAND Writes:** Runs purely from the SD card (`autoexec.sh` → `/tmp/leica_m11`) without modifying camera flash or killing Samsung's `di-camera-app`.

---

## UI Previews

### Status Screen & Clean LiveView HUD
![Leica M11-P Status Screen & Clean LiveView HUD](docs/images/01_home_liveview.png)

### 35mm Film Simulation, In-Camera Darkroom & Roll-by-Roll Playback
![35mm Film Simulation, Darkroom & Roll-by-Roll Playback](docs/images/02_film_lab.png)

### Offline Multi-Zoom Vector Street Maps (`.m11m`)
![Offline Multi-Zoom Vector Street Maps](docs/images/03_offline_maps.png)

---

## Repository Structure

```text
.
├── nx2000-leica-ui/
│   ├── src/                    # Freestanding ARMv7 C source (leica_m11.c, film lab, GPS & tile map engine)
│   ├── tools/                  # Custom ARM ELF linker, vector atlas builder, C++ OSM PBF -> .m11m compiler
│   ├── sim/                    # Interactive macOS/Linux web simulator (directly loads C rendering engine)
│   └── sdcard_m11_b/           # Ready-to-copy SD card deployment files (leica_m11, autoexec.sh, EDJ overlays, world_10m.m11m)
└── esp32-nx2000-remote/
    ├── CMakeLists.txt
    ├── sdkconfig.defaults      # 80 MHz DFS + Tickless Idle low-power config
    └── main/                   # ESP-IDF v5.5 firmware (8421 dial interrupt, ATGM336H GPS/BDS, low-TX Wi-Fi, Light Sleep)
```

---

## Key Features

### 1. Samsung NX2000 Leica M11-P UI (`nx2000-leica-ui`)
- **Authentic Monochrome Status Screen & Clean LiveView HUD**: Full-width Leica M11-P status card, inline EV ruler, custom 6-bit/manual lens profile presets (in-place JPEG EXIF 2.3 LensModel + FocalLength + FNumber + GPSInfo + satellite DateTime stamping).
- **In-Camera 35mm Film Simulation & Darkroom (`leica_film.h` / `mfilm_darkroom.h`)**:
  - 16 film stocks across Colour, Slide, B&W, and Cine (including **CineStill 800T** with signature red halation bloom, Portra 400, Tri-X 400, Velvia 50, Acros 100, etc.).
  - Roll-by-roll shooting, in-camera darkroom developing into `DCIM/100MFILM/`, and **2-level Film Roll Playback** (Home/LiveView `PB` → native Samsung Playback; Film pages `PB` → Roll Archive Shelf → Standalone Roll Viewer with tap-filename `PRINT INFO` popup and 2-finger pinch-to-zoom).
- **Offline Multi-Zoom Vector Street Map Engine (`leica_gps.h` / `leica_map_tiles.h`)**:
  - Built-in 202-country Natural Earth vector atlas with global state/province borders.
  - 64-bit streaming `.m11m` vector tile reader (`/mnt/mmc/MAPS/*.m11m`) supporting smooth 2-finger pinch-to-zoom & 1-finger pan down to **500 m street/alley level** (`1.6 m` precision) with a Leica metric scale bar.
  - Ships with `world_10m.m11m` (global highways, rivers, lakes); any country/region OpenStreetMap `.osm.pbf` can be compiled into `.m11m` using `tools/osm2m11map.cpp`.
- **Hardware Key Remapping**: `HOME` toggles Status ↔ LiveView, `REC` triggers native 5× MF+ focus magnification, `PB` is context-aware.

### 2. ESP32-S3 8421 Shutter Dial + ATGM336H GPS/BeiDou Remote (`esp32-nx2000-remote`)
- Interrupt-driven **16-detent 8421 rotary shutter dial** (`A`, `1/4000` … `8s`) synced directly to NX2000 via Telnet (`MultiNX`).
- **ATGM336H GPS + BeiDou** receiver with software duty-cycling (`$PCAS12`), pushing live coordinates, altitude, UTC clock, and ESP32 uptime/sleep timer to `/tmp/m11_gps.txt`.
- Deep low-power optimizations: `6.0 dBm` Wi-Fi TX power, auto SoftAP shutoff to pure STA + `WIFI_PS_MAX_MODEM`, 40–80 MHz DFS + tickless idle, and automatic Light Sleep when the camera powers off (turn dial to wake).

---

## Building

### NX2000 ARMv7 Binary (macOS / Linux with `clang` + `python3`)
```bash
cd nx2000-leica-ui
clang --target=armv7-linux-gnueabi -marm -mcpu=cortex-a9 -mfloat-abi=soft \
  -ffreestanding -fno-builtin -fno-stack-protector -fno-asynchronous-unwind-tables \
  -O2 -Wall -Wextra -Isrc -c src/leica_m11.c -o /tmp/leica_m11.o
python3 tools/arm_elf_link.py /tmp/leica_m11.o sdcard_m11_b/leica_m11
```

### Interactive Web Simulator
```bash
cd nx2000-leica-ui
clang -O2 -shared -fPIC -DHOST_PREVIEW -Isrc sim/sim_bridge.c -o sim/libm11_sim.dylib
python3 sim/server.py
# Open http://127.0.0.1:8765
```

### Build Custom Offline Street Map Packs (`.m11m`)
Download any regional `.osm.pbf` extract from [Geofabrik](https://download.geofabrik.de/) and compile it with the multithreaded C++17 tool:
```bash
clang++ -O3 -std=c++17 -pthread nx2000-leica-ui/tools/osm2m11map.cpp -lz -o /tmp/osm2m11map
/tmp/osm2m11map china-latest.osm.pbf china_streets.m11m
# Copy china_streets.m11m into SD_CARD/MAPS/
```

### ESP32-S3 Remote Firmware (ESP-IDF v5.5+)
```bash
cd esp32-nx2000-remote
idf.py set-target esp32s3
idf.py build flash monitor
```

---

## SD Card Installation (NX2000 v1.18)
Copy the contents of `nx2000-leica-ui/sdcard_m11_b/` to the root of your NX2000 SD card (keeping the `MAPS/` folder for offline `.m11m` map packs).
