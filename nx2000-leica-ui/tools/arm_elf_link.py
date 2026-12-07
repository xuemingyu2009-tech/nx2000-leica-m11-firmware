#!/usr/bin/env python3
"""Minimal pure-Python static ARMv7 (EABI5 soft-float) ELF32 linker.

Links a single clang-compiled relocatable ELF32 ARM object (`-marm -ffreestanding`)
into a self-contained static Linux ARM EABI5 executable (`ET_EXEC`).
"""

import struct
import sys
from typing import Dict, List, Tuple


SHT_PROGBITS = 1
SHT_SYMTAB = 2
SHT_STRTAB = 3
SHT_NOBITS = 8
SHT_REL = 9

SHF_ALLOC = 0x2

STT_SECTION = 3
SHN_UNDEF = 0
SHN_ABS = 0xFFF1
SHN_COMMON = 0xFFF2

R_ARM_NONE = 0
R_ARM_PC24 = 1
R_ARM_ABS32 = 2
R_ARM_REL32 = 3
R_ARM_CALL = 28
R_ARM_JUMP24 = 29
R_ARM_V4BX = 40
R_ARM_PREL31 = 42
R_ARM_MOVW_ABS_NC = 43
R_ARM_MOVT_ABS = 44

BASE_VADDR = 0x00010000


def align_up(val: int, align: int) -> int:
    if align <= 1:
        return val
    return (val + align - 1) & ~(align - 1)


def cstr(blob: bytes, off: int) -> str:
    end = blob.find(b"\x00", off)
    if end < 0:
        end = len(blob)
    return blob[off:end].decode("utf-8", errors="replace")


