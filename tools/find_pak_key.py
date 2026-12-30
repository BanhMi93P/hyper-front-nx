"""Locate & mathematically verify Hyper Front Offline V3.13 UE4.25 PAK AES-256 key."""
import base64
import hashlib
import re
import struct
import subprocess
import zipfile
from pathlib import Path

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

ROOT = Path(r"e:\!port\Hyper_Front_Offline")
APK = ROOT / "Hyper_Front_Offline_V3_13_Hotfix4.apk"
UE4 = ROOT / "data" / "staged" / "lib" / "arm64-v8a" / "libUE4.so"
OBJDUMP = r"C:\devkitPro\devkitA64\bin\aarch64-none-elf-objdump.exe"
TMP = ROOT / ".tmp"


def get_pakchunk101_index():
    with zipfile.ZipFile(APK) as z:
        info = z.getinfo("assets/main.obb.png")
        with open(APK, "rb") as fp:
            fp.seek(info.header_offset)
            lh = fp.read(30)
            fn_len, ex_len = struct.unpack_from("<HH", lh, 26)
            obb_off = info.header_offset + 30 + fn_len + ex_len
            fp.seek(obb_off + info.file_size - 65536)
            tail = fp.read(65536)
            eocd = tail.rfind(b"PK\x05\x06")
            cd_size, cd_off = struct.unpack_from("<II", tail, eocd + 12)
            fp.seek(obb_off + cd_off)
            cd = fp.read(cd_size)
            pos = 0
            while pos < len(cd) and cd[pos:pos + 4] == b"PK\x01\x02":
                _, uncomp_sz, flen, elen, clen = struct.unpack_from("<IIHHH", cd, pos + 20)
                lhoff, = struct.unpack_from("<I", cd, pos + 42)
                fname = cd[pos + 46:pos + 46 + flen].decode("utf-8", errors="replace")
                if fname.endswith("pakchunk101-Android_ASTC.pak"):
                    fp.seek(obb_off + lhoff)
                    ilh = fp.read(30)
                    ifn, iex = struct.unpack_from("<HH", ilh, 26)
                    pak_start = obb_off + lhoff + 30 + ifn + iex
                    fp.seek(pak_start + uncomp_sz - 205)
                    footer = fp.read(205)
                    magic, ver, idx_off, idx_sz = struct.unpack_from("<IIQQ", footer, 0)
                    idx_sha1 = footer[24:44]
                    fp.seek(pak_start + idx_off)
                    idx_ct = fp.read(idx_sz)
                    return ver, idx_off, idx_sz, idx_sha1, idx_ct
                pos += 46 + flen + elen + clen
    raise RuntimeError("pakchunk101 not found")


def test_key(key32: bytes, idx_ct: bytes, idx_sha1: bytes) -> bool:
    if len(key32) != 32:
        return False
    # Fast check on first 16 bytes
    dec16 = Cipher(algorithms.AES(key32), modes.ECB()).decryptor().update(idx_ct[:16])
    mlen, = struct.unpack_from("<i", dec16, 0)
    if not (3 <= mlen <= 32 and dec16[4:7] == b"../"):
        return False
    dec_all = Cipher(algorithms.AES(key32), modes.ECB()).decryptor().update(idx_ct)
    sha1 = hashlib.sha1(dec_all).digest()
    ok = sha1 == idx_sha1
    print(f"CANDIDATE KEY: 0x{key32.hex().upper()} | sha1_match={ok} | head={dec_all[:32]!r}")
    return ok


