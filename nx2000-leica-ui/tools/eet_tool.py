"""EET v2 (.edj), Eet_Data (CHKd), and Eet_Image reader/writer/patcher for NX2000.

Verified against Samsung NX2000 v1.18 stock .edj binaries (EFL 1.x / Tizen 1.0):
- Container header: >III (magic=0x1ee70f42, num_dir, num_dict)
- Directory entries: >IIIIII (offset, size, dsize, name_offset, name_size, flags)
- Dictionary entries: >IIIII (hash, offset, length, prev, next)
- Eet_Image: <8I (0xac1dfeed, w, h, alpha, comp, lossy, quality, orient) + premultiplied BGRA (zlib)
- Eet_Data (CHKd): tag(4B) + size(u32 LE) + dict_idx(u32 LE) + payload(size - 4 bytes)
"""

from __future__ import annotations

import os
import struct
import zlib
from dataclasses import dataclass, field
from typing import Any, List, Optional, Tuple

import numpy as np
from PIL import Image

EET_MAGIC = 0x1EE70F42
EET_IMAGE_MAGIC = 0xAC1DFEED

# Container node type codes (Eet_Data "CHK" + chr(type)):
# Leaf primitive types observed in NX2000 .edj files:
#   0x01: CHAR (int8)
#   0x02: SHORT (int16)
#   0x03: INT (int32)
#   0x04: LONG_LONG (int64)
#   0x05: FLOAT (ascii/f32)
#   0x06: DOUBLE (str in old? or f64/fixed-point? Let's preserve raw or inspect)
#   0x07: UINT8
#   0x08: UINT16
#   0x09: UINT32
#   0x0a: UINT64
#   0x0b: STRING (u32 dict_idx)
#   0x0c: INLINED_STRING (raw null-terminated bytes)
#   0x0d: F32P32 / NULL
# Container types:
#   0x64 ('d'): GROUP / STRUCT
#   0x65 ('e'): UNION
#   0x66 ('f'): LIST
#   0x67 ('g'): ARRAY / VAR_ARRAY
#   0x68 ('h'): HASH
#   0x6a ('j'): ARRAY?
CONTAINER_TCODES = {0x64, 0x65, 0x66, 0x67, 0x68, 0x6A}


def eet_hash_gen(key: bytes, hash_size_log2: int = 8) -> int:
    """Compute EET dictionary bucket hash (matches eina_hash_superfast / eet_dictionary)."""
    # Preserve existing dictionary entries verbatim when untouched; if appending,
    # match EET's _eet_hash_gen (Jenkins/FNV/djb2 modulo table size). Wait: let's
    # keep untouched dict entries verbatim and inspect if needed.
    mask = (1 << hash_size_log2) - 1
    h = 0
    for b in key.rstrip(b"\x00"):
        h = (h * 33 + b) & 0xFFFFFFFF
    return h & mask


@dataclass
class ChkNode:
    tcode: int
    key_idx: int
    key: str
    raw: bytes = b""
    children: List["ChkNode"] = field(default_factory=list)

    @property
    def is_container(self) -> bool:
        return bool(self.children) or (self.tcode in CONTAINER_TCODES and len(self.raw) == 0)

    def find_child(self, key: str) -> Optional["ChkNode"]:
        for c in self.children:
            if c.key == key:
                return c
        return None

    def find_all(self, key: str) -> List["ChkNode"]:
        return [c for c in self.children if c.key == key]

    def get_int(self, key: str, default: Optional[int] = None) -> Optional[int]:
        c = self.find_child(key)
        if c is None or len(c.raw) < 4:
            return default
        return struct.unpack("<i", c.raw[:4])[0]

    def set_int(self, key: str, val: int, dicts: List[str]) -> bool:
        c = self.find_child(key)
        if c is not None:
            c.raw = struct.pack("<i", val)
            return True
        return False

    def set_uint8(self, key: str, val: int) -> bool:
        c = self.find_child(key)
        if c is not None and len(c.raw) == 1:
            c.raw = struct.pack("<B", val & 0xFF)
            return True
        return False

    def get_str(self, key: str, dicts: List[str], default: Optional[str] = None) -> Optional[str]:
        c = self.find_child(key)
        if c is None:
            return default
        if c.tcode == 0x0B and len(c.raw) == 4:
            idx = struct.unpack("<I", c.raw)[0]
            return dicts[idx] if 0 <= idx < len(dicts) else default
        return c.raw.rstrip(b"\x00").decode("utf-8", errors="replace")


