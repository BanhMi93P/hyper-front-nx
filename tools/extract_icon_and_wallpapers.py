import os
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

ROOT = Path(r"e:\!port\Hyper_Front_Offline")
APK_PATH = ROOT / "Hyper_Front_Offline_V3_13_Hotfix4.apk"
TMP_DIR = ROOT / ".tmp"
RES_DIR = ROOT / "resources"
BM_DIR = ROOT / "BM"

for d in (TMP_DIR, RES_DIR, BM_DIR):
    d.mkdir(parents=True, exist_ok=True)


def extract_icon(z: zipfile.ZipFile) -> None:
    # Resolved from AndroidManifest.xml / resources.arsc:
    #   android:icon      = 0x7f070009 -> res/drawable-xxxhdpi/8xc.png (192x192)
    #   android:roundIcon = 0x7f0703be -> res/drawable-xxhdpi/83c.png (144x144)
    icon_entry = "res/drawable-xxxhdpi/8xc.png"
    round_entry = "res/drawable-xxhdpi/83c.png"

    raw = z.read(icon_entry)
    orig_path = RES_DIR / "icon_orig_192.png"
    orig_path.write_bytes(raw)
    print(f"[icon] Extracted {icon_entry} ({len(raw)} B) -> {orig_path}")

    if round_entry in z.namelist():
        rraw = z.read(round_entry)
        rpath = RES_DIR / "icon_round_144.png"
        rpath.write_bytes(rraw)
        print(f"[icon] Extracted {round_entry} ({len(rraw)} B) -> {rpath}")

    img = Image.open(orig_path).convert("RGBA")
    img_256 = img.resize((256, 256), Image.Resampling.LANCZOS)
    img_256.save(RES_DIR / "icon_256.png", "PNG")

    # Flatten RGBA over dark background for clean Switch JPEG icon
    bg = Image.new("RGB", (256, 256), (16, 18, 28))
    bg.paste(img_256, mask=img_256.split()[3])
    # Baseline (non-progressive) JPEG required by elf2nro
    jpg_path = RES_DIR / "icon_256.jpg"
    bg.save(jpg_path, "JPEG", quality=95, progressive=False, optimize=True)
    print(f"[icon] Saved {jpg_path} ({jpg_path.stat().st_size} B, 256x256 baseline JPEG)")


def extract_apk_splash(z: zipfile.ZipFile) -> Path:
    splash_entry = "res/drawable/3mb.png"
    out_path = BM_DIR / "01_apk_splash.png"
    raw = z.read(splash_entry)
    out_path.write_bytes(raw)
    # Normalize to exact 1280x720 RGB PNG
    im = Image.open(out_path).convert("RGB")
    if im.size != (1280, 720):
        im = fit_1280x720(im)
        im.save(out_path, "PNG")
    print(f"[bm] Saved {out_path.name} ({out_path.stat().st_size // 1024} KB, {im.size[0]}x{im.size[1]})")
    return out_path


def fit_1280x720(im: Image.Image) -> Image.Image:
    tw, th = 1280, 720
    sw, sh = im.size
    if (sw, sh) == (tw, th):
        return im
    # Cover-crop preserving aspect ratio so startup.png fills 16:9 edge-to-edge
    scale = max(tw / sw, th / sh)
    nw, nh = int(round(sw * scale)), int(round(sh * scale))
    resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
    left = (nw - tw) // 2
    top = (nh - th) // 2
    return resized.crop((left, top, left + tw, top + th))


