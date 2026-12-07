#!/usr/bin/env python3
"""Generate compact vector atlas C header (src/mfilm_atlas.h) from Natural Earth GeoJSON.

Includes:
- Global country polygons (ne_50m_admin_0_countries) with Douglas-Peucker simplification
- Global state/province boundaries (ne_10m_admin_1_lines) for country zoom view
- Delta-encoded int16 (0.01 deg) vertex stream (~2 bytes/vertex)
"""

from __future__ import annotations

import json
import math
import struct
from pathlib import Path

GIS_DIR = Path(__file__).resolve().parent.parent / "gis_data"
OUT_H = Path(__file__).resolve().parent.parent / "src/mfilm_atlas.h"

MERGE_ISO = {
    "TWN": "CHN",
    "HKG": "CHN",
    "MAC": "CHN",
}

PRETTY_NAME = {
    "CHN": "CHINA",
    "USA": "UNITED STATES",
    "GBR": "UNITED KINGDOM",
    "KOR": "SOUTH KOREA",
    "PRK": "NORTH KOREA",
    "RUS": "RUSSIA",
    "ARE": "UAE",
    "CZE": "CZECHIA",
    "NLD": "NETHERLANDS",
    "CHE": "SWITZERLAND",
    "ZAF": "SOUTH AFRICA",
    "NZL": "NEW ZEALAND",
    "SAU": "SAUDI ARABIA",
}

# Countries with dense sub-province departments where region boundaries are cleaner
PREFER_REGION_ADM1 = {"FRA", "ITA", "ESP"}
FINE_COUNTRIES = {"CHN", "JPN", "KOR", "GBR", "DEU", "FRA", "ITA", "ESP", "CHE", "NLD", "BEL", "AUT", "SGP", "MYS", "THA", "VNM"}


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
        dx = bx - ax
        dy = by - ay
        len2 = dx * dx + dy * dy
        max_d2 = -1.0
        idx = -1
        for i in range(a + 1, b):
            px, py = pts[i]
            if len2 == 0.0:
                d2 = (px - ax) ** 2 + (py - ay) ** 2
            else:
                t = ((px - ax) * dx + (py - ay) * dy) / len2
                if t < 0.0:
                    t = 0.0
                elif t > 1.0:
                    t = 1.0
                cx = ax + t * dx
                cy = ay + t * dy
                d2 = (px - cx) ** 2 + (py - cy) ** 2
            if d2 > max_d2:
                max_d2 = d2
                idx = i
        if max_d2 > tol2 and idx > a:
            keep[idx] = True
            stack.append((a, idx))
            stack.append((idx, b))
    return [pts[i] for i in range(len(pts)) if keep[i]]


def quantize_pts(pts: list[tuple[float, float]], closed: bool) -> list[tuple[int, int]]:
    q = []
    for lon, lat in pts:
        x = max(-18000, min(18000, int(round(lon * 100.0))))
        y = max(-8990, min(8990, int(round(lat * 100.0))))
        if not q or q[-1] != (x, y):
            q.append((x, y))
    if closed and len(q) >= 3 and q[0] == q[-1]:
        q.pop()
    return q


def stitch_polylines(lines: list[list[tuple[int, int]]]) -> list[list[tuple[int, int]]]:
    """Merge polylines sharing exact endpoints to slash segment count & ROM size."""
    segs = [list(s) for s in lines if len(s) >= 2]
    changed = True
    while changed:
        changed = False
        by_end: dict[tuple[int, int], list[int]] = {}
        for i, s in enumerate(segs):
            if not s:
                continue
            by_end.setdefault(s[0], []).append(i)
            by_end.setdefault(s[-1], []).append(i)
        for i in range(len(segs)):
            s = segs[i]
            if not s:
                continue
            # Try extending tail s[-1]
            cands = by_end.get(s[-1], [])
            for j in cands:
                if j == i or not segs[j]:
                    continue
                t = segs[j]
                if t[0] == s[-1]:
                    segs[i] = s + t[1:]
                elif t[-1] == s[-1]:
                    segs[i] = s + list(reversed(t[:-1]))
                else:
                    continue
                segs[j] = []
                changed = True
                break
            if changed:
                break
    return [s for s in segs if len(s) >= 2]


def encode_deltas(pts: list[tuple[int, int]], buf: bytearray) -> int:
    off = len(buf)
    x0, y0 = pts[0]
    buf.extend(struct.pack("<hh", x0, y0))
    px, py = x0, y0
    for x, y in pts[1:]:
        dx = x - px
        dy = y - py
        if -127 <= dx <= 127 and -127 <= dy <= 127:
            buf.extend(struct.pack("<bb", dx, dy))
        else:
            buf.extend(struct.pack("<bhh", -128, dx, dy))
        px, py = x, y
    return off


