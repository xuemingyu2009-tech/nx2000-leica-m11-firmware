#!/usr/bin/env python3
"""Build global LVL-0 regional vector tile pack (world_10m.m11m) from Natural Earth 10m GeoJSON.

Covers ALL 202 countries worldwide with:
- 10m Lakes (filled water polygons)
- 10m Rivers (major rivers & tributaries)
- 10m Highways & Expressways (motorways, major highways, primary regional roads)
Output format: .m11m v1 (4.00 deg LVL-0 cells, 12-bit local coords, delta-encoded).
"""

from __future__ import annotations

import json
import math
import struct
from collections import defaultdict
from pathlib import Path

GIS_DIR = Path(__file__).resolve().parent.parent / "gis_data"
OUT_MAP = Path(__file__).resolve().parent.parent / "sdcard_m11_b/MAPS/world_10m.m11m"

M11F_WATER_POLY  = 2
M11F_WATER_LINE  = 3
M11F_STREAM      = 4
M11F_SECONDARY   = 9
M11F_PRIMARY     = 10
M11F_TRUNK       = 11
M11F_MOTORWAY    = 12

STEP_E5 = 400000  # 4.00 degrees per LVL-0 tile


def dp_simplify(pts: list[tuple[float, float]], tol: float) -> list[tuple[float, float]]:
    if len(pts) <= 2:
        return pts
    tol2 = tol * tol
    keep = [False] * len(pts)
    keep[0] = True
    keep[-1] = True
    stack = [(0, len(pts) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1:
            continue
        ax, ay = pts[a]
        bx, by = pts[b]
        dx, dy = bx - ax, by - ay
        len2 = dx * dx + dy * dy
        max_d2 = -1.0
        idx = -1
        for i in range(a + 1, b):
            px, py = pts[i]
            if len2 == 0.0:
                d2 = (px - ax) ** 2 + (py - ay) ** 2
            else:
                t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / len2))
                cx, cy = ax + t * dx, ay + t * dy
                d2 = (px - cx) ** 2 + (py - cy) ** 2
            if d2 > max_d2:
                max_d2 = d2
                idx = i
        if max_d2 > tol2 and idx > a:
            keep[idx] = True
            stack.append((a, idx))
            stack.append((idx, b))
    return [pts[i] for i in range(len(pts)) if keep[i]]