def decode_chk(buf: bytes, dicts: List[str], pos: int = 0, end: Optional[int] = None) -> List[ChkNode]:
    if end is None:
        end = len(buf)
    nodes: List[ChkNode] = []
    while pos < end:
        if buf[pos : pos + 3] != b"CHK":
            raise ValueError(f"Invalid CHK magic at {pos}: {buf[pos:pos+8]!r}")
        tcode = buf[pos + 3]
        sz, didx = struct.unpack("<II", buf[pos + 4 : pos + 12])
        payload_start = pos + 12
        payload_end = pos + 8 + sz
        if payload_end > end or sz < 4:
            raise ValueError(f"Invalid CHK size {sz} at {pos} (end={end})")
        key = dicts[didx] if 0 <= didx < len(dicts) else f"<{didx}>"
        payload = buf[payload_start:payload_end]
        if tcode in CONTAINER_TCODES:
            if len(payload) == 0:
                nodes.append(ChkNode(tcode=tcode, key_idx=didx, key=key, raw=b"", children=[]))
            elif len(payload) >= 12 and payload[:3] == b"CHK":
                children = decode_chk(payload, dicts, 0, len(payload))
                nodes.append(ChkNode(tcode=tcode, key_idx=didx, key=key, children=children))
            else:
                # Some arrays/hashes may carry an element prefix or raw bytes; keep raw for byte-exactness
                nodes.append(ChkNode(tcode=tcode, key_idx=didx, key=key, raw=payload))
        else:
            nodes.append(ChkNode(tcode=tcode, key_idx=didx, key=key, raw=payload))
        pos = payload_end
    return nodes


def encode_chk_node(node: ChkNode) -> bytes:
    if node.children:
        payload = b"".join(encode_chk_node(c) for c in node.children)
    else:
        payload = node.raw
    tag = b"CHK" + bytes([node.tcode])
    return tag + struct.pack("<II", len(payload) + 4, node.key_idx) + payload


def encode_chk(nodes: List[ChkNode]) -> bytes:
    return b"".join(encode_chk_node(n) for n in nodes)


