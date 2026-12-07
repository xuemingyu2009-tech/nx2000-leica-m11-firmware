// Fast standalone multithreaded OSM PBF -> .m11m v1 Offline Vector Tile Compiler
// Zero external dependencies beyond zlib (-lz) and pthreads (-pthread).
// Compile: clang++ -O3 -std=c++17 -pthread tools/osm2m11map.cpp -lz -o /tmp/osm2m11map
// Usage:   /tmp/osm2m11map input.osm.pbf output.m11m

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>
#include <zlib.h>

// Feature kinds (pre-sorted ascending inside each tile for painter's order)
enum M11Kind : uint8_t {
    M11F_PARK        = 1,
    M11F_WATER_POLY  = 2,
    M11F_WATER_LINE  = 3,
    M11F_STREAM      = 4,
    M11F_RAIL        = 5,
    M11F_SERVICE     = 6,
    M11F_RESIDENTIAL = 7,
    M11F_TERTIARY    = 8,
    M11F_SECONDARY   = 9,
    M11F_PRIMARY     = 10,
    M11F_TRUNK       = 11,
    M11F_MOTORWAY    = 12
};

struct BlobSpan {
    uint64_t offset;
    uint32_t size;
};

struct RawWay {
    uint8_t kind;
    uint8_t closed;
    uint32_t ref_start;
    uint32_t ref_count;
};

struct PtE5 {
    int32_t lon;
    int32_t lat;
};

// ---- Minimal fast Protobuf wire reader ----
static inline uint64_t read_varint(const uint8_t *&p, const uint8_t *end) {
    uint64_t v = 0;
    unsigned shift = 0;
    while (p < end) {
        uint8_t b = *p++;
        v |= uint64_t(b & 0x7Fu) << shift;
        if (!(b & 0x80u)) break;
        shift += 7;
        if (shift >= 64) break;
    }
    return v;
}

static inline int64_t zigzag64(uint64_t v) {
    return int64_t((v >> 1) ^ (~(v & 1u) + 1u));
}

static inline void skip_field(const uint8_t *&p, const uint8_t *end, uint32_t wire) {
    if (wire == 0) {
        (void)read_varint(p, end);
    } else if (wire == 1) {
        p = std::min(end, p + 8);
    } else if (wire == 2) {
        uint64_t len = read_varint(p, end);
        p = std::min(end, p + len);
    } else if (wire == 5) {
        p = std::min(end, p + 4);
    } else {
        p = end;
    }
}

static bool decompress_blob(const uint8_t *data, size_t len, std::vector<uint8_t> &out) {
    const uint8_t *p = data, *end = data + len;
    const uint8_t *raw_ptr = nullptr, *z_ptr = nullptr;
    size_t raw_len = 0, z_len = 0;
    uint32_t expected_raw = 0;
    while (p < end) {
        uint64_t tag = read_varint(p, end);
        uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
        if (fn == 1 && wt == 2) {
            raw_len = size_t(read_varint(p, end));
            raw_ptr = p; p = std::min(end, p + raw_len);
        } else if (fn == 2 && wt == 0) {
            expected_raw = uint32_t(read_varint(p, end));
        } else if (fn == 3 && wt == 2) {
            z_len = size_t(read_varint(p, end));
            z_ptr = p; p = std::min(end, p + z_len);
        } else {
            skip_field(p, end, wt);
        }
    }
    if (raw_ptr) {
        out.assign(raw_ptr, raw_ptr + raw_len);
        return true;
    }
    if (z_ptr) {
        out.resize(expected_raw ? expected_raw : z_len * 4);
        uLongf dst_len = out.size();
        int rc = uncompress(out.data(), &dst_len, z_ptr, uLong(z_len));
        if (rc != Z_OK) return false;
        out.resize(dst_len);
        return true;
    }
    return false;
}