def get_obb_inner_map(apk_path: Path, info: zipfile.ZipInfo):
    with open(apk_path, "rb") as fp:
        fp.seek(info.header_offset)
        lh = fp.read(30)
        fn_len, ex_len = struct.unpack_from("<HH", lh, 26)
        obb_off = info.header_offset + 30 + fn_len + ex_len
        fp.seek(obb_off + info.file_size - 65536)
        tail = fp.read(65536)
        eocd = tail.rfind(b"PK\x05\x06")
        if eocd == -1:
            raise RuntimeError("Could not locate EOCD in assets/main.obb.png")
        cd_size, cd_off = struct.unpack_from("<II", tail, eocd + 12)
        fp.seek(obb_off + cd_off)
        cd = fp.read(cd_size)
        pos = 0
        entries = {}
        while pos < len(cd) and cd[pos:pos + 4] == b"PK\x01\x02":
            comp_method, = struct.unpack_from("<H", cd, pos + 10)
            comp_sz, uncomp_sz, flen, elen, clen = struct.unpack_from("<IIHHH", cd, pos + 20)
            lhoff, = struct.unpack_from("<I", cd, pos + 42)
            fname = cd[pos + 46:pos + 46 + flen].decode("utf-8", errors="replace")
            entries[fname] = (comp_method, obb_off + lhoff, comp_sz, uncomp_sz)
            pos += 46 + flen + elen + clen
        return entries


def extract_inner_file(apk_path: Path, entry_meta, out_path: Path) -> None:
    comp_method, lh_abs, comp_sz, uncomp_sz = entry_meta
    if comp_method != 0:
        raise RuntimeError(f"Unsupported inner compression method {comp_method} for {out_path.name}")
    with open(apk_path, "rb") as src, open(out_path, "wb") as dst:
        src.seek(lh_abs)
        lh = src.read(30)
        fn_len, ex_len = struct.unpack_from("<HH", lh, 26)
        src.seek(lh_abs + 30 + fn_len + ex_len)
        remaining = uncomp_sz
        buf_sz = 4 * 1024 * 1024
        while remaining > 0:
            chunk = src.read(min(buf_sz, remaining))
            if not chunk:
                break
            dst.write(chunk)
            remaining -= len(chunk)


