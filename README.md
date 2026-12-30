<p align="center"><img width="240" height="240" alt="icon" src="icon.jpg" /></p>

<p align="center">
  <a href="https://ko-fi.com/banhmi93p"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a>
</p>

# Hyper Front Offline — Nintendo Switch Port (`Hyper-Front-nx`)

> Compatibility loader / wrapper for running **Hyper Front Offline V3.13 — Hotfix 4** (`com.zuzong.thienkhai.offline.v3`, Android `arm64-v8a`, **UE4.25** OpenGL ES 3.1/3.2) natively on **Nintendo Switch** (Atmosphère CFW) via **100% native `deko3d`** (`dkgles3` + offline `DKPK v4` shader pack).
>
> - **Author / Maintainer:** [Bánh Mì (BanhMi93P)](https://github.com/BanhMi93P)
> - **Release Version:** `1.0`
> - **Download:** [GitHub Releases (`Hyper-Front-nx-v1.0.zip` / `Hyper-Front-nx.nro` + `shaders.dkpack`)](https://github.com/BanhMi93P/hyper-front-nx/releases)
> - **Current Status:** `v1.0` — Playable end-to-end on real Nintendo Switch hardware (Title `.mp4`, Lobby, Training, 5v5 TDM, Ranked):
>   - **100% Native `deko3d` Renderer (`dkgles3`, zero Mesa / Gallium / Nouveau / Vulkan)** with hardware-native ASTC decoding and `DkTileSize_OneGob` texture stability fix.
>   - **Native Wwise Audio via `audren`** (`48 kHz` stereo, zero SDL2) & **Native `.mp4` Title Screen** (`switch-ffmpeg`).
>   - **Cortex-A57 PGO Build (`-O3`, 22 real-Switch `.gcda` profiles)** + memory/VRAM hardening (`BinnedAllocFromOS` `4 MB` slab patch, `O(1)` 65K `hf_mmap`/`hf_munmap`, driver mip-cap, overflow-pool compaction).
>   - **Auto-Downgrade Graphics Disabled**: patched `UBFPlayerCtrlCompFPSMonito` (`CheckSettingValid -> -1`, `RecordFPS -> ret`) + `r.DynamicRes.AutoAdjustFSR=0`.
>   - **First-Launch Language Selector (`Tiếng Việt` / `English`)** right after `startup.png`, persisted to `config.txt` and synced two-way with in-game Settings.
>   - **Full Joy-Con / Pro Controller + Multi-Touch Controls** with 3-slot `X` weapon cycling (**Weapon 1 → Weapon 2 → Knife → Weapon 1**).

---

## ⚠️ Copyright & Legal Notice

This repository **ONLY contains the open-source loader/wrapper code and Switch runtime patches** — it contains **NO** copyrighted APKs, OBBs, game binaries (`libUE4.so`, `libc++_shared.so`), game assets (`InstalledContent`), or proprietary data from *Hyper Front*.  
To play on your Nintendo Switch, you **must supply your own legally obtained Android copy** of **Hyper Front Offline V3.13 — Hotfix 4** (`com.zuzong.thienkhai.offline.v3`).

---

## 1. Preparing Required Game Files

### Required Android Version (Exact Match Required)
- **APK:** **`Hyper_Front_Offline_V3_13_Hotfix4.apk`** (`arm64-v8a`, UE4.25)
- **Data:** **V3.13 — Hotfix 4** `files/` data (`InstalledContent/` + `zuzong_*`)

> **Important:** Other APK versions or 32-bit `armeabi-v7a` builds have different `libUE4.so` offsets and are **not supported**.

### Step A — Extract Binaries & OBB from Your APK
Using **7-Zip** or **WinRAR**, extract these 3 files from `Hyper_Front_Offline_V3_13_Hotfix4.apk`:
- `lib/arm64-v8a/libUE4.so` → `sdmc:/switch/Hyper-Front-nx/libUE4.so`
- `lib/arm64-v8a/libc++_shared.so` → `sdmc:/switch/Hyper-Front-nx/libc++_shared.so`
- `assets/main.obb.png` → `sdmc:/switch/Hyper-Front-nx/obb/main.obb.png`

### Step B — Copy Your V3.13 Hotfix 4 Game Data (`files/`)
Copy these items from your Android installation (or fetch via `tools/download_data.ps1` if using your local mirror) into `sdmc:/switch/Hyper-Front-nx/files/`:
- `InstalledContent/` *(all `.pak` & game assets)*
- `zuzong_native.zip`
- `zuzong_vi.py`
- `zuzong_features.py`
- `zuzong_progression.py`
- `zuzong_progression_ui.py`
- `zuzong_cosmetic_assets.py`
- `zuzong_skin_assets.py`
- `zuzong_lan.py`

### Step C — Install the Switch Release & Shader Pack
Download from [GitHub Releases](https://github.com/BanhMi93P/hyper-front-nx/releases):
1. Extract **`Hyper-Front-nx-v1.0.zip`** directly to **`sdmc:/`** (**Overwrite / Replace** when prompted). This installs `Hyper-Front-nx.nro`, **`shaders.dkpack`**, `config.txt`, and the Switch-patched **`files/zuzong_runtime.py`** + **`files/zuzong_offline.py`** in one step.
2. *(Standalone downloads `Hyper-Front-nx.nro` and `shaders.dkpack` are also attached on the Release page if you only need to update one file; or compile your own `shaders.dkpack` via `python tools/build_hf_dksh_pack.py` + `devkitPro uam`.)*

> **Important:** Always keep the Release versions of **`zuzong_runtime.py`** and **`zuzong_offline.py`** (do not overwrite them with the unmodified Android copies, which lack the Switch `X`/`+`/`-` button bridge, `config.txt` language sync, and Switch memory optimizations).

---

## 2. Nintendo Switch SD Card Directory Structure

```text
sdmc:/
└── switch/
    └── Hyper-Front-nx/
        ├── Hyper-Front-nx.nro          <-- Switch homebrew executable (from Release)
        ├── shaders.dkpack              <-- Precompiled deko3d shader pack (from Release or self-built)
        ├── config.txt                  <-- Release settings (auto-created if missing, editable)
        ├── startup.png                 <-- Optional custom 1280×720 startup splash image
        ├── libUE4.so                   <-- User-supplied (from APK lib/arm64-v8a/)
        ├── libc++_shared.so            <-- User-supplied (from APK lib/arm64-v8a/)
        ├── obb/
        │   └── main.obb.png            <-- User-supplied (from APK assets/)
        ├── files/
        │   ├── InstalledContent/       <-- User-supplied (V3.13 Hotfix 4 game data)
        │   ├── zuzong_runtime.py       <-- From Release (Overwrite Android copy!)
        │   ├── zuzong_offline.py       <-- From Release (Overwrite Android copy!)
        │   ├── zuzong_native.zip       <-- User-supplied
        │   ├── zuzong_vi.py            <-- User-supplied
        │   ├── zuzong_features.py      <-- User-supplied
        │   ├── zuzong_progression.py   <-- User-supplied
        │   ├── zuzong_progression_ui.py<-- User-supplied
        │   ├── zuzong_cosmetic_assets.py <-- User-supplied
        │   ├── zuzong_skin_assets.py   <-- User-supplied
        │   └── zuzong_lan.py           <-- User-supplied
        ├── cache/                      <-- Auto-created
        ├── shader_cache/               <-- Auto-created
        └── logs/                       <-- Crash-only by default (crash.log on crash)
```

> **Important Runtime Notes:**
> - **Full RAM Required (Title Override):** Hold **`R`** while launching any installed game to open `hbmenu` in Full RAM mode, then launch **Hyper Front Offline**. **Applet Mode (Album) is NOT supported** and does not have enough RAM for UE4.25.
> - **Storage Space:** Keep at least ~**5 GB** free on the SD card.

### `config.txt` Options
Edit `sdmc:/switch/Hyper-Front-nx/config.txt` with any text editor:

| Key | Values | Default | Description |
|---|---|---|---|
| `language` | `vi` / `en` / *(empty)* | *(empty)* | `vi` = Tiếng Việt, `en` = English, empty or `ask` = show language selector after startup |
| `res_handheld` | e.g. `960x540`, `1280x720` | `960x540` | Handheld render resolution |
| `res_docked` | e.g. `1280x720` | `1280x720` | Docked render resolution |
| `fps_cap` | `30` / `60` | `30` | Target frame rate cap hint |
| `safe_clocks` | `0` / `1` | `1` | Enable `clkrst` clock management |
| `oc_mode` | `0` / `1` / `2` | `1` | `0`=stock, `1`=safe (`1224/460.8 MHz`), `2`=high |
| `splash_seconds` | `0..15` | `4` | `startup.png` splash duration in seconds |
| `splash_skip` | `0` / `1` | `0` | Allow pressing `A` / `+` to skip splash |
| `enable_audio` | `0` / `1` | `1` | Native Switch `audren` Wwise audio |
| `enable_video` | `0` / `1` | `0` | Legacy toggle (Title `.mp4` plays via `AndroidMedia` / `switch-ffmpeg`) |
| `debug` | `0` / `1` | `0` | Debug log output (gated by `force_debug_logs`) |
| `force_debug_logs` | `0` / `1` | `0` | Keep `0` for smoothest play (`logs/crash.log` **always** writes on crash) |
| `log_gl` / `log_jni` | `0` / `1` | `0` | Verbose GL/JNI tracing (requires `force_debug_logs=1`) |
| `dump_shaders` | `0` / `1` | `0` | Dump unknown GLSL ES shaders (requires `force_debug_logs=1`) |
| `perf_hud` | `0` / `1` | `0` | Performance HUD flag |
| `perf_csv` | `0` / `1` | `0` | Write `perf.csv` (requires `force_debug_logs=1`) |

> **Two-way Language Sync:** Changing language inside in-game **Settings → Language** automatically updates `language=` inside `config.txt`. To bring back the first-launch selector, clear `language=` (or set `language=ask`).

---

## 3. Controls (Hướng dẫn nút điều khiển)

### First-Launch Language Selector (Màn hình chọn ngôn ngữ lần đầu)

| Switch Control | Action / Chức năng |
|---|---|
| **D-Pad / Left Stick / `L` / `R` / Touch** | Select **Tiếng Việt** (`vi`) or **English** (`en`) |
| **`A` / `+ (Plus)` / Release touch on card** | Confirm & save to `config.txt` |
| **`HOME`** | Exit without saving (prompts again next launch) |

### In-Match Controls (Joy-Con / Pro Controller)

| Switch Control | Action / Chức năng |
|---|---|
| **Left Stick** | Move *(Di chuyển)* |
| **Right Stick** | 360° Camera / Look *(Xoay camera)* |
| **`ZR`** | Fire *(Bắn)* |
| **`ZL`** | **Hold** to ADS / Scope, **release** to auto-cancel *(Giữ để nhắm, thả tự động hủy)* |
| **`B`** | Jump *(Nhảy)* |
| **Right Stick Click (`R3`)** | Crouch *(Cúi người)* |
| **`X`** | Cycle weapons: **Weapon 1 → Weapon 2 → Knife → Weapon 1** *(Xoay vòng Vũ khí 1 → Vũ khí 2 → Dao)* |
| **`Y`** | Reload *(Thay đạn)* |
| **`A`** | Quick Knife / Melee *(Rút nhanh dao / cận chiến)* |
| **`+ (Plus)`** | Toggle Weapon Shop *(Nhấn lần 1 mở, lần 2 đóng Shop mua súng)* |
| **`- (Minus)`** | Toggle Settings Menu *(Nhấn lần 1 mở, lần 2 đóng Cài đặt — trong trận & ngoài sảnh)* |
| **Touchscreen** | Full multi-touch for Hero Skills *(Kỹ năng 1/2/Ult)*, bomb plant/defuse, ping, chat & unmapped buttons |

### System Shortcuts

| Combo | Action / Chức năng |
|---|---|
| **`L` + `R` + `+ (Plus)`** | Clean exit back to Homebrew Menu (`hbmenu`) |

> *Note:* Buttons not mapped to physical Joy-Con inputs (such as hero skills, bomb, ping, and chat) remain visible on screen for direct touchscreen control.

---

## 4. Building from Source (Developers)

### Requirements
- **devkitPro / devkitA64** with `libnx`, `deko3d`, `switch-ffmpeg`, `switch-libpng`, `switch-zlib`, and `elf2nro`.
- **Python 3** (for `tools/build_hf_dksh_pack.py`).
- Windows PowerShell 5.1+.

### Build Commands (PowerShell)
```powershell
$env:TMP  = "$PWD\.tmp"
$env:TEMP = "$PWD\.tmp"

# Standard native deko3d build
make -j8

# PGO-optimized build (uses merged .gcda profiles in pgo_data/)
make PGO=use -j8
```
Output: `switch/Hyper-Front-nx/Hyper-Front-nx.nro`.

---

## 5. Troubleshooting & Logs

- **Warning about Applet Mode / immediate crash on map load:** Hold **`R`** when launching any installed title to enter `hbmenu` in **Full RAM mode**.
- **Blue diagnostic screen instead of UE4:** Verify `libUE4.so` and `libc++_shared.so` are copied directly into `sdmc:/switch/Hyper-Front-nx/`.
- **Missing maps or assets:** Verify `obb/main.obb.png` and all files under `files/InstalledContent/` match **V3.13 — Hotfix 4**.
- **Crash during gameplay:** Check and attach `sdmc:/switch/Hyper-Front-nx/logs/crash.log` when reporting issues.