static uint8_t classify_way(const std::vector<std::string_view> &st,
                            const std::vector<uint32_t> &keys,
                            const std::vector<uint32_t> &vals,
                            bool &is_closed_hint) {
    is_closed_hint = false;
    uint8_t best = 0;
    std::string_view hw, ww, nat, lu, leis, rail, area;
    size_t n = std::min(keys.size(), vals.size());
    for (size_t i = 0; i < n; i++) {
        uint32_t ki = keys[i], vi = vals[i];
        if (ki >= st.size() || vi >= st.size()) continue;
        std::string_view k = st[ki], v = st[vi];
        if (k == "highway") hw = v;
        else if (k == "waterway") ww = v;
        else if (k == "natural") nat = v;
        else if (k == "landuse") lu = v;
        else if (k == "leisure") leis = v;
        else if (k == "railway") rail = v;
        else if (k == "area") area = v;
    }
    if (!hw.empty()) {
        if (hw == "motorway" || hw == "motorway_link") return M11F_MOTORWAY;
        if (hw == "trunk" || hw == "trunk_link") return M11F_TRUNK;
        if (hw == "primary" || hw == "primary_link") return M11F_PRIMARY;
        if (hw == "secondary" || hw == "secondary_link") return M11F_SECONDARY;
        if (hw == "tertiary" || hw == "tertiary_link") return M11F_TERTIARY;
        if (hw == "residential" || hw == "unclassified" || hw == "living_street" || hw == "road") return M11F_RESIDENTIAL;
        if (hw == "service" || hw == "pedestrian" || hw == "track" || hw == "footway") return M11F_SERVICE;
        return 0;
    }
    if (nat == "water" || ww == "riverbank" || lu == "reservoir" || lu == "basin") {
        is_closed_hint = true;
        return M11F_WATER_POLY;
    }
    if (!ww.empty()) {
        if (ww == "river" || ww == "canal") return M11F_WATER_LINE;
        if (ww == "stream" || ww == "drain" || ww == "ditch") return M11F_STREAM;
        return 0;
    }
    if (leis == "park" || leis == "garden" || leis == "nature_reserve" ||
        lu == "forest" || lu == "grass" || lu == "recreation_ground" || nat == "wood") {
        is_closed_hint = true;
        return M11F_PARK;
    }
    if (rail == "rail" || rail == "light_rail" || rail == "subway") {
        return M11F_RAIL;
    }
    (void)best; (void)area;
    return 0;
}

// ---- Geometry: Douglas-Peucker, Liang-Barsky line clip, Sutherland-Hodgman poly clip ----
struct PtD { double x, y; };

static std::vector<PtD> dp_simplify(const std::vector<PtD> &pts, double tol) {
    size_t n = pts.size();
    if (n <= 2) return pts;
    double tol2 = tol * tol;
    std::vector<uint8_t> keep(n, 0);
    keep[0] = 1; keep[n - 1] = 1;
    std::vector<std::pair<size_t, size_t>> st;
    st.reserve(64);
    st.push_back({0, n - 1});
    while (!st.empty()) {
        auto [a, b] = st.back(); st.pop_back();
        if (b <= a + 1) continue;
        double ax = pts[a].x, ay = pts[a].y;
        double dx = pts[b].x - ax, dy = pts[b].y - ay;
        double len2 = dx * dx + dy * dy;
        double max_d2 = -1.0;
        size_t idx = a;
        for (size_t i = a + 1; i < b; i++) {
            double px = pts[i].x, py = pts[i].y;
            double d2;
            if (len2 == 0.0) {
                d2 = (px - ax) * (px - ax) + (py - ay) * (py - ay);
            } else {
                double t = ((px - ax) * dx + (py - ay) * dy) / len2;
                if (t < 0.0) t = 0.0; else if (t > 1.0) t = 1.0;
                double cx = ax + t * dx, cy = ay + t * dy;
                d2 = (px - cx) * (px - cx) + (py - cy) * (py - cy);
            }
            if (d2 > max_d2) { max_d2 = d2; idx = i; }
        }
        if (max_d2 > tol2 && idx > a) {
            keep[idx] = 1;
            st.push_back({a, idx});
            st.push_back({idx, b});
        }
    }
    std::vector<PtD> out;
    out.reserve(n);
    for (size_t i = 0; i < n; i++) if (keep[i]) out.push_back(pts[i]);
    return out;
}

static bool clip_seg(double x0, double y0, double x1, double y1,
                     double bx0, double by0, double bx1, double by1,
                     PtD &oa, PtD &ob) {
    double dx = x1 - x0, dy = y1 - y0;
    double t0 = 0.0, t1 = 1.0;
    double ps[4] = {-dx, dx, -dy, dy};
    double qs[4] = {x0 - bx0, bx1 - x0, y0 - by0, by1 - y0};
    for (int i = 0; i < 4; i++) {
        if (ps[i] == 0.0) {
            if (qs[i] < 0.0) return false;
        } else {
            double r = qs[i] / ps[i];
            if (ps[i] < 0.0) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
        }
    }
    oa = {x0 + t0 * dx, y0 + t0 * dy};
    ob = {x0 + t1 * dx, y0 + t1 * dy};
    return true;
}