def main():
    ver, idx_off, idx_sz, idx_sha1, idx_ct = get_pakchunk101_index()
    print(f"pakchunk101: ver={ver} idx_sz={idx_sz} sha1={idx_sha1.hex()}")

    raw = bytearray(UE4.read_bytes())
    e_entry, e_phoff, e_shoff, e_flags = struct.unpack_from("<QQQI", raw, 24)
    lut = bytes((((b >> 5) | (b << 3)) & 0xFF) ^ 0x37 for b in range(256))
    raw[e_flags:e_flags + e_entry] = raw[e_flags:e_flags + e_entry].translate(lut)
    e_phentsize, e_phnum = struct.unpack_from("<HH", raw, 54)
    loads = []
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", raw, e_phoff + i * e_phentsize
        )
        if p_type == 1:
            loads.append((p_flags, p_offset, p_vaddr, p_filesz, p_memsz))

    def va2off(va):
        for _, po, pv, pf, _ in loads:
            if pv <= va < pv + pf:
                return po + (va - pv)
        return None

    def dis(label, va, length):
        off = va2off(va)
        if off is None:
            return
        tmp = TMP / f"dk_{va:x}.bin"
        tmp.write_bytes(raw[off:off + length])
        res = subprocess.run([OBJDUMP, "-D", "-b", "binary", "-m", "aarch64", f"--adjust-vma=0x{va:x}", str(tmp)], capture_output=True, text=True)
        tmp.unlink(missing_ok=True)
        print(f"=== {label} ===")
        for ln in res.stdout.splitlines()[6:70]:
            if ln.strip():
                print(ln)

    # 1. Check references to 0x789095c..0x7890d14 delegate & key getter functions
    for fn_va in (0x789095c, 0x7890ab0, 0x7890b20, 0x7890b8c, 0x7890d14):
        dis(f"Key func 0x{fn_va:x}", fn_va, 0x100)

    # 2. Check all 32-byte aligned & unaligned windows in LOAD[0] near Crypto strings or 0x789095c refs
    # Also scan INIT_ARRAY / .data (LOAD[2] and LOAD[3]) for base64 or hex strings
    # 3. Search ALL functions in .text that store/bind into 0xae97690 (GetPakEncryptionKeyDelegate)!
    fl, po, pv, pf, _ = loads[1]
    text = bytes(raw[po:po + pf])
    store_sites = []
    for off in range(0, len(text) - 16, 4):
        w, = struct.unpack_from("<I", text, off)
        if (w & 0x9F000000) == 0x90000000:
            immlo = (w >> 29) & 3
            immhi = (w >> 5) & 0x7FFFF
            imm = (immhi << 2) | immlo
            if imm & (1 << 20): imm -= (1 << 21)
            va = pv + off
            if ((va & ~0xFFF) + (imm << 12)) == 0xae97000:
                reg = w & 31
                for k in range(1, 6):
                    w2, = struct.unpack_from("<I", text, off + k * 4)
                    # Check LDR/STR/ADD with offset 0x690 (0x690/8 = 0xd2) or 0x698 (0xd3)
                    if (w2 & 0xFFC00000) in (0xF9000000, 0xF9400000, 0xB9000000, 0xB9400000, 0x91000000):
                        imm12 = (w2 >> 10) & 0xFFF
                        if (imm12 in (0xd2, 0xd3, 0x690, 0x698, 0x1a6)) and (((w2 >> 5) & 31) == reg):
                            store_sites.append((hex(va), hex(w2)))
                            break
    print(f"\nSites touching 0xae97690/0x698 ({len(store_sites)}):", store_sites[:30])

    # 4. Also check pakchunk0-Zuzong_999_P.pak & zuzong_*.py for any key hints
    for p in (ROOT / "data" / "remote").glob("zuzong_*.py"):
        txt = p.read_text(encoding="utf-8", errors="replace")
        for m in re.finditer(r"aes|crypto|encrypt|pak.*key|0x[0-9a-fA-F]{32,64}", txt, re.IGNORECASE):
            s0 = max(0, m.start() - 20)
            s1 = min(len(txt), m.end() + 40)
            print(f"[{p.name}] {txt[s0:s1]!r}")

    # 5. Check known NetEase Hyper Front / Project M / Tianqi keys AND test raw 32-byte sliding scan?
    # Wait: test ALL 32-byte strings with high entropy in LOAD[0] (around 0x2000000..0x2700000) — only ~100k checks? No, first check code xrefs above!
    # Check 4-byte aligned scan of LOAD[0] for raw 32-byte key is only ~15M ops -> too slow in pure Python, check xrefs first!
    # Also scan for 64-char hex strings in ALL of raw (not just dec_ro!)
    for m in re.finditer(rb"[0-9A-Fa-f]{64}", raw):
        hx = m.group(0).decode()
        if hx.startswith("00010203") or hx.startswith("32333435") or hx.startswith("64656667"):
            continue
        test_key(bytes.fromhex(hx), idx_ct, idx_sha1)


if __name__ == "__main__":
    main()
