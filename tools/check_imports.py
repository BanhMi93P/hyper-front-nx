"""Check exact symbol resolution coverage for libUE4.so + libc++_shared.so."""
import re
import struct
import zipfile
from pathlib import Path

ROOT = Path(r"e:\!port\Hyper_Front_Offline")
UE4_PATH = ROOT / "data" / "staged" / "lib" / "arm64-v8a" / "libUE4.so"
APK_PATH = ROOT / "Hyper_Front_Offline_V3_13_Hotfix4.apk"


def parse_elf_syms(data: bytes):
    e_phoff = struct.unpack_from("<Q", data, 32)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    loads = []
    dyn_off = dyn_sz = 0
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", data, e_phoff + i * e_phentsize
        )
        if p_type == 1:
            loads.append((p_flags, p_offset, p_vaddr, p_filesz, p_memsz))
        elif p_type == 2:
            dyn_off, dyn_sz = p_offset, p_filesz

    def va2off(va):
        for _, po, pv, pf, _ in loads:
            if pv <= va < pv + pf:
                return po + (va - pv)
        return None

    strtab = strsz = symtab = jmprel = pltsz = rela = relasz = 0
    for pos in range(dyn_off, dyn_off + dyn_sz, 16):
        tag, val = struct.unpack_from("<qQ", data, pos)
        if tag == 0:
            break
        elif tag == 5:
            strtab = val
        elif tag == 10:
            strsz = val
        elif tag == 6:
            symtab = val
        elif tag == 23:
            jmprel = val
        elif tag == 2:
            pltsz = val
        elif tag == 7:
            rela = val
        elif tag == 8:
            relasz = val

    stroff = va2off(strtab)
    symoff = va2off(symtab)
    dynstr = data[stroff:stroff + strsz]

    def gstr(idx):
        e = dynstr.find(b"\x00", idx)
        return dynstr[idx:e].decode("ascii", errors="ignore") if e != -1 else ""

    und = set()
    for va, sz in [(jmprel, pltsz), (rela, relasz)]:
        if not va or not sz:
            continue
        off = va2off(va)
        for p in range(off, off + sz, 24):
            r_off, r_info, r_add = struct.unpack_from("<QQq", data, p)
            if (r_info & 0xFFFFFFFF) in (1026, 1025, 257):
                sidx = r_info >> 32
                st_name, _, _, st_shndx = struct.unpack_from("<IBBH", data, symoff + sidx * 24)
                if st_shndx == 0:
                    und.add(gstr(st_name))

    exp = set()
    n = (stroff - symoff) // 24
    for i in range(1, n):
        st_name, _, _, st_shndx = struct.unpack_from("<IBBH", data, symoff + i * 24)
        if st_shndx != 0 and st_name < strsz:
            exp.add(gstr(st_name))
    return und, exp


def collect_table_names(paths):
    found = set()
    pat = re.compile(r'\{\s*"([^"]+)"\s*,')
    for p in paths:
        if p.exists():
            txt = p.read_text(encoding="utf-8", errors="replace")
            found.update(pat.findall(txt))
    return found


def main():
    ue4_und, _ = parse_elf_syms(UE4_PATH.read_bytes())
    with zipfile.ZipFile(APK_PATH) as z:
        cpp_und, cpp_exp = parse_elf_syms(z.read("lib/arm64-v8a/libc++_shared.so"))

    src = ROOT / "source"
    registered = collect_table_names([
        src / "hf_imports.c",
        src / "hf_bionic_table.inc",
        src / "libc_shim.c",
        src / "android_ndk_shim.c",
        src / "dkgles3" / "dk_egl.c",
        src / "dkgles3" / "dk_ue4_ext.c",
    ])
    provided = cpp_exp | registered

    all_und = ue4_und | cpp_und
    missing = sorted(all_und - provided)
    resolved = len(all_und) - len(missing)
    pct = 100.0 * resolved / max(1, len(all_und))
    print(f"libUE4.so UND: {len(ue4_und)} | libc++_shared.so UND: {len(cpp_und)} | Combined unique: {len(all_und)}")
    print(f"Resolved: {resolved}/{len(all_und)} ({pct:.2f}%) | Missing: {len(missing)}")
    if missing:
        print("Missing symbols (first 60):", ", ".join(missing[:60]))
        return 1
    print("PERFECT: 100% of libUE4.so + libc++_shared.so imports are resolved!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