static std::vector<PtD> clip_poly(const std::vector<PtD> &in, double bx0, double by0, double bx1, double by1) {
    auto clip_axis = [](const std::vector<PtD> &poly, int side, double val) {
        std::vector<PtD> out;
        if (poly.empty()) return out;
        auto inside = [&](const PtD &p) {
            if (side == 0) return p.x >= val;
            if (side == 1) return p.x <= val;
            if (side == 2) return p.y >= val;
            return p.y <= val;
        };
        auto isect = [&](const PtD &a, const PtD &b) -> PtD {
            if (side == 0 || side == 1) {
                double d = b.x - a.x;
                double t = (std::abs(d) > 1e-12) ? (val - a.x) / d : 0.0;
                return {val, a.y + (b.y - a.y) * t};
            } else {
                double d = b.y - a.y;
                double t = (std::abs(d) > 1e-12) ? (val - a.y) / d : 0.0;
                return {a.x + (b.x - a.x) * t, val};
            }
        };
        PtD s = poly.back();
        bool s_in = inside(s);
        for (const PtD &e : poly) {
            bool e_in = inside(e);
            if (e_in) {
                if (!s_in) out.push_back(isect(s, e));
                out.push_back(e);
            } else if (s_in) {
                out.push_back(isect(s, e));
            }
            s = e; s_in = e_in;
        }
        return out;
    };
    auto p = clip_axis(in, 0, bx0);
    p = clip_axis(p, 1, bx1);
    p = clip_axis(p, 2, by0);
    p = clip_axis(p, 3, by1);
    return p;
}

static inline void append_u16(std::vector<uint8_t> &b, uint16_t v) {
    b.push_back(uint8_t(v & 0xFF)); b.push_back(uint8_t(v >> 8));
}
static inline void append_i16(std::vector<uint8_t> &b, int16_t v) {
    append_u16(b, uint16_t(v));
}