def main() -> None:
    with open(GIS_DIR / "ne_50m_admin_0_countries.geojson") as f:
        countries_gj = json.load(f)
    with open(GIS_DIR / "ne_10m_admin_1_lines.geojson") as f:
        adm1_gj = json.load(f)

    # 1. Group country polygons by merged ISO3
    c_map: dict[str, dict] = {}
    for ft in countries_gj["features"]:
        props = ft["properties"]
        iso = props.get("ADM0_A3") or "UNK"
        if iso == "ATA":
            continue  # Skip Antarctica to save space
        iso = MERGE_ISO.get(iso, iso)
        name = PRETTY_NAME.get(iso, (props.get("NAME") or iso).upper())
        # Keep pure ASCII uppercase <= 17 chars
        name = "".join(ch if 32 <= ord(ch) < 127 else " " for ch in name).strip()[:17]
        if iso not in c_map:
            c_map[iso] = {"iso": iso, "name": name, "polys": [], "adm1": []}

        geom = ft["geometry"]
        if not geom:
            continue
        polys_raw = []
        if geom["type"] == "Polygon":
            polys_raw.append(geom["coordinates"][0])
        elif geom["type"] == "MultiPolygon":
            for poly in geom["coordinates"]:
                polys_raw.append(poly[0])

        tol = 0.035 if iso == "CHN" else (0.055 if iso in FINE_COUNTRIES else 0.095)
        for ring in polys_raw:
            if len(ring) < 4:
                continue
            lons = [p[0] for p in ring]
            lats = [p[1] for p in ring]
            span = max(max(lons) - min(lons), max(lats) - min(lats))
            # Skip tiny remote islets (<0.18 deg) except microstates or major CHN/JPN/GBR islands
            min_span = 0.08 if iso in ("SGP", "CHN", "JPN", "GBR", "KOR") else 0.22
            if span < min_span and len(c_map[iso]["polys"]) > 0:
                continue
            # Also drop antimeridian-wrapping single rings cleanly
            if max(lons) - min(lons) > 300.0:
                continue
            simp = dp_simplify([(p[0], p[1]) for p in ring], tol)
            q = quantize_pts(simp, closed=True)
            if len(q) >= 3:
                c_map[iso]["polys"].append(q)

    # 2. Group Admin-1 state/province polylines by merged ISO3
    for ft in adm1_gj["features"]:
        props = ft["properties"]
        iso = props.get("ADM0_A3") or ""
        iso = MERGE_ISO.get(iso, iso)
        if iso not in c_map:
            continue
        fc = props.get("FEATURECLA") or ""
        if fc == "Admin-1 boundary indicator":
            continue
        if iso in PREFER_REGION_ADM1 and fc != "Admin-1 region boundary":
            continue
        if iso == "GBR":
            # UK has 590 tiny unitary boundaries; keep only regional meta bounds (England/Scotland/Wales)
            if fc != "Admin-1 statistical meta bounds":
                continue
        geom = ft["geometry"]
        if not geom:
            continue
        lines_raw = []
        if geom["type"] == "LineString":
            lines_raw.append(geom["coordinates"])
        elif geom["type"] == "MultiLineString":
            lines_raw.extend(geom["coordinates"])

        tol = 0.035 if iso == "CHN" else (0.065 if iso in ("USA", "JPN", "KOR", "DEU", "GBR", "FRA", "ITA", "ESP") else 0.11)
        for line in lines_raw:
            if len(line) < 2:
                continue
            lons = [p[0] for p in line]
            lats = [p[1] for p in line]
            span = math.hypot(max(lons) - min(lons), max(lats) - min(lats))
            if span < 0.12:
                continue
            if max(lons) - min(lons) > 300.0:
                continue
            simp = dp_simplify([(p[0], p[1]) for p in line], tol)
            q = quantize_pts(simp, closed=False)
            if len(q) >= 2:
                c_map[iso]["adm1"].append(q)

    # 3. Build China detail layers (10m Lakes, Rivers, Roads clipped to China polygons)
    def pip_ring(x: float, y: float, ring: list) -> bool:
        inside = False
        n = len(ring)
        j = n - 1
        for i in range(n):
            xi, yi = ring[i][0], ring[i][1]
            xj, yj = ring[j][0], ring[j][1]
            if ((yi > y) != (yj > y)) and (x < (xj - xi) * (y - yi) / (yj - yi + 1e-12) + xi):
                inside = not inside
            j = i
        return inside

    chn_raw_rings: list[tuple[float, float, float, float, list]] = []
    for ft in countries_gj["features"]:
        iso = MERGE_ISO.get(ft["properties"].get("ADM0_A3") or "", ft["properties"].get("ADM0_A3") or "")
        if iso != "CHN":
            continue
        geom = ft["geometry"]
        if not geom:
            continue
        rings = [geom["coordinates"][0]] if geom["type"] == "Polygon" else (
            [p[0] for p in geom["coordinates"]] if geom["type"] == "MultiPolygon" else []
        )
        for r in rings:
            if len(r) < 4:
                continue
            xs = [p[0] for p in r]
            ys = [p[1] for p in r]
            chn_raw_rings.append((min(xs), max(xs), min(ys), max(ys), r))

    def in_chn_pt(lon: float, lat: float) -> bool:
        if not (73.0 <= lon <= 135.5 and 18.0 <= lat <= 54.0):
            return False
        for x0, x1, y0, y1, r in chn_raw_rings:
            if x0 <= lon <= x1 and y0 <= lat <= y1 and pip_ring(lon, lat, r):
                return True
        return False

    def clip_line_to_chn(pts: list[tuple[float, float]]) -> list[list[tuple[float, float]]]:
        """Split polyline into contiguous sub-runs inside China (with 1-pt border bridge)."""
        out: list[list[tuple[float, float]]] = []
        cur: list[tuple[float, float]] = []
        inside_flags = [in_chn_pt(p[0], p[1]) for p in pts]
        for i, p in enumerate(pts):
            if inside_flags[i]:
                if not cur and i > 0:
                    cur.append(pts[i - 1])
                cur.append(p)
            else:
                if cur:
                    cur.append(p)
                    if len(cur) >= 2:
                        out.append(cur)
                    cur = []
        if len(cur) >= 2:
            out.append(cur)
        return out

    chn_lakes: list[list[tuple[int, int]]] = []
    with open(GIS_DIR / "ne_10m_lakes.geojson") as f:
        lakes_gj = json.load(f)
    for ft in lakes_gj["features"]:
        geom = ft["geometry"]
        if not geom:
            continue
        rings = [geom["coordinates"][0]] if geom["type"] == "Polygon" else (
            [p[0] for p in geom["coordinates"]] if geom["type"] == "MultiPolygon" else []
        )
        for r in rings:
            if len(r) < 4:
                continue
            lons = [p[0] for p in r]
            lats = [p[1] for p in r]
            cx = sum(lons) / len(lons)
            cy = sum(lats) / len(lats)
            if not in_chn_pt(cx, cy):
                continue
            span = max(max(lons) - min(lons), max(lats) - min(lats))
            if span < 0.08:
                continue
            simp = dp_simplify([(p[0], p[1]) for p in r], 0.022)
            q = quantize_pts(simp, closed=True)
            if len(q) >= 3:
                chn_lakes.append(q)

    chn_rivers_t1: list[list[tuple[int, int]]] = []
    chn_rivers_t0: list[list[tuple[int, int]]] = []
    with open(GIS_DIR / "ne_10m_rivers_lake_centerlines.geojson") as f:
        rivers_gj = json.load(f)
    for ft in rivers_gj["features"]:
        props = ft["properties"]
        if props.get("featurecla") != "River":
            continue
        sr = props.get("scalerank")
        if sr is None or sr > 8.5:
            continue
        geom = ft["geometry"]
        if not geom:
            continue
        lines_raw = [geom["coordinates"]] if geom["type"] == "LineString" else (
            geom["coordinates"] if geom["type"] == "MultiLineString" else []
        )
        tier = 1 if sr <= 5.5 else 0
        for ln in lines_raw:
            if len(ln) < 2:
                continue
            lons = [p[0] for p in ln]
            lats = [p[1] for p in ln]
            if max(lons) < 73.0 or min(lons) > 135.5 or max(lats) < 18.0 or min(lats) > 54.0:
                continue
            for seg in clip_line_to_chn([(p[0], p[1]) for p in ln]):
                simp = dp_simplify(seg, 0.028)
                q = quantize_pts(simp, closed=False)
                if len(q) >= 2:
                    (chn_rivers_t1 if tier == 1 else chn_rivers_t0).append(q)

    chn_roads_t1: list[list[tuple[int, int]]] = []
    chn_roads_t0: list[list[tuple[int, int]]] = []
    with open(GIS_DIR / "ne_10m_roads.geojson") as f:
        roads_gj = json.load(f)
    for ft in roads_gj["features"]:
        props = ft["properties"]
        rtype = props.get("type") or ""
        sr = props.get("scalerank")
        exp = props.get("expressway") or 0
        if sr is None:
            continue
        # Tier 1: National Expressways (sr <= 5) + Major Highways (sr <= 4)
        # Tier 0: Secondary Expressways (sr == 6) + National/Provincial trunk roads (Road sr <= 4, Major Highway sr <= 5)
        if rtype == "Major Highway" and ((exp == 1 and sr <= 5) or sr <= 4):
            tier = 1
        elif (rtype == "Major Highway" and sr <= 6) or (rtype == "Road" and sr <= 4):
            tier = 0
        else:
            continue
        geom = ft["geometry"]
        if not geom:
            continue
        lines_raw = [geom["coordinates"]] if geom["type"] == "LineString" else (
            geom["coordinates"] if geom["type"] == "MultiLineString" else []
        )
        for ln in lines_raw:
            if len(ln) < 2:
                continue
            mid = ln[len(ln) // 2]
            if not in_chn_pt(mid[0], mid[1]):
                continue
            simp = dp_simplify([(p[0], p[1]) for p in ln], 0.032)
            q = quantize_pts(simp, closed=False)
            if len(q) >= 2:
                (chn_roads_t1 if tier == 1 else chn_roads_t0).append(q)

    # 4. Sort countries cleanly & encode vertex data
    countries_sorted = [v for v in sorted(c_map.values(), key=lambda x: x["iso"]) if v["polys"]]
    vdata = bytearray()
    poly_recs = []
    adm1_recs = []
    country_recs = []
    chn_cid = -1

    for cid, c in enumerate(countries_sorted):
        if c["iso"] == "CHN":
            chn_cid = cid
        p_start = len(poly_recs)
        for q in c["polys"]:
            xs = [p[0] for p in q]
            ys = [p[1] for p in q]
            off = encode_deltas(q, vdata)
            poly_recs.append((min(xs), max(xs), min(ys), max(ys), off, len(q), cid))
        p_cnt = len(poly_recs) - p_start

        a_start = len(adm1_recs)
        for q in stitch_polylines(c["adm1"]):
            xs = [p[0] for p in q]
            ys = [p[1] for p in q]
            off = encode_deltas(q, vdata)
            adm1_recs.append((min(xs), max(xs), min(ys), max(ys), off, len(q), cid))
        a_cnt = len(adm1_recs) - a_start

        country_recs.append((c["name"], p_start, p_cnt, a_start, a_cnt))

    chn_lake_recs = []
    for q in chn_lakes:
        xs = [p[0] for p in q]
        ys = [p[1] for p in q]
        off = encode_deltas(q, vdata)
        chn_lake_recs.append((min(xs), max(xs), min(ys), max(ys), off, len(q), 0))

    chn_river_recs = []
    for tier, bucket in ((0, chn_rivers_t0), (1, chn_rivers_t1)):
        for q in stitch_polylines(bucket):
            xs = [p[0] for p in q]
            ys = [p[1] for p in q]
            off = encode_deltas(q, vdata)
            chn_river_recs.append((min(xs), max(xs), min(ys), max(ys), off, len(q), tier))

    chn_road_recs = []
    for tier, bucket in ((0, chn_roads_t0), (1, chn_roads_t1)):
        for q in stitch_polylines(bucket):
            xs = [p[0] for p in q]
            ys = [p[1] for p in q]
            off = encode_deltas(q, vdata)
            chn_road_recs.append((min(xs), max(xs), min(ys), max(ys), off, len(q), tier))

    # 5. Emit src/mfilm_atlas.h
    lines = []
    lines.append("/* Auto-generated Natural Earth Vector Atlas")
    lines.append(" * Global 50m Countries + 10m State/Province Borders + China 10m Lakes, Rivers & Highways")
    lines.append(" * Coordinates quantized to int16_t (degrees * 100), delta-encoded (~2 bytes/vertex), zero FPU. */")
    lines.append("#ifndef MFILM_ATLAS_H")
    lines.append("#define MFILM_ATLAS_H")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    char     name[18];")
    lines.append("    uint16_t poly_start;")
    lines.append("    uint16_t poly_count;")
    lines.append("    uint16_t adm1_start;")
    lines.append("    uint16_t adm1_count;")
    lines.append("} AtlasCountry;")
    lines.append("")
    lines.append("typedef struct {")
    lines.append("    int16_t  min_lon, max_lon;")
    lines.append("    int16_t  min_lat, max_lat;")
    lines.append("    uint32_t data_off;")
    lines.append("    uint16_t n_pts;")
    lines.append("    uint16_t country_id;")
    lines.append("} AtlasShape;")
    lines.append("")
    lines.append(f"#define ATLAS_COUNTRY_COUNT   {len(country_recs)}")
    lines.append(f"#define ATLAS_POLY_COUNT      {len(poly_recs)}")
    lines.append(f"#define ATLAS_ADM1_COUNT      {len(adm1_recs)}")
    lines.append(f"#define ATLAS_CHN_CID         {chn_cid}")
    lines.append(f"#define ATLAS_CHN_LAKE_COUNT  {len(chn_lake_recs)}")
    lines.append(f"#define ATLAS_CHN_RIVER_COUNT {len(chn_river_recs)}")
    lines.append(f"#define ATLAS_CHN_ROAD_COUNT  {len(chn_road_recs)}")
    lines.append(f"#define ATLAS_VDATA_LEN       {len(vdata)}")
    lines.append("")

    lines.append("static const AtlasCountry ATLAS_COUNTRIES[ATLAS_COUNTRY_COUNT] = {")
    for name, ps, pc, as_, ac in country_recs:
        esc = name.replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    {{"{esc}", {ps}u, {pc}u, {as_}u, {ac}u}},')
    lines.append("};")
    lines.append("")

    lines.append("static const AtlasShape ATLAS_POLYS[ATLAS_POLY_COUNT] = {")
    for x0, x1, y0, y1, off, np_, cid in poly_recs:
        lines.append(f"    {{{x0}, {x1}, {y0}, {y1}, {off}u, {np_}u, {cid}u}},")
    lines.append("};")
    lines.append("")

    lines.append("static const AtlasShape ATLAS_ADM1[ATLAS_ADM1_COUNT] = {")
    for x0, x1, y0, y1, off, np_, cid in adm1_recs:
        lines.append(f"    {{{x0}, {x1}, {y0}, {y1}, {off}u, {np_}u, {cid}u}},")
    lines.append("};")
    lines.append("")

    lines.append("static const AtlasShape ATLAS_CHN_LAKES[ATLAS_CHN_LAKE_COUNT] = {")
    for x0, x1, y0, y1, off, np_, cid in chn_lake_recs:
        lines.append(f"    {{{x0}, {x1}, {y0}, {y1}, {off}u, {np_}u, {cid}u}},")
    lines.append("};")
    lines.append("")

    lines.append("static const AtlasShape ATLAS_CHN_RIVERS[ATLAS_CHN_RIVER_COUNT] = {")
    for x0, x1, y0, y1, off, np_, cid in chn_river_recs:
        lines.append(f"    {{{x0}, {x1}, {y0}, {y1}, {off}u, {np_}u, {cid}u}},")
    lines.append("};")
    lines.append("")

    lines.append("static const AtlasShape ATLAS_CHN_ROADS[ATLAS_CHN_ROAD_COUNT] = {")
    for x0, x1, y0, y1, off, np_, cid in chn_road_recs:
        lines.append(f"    {{{x0}, {x1}, {y0}, {y1}, {off}u, {np_}u, {cid}u}},")
    lines.append("};")
    lines.append("")

    lines.append("static const uint8_t ATLAS_VDATA[ATLAS_VDATA_LEN] = {")
    for i in range(0, len(vdata), 24):
        chunk = ",".join(str(b) for b in vdata[i : i + 24])
        lines.append(f"    {chunk},")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* MFILM_ATLAS_H */")

    OUT_H.write_text("\n".join(lines) + "\n")
    tot_shapes = len(poly_recs) + len(adm1_recs) + len(chn_lake_recs) + len(chn_river_recs) + len(chn_road_recs)
    tot_bytes = len(country_recs) * 28 + tot_shapes * 16 + len(vdata)
    print(f"OK: wrote {OUT_H}")
    print(f"  Countries  : {len(country_recs)} (CHN cid={chn_cid})")
    print(f"  Polygons   : {len(poly_recs)}")
    print(f"  Adm1 lines : {len(adm1_recs)}")
    print(f"  CHN Lakes  : {len(chn_lake_recs)}")
    print(f"  CHN Rivers : {len(chn_river_recs)}")
    print(f"  CHN Roads  : {len(chn_road_recs)}")
    print(f"  VData      : {len(vdata):,} bytes")
    print(f"  Est ROM    : {tot_bytes:,} bytes ({tot_bytes/1024:.1f} KB)")
    for iso in ("CHN", "USA", "JPN", "GBR", "FRA", "DEU", "AUS", "CAN"):
        if iso in c_map:
            c = c_map[iso]
            print(f"  {iso} ({c['name']}): {len(c['polys'])} polys, {len(c['adm1'])} adm1 lines")


if __name__ == "__main__":
    main()
