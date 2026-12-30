import struct
import subprocess
import zipfile
from pathlib import Path

ROOT = Path(r"e:\!port\Hyper_Front_Offline")
APK = ROOT / "Hyper_Front_Offline_V3_13_Hotfix4.apk"
TMP = ROOT / ".tmp"
STAGED_LIB = ROOT / "data" / "staged" / "lib" / "arm64-v8a"
OBJDUMP = r"C:\devkitPro\devkitA64\bin\aarch64-none-elf-objdump.exe"

STAGED_LIB.mkdir(parents=True, exist_ok=True)
TMP.mkdir(parents=True, exist_ok=True)

ue4_so = STAGED_LIB / "libUE4.so"
if not ue4_so.exists():
    with zipfile.ZipFile(APK, "r") as z:
        print("[extract] Extracting libUE4.so ...")
        with z.open("lib/arm64-v8a/libUE4.so") as src, open(ue4_so, "wb") as dst:
            while True:
                buf = src.read(4 * 1024 * 1024)
                if not buf:
                    break
                dst.write(buf)
        print(f"[extract] Saved {ue4_so} ({ue4_so.stat().st_size / 1024 / 1024:.2f} MB)")

data = ue4_so.read_bytes()
e_phoff = struct.unpack_from("<Q", data, 32)[0]
e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
loads = []
for i in range(e_phnum):
    p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
        "<IIQQQQQQ", data, e_phoff + i * e_phentsize
    )
    if p_type == 1:
        loads.append((p_flags, p_offset, p_vaddr, p_filesz, p_memsz))


def va_to_off(va: int):
    for _, po, pv, pf, _ in loads:
        if pv <= va < pv + pf:
            return po + (va - pv)
    return None


def disasm_range(label: str, start_va: int, length: int):
    off = va_to_off(start_va)
    if off is None:
        print(f"=== {label}: VA 0x{start_va:x} not mapped ===")
        return
    raw_bin = TMP / f"dis_{start_va:x}.bin"
    raw_bin.write_bytes(data[off:off + length])
    cmd = [
        OBJDUMP, "-D", "-b", "binary", "-m", "aarch64",
        f"--adjust-vma=0x{start_va:x}",
        str(raw_bin),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    print(f"=== {label} (VA 0x{start_va:x}, {length} B) ===")
    lines = res.stdout.splitlines()
    for ln in lines[6:]:
        if ln.strip():
            print(ln)
    raw_bin.unlink(missing_ok=True)


# 1. Disassemble LOAD[4] (0x1a961000 .. 0x1a961260)
disasm_range("LOAD[4] INIT_ARRAY[0] stub", 0x1a961000, 0x260)

# 2. Disassemble the 3 svc #0 sites in LOAD[1]
for va in (0x8977864, 0x8977918, 0x8977998):
    disasm_range(f"LOAD[1] svc #0 @ 0x{va:x}", va - 0x24, 0x54)

# 3. Check what lies at 0x3d8f28c (referenced by 0x1a961214..0x1a961218 offset math?)
# Also check exact target computed around 0x1a961214
print("=== LOAD[4] trailing bytes (0x1a961200..0x1a961260) ===")
o = va_to_off(0x1a961200)
print(data[o:o + 0x60].hex())

# 4. Check DT_DYNAMIC flags / SONAME / NEEDED / RELRO / STACK / INIT_ARRAY count
dyn_off = dyn_sz = 0
for i in range(e_phnum):
    p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
        "<IIQQQQQQ", data, e_phoff + i * e_phentsize
    )
    if p_type == 2:
        dyn_off, dyn_sz = p_offset, p_filesz
    elif p_type == 4:
        print(f"PT_NOTE off=0x{p_offset:x} sz=0x{p_filesz:x}")
    elif p_type == 0x6474e552:
        print(f"PT_GNU_RELRO vaddr=0x{p_vaddr:x} memsz=0x{p_memsz:x}")

# Check LOAD[3] layout (is LOAD[3] encrypted/compressed blob?)
fl, po, pv, pf, pm = loads[3]
print(f"LOAD[3] vaddr=0x{pv:x} filesz=0x{pf:x} memsz=0x{pm:x}")
for chunk_off in range(0, pf, 0x100000):
    chunk = data[po + chunk_off:po + min(pf, chunk_off + 256)]
    nz = sum(1 for b in chunk if b != 0)
    print(f"  +0x{chunk_off:06x} (VA 0x{pv + chunk_off:x}): nz={nz}/256 first16={chunk[:16].hex()}")