def get_duration(mp4_path: Path) -> float:
    cmd = [
        "ffprobe", "-v", "error",
        "-show_entries", "format=duration",
        "-of", "default=noprint_wrappers=1:nokey=1",
        str(mp4_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        return 0.0
    try:
        return float(res.stdout.strip())
    except ValueError:
        return 0.0


def score_frame(bgr: np.ndarray) -> float:
    gray = cv2.cvtColor(bgr, cv2.COLOR_BGR2GRAY)
    mean_b = float(np.mean(gray))
    std_b = float(np.std(gray))
    # Reject dark/black/fade frames and blown-out white frames
    if mean_b < 22.0 or mean_b > 235.0 or std_b < 18.0:
        return -1.0
    lap = float(cv2.Laplacian(gray, cv2.CV_64F).var())
    hsv = cv2.cvtColor(bgr, cv2.COLOR_BGR2HSV)
    sat = float(np.mean(hsv[:, :, 1]))
    # Favor sharp, colorful, well-exposed cinematic frames
    exposure_bonus = 1.0 - abs(mean_b - 115.0) / 150.0
    return lap * (0.6 + 0.4 * max(0.0, exposure_bonus)) * (0.7 + sat / 255.0)


def extract_best_frames(mp4_path: Path, outputs: list[tuple[str, float, float]]) -> None:
    dur = get_duration(mp4_path)
    if dur <= 0.1:
        print(f"[bm/WARN] Invalid duration for {mp4_path.name}")
        return
    cap = cv2.VideoCapture(str(mp4_path))
    if not cap.isOpened():
        print(f"[bm/WARN] Cannot open {mp4_path.name}")
        return

    for out_name, t_start_frac, t_end_frac in outputs:
        t0 = max(0.15, dur * t_start_frac)
        t1 = max(t0 + 0.1, min(dur - 0.15, dur * t_end_frac))
        samples = 14
        best_score = -1.0
        best_frame = None
        best_t = t0
        for i in range(samples):
            t = t0 + (t1 - t0) * (i / max(1, samples - 1))
            cap.set(cv2.CAP_PROP_POS_MSEC, t * 1000.0)
            ok, frame = cap.read()
            if not ok or frame is None:
                continue
            sc = score_frame(frame)
            if sc > best_score:
                best_score = sc
                best_frame = frame.copy()
                best_t = t
        if best_frame is None:
            # Fallback to midpoint frame
            mid = 0.5 * (t0 + t1)
            cap.set(cv2.CAP_PROP_POS_MSEC, mid * 1000.0)
            ok, frame = cap.read()
            if not ok or frame is None:
                print(f"[bm/WARN] Failed to sample {out_name}")
                continue
            best_frame = frame
            best_t = mid
        rgb = cv2.cvtColor(best_frame, cv2.COLOR_BGR2RGB)
        im = fit_1280x720(Image.fromarray(rgb))
        out_path = BM_DIR / out_name
        im.save(out_path, "PNG", optimize=True)
        print(f"[bm] Saved {out_name} (t={best_t:.2f}s/{dur:.2f}s, score={best_score:.1f}, {out_path.stat().st_size // 1024} KB)")
    cap.release()


def main() -> int:
    if not APK_PATH.exists():
        print(f"ERROR: Missing APK: {APK_PATH}", file=sys.stderr)
        return 1

    os.environ["TEMP"] = str(TMP_DIR)
    os.environ["TMP"] = str(TMP_DIR)

    with zipfile.ZipFile(APK_PATH, "r") as z:
        extract_icon(z)
        splash_path = extract_apk_splash(z)
        shutil.copy2(splash_path, RES_DIR / "startup.png")
        print(f"[startup] Default placeholder copied -> {RES_DIR / 'startup.png'}")

        obb_info = z.getinfo("assets/main.obb.png")
        inner = get_obb_inner_map(APK_PATH, obb_info)

    mp4_jobs = [
        ("MF/Content/Movies/FrontEnd/Lobby/Lobby.mp4", [
            ("02_lobby_keyart.png", 0.15, 0.85),
        ]),
        ("MF/Content/Movies/FrontEnd/HeroesAssembled/HeroesAssembledCG.mp4", [
            ("03_heroes_assembled_a.png", 0.15, 0.50),
            ("04_heroes_assembled_b.png", 0.52, 0.92),
        ]),
        ("MF/Content/Movies/FrontEnd/CG/Movie/S1_CG1.mp4", [
            ("05_s1_cg_a.png", 0.15, 0.50),
            ("06_s1_cg_b.png", 0.52, 0.90),
        ]),
        ("MF/Content/Movies/FrontEnd/CG/Movie/Rookie_Part_A.mp4", [
            ("07_rookie_cg_a.png", 0.12, 0.45),
            ("08_rookie_cg_b.png", 0.50, 0.88),
        ]),
        ("MF/Content/Movies/FrontEnd/BattlePass/BattlePassEnterA.mp4", [
            ("09_battlepass.png", 0.25, 0.88),
        ]),
        ("MF/Content/Movies/FrontEnd/Activity/DragonGun/DragonGunLottery.mp4", [
            ("10_dragongun.png", 0.25, 0.88),
        ]),
        ("MF/Content/Movies/FrontEnd/Rank/Rank_Trophy.mp4", [
            ("11_rank_trophy.png", 0.30, 0.90),
        ]),
        ("MF/Content/Movies/FrontEnd/TopWeapon/TopWeapon.mp4", [
            ("12_top_weapon.png", 0.25, 0.88),
        ]),
    ]

    for rel_mp4, targets in mp4_jobs:
        if rel_mp4 not in inner:
            print(f"[bm/WARN] Not found in OBB: {rel_mp4}")
            continue
        tmp_mp4 = TMP_DIR / Path(rel_mp4).name
        try:
            extract_inner_file(APK_PATH, inner[rel_mp4], tmp_mp4)
            extract_best_frames(tmp_mp4, targets)
        finally:
            if tmp_mp4.exists():
                tmp_mp4.unlink()

    print("[done] Icon & BM wallpaper curation complete.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