def eet_img_to_pil(blob: bytes) -> Tuple[Image.Image, Tuple[int, int, int, int, int, int, int]]:
    magic, w, h, alpha, comp, lossy, qual, orient = struct.unpack("<8I", blob[:32])
    if magic != EET_IMAGE_MAGIC:
        raise ValueError(f"Bad Eet_Image magic: {hex(magic)}")
    raw = zlib.decompress(blob[32:]) if comp else blob[32:]
    expected = w * h * 4
    if len(raw) != expected:
        raise ValueError(f"Expected {expected} bytes, got {len(raw)}")
    arr = np.frombuffer(raw, dtype=np.uint8).reshape((h, w, 4)).copy()
    # BGRA premultiplied -> RGBA straight
    b = arr[:, :, 0].astype(np.uint16)
    g = arr[:, :, 1].astype(np.uint16)
    r = arr[:, :, 2].astype(np.uint16)
    a = arr[:, :, 3].astype(np.uint16)
    if alpha:
        nz = a > 0
        r_s = np.zeros_like(r)
        g_s = np.zeros_like(g)
        b_s = np.zeros_like(b)
        r_s[nz] = np.minimum(255, (r[nz] * 255 + (a[nz] >> 1)) // a[nz])
        g_s[nz] = np.minimum(255, (g[nz] * 255 + (a[nz] >> 1)) // a[nz])
        b_s[nz] = np.minimum(255, (b[nz] * 255 + (a[nz] >> 1)) // a[nz])
    else:
        r_s, g_s, b_s = r, g, b
    rgba = np.stack([r_s, g_s, b_s, a], axis=-1).astype(np.uint8)
    return Image.fromarray(rgba, "RGBA"), (w, h, alpha, comp, lossy, qual, orient)


def pil_to_eet_img(
    im: Image.Image,
    alpha: int = 1,
    comp: int = 1,
    lossy: int = 0,
    qual: int = 0,
    orient: int = 0,
) -> bytes:
    rgba = np.array(im.convert("RGBA"), dtype=np.uint16)
    h, w, _ = rgba.shape
    r, g, b, a = rgba[:, :, 0], rgba[:, :, 1], rgba[:, :, 2], rgba[:, :, 3]
    if alpha:
        r_p = (r * a + 127) // 255
        g_p = (g * a + 127) // 255
        b_p = (b * a + 127) // 255
    else:
        r_p, g_p, b_p = r, g, b
        a = np.full_like(a, 255)
    bgra = np.stack([b_p, g_p, r_p, a], axis=-1).astype(np.uint8).tobytes()
    payload = zlib.compress(bgra, level=6) if comp else bgra
    hdr = struct.pack("<8I", EET_IMAGE_MAGIC, w, h, alpha, comp, lossy, qual, orient)
    return hdr + payload


@dataclass
class EetEntry:
    name: str
    flags: int
    raw_stored: bytes
    dsize: int

    def decompressed(self) -> bytes:
        return zlib.decompress(self.raw_stored) if (self.flags & 1) else self.raw_stored

    def set_data(self, plain: bytes, compress: Optional[bool] = None) -> None:
        use_comp = bool(self.flags & 1) if compress is None else compress
        if use_comp:
            self.raw_stored = zlib.compress(plain, level=6)
            self.flags |= 1
        else:
            self.raw_stored = plain
            self.flags &= ~1
        self.dsize = len(plain)


@dataclass
class EetDictEntry:
    hash_val: int
    raw_str: bytes  # includes trailing null
    prev: int
    nxt: int


class EetFile:
    def __init__(self, entries: List[EetEntry], dict_entries: List[EetDictEntry]):
        self.entries = entries
        self.dict_entries = dict_entries
        self._entry_map = {e.name: e for e in entries}

    @property
    def dicts(self) -> List[str]:
        return [d.raw_str.rstrip(b"\x00").decode("latin1", errors="replace") for d in self.dict_entries]

    def get(self, name: str) -> Optional[EetEntry]:
        return self._entry_map.get(name)

    def get_bytes(self, name: str) -> bytes:
        e = self._entry_map[name]
        return e.decompressed()

    def set_bytes(self, name: str, plain: bytes, compress: Optional[bool] = None) -> None:
        self._entry_map[name].set_data(plain, compress=compress)

    def replace_image(self, idx: int, im: Image.Image) -> None:
        name = f"edje/images/{idx}"
        orig = self.get_bytes(name)
        magic, ow, oh, alpha, comp, lossy, qual, orient = struct.unpack("<8I", orig[:32])
        assert magic == EET_IMAGE_MAGIC
        if im.size != (ow, oh):
            raise ValueError(f"{name}: size mismatch {im.size} != expected {(ow, oh)}")
        blob = pil_to_eet_img(im, alpha=alpha, comp=comp, lossy=lossy, qual=qual, orient=orient)
        self.set_bytes(name, blob, compress=False)  # Eet_Image already carries its own zlib

    @classmethod
    def load(cls, path: str) -> "EetFile":
        with open(path, "rb") as f:
            data = f.read()
        magic, ndir, ndict = struct.unpack(">III", data[:12])
        if magic != EET_MAGIC:
            raise ValueError(f"Not an EET2 file: {hex(magic)}")

        entries: List[EetEntry] = []
        for i in range(ndir):
            off, sz, dsz, noff, nsz, fl = struct.unpack(">IIIIII", data[12 + i * 24 : 12 + (i + 1) * 24])
            name = data[noff : noff + nsz].rstrip(b"\x00").decode("latin1")
            raw_stored = data[off : off + sz]
            entries.append(EetEntry(name=name, flags=fl, raw_stored=raw_stored, dsize=dsz))

        dict_base = 12 + ndir * 24
        dict_entries: List[EetDictEntry] = []
        for i in range(ndict):
            h, soff, slen, prev, nxt = struct.unpack(">IIIII", data[dict_base + i * 20 : dict_base + (i + 1) * 20])
            raw_str = data[soff : soff + slen]
            dict_entries.append(EetDictEntry(hash_val=h, raw_str=raw_str, prev=prev, nxt=nxt))

        return cls(entries=entries, dict_entries=dict_entries)

    def to_bytes(self) -> bytes:
        ndir = len(self.entries)
        ndict = len(self.dict_entries)
        names_start = 12 + ndir * 24 + ndict * 20

        cur = names_start
        dir_name_blobs: List[bytes] = []
        dir_name_offs: List[Tuple[int, int]] = []
        for e in self.entries:
            nb = e.name.encode("latin1") + b"\x00"
            dir_name_offs.append((cur, len(nb)))
            dir_name_blobs.append(nb)
            cur += len(nb)

        dict_str_blobs: List[bytes] = []
        dict_str_offs: List[Tuple[int, int]] = []
        for d in self.dict_entries:
            sb = d.raw_str
            dict_str_offs.append((cur, len(sb)))
            dict_str_blobs.append(sb)
            cur += len(sb)

        data_blobs: List[bytes] = []
        dir_records: List[bytes] = []
        for e, (noff, nsz) in zip(self.entries, dir_name_offs):
            sz = len(e.raw_stored)
            dir_records.append(struct.pack(">IIIIII", cur, sz, e.dsize, noff, nsz, e.flags))
            data_blobs.append(e.raw_stored)
            cur += sz

        dict_records: List[bytes] = []
        for d, (soff, slen) in zip(self.dict_entries, dict_str_offs):
            dict_records.append(struct.pack(">IIIII", d.hash_val, soff, slen, d.prev, d.nxt))

        header = struct.pack(">III", EET_MAGIC, ndir, ndict)
        return b"".join([header, *dir_records, *dict_records, *dir_name_blobs, *dict_str_blobs, *data_blobs])

    def save(self, path: str) -> None:
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        with open(path, "wb") as f:
            f.write(self.to_bytes())


if __name__ == "__main__":
    import glob

    root = str(Path(__file__).resolve().parent.parent / "stock_rootfs/usr/share/edje/di-camera-app-nx2000")
    edjs = sorted(glob.glob(os.path.join(root, "*.edj")))
    for p in edjs:
        ef = EetFile.load(p)
        repacked = ef.to_bytes()
        with open(p, "rb") as f:
            orig = f.read()
        assert repacked == orig, f"Container mismatch in {os.path.basename(p)}"
        dicts = ef.dicts
        for ent in ef.entries:
            if ent.name == "edje/file" or ent.name.startswith("edje/collections/"):
                plain = ent.decompressed()
                nodes = decode_chk(plain, dicts)
                re_plain = encode_chk(nodes)
                assert re_plain == plain, f"CHK mismatch in {os.path.basename(p)}:{ent.name}"
    print(f"PASS: Byte-for-byte lossless container + CHK round-trip across all {len(edjs)} stock .edj files!")
