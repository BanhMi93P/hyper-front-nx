## What's New in `v1.0`

**Author / Maintainer:** [Bánh Mì (BanhMi93P)](https://github.com/BanhMi93P)  
**Backend:** 100% Native `deko3d` (`dkgles3` + `DKPK v4` offline shader pack — ZERO Mesa / Gallium / Nouveau / Vulkan)

> **⚠️ Copyright Notice:** This release contains **NO** copyrighted APK, OBB, `libUE4.so`, `libc++_shared.so`, `InstalledContent`, or proprietary game data. Supply your own Android **Hyper Front Offline V3.13 — Hotfix 4** files following `README.md`.

### Highlights
- **100% Native `deko3d` + Native `audren` Wwise Audio + Native `.mp4` Title Screen (`switch-ffmpeg`)**.
- **Cortex-A57 PGO Build (`-O3`, 22 real-Switch `.gcda` profiles)** with full RAM/VRAM hardening (`BinnedAllocFromOS` `4 MB` slab fix, `O(1)` 65K `hf_mmap`/`hf_munmap`, driver mip-cap, overflow-pool compaction).
- **Auto-Downgrade Graphics Disabled**: patched `UBFPlayerCtrlCompFPSMonito` (`CheckSettingValid -> -1`, `RecordFPS -> ret`) and `r.DynamicRes.AutoAdjustFSR=0`.
- **First-Launch Language Selector (`Tiếng Việt` / `English`)** shown after `startup.png`, saved to `config.txt` (manually editable and synced two-way with in-game Settings).
- **3-Slot `X` Weapon Cycling**: `X` cycles **Weapon 1 → Weapon 2 → Knife → Weapon 1** cleanly via `SwitchToDestInventory`.
- **Crash-Only Release Logging** (`force_debug_logs=0` by default; `logs/crash.log` always writes on crash).

### Release Assets
- `Hyper-Front-nx-v1.0.zip` — all-in-one Switch package: `Hyper-Front-nx.nro`, **`shaders.dkpack`**, `config.txt`, Switch-patched `files/zuzong_runtime.py` & `files/zuzong_offline.py`, and `README.md` (extract directly to `sdmc:/` and overwrite Android `zuzong_runtime.py` / `zuzong_offline.py`).
- `Hyper-Front-nx.nro` — standalone Switch homebrew executable.
- `shaders.dkpack` — standalone precompiled Tegra X1 Maxwell `DKPK v4` shader pack (already bundled inside `Hyper-Front-nx-v1.0.zip`).
- `SHA256SUMS.txt` — SHA-256 verification checksums.

### Quick Controls (Hướng dẫn nút nhanh)
- **Language Selector (First launch):** `D-Pad` / `Left Stick` / `L` / `R` / `Touch`, `A` or `+` confirm.
- **Move / Look:** `Left Stick` / `Right Stick` (360° camera).
- **Fire / ADS:** `ZR` fire, hold `ZL` ADS (release auto-cancels).
- **Jump / Crouch:** `B` jump, `R3` (Right Stick click) crouch.
- **Weapons:** `X` cycle Weapon 1 → Weapon 2 → Knife, `Y` reload, `A` quick knife.
- **Shop / Settings:** `+` toggle Shop, `-` toggle Settings.
- **Skills / Other UI:** Multi-touch touchscreen.
- **Exit:** `L` + `R` + `+`.