def encode_feature_for_tile(kind: int, closed: bool, pts_e5: list[tuple[int, int]], tx: int, ty: int) -> bytes | None:
    lon0 = -18000000 + tx * STEP_E5
    lat0 = -9000000 + ty * STEP_E5
    q: list[tuple[int, int]] = []
    for lon_e5, lat_e5 in pts_e5:
        lx = int(((lon_e5 - lon0) * 4096) // STEP_E5)
        ly = int(((lat_e5 - lat0) * 4096) // STEP_E5)
        # Clamp to slight margin -512..4607? No, keep unsigned 0..4095 by clamping to cell edges cleanly
        if lx < 0:
            lx = 0
        elif lx > 4095:
            lx = 4095
        if ly < 0:
            ly = 0
        elif ly > 4095:
            ly = 4095
        if not q or q[-1] != (lx, ly):
            q.append((lx, ly))
    if closed and len(q) >= 3 and q[0] == q[-1]:
        q.pop()
    if (closed and len(q) < 3) or (not closed and len(q) < 2):
        return None
    if len(q) > 2000:
        q = q[:2000]
    buf = bytearray()
    buf.extend(struct.pack("<BBHHH", kind, 1 if closed else 0, len(q), q[0][0], q[0][1]))
    px, py = q[0]
    for x, y in q[1:]:
        dx, dy = x - px, y - py
        if -127 <= dx <= 127 and -127 <= dy <= 127:
            buf.extend(struct.pack("<bb", dx, dy))
        else:
            buf.extend(struct.pack("<bhh", -128, dx, dy))
        px, py = x, y
    return bytes(buf)


def clip_segment_to_box(x0: float, y0: float, x1: float, y1: float,
                        bx0: float, by0: float, bx1: float, by1: float):
    """Liang-Barsky segment clip to tile box."""
    dx, dy = x1 - x0, y1 - y0
    t0, t1 = 0.0, 1.0
    for p, q in ((-dx, x0 - bx0), (dx, bx1 - x0), (-dy, y0 - by0), (dy, by1 - y0)):
        if p == 0.0:
            if q < 0.0:
                return None
        else:
            r = q / p
            if p < 0.0:
                if r > t1:
                    return None
                if r > t0:
                    t0 = r
            else:
                if r < t0:
                    return None
                if r < t1:
                    t1 = r
    return (x0 + t0 * dx, y0 + t0 * dy, x0 + t1 * dx, y0 + t1 * dy)


def clip_polyline_to_tile(pts: list[tuple[float, float]], tx: int, ty: int) -> list[list[tuple[int, int]]]:
    bx0 = -180.0 + tx * 4.0
    by0 = -90.0 + ty * 4.0
    bx1 = bx0 + 4.0
    by1 = by0 + 4.0
    runs: list[list[tuple[int, int]]] = []
    cur: list[tuple[int, int]] = []
    for i in range(len(pts) - 1):
        c = clip_segment_to_box(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], bx0, by0, bx1, by1)
        if c is None:
            if len(cur) >= 2:
                runs.append(cur)
            cur = []
        else:
            ax, ay, bx, by = c
            p0 = (int(round(ax * 100000)), int(round(ay * 100000)))
            p1 = (int(round(bx * 100000)), int(round(by * 100000)))
            if not cur:
                cur = [p0, p1]
            elif cur[-1] == p0:
                cur.append(p1)
            else:
                if len(cur) >= 2:
                    runs.append(cur)
                cur = [p0, p1]
    if len(cur) >= 2:
        runs.append(cur)
    return runs


def clip_polygon_to_box(pts: list[tuple[float, float]], bx0: float, by0: float, bx1: float, by1: float):
    """Sutherland-Hodgman polygon clip against axis-aligned tile box."""
    def clip_edge(poly, inside_fn, intersect_fn):
        if not poly:
            return []
        out = []
        s = poly[-1]
        s_in = inside_fn(s)
        for e in poly:
            e_in = inside_fn(e)
            if e_in:
                if not s_in:
                    out.append(intersect_fn(s, e))
                out.append(e)
            elif s_in:
                out.append(intersect_fn(s, e))
            s, s_in = e, e_in
        return out

    poly = list(pts)
    poly = clip_edge(poly, lambda p: p[0] >= bx0,
                     lambda a, b: (bx0, a[1] + (b[1] - a[1]) * (bx0 - a[0]) / (b[0] - a[0] + 1e-12)))
    poly = clip_edge(poly, lambda p: p[0] <= bx1,
                     lambda a, b: (bx1, a[1] + (b[1] - a[1]) * (bx1 - a[0]) / (b[0] - a[0] + 1e-12)))
    poly = clip_edge(poly, lambda p: p[1] >= by0,
                     lambda a, b: (a[0] + (b[0] - a[0]) * (by0 - a[1]) / (b[1] - a[1] + 1e-12), by0))
    poly = clip_edge(poly, lambda p: p[1] <= by1,
                     lambda a, b: (a[0] + (b[0] - a[0]) * (by1 - a[1]) / (b[1] - a[1] + 1e-12), by1))
    return poly


def main() -> None:
    tiles: dict[tuple[int, int], list[tuple[int, bytes]]] = defaultdict(list)

    def add_line(kind: int, coords: list[tuple[float, float]], tol: float) -> None:
        if len(coords) < 2:
            return
        simp = dp_simplify(coords, tol)
        if len(simp) < 2:
            return
        lons = [p[0] for p in simp]
        lats = [p[1] for p in simp]
        if max(lons) - min(lons) > 180.0:
            return
        tx0 = max(0, min(89, int(math.floor((min(lons) + 180.0) / 4.0))))
        tx1 = max(0, min(89, int(math.floor((max(lons) + 180.0) / 4.0))))
        ty0 = max(0, min(44, int(math.floor((min(lats) + 90.0) / 4.0))))
        ty1 = max(0, min(44, int(math.floor((max(lats) + 90.0) / 4.0))))
        for ty in range(ty0, ty1 + 1):
            for tx in range(tx0, tx1 + 1):
                for run in clip_polyline_to_tile(simp, tx, ty):
                    enc = encode_feature_for_tile(kind, False, run, tx, ty)
                    if enc:
                        tiles[(tx, ty)].append((kind, enc))

    def add_poly(kind: int, ring: list[tuple[float, float]], tol: float) -> None:
        if len(ring) < 4:
            return
        simp = dp_simplify(ring, tol)
        if len(simp) < 3:
            return
        lons = [p[0] for p in simp]
        lats = [p[1] for p in simp]
        if max(lons) - min(lons) > 180.0:
            return
        tx0 = max(0, min(89, int(math.floor((min(lons) + 180.0) / 4.0))))
        tx1 = max(0, min(89, int(math.floor((max(lons) + 180.0) / 4.0))))
        ty0 = max(0, min(44, int(math.floor((min(lats) + 90.0) / 4.0))))
        ty1 = max(0, min(44, int(math.floor((max(lats) + 90.0) / 4.0))))
        for ty in range(ty0, ty1 + 1):
            for tx in range(tx0, tx1 + 1):
                bx0, by0 = -180.0 + tx * 4.0, -90.0 + ty * 4.0
                clipped = clip_polygon_to_box(simp, bx0, by0, bx0 + 4.0, by0 + 4.0)
                if len(clipped) >= 3:
                    pts_e5 = [(int(round(p[0] * 100000)), int(round(p[1] * 100000))) for p in clipped]
                    enc = encode_feature_for_tile(kind, True, pts_e5, tx, ty)
                    if enc:
                        tiles[(tx, ty)].append((kind, enc))

    print("1/3 Loading global 10m lakes...")
    with open(GIS_DIR / "ne_10m_lakes.geojson") as f:
        gj = json.load(f)
    for ft in gj["features"]:
        g = ft["geometry"]
        if not g:
            continue
        rings = [g["coordinates"][0]] if g["type"] == "Polygon" else (
            [p[0] for p in g["coordinates"]] if g["type"] == "MultiPolygon" else []
        )
        for r in rings:
            add_poly(M11F_WATER_POLY, [(p[0], p[1]) for p in r], 0.015)

    print("2/3 Loading global 10m rivers...")
    with open(GIS_DIR / "ne_10m_rivers_lake_centerlines.geojson") as f:
        gj = json.load(f)
    for ft in gj["features"]:
        props = ft["properties"]
        if props.get("featurecla") != "River":
            continue
        sr = props.get("scalerank")
        if sr is None or sr > 8.5:
            continue
        kind = M11F_WATER_LINE if sr <= 5.5 else M11F_STREAM
        g = ft["geometry"]
        if not g:
            continue
        lines = [g["coordinates"]] if g["type"] == "LineString" else (
            g["coordinates"] if g["type"] == "MultiLineString" else []
        )
        for ln in lines:
            add_line(kind, [(p[0], p[1]) for p in ln], 0.02)

    print("3/3 Loading global 10m roads...")
    with open(GIS_DIR / "ne_10m_roads.geojson") as f:
        gj = json.load(f)
    for ft in gj["features"]:
        props = ft["properties"]
        rtype = props.get("type") or ""
        sr = props.get("scalerank")
        exp = props.get("expressway") or 0
        if sr is None:
            continue
        if rtype == "Major Highway" and exp == 1 and sr <= 6:
            kind = M11F_MOTORWAY
        elif rtype == "Major Highway" and sr <= 5:
            kind = M11F_TRUNK
        elif rtype in ("Major Highway", "Secondary Highway", "Road") and sr <= 6:
            kind = M11F_PRIMARY
        elif rtype in ("Secondary Highway", "Road") and sr <= 8:
            kind = M11F_SECONDARY
        else:
            continue
        g = ft["geometry"]
        if not g:
            continue
        lines = [g["coordinates"]] if g["type"] == "LineString" else (
            g["coordinates"] if g["type"] == "MultiLineString" else []
        )
        for ln in lines:
            add_line(kind, [(p[0], p[1]) for p in ln], 0.025)

    # Write sorted .m11m v1 file
    OUT_MAP.parent.mkdir(parents=True, exist_ok=True)
    sorted_keys = sorted(tiles.keys(), key=lambda k: (0 << 32) | (k[1] << 16) | k[0])

    # Header: 48 bytes
    # magic(4), ver(2), flags(2), tile_count(4), reserved(4), index_off(8), min_lon(4), max_lon(4), min_lat(4), max_lat(4), pad(8)
    HEADER_SZ = 48
    index_entries = []
    payload_blobs = []
    cur_off = HEADER_SZ + len(sorted_keys) * 24

    for tx, ty in sorted_keys:
        feats = tiles[(tx, ty)]
        feats.sort(key=lambda x: x[0])  # Painter's order ascending
        blob = b"".join(f[1] for f in feats)
        key = (0 << 32) | (ty << 16) | tx
        index_entries.append((key, cur_off, len(blob), len(feats)))
        payload_blobs.append(blob)
        cur_off += len(blob)

    with open(OUT_MAP, "wb") as out:
        out.write(struct.pack(
            "<4sHHIIQiiiiQ",
            b"M11M", 1, 0, len(index_entries), 0, HEADER_SZ,
            -18000000, 18000000, -9000000, 9000000, 0,
        ))
        for key, off, sz, cnt in index_entries:
            out.write(struct.pack("<QQII", key, off, sz, cnt))
        for blob in payload_blobs:
            out.write(blob)

    print(f"OK: wrote {OUT_MAP} ({OUT_MAP.stat().st_size / (1024*1024):.2f} MB), tiles={len(index_entries)}")


if __name__ == "__main__":
    main()