def link_arm_elf(obj_path: str, out_path: str, entry_sym: str = "_start") -> None:
    raw = open(obj_path, "rb").read()
    (
        e_ident,
        e_type,
        e_machine,
        e_version,
        e_entry,
        e_phoff,
        e_shoff,
        e_flags,
        e_ehsize,
        e_phentsize,
        e_phnum,
        e_shentsize,
        e_shnum,
        e_shstrndx,
    ) = struct.unpack("<16sHHIIIIIHHHHHH", raw[:52])

    assert e_ident[:4] == b"\x7fELF" and e_ident[4] == 1 and e_ident[5] == 1, "Not ELF32 LSB"
    assert e_machine == 40, f"Not ARM ELF (e_machine={e_machine})"
    assert e_type == 1, f"Expected ET_REL, got {e_type}"

    shdrs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        fields = struct.unpack("<10I", raw[off : off + 40])
        shdrs.append(
            {
                "idx": i,
                "sh_name": fields[0],
                "sh_type": fields[1],
                "sh_flags": fields[2],
                "sh_addr": fields[3],
                "sh_offset": fields[4],
                "sh_size": fields[5],
                "sh_link": fields[6],
                "sh_info": fields[7],
                "sh_addralign": fields[8],
                "sh_entsize": fields[9],
            }
        )

    shstr = raw[shdrs[e_shstrndx]["sh_offset"] : shdrs[e_shstrndx]["sh_offset"] + shdrs[e_shstrndx]["sh_size"]]
    for s in shdrs:
        s["name"] = cstr(shstr, s["sh_name"])

    symtab_sec = next(s for s in shdrs if s["sh_type"] == SHT_SYMTAB)
    strtab_sec = shdrs[symtab_sec["sh_link"]]
    strtab = raw[strtab_sec["sh_offset"] : strtab_sec["sh_offset"] + strtab_sec["sh_size"]]

    syms = []
    n_syms = symtab_sec["sh_size"] // 16
    for i in range(n_syms):
        off = symtab_sec["sh_offset"] + i * 16
        st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack("<IIIBBH", raw[off : off + 16])
        syms.append(
            {
                "idx": i,
                "name": cstr(strtab, st_name),
                "st_value": st_value,
                "st_size": st_size,
                "st_type": st_info & 0xF,
                "st_bind": st_info >> 4,
                "st_shndx": st_shndx,
            }
        )

    # Separate allocated PROGBITS (prog + rodata + data) from NOBITS (.bss)
    alloc_prog: List[dict] = []
    alloc_nobits: List[dict] = []
    for s in shdrs:
        if not (s["sh_flags"] & SHF_ALLOC):
            continue
        if s["name"].startswith(".ARM.ex"):
            continue
        if s["sh_type"] == SHT_NOBITS:
            alloc_nobits.append(s)
        else:
            alloc_prog.append(s)

    # Order .text first, then .rodata*, then .data*
    def sec_rank(s: dict) -> Tuple[int, int]:
        nm = s["name"]
        if nm.startswith(".text"):
            return (0, s["idx"])
        if nm.startswith(".rodata"):
            return (1, s["idx"])
        return (2, s["idx"])

    alloc_prog.sort(key=sec_rank)

    # Lay out file image starting at 0x100 (after Ehdr+Phdr)
    cursor = 0x100
    sec_vaddr: Dict[int, int] = {}
    sec_foff: Dict[int, int] = {}
    for s in alloc_prog:
        align = max(4, s["sh_addralign"])
        cursor = align_up(cursor, align)
        sec_foff[s["idx"]] = cursor
        sec_vaddr[s["idx"]] = BASE_VADDR + cursor
        cursor += s["sh_size"]

    filesz = cursor
    memsz = cursor

    for s in alloc_nobits:
        align = max(4, s["sh_addralign"])
        memsz = align_up(memsz, align)
        sec_vaddr[s["idx"]] = BASE_VADDR + memsz
        memsz += s["sh_size"]

    # Place any SHN_COMMON symbols into .bss tail
    common_vaddr: Dict[int, int] = {}
    for sym in syms:
        if sym["st_shndx"] == SHN_COMMON:
            align = max(4, sym["st_value"])
            memsz = align_up(memsz, align)
            common_vaddr[sym["idx"]] = BASE_VADDR + memsz
            memsz += sym["st_size"]

    # Build mutable image buffer of size `filesz`
    img = bytearray(filesz)
    for s in alloc_prog:
        fo = sec_foff[s["idx"]]
        so = s["sh_offset"]
        sz = s["sh_size"]
        img[fo : fo + sz] = raw[so : so + sz]

    def sym_addr(sym: dict) -> int:
        shndx = sym["st_shndx"]
        if shndx == SHN_UNDEF:
            raise ValueError(f"Unresolved external symbol: {sym['name']}")
        if shndx == SHN_ABS:
            return sym["st_value"]
        if shndx == SHN_COMMON:
            return common_vaddr[sym["idx"]]
        if shndx not in sec_vaddr:
            raise ValueError(f"Symbol {sym['name']} in non-allocated section {shndx}")
        return sec_vaddr[shndx] + sym["st_value"]

    # Apply SHT_REL relocations for allocated sections
    for rsec in shdrs:
        if rsec["sh_type"] != SHT_REL:
            continue
        target_idx = rsec["sh_info"]
        if target_idx not in sec_foff:
            continue
        t_foff = sec_foff[target_idx]
        t_vaddr = sec_vaddr[target_idx]
        n_rel = rsec["sh_size"] // 8
        for i in range(n_rel):
            roff = rsec["sh_offset"] + i * 8
            r_offset, r_info = struct.unpack("<II", raw[roff : roff + 8])
            r_sym = r_info >> 8
            r_type = r_info & 0xFF
            if r_type in (R_ARM_NONE, R_ARM_V4BX):
                continue

            P = t_vaddr + r_offset
            F = t_foff + r_offset
            S = sym_addr(syms[r_sym])
            word = struct.unpack_from("<I", img, F)[0]

            if r_type == R_ARM_ABS32:
                A = struct.unpack_from("<i", img, F)[0]
                struct.pack_into("<I", img, F, (S + A) & 0xFFFFFFFF)
            elif r_type == R_ARM_REL32:
                A = struct.unpack_from("<i", img, F)[0]
                struct.pack_into("<I", img, F, (S + A - P) & 0xFFFFFFFF)
            elif r_type in (R_ARM_PC24, R_ARM_CALL, R_ARM_JUMP24):
                imm24 = word & 0x00FFFFFF
                if imm24 & 0x00800000:
                    imm24 -= 0x01000000
                A = imm24 << 2
                disp = (S + A - P) >> 2
                if disp < -0x800000 or disp > 0x7FFFFF:
                    raise ValueError(f"Branch out of range for {syms[r_sym]['name']}")
                new_word = (word & 0xFF000000) | (disp & 0x00FFFFFF)
                struct.pack_into("<I", img, F, new_word)
            elif r_type in (R_ARM_MOVW_ABS_NC, R_ARM_MOVT_ABS):
                imm4 = (word >> 16) & 0xF
                imm12 = word & 0xFFF
                A = (imm4 << 12) | imm12
                if A & 0x8000:
                    A -= 0x10000
                val = (S + A) & 0xFFFFFFFF
                imm16 = (val >> 16) if r_type == R_ARM_MOVT_ABS else (val & 0xFFFF)
                new_word = (word & 0xFFF0F000) | (((imm16 >> 12) & 0xF) << 16) | (imm16 & 0xFFF)
                struct.pack_into("<I", img, F, new_word)
            else:
                raise ValueError(f"Unsupported ARM relocation type {r_type} for {syms[r_sym]['name']}")

    entry_vaddr = sym_addr(next(s for s in syms if s["name"] == entry_sym))

    # Write ELF32 header + single RWX PT_LOAD program header
    ehdr = struct.pack(
        "<16sHHIIIIIHHHHHH",
        b"\x7fELF\x01\x01\x01\x00" + b"\x00" * 8,
        2,  # ET_EXEC
        40,  # EM_ARM
        1,  # EV_CURRENT
        entry_vaddr,
        52,  # e_phoff
        0,  # e_shoff
        0x05000200,  # EF_ARM_EABI_VER5 | EF_ARM_SOFT_FLOAT
        52,  # e_ehsize
        32,  # e_phentsize
        1,  # e_phnum
        40,
        0,
        0,
    )
    phdr = struct.pack(
        "<8I",
        1,  # PT_LOAD
        0,  # p_offset
        BASE_VADDR,
        BASE_VADDR,
        filesz,
        memsz,
        7,  # PF_R | PF_W | PF_X
        0x1000,
    )
    img[0:52] = ehdr
    img[52:84] = phdr

    with open(out_path, "wb") as f:
        f.write(img)
    import os
    os.chmod(out_path, 0o755)
    print(f"Linked {out_path}: entry=0x{entry_vaddr:08x}, filesz={filesz}, memsz={memsz}")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(f"Usage: {sys.argv[0]} input.o output_elf [entry_sym]")
    link_arm_elf(sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "_start")