static bool encode_feature(uint8_t kind, bool closed, const std::vector<PtD> &pts,
                           double bx0, double by0, double step_deg,
                           std::vector<uint8_t> &out) {
    std::vector<std::pair<int, int>> q;
    q.reserve(pts.size());
    double inv_step = 4096.0 / step_deg;
    for (const auto &pt : pts) {
        int lx = int(std::floor((pt.x - bx0) * inv_step));
        int ly = int(std::floor((pt.y - by0) * inv_step));
        if (lx < 0) lx = 0; else if (lx > 4095) lx = 4095;
        if (ly < 0) ly = 0; else if (ly > 4095) ly = 4095;
        if (q.empty() || q.back().first != lx || q.back().second != ly) {
            q.push_back({lx, ly});
        }
    }
    if (closed && q.size() >= 3 && q.front() == q.back()) q.pop_back();
    if ((closed && q.size() < 3) || (!closed && q.size() < 2)) return false;
    if (q.size() > 1100) q.resize(1100);

    out.clear();
    out.reserve(8 + q.size() * 2);
    out.push_back(kind);
    out.push_back(closed ? 1 : 0);
    append_u16(out, uint16_t(q.size()));
    append_u16(out, uint16_t(q[0].first));
    append_u16(out, uint16_t(q[0].second));
    int px = q[0].first, py = q[0].second;
    for (size_t i = 1; i < q.size(); i++) {
        int dx = q[i].first - px, dy = q[i].second - py;
        if (dx >= -127 && dx <= 127 && dy >= -127 && dy <= 127) {
            out.push_back(uint8_t(int8_t(dx)));
            out.push_back(uint8_t(int8_t(dy)));
        } else {
            out.push_back(uint8_t(int8_t(-128)));
            append_i16(out, int16_t(dx));
            append_i16(out, int16_t(dy));
        }
        px = q[i].first; py = q[i].second;
    }
    return true;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        std::fprintf(stderr, "Usage: %s input.osm.pbf output.m11m\n", argv[0]);
        return 1;
    }
    const char *in_path = argv[1];
    const char *out_path = argv[2];

    FILE *fp = std::fopen(in_path, "rb");
    if (!fp) { std::perror("fopen input"); return 1; }

    // Index all OSMData blobs in the PBF file
    std::vector<BlobSpan> blobs;
    blobs.reserve(32768);
    uint8_t hdr_buf[1024];
    while (true) {
        uint8_t len4[4];
        if (std::fread(len4, 1, 4, fp) != 4) break;
        uint32_t hlen = (uint32_t(len4[0]) << 24) | (uint32_t(len4[1]) << 16) | (uint32_t(len4[2]) << 8) | len4[3];
        if (hlen == 0 || hlen > sizeof(hdr_buf)) break;
        if (std::fread(hdr_buf, 1, hlen, fp) != hlen) break;
        const uint8_t *p = hdr_buf, *end = hdr_buf + hlen;
        std::string_view btype;
        uint32_t dsize = 0;
        while (p < end) {
            uint64_t tag = read_varint(p, end);
            uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
            if (fn == 1 && wt == 2) {
                uint64_t l = read_varint(p, end);
                btype = std::string_view((const char *)p, size_t(l));
                p = std::min(end, p + l);
            } else if (fn == 3 && wt == 0) {
                dsize = uint32_t(read_varint(p, end));
            } else {
                skip_field(p, end, wt);
            }
        }
        uint64_t off = uint64_t(ftello(fp));
        if (btype == "OSMData") blobs.push_back({off, dsize});
        fseeko(fp, off_t(dsize), SEEK_CUR);
    }
    std::fclose(fp);
    unsigned nthr = std::max(1u, std::min(12u, std::thread::hardware_concurrency()));
    std::printf("Indexed %zu OSMData blobs, running with %u threads...\n", blobs.size(), nthr);
    std::fflush(stdout);

    // ---- Pass 1: Extract all matching Ways & mark node-containing blobs ----
    std::vector<uint8_t> has_nodes(blobs.size(), 0);
    struct ThreadWays {
        std::vector<RawWay> ways;
        std::vector<int64_t> refs;
    };
    std::vector<ThreadWays> tw(nthr);
    std::atomic<size_t> next_blob{0};

    auto pass1_fn = [&](unsigned tid) {
        FILE *f = std::fopen(in_path, "rb");
        std::vector<uint8_t> cbuf, raw;
        std::vector<std::string_view> st;
        std::vector<uint32_t> keys, vals;
        std::vector<int64_t> wrefs;
        auto &out_w = tw[tid].ways;
        auto &out_r = tw[tid].refs;

        while (true) {
            size_t bi = next_blob.fetch_add(1);
            if (bi >= blobs.size()) break;
            cbuf.resize(blobs[bi].size);
            fseeko(f, off_t(blobs[bi].offset), SEEK_SET);
            if (std::fread(cbuf.data(), 1, cbuf.size(), f) != cbuf.size()) continue;
            if (!decompress_blob(cbuf.data(), cbuf.size(), raw)) continue;

            st.clear();
            const uint8_t *p = raw.data(), *end = raw.data() + raw.size();
            std::vector<std::pair<const uint8_t *, const uint8_t *>> pgroups;
            while (p < end) {
                uint64_t tag = read_varint(p, end);
                uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
                if (fn == 1 && wt == 2) {
                    uint64_t l = read_varint(p, end);
                    const uint8_t *sp = p, *se = std::min(end, p + l);
                    while (sp < se) {
                        uint64_t stag = read_varint(sp, se);
                        if ((stag >> 3) == 1 && (stag & 7u) == 2) {
                            uint64_t sl = read_varint(sp, se);
                            st.emplace_back((const char *)sp, size_t(sl));
                            sp = std::min(se, sp + sl);
                        } else skip_field(sp, se, uint32_t(stag & 7u));
                    }
                    p = se;
                } else if (fn == 2 && wt == 2) {
                    uint64_t l = read_varint(p, end);
                    pgroups.push_back({p, std::min(end, p + l)});
                    p = std::min(end, p + l);
                } else {
                    skip_field(p, end, wt);
                }
            }

            for (auto [gp, ge] : pgroups) {
                while (gp < ge) {
                    uint64_t tag = read_varint(gp, ge);
                    uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
                    if ((fn == 1 || fn == 2) && wt == 2) {
                        has_nodes[bi] = 1;
                        skip_field(gp, ge, wt);
                    } else if (fn == 3 && wt == 2) {
                        uint64_t l = read_varint(gp, ge);
                        const uint8_t *wp = gp, *we = std::min(ge, gp + l);
                        gp = we;
                        keys.clear(); vals.clear(); wrefs.clear();
                        while (wp < we) {
                            uint64_t wtag = read_varint(wp, we);
                            uint32_t wfn = uint32_t(wtag >> 3), wwt = uint32_t(wtag & 7u);
                            if (wfn == 2 && wwt == 2) {
                                uint64_t pl = read_varint(wp, we);
                                const uint8_t *pp = wp, *pe = std::min(we, wp + pl);
                                while (pp < pe) keys.push_back(uint32_t(read_varint(pp, pe)));
                                wp = pe;
                            } else if (wfn == 3 && wwt == 2) {
                                uint64_t pl = read_varint(wp, we);
                                const uint8_t *pp = wp, *pe = std::min(we, wp + pl);
                                while (pp < pe) vals.push_back(uint32_t(read_varint(pp, pe)));
                                wp = pe;
                            } else if (wfn == 8 && wwt == 2) {
                                uint64_t pl = read_varint(wp, we);
                                const uint8_t *pp = wp, *pe = std::min(we, wp + pl);
                                int64_t acc = 0;
                                while (pp < pe) {
                                    acc += zigzag64(read_varint(pp, pe));
                                    wrefs.push_back(acc);
                                }
                                wp = pe;
                            } else skip_field(wp, we, wwt);
                        }
                        if (wrefs.size() < 2) continue;
                        bool closed_hint = false;
                        uint8_t kind = classify_way(st, keys, vals, closed_hint);
                        if (!kind) continue;
                        bool closed = closed_hint && (wrefs.size() >= 4 && wrefs.front() == wrefs.back());
                        if (closed_hint && !closed) continue; // Only keep closed polygons for water/park
                        uint32_t rstart = uint32_t(out_r.size());
                        out_r.insert(out_r.end(), wrefs.begin(), wrefs.end());
                        out_w.push_back({kind, uint8_t(closed ? 1 : 0), rstart, uint32_t(wrefs.size())});
                    } else {
                        skip_field(gp, ge, wt);
                    }
                }
            }
        }
        std::fclose(f);
    };

    std::vector<std::thread> threads;
    for (unsigned t = 0; t < nthr; t++) threads.emplace_back(pass1_fn, t);
    for (auto &th : threads) th.join();

    // Merge ways & collect unique sorted needed node IDs
    size_t total_ways = 0, total_refs = 0;
    for (auto &t : tw) { total_ways += t.ways.size(); total_refs += t.refs.size(); }
    std::printf("Pass 1 done: %zu map ways, %zu node refs. Deduplicating node IDs...\n", total_ways, total_refs);
    std::fflush(stdout);

    std::vector<RawWay> all_ways;
    std::vector<int64_t> all_refs;
    all_ways.reserve(total_ways);
    all_refs.reserve(total_refs);
    for (auto &t : tw) {
        uint32_t base = uint32_t(all_refs.size());
        all_refs.insert(all_refs.end(), t.refs.begin(), t.refs.end());
        for (auto w : t.ways) { w.ref_start += base; all_ways.push_back(w); }
        std::vector<RawWay>().swap(t.ways);
        std::vector<int64_t>().swap(t.refs);
    }

    std::vector<int64_t> needed_ids = all_refs;
    std::sort(needed_ids.begin(), needed_ids.end());
    needed_ids.erase(std::unique(needed_ids.begin(), needed_ids.end()), needed_ids.end());
    std::vector<PtE5> node_coords(needed_ids.size(), {INT32_MIN, INT32_MIN});
    std::printf("Unique referenced nodes: %zu (%.1f MB table). Starting Pass 2 (coordinates)...\n",
                needed_ids.size(), double(needed_ids.size() * 16) / (1024.0 * 1024.0));
    std::fflush(stdout);

    // ---- Pass 2: Extract coordinates for needed_ids from DenseNodes blobs in parallel ----
    next_blob.store(0);
    auto pass2_fn = [&](unsigned) {
        FILE *f = std::fopen(in_path, "rb");
        std::vector<uint8_t> cbuf, raw;
        while (true) {
            size_t bi = next_blob.fetch_add(1);
            if (bi >= blobs.size()) break;
            if (!has_nodes[bi]) continue;
            cbuf.resize(blobs[bi].size);
            fseeko(f, off_t(blobs[bi].offset), SEEK_SET);
            if (std::fread(cbuf.data(), 1, cbuf.size(), f) != cbuf.size()) continue;
            if (!decompress_blob(cbuf.data(), cbuf.size(), raw)) continue;

            int32_t gran = 100;
            int64_t lat_off = 0, lon_off = 0;
            std::vector<std::pair<const uint8_t *, const uint8_t *>> pgroups;
            const uint8_t *p = raw.data(), *end = raw.data() + raw.size();
            while (p < end) {
                uint64_t tag = read_varint(p, end);
                uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
                if (fn == 2 && wt == 2) {
                    uint64_t l = read_varint(p, end);
                    pgroups.push_back({p, std::min(end, p + l)});
                    p = std::min(end, p + l);
                } else if (fn == 17 && wt == 0) gran = int32_t(read_varint(p, end));
                else if (fn == 19 && wt == 0) lat_off = int64_t(read_varint(p, end));
                else if (fn == 20 && wt == 0) lon_off = int64_t(read_varint(p, end));
                else skip_field(p, end, wt);
            }

            for (auto [gp, ge] : pgroups) {
                while (gp < ge) {
                    uint64_t tag = read_varint(gp, ge);
                    uint32_t fn = uint32_t(tag >> 3), wt = uint32_t(tag & 7u);
                    if (fn == 2 && wt == 2) {
                        uint64_t l = read_varint(gp, ge);
                        const uint8_t *dp = gp, *de = std::min(ge, gp + l);
                        gp = de;
                        const uint8_t *id_p = nullptr, *id_e = nullptr;
                        const uint8_t *la_p = nullptr, *la_e = nullptr;
                        const uint8_t *lo_p = nullptr, *lo_e = nullptr;
                        while (dp < de) {
                            uint64_t dtag = read_varint(dp, de);
                            uint32_t dfn = uint32_t(dtag >> 3), dwt = uint32_t(dtag & 7u);
                            if (dwt == 2 && (dfn == 1 || dfn == 8 || dfn == 9)) {
                                uint64_t pl = read_varint(dp, de);
                                const uint8_t *pe = std::min(de, dp + pl);
                                if (dfn == 1) { id_p = dp; id_e = pe; }
                                else if (dfn == 8) { la_p = dp; la_e = pe; }
                                else { lo_p = dp; lo_e = pe; }
                                dp = pe;
                            } else skip_field(dp, de, dwt);
                        }
                        if (!id_p || !la_p || !lo_p) continue;
                        int64_t cid = 0, clat = 0, clon = 0;
                        while (id_p < id_e && la_p < la_e && lo_p < lo_e) {
                            cid  += zigzag64(read_varint(id_p, id_e));
                            clat += zigzag64(read_varint(la_p, la_e));
                            clon += zigzag64(read_varint(lo_p, lo_e));
                            auto it = std::lower_bound(needed_ids.begin(), needed_ids.end(), cid);
                            if (it != needed_ids.end() && *it == cid) {
                                size_t idx = size_t(it - needed_ids.begin());
                                int32_t lat_e5 = int32_t((lat_off + int64_t(gran) * clat) / 10000LL);
                                int32_t lon_e5 = int32_t((lon_off + int64_t(gran) * clon) / 10000LL);
                                node_coords[idx] = {lon_e5, lat_e5};
                            }
                        }
                    } else {
                        skip_field(gp, ge, wt);
                    }
                }
            }
        }
        std::fclose(f);
    };

    threads.clear();
    for (unsigned t = 0; t < nthr; t++) threads.emplace_back(pass2_fn, t);
    for (auto &th : threads) th.join();
    std::printf("Pass 2 done. Starting Pass 3 (multi-zoom tile clipping & encoding)...\n");
    std::fflush(stdout);

    // ---- Pass 3: Clip ways into LVL 1 (0.50 deg) and LVL 2 (0.0625 deg) tiles in parallel ----
    struct TileFeat {
        uint8_t kind;
        std::vector<uint8_t> data;
    };
    std::vector<std::unordered_map<uint64_t, std::vector<TileFeat>>> tmaps(nthr);
    std::atomic<size_t> next_way{0};
    int32_t g_min_lon = 18000000, g_max_lon = -18000000, g_min_lat = 9000000, g_max_lat = -9000000;
    std::mutex bbox_mtx;

    auto emit_level = [](std::unordered_map<uint64_t, std::vector<TileFeat>> &tmap,
                         uint32_t lvl, double step_deg, int max_tx, int max_ty,
                         uint8_t kind, bool closed, const std::vector<PtD> &pts, double tol) {
        auto simp = dp_simplify(pts, tol);
        if ((closed && simp.size() < 3) || (!closed && simp.size() < 2)) return;
        double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
        for (const auto &p : simp) {
            if (p.x < minx) minx = p.x; if (p.x > maxx) maxx = p.x;
            if (p.y < miny) miny = p.y; if (p.y > maxy) maxy = p.y;
        }
        if (maxx - minx > 120.0) return;
        int tx0 = std::max(0, std::min(max_tx, int(std::floor((minx + 180.0) / step_deg))));
        int tx1 = std::max(0, std::min(max_tx, int(std::floor((maxx + 180.0) / step_deg))));
        int ty0 = std::max(0, std::min(max_ty, int(std::floor((miny + 90.0) / step_deg))));
        int ty1 = std::max(0, std::min(max_ty, int(std::floor((maxy + 90.0) / step_deg))));
        std::vector<uint8_t> enc;
        for (int ty = ty0; ty <= ty1; ty++) {
            double by0 = -90.0 + ty * step_deg, by1 = by0 + step_deg;
            for (int tx = tx0; tx <= tx1; tx++) {
                double bx0 = -180.0 + tx * step_deg, bx1 = bx0 + step_deg;
                uint64_t key = (uint64_t(lvl) << 32) | (uint64_t(ty) << 16) | uint64_t(tx);
                if (closed) {
                    auto cp = clip_poly(simp, bx0, by0, bx1, by1);
                    if (cp.size() >= 3 && encode_feature(kind, true, cp, bx0, by0, step_deg, enc)) {
                        tmap[key].push_back({kind, enc});
                    }
                } else {
                    std::vector<PtD> cur;
                    for (size_t i = 0; i + 1 < simp.size(); i++) {
                        PtD oa, ob;
                        if (clip_seg(simp[i].x, simp[i].y, simp[i + 1].x, simp[i + 1].y, bx0, by0, bx1, by1, oa, ob)) {
                            if (cur.empty()) { cur.push_back(oa); cur.push_back(ob); }
                            else if (std::abs(cur.back().x - oa.x) < 1e-7 && std::abs(cur.back().y - oa.y) < 1e-7) cur.push_back(ob);
                            else {
                                if (cur.size() >= 2 && encode_feature(kind, false, cur, bx0, by0, step_deg, enc)) {
                                    tmap[key].push_back({kind, enc});
                                }
                                cur.clear(); cur.push_back(oa); cur.push_back(ob);
                            }
                        } else if (!cur.empty()) {
                            if (cur.size() >= 2 && encode_feature(kind, false, cur, bx0, by0, step_deg, enc)) {
                                tmap[key].push_back({kind, enc});
                            }
                            cur.clear();
                        }
                    }
                    if (cur.size() >= 2 && encode_feature(kind, false, cur, bx0, by0, step_deg, enc)) {
                        tmap[key].push_back({kind, enc});
                    }
                }
            }
        }
    };

    auto pass3_fn = [&](unsigned tid) {
        auto &tmap = tmaps[tid];
        std::vector<PtD> pts;
        pts.reserve(256);
        int32_t lminx = 18000000, lmaxx = -18000000, lminy = 9000000, lmaxy = -9000000;

        while (true) {
            size_t wi0 = next_way.fetch_add(1024);
            if (wi0 >= all_ways.size()) break;
            size_t wi1 = std::min(all_ways.size(), wi0 + 1024);
            for (size_t wi = wi0; wi < wi1; wi++) {
                const RawWay &w = all_ways[wi];
                pts.clear();
                bool ok = true;
                double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
                for (uint32_t k = 0; k < w.ref_count; k++) {
                    int64_t nid = all_refs[w.ref_start + k];
                    auto it = std::lower_bound(needed_ids.begin(), needed_ids.end(), nid);
                    if (it == needed_ids.end() || *it != nid) { ok = false; break; }
                    PtE5 c = node_coords[size_t(it - needed_ids.begin())];
                    if (c.lon == INT32_MIN) { ok = false; break; }
                    if (c.lon < lminx) lminx = c.lon; if (c.lon > lmaxx) lmaxx = c.lon;
                    if (c.lat < lminy) lminy = c.lat; if (c.lat > lmaxy) lmaxy = c.lat;
                    double x = c.lon * 1e-5, y = c.lat * 1e-5;
                    if (x < minx) minx = x; if (x > maxx) maxx = x;
                    if (y < miny) miny = y; if (y > maxy) maxy = y;
                    pts.push_back({x, y});
                }
                if (!ok || pts.size() < 2) continue;
                double span = std::max(maxx - minx, maxy - miny);

                // LVL 1 (0.50 deg city/metro tiles): Motorway/Trunk/Primary/Secondary/Tertiary + Rivers + Major Lakes/Parks
                bool in_lvl1 = (w.kind >= M11F_TERTIARY) ||
                               (w.kind == M11F_WATER_LINE) ||
                               (w.kind == M11F_WATER_POLY && span >= 0.005) ||
                               (w.kind == M11F_PARK && span >= 0.012);
                if (in_lvl1) {
                    emit_level(tmap, 1, 0.50, 719, 359, w.kind, w.closed != 0, pts, 0.00045);
                }

                // LVL 2 (0.0625 deg street/alley tiles): ALL roads/streets/alleys, water, streams, rail, parks!
                bool skip_tiny_poly = (w.closed && span < 0.00045); // skip sub-50m tiny ponds/bushes
                if (!skip_tiny_poly) {
                    emit_level(tmap, 2, 0.0625, 5759, 2879, w.kind, w.closed != 0, pts, 0.00004);
                }
            }
        }
        std::lock_guard<std::mutex> lk(bbox_mtx);
        if (lminx < g_min_lon) g_min_lon = lminx;
        if (lmaxx > g_max_lon) g_max_lon = lmaxx;
        if (lminy < g_min_lat) g_min_lat = lminy;
        if (lmaxy > g_max_lat) g_max_lat = lmaxy;
    };

    threads.clear();
    for (unsigned t = 0; t < nthr; t++) threads.emplace_back(pass3_fn, t);
    for (auto &th : threads) th.join();

    // Free Pass 1/2 memory before merging tiles
    std::vector<RawWay>().swap(all_ways);
    std::vector<int64_t>().swap(all_refs);
    std::vector<int64_t>().swap(needed_ids);
    std::vector<PtE5>().swap(node_coords);

    // Merge per-thread tile maps
    std::unordered_map<uint64_t, std::vector<TileFeat>> merged;
    merged.reserve(131072);
    for (auto &tm : tmaps) {
        for (auto &[k, vec] : tm) {
            auto &dst = merged[k];
            dst.insert(dst.end(), std::make_move_iterator(vec.begin()), std::make_move_iterator(vec.end()));
        }
        tm.clear();
    }

    std::vector<uint64_t> keys;
    keys.reserve(merged.size());
    for (const auto &kv : merged) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end());

    // Build sorted index + write .m11m v1 file
    struct IdxEntry { uint64_t key, offset; uint32_t size, feat_count; };
    std::vector<IdxEntry> idx;
    idx.reserve(keys.size());
    const uint64_t HEADER_SZ = 48;
    uint64_t cur_off = HEADER_SZ + uint64_t(keys.size()) * 24ULL;
    uint64_t lvl1_cnt = 0, lvl2_cnt = 0;

    for (uint64_t k : keys) {
        auto &feats = merged[k];
        std::sort(feats.begin(), feats.end(), [](const TileFeat &a, const TileFeat &b) { return a.kind < b.kind; });
        uint32_t sz = 0;
        for (const auto &f : feats) sz += uint32_t(f.data.size());
        idx.push_back({k, cur_off, sz, uint32_t(feats.size())});
        cur_off += sz;
        if ((k >> 32) == 1) lvl1_cnt++; else lvl2_cnt++;
    }

    FILE *of = std::fopen(out_path, "wb");
    if (!of) { std::perror("fopen output"); return 1; }
    // 48-byte Header
    struct __attribute__((packed)) M11Header {
        char magic[4];
        uint16_t ver, flags;
        uint32_t tile_count, reserved;
        uint64_t index_off;
        int32_t min_lon, max_lon, min_lat, max_lat;
        uint64_t pad;
    } hdr = {{'M','1','1','M'}, 1, 0, uint32_t(idx.size()), 0, HEADER_SZ,
             g_min_lon, g_max_lon, g_min_lat, g_max_lat, 0};
    std::fwrite(&hdr, 1, sizeof(hdr), of);
    for (const auto &e : idx) {
        std::fwrite(&e, 1, sizeof(e), of);
    }
    for (uint64_t k : keys) {
        const auto &feats = merged[k];
        for (const auto &f : feats) {
            std::fwrite(f.data.data(), 1, f.data.size(), of);
        }
    }
    std::fclose(of);

    std::printf("OK: wrote %s (%.2f MB) | tiles=%zu (LVL1=%llu, LVL2=%llu)\n",
                out_path, double(cur_off) / (1024.0 * 1024.0), keys.size(),
                (unsigned long long)lvl1_cnt, (unsigned long long)lvl2_cnt);
    return 0;
}
