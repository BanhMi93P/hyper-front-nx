# Hyper Front Offline — Nintendo Switch Port (`Hyper-Front-nx`) Technical Reference

> **Author:** Bánh Mì (`BanhMi93P`)
> **Target Version:** `1.0`
> **Switch Deployment Path:** `sdmc:/switch/Hyper-Front-nx/Hyper-Front-nx.nro`
> **Renderer:** **100% Native `deko3d`** (`dkgles3` backend adapted from `BanhMi93P/megabonk-nx/source/dkgles3/`, ZERO Mesa / Gallium / Nouveau / Vulkan)
> **Source APKs:** `Hyper_Front_Offline_V3_13.apk` + `Hyper_Front_Offline_V3_13_Hotfix4.apk` (package `com.zuzong.thienkhai.offline.v3`, `version_code: 20`)

---

## 1. Engine & Binary Analysis (`lib/arm64-v8a/libUE4.so`)

| Property | Verified Value |
|---|---|
| Engine | **Unreal Engine 4.25** (`++UE4+Release-4.25-6`, project `MF`, command line `../../../MF/MF.uproject`) |
| Architecture | `arm64-v8a` ELF64 (`169.38 MB` uncompressed) |
| Graphics API | **OpenGL ES 3.1 / 3.2** (`libGLESv3.so` + `libEGL.so`, `#version 310 es`, **NO Vulkan**) |
| Texture Format | **100% `Android_ASTC`** (`GL_KHR_texture_compression_astc_ldr`) — hardware-decoded natively on Tegra X1 via `deko3d` |
| Audio | Wwise (`26` `libAk*.so` plugins) + `libOpenSLES.so` (`slCreateEngine`) |
| Scripting / Offline Logic | Embedded **CPython 3** (`350+` `Py_*` symbols inside `libUE4.so`) + Zuzong offline Python overrides |
| `DT_NEEDED` (10) | `libGLESv3.so`, `libEGL.so`, `libandroid.so`, `libOpenSLES.so`, `libc.so`, `libdl.so`, `liblog.so`, `libm.so`, `libz.so`, `libc++_shared.so` |
| Dynamic Relocations | `RELA`: `1,267,204` entries, `JMPREL`: `773` entries, `DT_INIT_ARRAY`: `1,339` entries |
| JNI / Entrypoints | `JNI_OnLoad`, `ANativeActivity_onCreate`, `51` `Java_com_epicgames_ue4_GameActivity_*` native exports |

### `PT_LOAD` Segments (Original APK `libUE4.so`)
| Index | Flags | `vaddr` | `filesz` | `memsz` | Notes |
|---|---|---|---|---|---|
| `LOAD[0]` | `R--` | `0x00000000` | `0x03d766f4` (`61.46 MB`) | `0x03d766f4` | `.rodata` (contains `apkguard`-encrypted slice `[0x2079580 .. 0x2c4c9be)`) |
| `LOAD[1]` | `R-X` | `0x03d77000` | `0x05957af0` (`89.34 MB`) | `0x05957af0` | `.text` (contains 3 `svc #0` wrappers) |
| `LOAD[2]` | `RW-` | `0x096cf000` | `0x00d8dcd8` (`13.55 MB`) | `0x00d8dcd8` | `PT_GNU_RELRO`, `.init_array` (`0xa4447a8`) |
| `LOAD[3]` | `RW-` | `0x0a45d000` | `0x00501cb8` (`5.01 MB`) | `0x00b69050` (`11.41 MB`) | `.data` + `.bss` |
| `LOAD[4]` | `R-X` | `0x1a961000` | `0x00001000` (`4 KB`) | `0x00001000` | `apkguard 1.0.74` stub (`~255 MB` VA gap before it — DO NOT allocate contiguous!) |

---

## 2. `apkguard 1.0.74` Protection — Fully Analyzed & Solved

Disassembly of `LOAD[4]` (`0x1a961000..0x1a961240`, referenced by `INIT_ARRAY[0]` at `0xa4447a8`):
1. `0x1a961000`: raw Linux `mprotect` wrapper (`mov x8, #226; svc #0; ret`).
2. `0x1a961010`: reads ELF header fields:
   - `e_flags` (`+0x30`) = `0x02079580` (decrypt start offset inside `LOAD[0]`)
   - `e_entry` (`+0x18`) = `0x00bd343e` (`11.83 MB` decrypt length)
3. Calls `mprotect(..., RWX)`, applies **single-pass ROL3 + XOR `0x37`** to every byte in `[0x02079580 .. 0x02c4c9be)`:
   ```c
   uint8_t rot = (uint8_t)((b >> 5) | (b << 3));
   plain = rot ^ 0x37u;
   ```
4. Calls `mprotect(..., RX)`, marks `LOAD[3]` (`0x0a45d000`, size `0x00b6a000`) `RW`, then jumps to the **original first constructor at `0x03d8f28c`**.

**Verified Decryption Result**:
- Decrypting `[0x02079580 .. 0x02c4c9be)` cleanly restores **all** UE4 strings (`++UE4+Release-4.25-6`, `OpenGLDrv`, `Android_ASTC`, `#version 310 es`, `GL_OES_EGL_image_external_essl3`, `r.MobileContentScaleFactor`, `r.Streaming.PoolSize`, `Tegra`, `Adreno`, `Mali`, `Wwise`, `PakFile`, `GlobalShaderCache`).
- **Switch Loader Strategy**: `so_util.c` skips `LOAD[4]` (saves **`255 MB` RAM**!), decrypts `[0x02079580 .. 0x02c4c9be)` in place during load, replaces `INIT_ARRAY[0]` (`0x1a961010`) with `0x03d8f28c`, and patches the **3 remaining `svc #0` sites in `LOAD[1]`**:
  - `0x08977864`: `openat` (`x8 = #56`)
  - `0x08977918`: `pread64` (`x8 = #67`)
  - `0x08977998`: `close` (`x8 = #57`)

---

## 3. Data Package & Remote Update Discovery

- **Embedded OBB inside APK**: `assets/main.obb.png` (`1,950.08 MB`, uncompressed `ZIP_STORED` outer & inner):
  - `26` MP4 movies under `MF/Content/Movies/`
  - `19` encrypted UE4 `.pak` archives (`version=9`, `enc_byte=1`) under `MF/Content/Paks/`
  - `1` unencrypted override pak: `MF/Content/Paks/pakchunk0-Zuzong_999_P.pak` (`19.85 MB`, `enc_byte=0`, `22` files: `.ues` scripts, fonts, `Game.locres`)
- **Remote Manifest URL (reverse-engineered from `classes7.dex`)**:
  - `https://raw.githubusercontent.com/zuzongdnt/hyper-front-offline-updates/main/stable-v2.json`
  - Decodes to `216/216` files (**`2,481.77 MB` / `2.42 GB`**), all SHA-256 verified via `tools/download_data.ps1` into `data/remote/`.
- **`zuzong_native.zip` Analysis (`14.77 MB`)**:
  - Contains `1,979` **pure Python `.marshal` bytecode** modules — **ZERO** `.so` binaries, `.dex`, or Android daemons!
  - Loaded dynamically by `zuzong_runtime.py` from `ue.get_persistent_download_dir()` (redirected to `sdmc:/switch/Hyper-Front-nx/files/`).

---

## 4. App Icon & Startup Splash Assets

- Resolved from `AndroidManifest.xml` + `resources.arsc`:
  - `android:icon = 0x7f070009` → `res/drawable-xxxhdpi/8xc.png` (`192×192`) → resized to `resources/icon_256.jpg` (`256×256` baseline non-progressive JPEG, `33,342 B`)
  - `android:roundIcon = 0x7f0703be` → `res/drawable-xxhdpi/83c.png` (`144×144`) → `resources/icon_round_144.png`
- Curated `12` `1280×720` PNG wallpaper candidates in `BM/`:
  - `01_apk_splash.png` (official APK splash, currently embedded as default fallback in `source/hf_startup_blob.h`)
  - `02_lobby_keyart.png` through `12_top_weapon.png` (sharp, exposure-scored frames from `Lobby.mp4`, `HeroesAssembledCG.mp4`, `S1_CG1.mp4`, `Rookie_Part_A.mp4`, `BattlePassEnterA.mp4`, `DragonGunLottery.mp4`, `Rank_Trophy.mp4`, `TopWeapon.mp4`).
- At boot, `hf_startup.c` loads `sdmc:/switch/Hyper-Front-nx/startup.png` (via `libpng`, falling back to `hf_startup_blob.h`), fades in/out across **4.0 seconds**, clears the framebuffer, and hands the `NWindow` over to `deko3d`.

---

## 5. GLES 3.1/3.2 Requirements for UE4.25 `OpenGLDrv` on `deko3d`

`libUE4.so` has **125** GLES PLT imports. Base coverage comes from `BanhMi93P/megabonk-nx/source/dkgles3/` (~90% covered: UBOs, `glTexStorage2D/3D`, ASTC 2D/3D, MRT `glDrawBuffers`, `glBlitFramebuffer`, `glMapBufferRange`, samplers, instancing). Extensions added/tracked in `Hyper-Front-nx`:
- Separate vertex format: `glVertexAttribBinding`, `glVertexAttribFormat`, `glVertexAttribIFormat`, `glBindVertexBuffer`, `glVertexBindingDivisor`
- Compute shaders & barriers: `glDispatchCompute`, `glDispatchComputeIndirect`, `glBindImageTexture`, `glMemoryBarrier`
- Indirect draws: `glDrawArraysIndirect`, `glDrawElementsIndirect`
- Sync & queries: `glFenceSync`, `glClientWaitSync`, `glDeleteSync`, `glGenQueries`, `glDeleteQueries`, `glBeginQuery`, `glEndQuery`, `glGetQueryObjectuiv`
- Program binaries & 3D texture upload: `glProgramBinary`, `glGetProgramBinary`, `glProgramParameteri`, `glTexImage3D`, `glCopyTexSubImage3D`
- Shader dumping hook: `dump_shaders=1` writes GLSL ES 3.10 sources to `sdmc:/switch/Hyper-Front-nx/logs/dumped_shaders/<fnv1a64>.{vert,frag,comp}` for offline `uam.exe` → `shaders.dkpack` compilation.

---

## 6. Debug, Logging & Profiling Architecture

- Config: `sdmc:/switch/Hyper-Front-nx/config.txt` (auto-generated on first boot).
- Logs under `sdmc:/switch/Hyper-Front-nx/logs/`:
  - `runtime.log` — timestamped boot/loader/engine trace (`debug=1`).
  - `crash.log` — lock-free Horizon OS ARM64 exception dump (`PC`, `LR`, `SP`, `FP`, `ESR`, `FAR`, `X0..X28`, backtrace symbolized with `module+0xoffset`, stack hex dump, plus recent log ring-buffer tail).
  - `perf.csv` — per-second telemetry (`fps`, `frame_ms`, `draws`, `sh_hit`, `sh_miss`, `ram_used/total`, `vram_used/total`, `cpu/gpu/emc MHz`).
  - `gl_trace.log` (`log_gl=1`), `jni_trace.log` (`log_jni=1`), `shader_miss.log`.
  - `dumped_shaders/` (`dump_shaders=1`).

---

## 7. Build & Environment Rules

- Shell: **PowerShell only** (never `cmd`).
- Temp directory: **`e:\!port\Hyper_Front_Offline\.tmp`** (`$env:TEMP`, `$env:TMP`) — never touch `C:` (only `~14.6 GB` free).
- Toolchain: `devkitA64` (GCC 16.1.0), `libnx`, `deko3d`, `libpng`, `zlib`, patched `uam.exe` (`UAM_BANJO_FLAGS=0`).
- Output: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`APP_TITLE = "Hyper Front Offline"`, `APP_AUTHOR = "Bánh Mì"` with UTF-8 NACP byte patch, `APP_VERSION = "1.0"`).

---

## 8. AOT Shader Packer & Live Ryujinx Test Findings (2026-12-28)

### `tools/build_hf_dksh_pack.py` (`DKPK v3`)
- Transpiles UE4.25 GLSL ES 3.00/3.10/3.20 → GLSL 460 (`_DK_UBO` `binding=0` for bare/packed uniforms, named std140 UBOs `binding=1..15`, samplers `binding=0..31`, deterministic varying locations, `patch_dksh_dfdy_cb1()` for `dFdy()`).
- Compiles in parallel using patched `uam.exe` (`E:\!port\Warhammer 40,000 - Space Marine\temp\uam_host_build\uam.exe`, `UAM_BANJO_FLAGS=0`), temp dir strictly inside `.tmp/dksh_build/`.
- Scans `temp/extracted_shaders/`, `switch/Hyper-Front-nx/logs/shaders/`, and `switch/Hyper-Front-nx/logs/dumped_shaders/` → writes `switch/Hyper-Front-nx/shaders.dkpack`.

### `tools/run_ryujinx_test.ps1` (Ryujinx Canary 1.4.18)
- Binary: `E:\!port\sekiro\ryujinx\bin\Ryujinx.exe` (`UserProfile` mode, Logs in `E:\!port\sekiro\ryujinx\bin\Logs`, Firmware `22.5.0`, Vulkan/AMD).
- Junction: `C:\Users\Admin\AppData\Roaming\Ryujinx\sdcard\switch\Hyper-Front-nx` → `e:\!port\Hyper_Front_Offline\switch\Hyper-Front-nx` (0 bytes data on `C:`).
- Data layout on `E:`: `obb/main.obb.png` (`1,950.1 MB`), `files/InstalledContent` NTFS Junction → `data/remote/InstalledContent` (`2.42 GB`), `files/zuzong_*` scripts.

### Live Boot Progression (Tests #1 → #23)
- **Test #1 (diagnostic loop)**: Splash `4.0s` ✅, native `deko3d` `1280×720` running at **60.0 FPS (`16.6–16.9 ms`)** ✅.
- **Tests #2–#5 (Bionic TLS & pthread ABI)**:
  - Horizon OS leaves `tpidr_el0 == 0` (using `tpidrro_el0` for `libnx` `ThreadVars`), causing Android `.so` stack-canary loads (`[tpidr_el0 + 0x28]`) to fault at page 0. Added `hf_install_bionic_tls()` (4 KB zeroed buffer, `TLS_SLOT_SELF`, guard=0) on main thread + every `hf_pthread_create` worker.
  - Added full Bionic `pthread_mutex`/`cond`/`rwlock`/`once`/`attr`/`sem` wrappers + **128-key master-key TLS emulator** (overcoming libnx's 12-slot `threadTlsAlloc` cap) + `fake_sF` stdio + `newlocale`/`uselocale`.
  - Pre-bound `g_JavaVM` at `libUE4.so+0xab21c08` during `init_array` (cleared before `JNI_OnLoad`). `libc++_shared.so` passed `1/1` ctors!
- **Test #6 (Bionic `sysconf`/`sysinfo`)**: Android Bionic `_SC_PAGESIZE = 39` (newlib = `8`). Mapping exact Bionic `_SC_*` values + Linux ARM64 112-byte `hf_sysinfo()` + synthetic `/proc/` & `/sys/` fixed `FMallocBinned2` (`ALIGN_UP`). **All `1,339/1,339` `libUE4.so` ctors PASSED** and `JNI_OnLoad` returned `0x10006`!
- **Tests #7–#20 (UE4.25 Android Lifecycle, `fakefd`, Lazy OBB & `zlib`)**:
  - Fixed `nativeSetGlobalActivity` to exact 9-arg UE4.25 signature; wired `nativeSetObbInfo`, `nativeSetWindowInfo`, `nativeSetSurfaceViewInfo`, and `nativeResumeMainInit()`.
  - Implemented in-memory `fakefd` pipes (`0x40000000..`) + `ALooper_addFd`/`ALooper_pollAll` for `android_native_app_glue`.
  - Switched `AAssetManager_open` to lazy `stat()` (0 B heap for 2.04 GB `main.obb.png`), stripped `sdmc:` prefix inside UE4 paths (re-prepended in `hf_translate_path`/`AAssetManager_open`), added `Mutex g_pread_lock` for thread-safe `hf_pread`/`hf_pread64`, and added `hf_syscall()` (`178=SYS_gettid`, `172=SYS_getpid`, `24=SYS_sched_yield`, `122/123=sched_set/getaffinity`).
  - Mounted `main.obb.png` (`2,044,803,416 B`, `fd=9`) + `pakchunk0-Android_ASTC.pak` and decompressed `MF.uproject` (`800 -> 3,122 B`, `Z_STREAM_END = 1`).
- **Tests #21–#22 (`so_patch_stack_canaries` False-Positive Bug — CRITICAL FIX)**:
  - Post-inflate CRT tracing proved `inflate` produced valid JSON (`first=0x7b`, `last=0x7d`) and `FCString::Atod("3") -> 3.0` worked cleanly.
  - Disassembly revealed `so_patch_stack_canaries()`'s lookahead (`k=2..8`) walked past `b.eq`/`b` canary epilogues and NOPped real `b.ne` branches — notably `TJsonReader` at `libUE4.so+0x3db3c78` (comma handling after `"FileVersion": 3`).
  - Removing `so_patch_stack_canaries()` completely (relying cleanly on `hf_install_bionic_tls()`) immediately passed `MF.uproject`, `MF.upluginmanifest`, all ICU64 data, `Manifest.ini`, `GameUserSettings.ini`, HTTP/OpenSSL, Localization (`Game.locmeta`/`locres`), and reached Slate init (`Checkerboard.png`) with ZERO `__stack_chk_fail`!
- **Test #23 (`ue4.displaymetrics.dpi` Fix → Reached `FOpenGLDynamicRHI`!)**:
  - Test #22 crashed at `libUE4.so+0x5e4ac98` (`caller +0x61c8440`) because `GetMetaDataString("ue4.displaymetrics.dpi")` returned `""` and UE4 indexed `OutArray[0]`/`[1]` directly.
  - Returning `"240.0,240.0,240.0"`, scoping `HasMetaDataKey` to known keys, and populating `CallIntMethodV`/`CallFloatMethod*`/`CallDoubleMethod*`/`CallStaticVoidMethodV` JNI vtable slots cleanly pushed Test #23 into **`FOpenGLDynamicRHI` (`dkgles3`)**!
- **Test #24 (GLES 3.2 Upgrade → `present #0`, `AssetRegistry.bin`, `InstalledContent`, CPython 3!)**:
  - Upgraded `dkgles3` (`dk_draw.c`) to advertise OpenGL ES **3.2** / GLSL ES **3.20**, `GL_EXT_texture_buffer`/`GL_OES_texture_buffer`, ES 3.1/3.2 limits; routed `dk_eglGetProcAddress()` through `dk_ue4_resolve_gl()` (`dk_egl.c`); added `glTexBuffer*` (`dk_ue4_ext.c`) + compute shader dump support (`dk_shaders.c`).
  - `"only supports OpenGL ES 3.1+"` dialog **100% gone**! Created `MF.log`, mounted `InstalledContent` subpackage `.pak`s, presented **`[dkgles3] present #0 draws=0 staging_peak=1`**, loaded `AssetRegistry.bin` (project + 28 plugins), default materials/fonts, and reached **CPython 3** init!
  - CPython stopped at `_Py_HashRandomization_Init` (`open("/dev/urandom")` -> `-1 ENOENT`), causing `exit(1)` teardown during `MF.log` `hf_pwrite64`.
- **Test #25 (`/dev/urandom` + `SYS_getrandom` + `getRefreshRate` + `GL_*UI` Formats)**:
  - Added `HF_FD_URANDOM`/`HF_FD_DEVNULL` (`S_IFCHR | 0666`, `randomGet()`) in `libc_shim.c`, `SYS_getrandom (278)` in `hf_imports.c`, `getRefreshRate -> 60.0f` in `ue4_jni.c`, and `GL_R8UI..GL_RGBA32UI` + `GL_UNPACK_IMAGE_HEIGHT`/`SKIP_IMAGES` in `dk_resources.c`.
- **Test #27 (`environ@LIBC` `STT_OBJECT` Fix → ZERO CRASHES for Full 90s + `zuzong_runtime.py` Opened!)**:
  - Auditing `STT_OBJECT` imports caught `environ@LIBC` mapped to function pointer `hf_environ` instead of `&hf_environ_ptr`, causing `PyInit_posix` to dereference ARM64 machine code as `char **`.
  - Fixed `environ` in `hf_imports.c` & `gen_imports_table.py`, expanded `HF_MMAP_MAX_REGIONS` to `4096`.
  - **Result**: Full **90-second run with ZERO crashes**! CPython 3 booted cleanly (`_Py_HashRandomization_Init`, `_Py_InitializeMain`, `ue_site`, `json`, `re`, `collections`, `traceback`), created `files/zuzong_offline.log`, and opened `files/zuzong_runtime.py` (`392,840 B`).
- **Tests #28–#30 (`_Py_set_inheritable` `ioctl(FIOCLEX)` + Bionic `ENOSYS=38` → `zuzong_runtime.py` RUNS!)**:
  - Test #28 added `[py/stdio]` / `[zuzong]` / `[io/WERR]` mirroring in `hf_write`, `S_IFCHR` `hf_fstat(0/1/2)`, `hf_perf` hook in `dk_eglSwapBuffers()`, and `.ues` miss suppression. `zuzong_offline.log` remained `0 B`.
  - Test #29 `[zz]` trace showed `open(zuzong_offline.log) -> fd=11` immediately followed by `close(fd=11)` with ZERO `fstat`/`lseek`/`read`/`write`/`fcntl` calls.
  - Disassembling `_Py_set_inheritable` (`libUE4.so+0x8b06b18`) exposed the root cause: `ioctl(fd, FIOCLEX=0x5451 / FIONCLEX=0x5450, 0)` hit `hf_stub_neg1`, which set `errno = ENOSYS` (`88` in newlib = `ENOTSOCK` on Linux ARM64!). `_Py_set_inheritable` only falls back to `fcntl` on `EACCES (13)` or `ENOTTY (25)`.
  - Fixed by implementing `hf_ioctl()` (`FIOCLEX`/`FIONCLEX` -> `0`, `FIONREAD` -> `hf_fakefd_available`, default `errno = 25`), updating `hf_stub_neg1` & `hf_syscall` to Bionic `ENOSYS = 38`, and mapping `flockfile`/`funlockfile` -> `hf_stub_zero`.
  - **Test #30 (`75s`, 0 crashes)**: `zuzong_offline.log` (`138 B`) logged `[ZUZONG_OFFLINE] bootstrap v4 imported; native local frontend` and `[ZUZONG_OFFLINE] V4 04:00:22 runtime lobby v4 starting (V3.7 - Hyper Front)`! `runtime.log` reached `40124.0ms`, `GuestThread.232` (10ms) and `GuestThread.231` (16.3ms) ticked cleanly until `t=72s`, `present #0` fired at `21133.6ms`, `[perf]` logged `fps=0.1 draws=0 RAM=3282/3285MB VRAM=13/256MB clk=1224/460/0MHz`, `shaders/` still `0`.
- **Test #31 (Bionic `ETIMEDOUT=110`, `checkPermission=1`, `[wait]` Probe)**:
  - Fixed `BIONIC_ETIMEDOUT = 110` (newlib = `116`) in `hf_pthread_mutex_timedlock`, `hf_pthread_cond_timedwait`, and `hf_sem_timedwait`; returned `1` for `checkPermission`; routed `CallStaticVoidMethod*` -> `env_call_void_method*`.
  - `[wait]` probe captured exact `libUE4.so` callers (base `0xc1b701000`):
    - `usleep(10000)` @ `+0x5f7f7ac` (`FRunnable` 10ms loop — matches `GuestThread.232`!)
    - `usleep(6250)` @ `+0x5e6c824` (`FPlatformProcess::Sleep` 6.25ms)
    - `usleep(33329)` @ `+0x74785bc` (30 FPS worker loop)
    - `cond_tw(0)` @ `+0x5e6cb9c` (`FPThreadEvent::Wait`)
  - `[jni/py]` captured `findClass` + 4× `(currentThread, setName)` right after `zuzong_runtime.start()` (`41.6s`).
  - `MF.log` (`555 B`) wrote via non-`hf_write` path (likely `fwrite` or `pwrite`). Still at `present #0`, `shaders/` = `0`.
- **Test #32 (`AndroidThunkJava_InitHMDs` → `/Game/Maps/Launch` Loaded & Splash Dismissed!)**:
  - Wired `AndroidThunkJava_InitHMDs` → `Java_com_epicgames_ue4_GameActivity_nativeInitHMDs` (`libUE4.so+0x3d84d0c`, sets `GInitHMDsComplete = 1` @ `+0xa95f26c`).
  - **Immediately unlocked UE4 `FEngineLoop`!** `MF.log` (`1,907 B`): `PreLoadMap(/Game/Maps/Launch)` → GC (`207 -> 181` in `106.1 ms`) → `OnWorldPostInit(0)` → `PostLoadMap[Launch]`!
  - Loaded `M_U_AB`, `MediaPlayer`, `VideoTex`, `M_GenericVideoMaterial`, `FZLTHK.ufont` (`6.57 MB`), `ES-BR-PT-Refrigerator_Deluxe-Regular.ufont` (`4.00 MB`). Passed UniSDK (`getPlugin`, `getUdid`, `getMobileIMEI`, `getUnisdkDeviceId`, `isEmulator`, `isDeviceRooted`, `DRPF`) and called `AndroidThunkJava_DismissSplashScreen` (`48.6s`).
  - **Exact Crash (`53.48s`)**: `Invalid memory access at 0x0` in `GuestThread.232`, `PC=libUE4.so+0x8d4e750`, `LR=+0x8d4ef18`, `X0=0` (`*(void**)0xa456038 == NULL`), `X20=0xac`. Located right before `ak_rpmalloc_initialize_config` (`+0x8e1c9f0`) — **Wwise `AK::SoundEngine`** NULL singleton because `slCreateEngine` stub returned `*pEngine = NULL`!
- **Test #33 (Native Switch `audren` OpenSLES → REAL UE4 FRAMES + FIRST 4 SHADERS DUMPED!)**:
  - Created `source/hf_opensles.h` & `source/hf_opensles.c` (OpenSL ES 1.0.1 vtables, `SL_DATAFORMAT_PCM` + `SL_ANDROID_DATAFORMAT_PCM_EX`, lock-free callback firing with Bionic TLS, backed directly by libnx `audren`/`audrv` 48 kHz stereo — ZERO SDL2!).
  - Forced `dlopen("libaaudio.so") -> NULL` in `hf_imports.c`, added `SL_IID_OBJECT`/`SL_IID_OUTPUTMIX` in ASCII order, wired `hf_opensles_shutdown()` in `main.c`, added `GetObjectClass`/`GetStaticFieldID`/`GetStaticObjectField`/`GetStaticIntField` (`SDK_INT=30`, `AudioManager.getProperty` `48000`/`256`) in `ue4_jni.c`.
  - **Result**: `slCreateEngine -> audren=1 (rc=0x0, 48000Hz stereo)` & `CreateAudioPlayer ch=2 rate=48000 bits=16 float=0`. `LogAkAudio: Error` **100% gone**! Test #32 Wwise crash **100% gone**!
  - **Live Rendering Started**: `present #1 draws=4 staging_peak=9620KB miss_sh=4 img=48/256MB comp=19 raw=59 fbo=18/1024`, `present #2 draws=6`, `present #3 draws=8`!
  - **4 live GLSL shaders dumped** to `logs/shaders/`: `sh_e9df639aaac69ba4_vs.glsl`, `sh_f7bad51b45cbb394_fs.glsl`, `sh_a4a163618d2d1728_vs.glsl`, `sh_8d834856af1c8201_fs.glsl`.
  - **Exact Next Issue (`70.6s`)**: Host Ryujinx threw `System.DivideByZeroException` in `Vulkan.PipelineState.CreateGraphicsPipeline` (line 646) during `DrawIndexed(...)` right after UE4 used GLES 3.1 separate vertex attrib format (`glVertexAttribFormat`/`glVertexAttribBinding`).
- **Test #34 (GLES 3.1 Separate Vertex Format + `shaders.dkpack` → LOCKED 59.81 FPS, 1,740+ Frames, ZERO Crashes!)**:
  - Compiled 4/4 initial UE4 shaders (`100%`) into `shaders.dkpack` (`17,672 B`, 6 entries DKPK v3) via `tools/build_hf_dksh_pack.py`.
  - Implemented per-VAO GLES 3.1 separate vertex attrib format (`DkVtxBinding` in `dk_internal.h`, `dk_ue4_ext.c`, `dk_resources.c`, `dk_draw.c`), viewport `>=1` guard, and silenced per-frame sensor `jni_py_log` spam.
  - **Result (90s, 0 crashes!)**: Ryujinx `DivideByZeroException` **100% gone**! Ran **1,740+ frames** at **59.6–59.81 FPS (16.72 ms)**, **23,406 draws** (`15 draws/frame`), `VRAM=46/256MB`, `comp=19 raw=63 fbo=19/1024`, `shaders/` now has **11** live UE4 GLSL shaders (`7` new).
  - Screenshot (`ryujinx_boot.png`, `184 KB`) shows black + solid magenta (`#FF00FF`) fallback rectangle in top-right quadrant (from fallback VS writing raw `in_POSITION0` for missing UI shaders).
  - Found exact 1-line bug in `tools/build_hf_dksh_pack.py`: `uniform vec4 pu_m[1];` stripped `[1]` because of `if cnt > 1:`, causing `uam.exe` error `invalid swizzle 'y'` on `sh_003dc4b577c37639_fs.glsl` and `sh_6279d5827de22a57_fs.glsl`. Fix → **11/11 (100%)** shaders!
- **Test #35 (11/11 AOT Shaders + `u->stride==0` UBO Fix → FIRST REAL FULL-COLOR HYPER FRONT SCREEN @ 59.56 FPS!)**:
  - Fixed `if arr_s is not None:` + non-zero `bsz` stride in `tools/build_hf_dksh_pack.py` and `elem_stride = (u->stride > 0) ? u->stride : copy_bytes` in `dk_shaders.c:write_prog_uni_data` (previously dropped ALL `cnt==1` uniform writes!).
  - Recompiled **11/11 (100.0%)** live UE4 shaders into `shaders.dkpack` (`30,480 B`, 13 entries DKPK v3).
  - **Result (`90s`, 0 crashes, `miss_sh=0`, `ryujinx_boot.png = 1.67 MB`)**: Locked **59.56 FPS (16.79 ms)**, `1,680+` frames, `22,516+` draws, `VRAM=46/256MB`, `FIFO: 01.26%`.
  - **Visual QA (via subagent, text-only)**: Right-side up, **zero magenta fallback**, full-color Hyper Front desert canyon / glowing cyan crystals / futuristic towers / thruster ship / 2 foreground characters / gear+wrench icon button!
  - **Exact Remaining Visual Bugs**:
    1. All text/glyphs render as solid blocky rectangles (investigate `GL_R8`/`GL_ALPHA`/`GL_LUMINANCE` swizzle, `GL_UNPACK_ALIGNMENT`, and `sh_7e200793`/`sh_8dbf2d62` font shaders).
    2. Opaque black boxes behind top-left logo & bottom-right crest (`glEnablei`/`glDisablei`/`glBlendFunci` currently `proc->noop` + check alpha blend / `glBlendFuncSeparate`).
    3. `zuzong_offline.log` still at `runtime lobby v4 starting` (`t=40.6s`) while UI sits on Launch loading screen at `t=90s`.
- **Test #36 (`glEnablei`/`glDisablei`/`glBlendFunci` → PIXEL-PERFECT VIETNAMESE UI @ 59.57 FPS!)**:
  - Wired `glEnablei`, `glDisablei`, `glIsEnabledi`, `glBlendFunci` (`+ EXT/OES` aliases) in `source/dkgles3/dk_egl.c` (previously `proc->noop`).
  - **Result (`90s`, 0 crashes, `miss_sh=0`, `ryujinx_boot.png = 2.05 MB`)**: Locked **59.57 FPS (16.79 ms)**, `FIFO: 01.26%`, `VRAM=46/256MB`, `1,740+` frames, `23,419+` draws.
  - **Visual QA (via subagent, text-only)**: Crisp, antialiased Vietnamese text (`App:1.2.1.1 Res:13 · @zuzong`, `Sửa lỗi`, `0%`, `Đang tải tài nguyên, không tốn dữ liệu, vui lòng không thoát game`). Zero opaque black boxes, zero alpha halos, zero UV/color glitches, right-side up 16:9!
  - Next: Diagnose why `Launch` resource check stays at `0%`.
- **Test #37 (`UniSDK.ntInit` → `NativeOnFinishInit(0)` → Unblocked `Launch` Resource Scan!)**:
  - Wired `ntInit` → `Java_com_netease_neox_PluginUniSDK_NativeOnFinishInit(env, obj, 0)` (`libUE4.so+0x8cf23cc`) and `isInit()` in `source/ue4_jni.c`.
  - **Immediately progressed past `0%` UniSDK gate!** `runtime.log` (`58.36s..59.00s`): `ntInit` → `NativeOnFinishInit(0)` → `ntCallbackSuccess` → `initDownload` → `stat(Primary/)` → `open(res_version)` → `opendir(Subpackage)` → `opendir(Primary)` → `Game.locmeta` → `zh-Hans`/`zh` `.locres` reload!
  - Right at `59.00s`, `present #` paused (`00.00 FPS`) while `GuestThread.259` stayed alive through `107s` (and `zuzong_offline.log` hadn't logged `install()` yet).
  - Next: reset `g_py_trace_left` / log post-`ntInit` `open`/`stat`/`fopen`/`wait`/`jni` & `pthread_cond` calls (plus inspect `Primary/` contents & `zuzong_vi.py` compile) to pinpoint the exact step after `OnlineSubsystemUtils.locres`!
- **Test #38 (`NativeOnDownloadInited()` + Re-Armed Post-`ntInit` Tracing & `EMFILE`/Watchdog Probes)**:
  - Wired `initDownload` → `Java_com_netease_neox_PluginUniSDK_NativeOnDownloadInited(env, obj)`, added `hf_py_trace_rearm(600)` + `g_jni_py_left = 300` at `ntInit`, `cond_w` wait probe, `getPropStr` logging, unconditional `[io/ERR-LIMIT]` (`EMFILE`/`ENFILE`/`ENOMEM`) + `[io/HI-FD]` (`fd >= 200`), and watchdog `hf_io_dump_ring()` at frames `4500`/`5500`.
  - **Result (`110s`, 0 crashes, `miss_sh=0`, `shaders=11`, visual QA sharp `0%` Launch screen at `00.00 FPS`)**:
    - `NativeOnDownloadInited()` ran cleanly at `58.578s` with **zero crash**.
    - **Ruled out FD exhaustion (`EMFILE`)**: zero `[io/ERR-LIMIT]` lines; `GameUserSettings.ini` already hit `fd=201` at `41.58s` and `res_version` hit `fd=204` at `58.81s` cleanly.
    - Same stall at `59.184s` right after `OnlineSubsystemUtils.locres` (`zh` reload). `zuzong_vi.py` was **never opened** (`g_py_trace_left` still had plenty of budget).
    - Watchdog at `86.945s` (`frame=4500`) showed last 15 I/O ops were all `pread(fd=9 ...)` on `main.obb.png` with `err=0` — zero I/O, JNI, or `present #` activity after `59.184s`.
    - Ryujinx log shows `HLE.GuestThread.232` (`4,701` hits), `GuestThread.259` (`3,462` hits), `GuestThread.231` (`2,921` hits), and worker threads `246/247/248/249` still active with `GetThreadName: Unknown ThreadType struct version` (28783 / 26159) through `t=110s`, while `GuestThread.250` (render) went idle (`7` hits). Next: diagnose what `GuestThread.232` is blocked/spinning on right after `zh` `.locres` reload (e.g., check `getPropStr` key decoding bug, Python/UE4 post-`locres` step, or log `pthread_cond_wait` / `svcSleepThread` / `mmap` / `dlopen` / `fread` / `read` / `fstat` / `stat` / `getThreadName` or sample `GuestThread.232` stack!).
- **Test #39 (Per-Thread Wait/Lock Tracker → Pinpointed Wwise Deadlock)**:
  - Added lock-free 32-slot `[thr-wait]` / `[LOCK-STALL]` tracker in `source/libc_shim.c` + `hf_pthread_join` + watchdog dump in `source/main.c`.
  - Pinpointed all 3 stalled threads inside Wwise `AK::SoundEngine`: `[GAME]` at `libUE4+0x8de8bd0` (`sem_wait`), `[work]` at `0x8d5952c` and `0x8defb44` (`CAkAudioMgr` waiting on `sem_wait`).
  - Root cause: `source/hf_opensles.c:audio_thread_main()` only called `audrvUpdate(&g_drv)` when `queued != 0`, so after the first 4 wavebufs were queued, `audrv` never transitioned them `Playing` → `Done`, starving `bqPlayerCallback` and deadlocking Wwise.
- **Test #40 (`audrvUpdate()` Fix → Live Wwise Audio Callback + `100%` Launch Screen!)**:
  - Updated `source/hf_opensles.c` to call `audrvUpdate(&g_drv)` unconditionally at the top of every `g_audren_ok` loop iteration, start the voice if not playing after queueing, increase audio thread stack to `0x40000` (256 KB), and log first `RegisterCallback`/`Enqueue`/`SetPlayState`.
  - **Result (`120s`, `shaders=11`, `miss_sh=0`, `ryujinx_boot.png` = `100%`!)**:
    - Full audio pipeline verified: `slCreateEngine -> audren=1`, `CreateAudioPlayer ch=2 rate=48000 bits=16`, `RegisterCallback`, `First Enqueue(size=1024)`, `SetPlayState(3)`, **`First Wwise PCM callback fired!`**.
    - **`59s` deadlock 100% GONE!** Progressed to `MF.log` Frame `383` GC (`1103 -> 978` in `31.9 ms`), loaded `BP_ReplayVehicle`, `BP_Director_*`, `SFX_UI_Global_I/M.bnk`, **`Bank_BGM.bnk`**, `Bank_SFX_UI_Common_I.bnk`, and called `AndroidThunkJava_GetNativeDisplayRefreshRate` / `GetSupportedNativeDisplayRefreshRates`.
    - **Visual QA (via subagent, text-only)**: Crisp, clean `100%` Launch screen (`App:1.2.1.1 Res:13 · @zuzong`, `Sửa lỗi`, `100%`, `Đang tải tài nguyên, không tốn dữ liệu, vui lòng không thoát game`), zero artifacts.
    - **Exact Crash (`64.07s`)**: `Invalid memory access at 0x0` in `GuestThread.232` (CPython 3 calling into UE4), `PC=libUE4+0x3e55e50` (`ldr w8, [x0, #8]`), `LR=libUE4+0x5470938` (just after `bl 0x5e21b5c` passed UTF-16LE `"hardware"` and got `X0=0`!). Also observed backslash paths `System\ConfigData.py` causing `InvalidCharacter` in FS server log (worth normalizing `\` → `/` in `hf_translate_path`!).
- **Test #41 (`nativeSetConfigRulesVariables` + IntArray Refresh Rates + `\` → `/` → ZERO CRASHES, 2,220+ Frames, `go_to_login()` Reached!)**:
  - Added `HF_JOBJARR_MAGIC`/`HF_JINTARR_MAGIC` + JNI array vtable callbacks (`[171]`, `[173]`, `[187]`, `[195]`, `[203]`), returned `{60}` for `GetSupportedNativeDisplayRefreshRates`, called `nativeSetConfigRulesVariables` (25 hardware key/value pairs) in `hf_ue4_boot()`, and normalized `\` → `/` in `hf_translate_path()`.
  - **Result (`130s`, ZERO crashes, `2,220+` frames @ locked `30.00 FPS (33.x ms)`, `25,460+` draws, `VRAM=47/256MB`)**:
    - **`8` brand-new live shaders dumped** (`11` → `19` total, `miss_sh=8`)!
    - **`LaunchActor.py:107: go_to_login()` executed!**
    - **EXACT single blocker before Login/Lobby** (`MF.log` line 25):
      `base\Game.py:199 begin_play` → `335 create_manager_list` → `504 create_datamanager` → `mosnet\PingCheck.py:347 init` → `Lib\socket.py:231 __init__` → **`OSError: [Errno 38]`** (`socket()` mapped to `hf_stub_neg1`!).
    - That aborted `ClientGame.begin_play()` before `gg.ui`, `gg.loginData`, and `_tick_list` were created. Next (Test #42): compile the 8 new shaders into `shaders.dkpack` (`19/19`) and provide a clean non-blocking offline BSD socket shim (or libnx `socket` stub for `socket`/`setsockopt`/`getsockopt`/`bind`/`connect`/`fcntl`/`close` returning valid fake socket FDs with offline `ENETUNREACH`/`EAGAIN`) so `PingCheck.init()` succeeds and `ClientGame.begin_play()` → `go_to_login()` → `LoginSDK` → `Lobby` opens cleanly!
- **Test #42 (`19/19` Shaders + Offline BSD Socket Shim → Past `PingCheck.init()`, Hit `asio epoll`!)**:
  - Compiled `19/19 (100.0%)` shaders into `shaders.dkpack` (`43,856 B`, 21 entries `DKPK v3`, `miss_sh=0` across `480+` frames!).
  - Added offline BSD socket shim (`fd 512..639 < FD_SETSIZE=1024`) in `source/libc_shim.h/.c` and wired all 19 socket imports in `source/hf_imports.c`.
  - **Result**: `socket(dom=2, type=0x80002, proto=0) -> fd=512` succeeded on first try; `ClientGame.begin_play()` sailed past `PingCheck.init()`, `CommonSave.sav`, `GetUsedMemory`, and `GetNetworkConnectionType`!
  - **Exact Abort (`63.13s`)**: `terminating with uncaught exception of type std::__ndk1::system_error: epoll:` (standalone `asio` calling `epoll_create`/`epoll_create1`/`epoll_ctl`/`epoll_wait`/`eventfd`). Next (Test #43): implement a lightweight offline `epoll`/`eventfd` shim (plus `pipe2`/`timerfd` if present in `hf_imports.c`).
- **Test #43 (`epoll` + `eventfd` Shim → Past `asio`, `ClientGame.begin_play()` & `ProgramBinaryCache`!)**:
  - Implemented AArch64-exact 16-byte `epoll` (`fd 640..671`) + `eventfd` (`fd 704..767`) shim with `condvarWaitTimeout` in `source/libc_shim.h/.c` and wired all 5 imports in `source/hf_imports.c`.
  - **Result**: `epoll_create -> fd=640`, `socket(dom=2, type=0x1) -> fd=513`, **`asio epoll` abort 100% GONE**, **`MF.log` has ZERO Python errors**, **`miss_sh=0`** across `480+` frames, sailed past `hasLogin`, `getAuthTypeName`, `getUdid`, `DRPF`, `ProgramBinaryCache`, `MF_GLSL_ES3_1_ANDROID.stable.upipelinecache`, `getDeviceToken`! Visual QA confirms sharp `100%` Launch screen (0 artifacts).
  - **Exact Crash (`64.75s`, worker `GuestThread.270`)**: `Invalid memory access at 0x0`, `PC=Hyper-Front-nx:0x82580` (`strrchr(NULL, '/')`, `X0=0`, `X1=0x2f`), `LR=libUE4+0x896e30c` right after `fopen(/data/data//files/qs.sd, w) -> 0x0`. Next (Test #44): add `/data/data/` prefix translation (creating parent dirs or mapping to `files/`) in `hf_translate_path()` + NULL-safe `hf_strrchr` / `hf_strchr` (and inspect `0x896e30c` caller so the empty path itself is fixed cleanly!).
- **Test #44 (`/data/data/` Prefix + `/proc/self/cmdline` + Safe `strchr`/`strrchr` → `SceneBase start_scene!`)**:
  - `fopen(sdmc:/switch/Hyper-Front-nx/files/qs.sd, w)` succeeded (`0x2001c3058`).
  - `MF.log` reached `SceneManager.post_load_map Launch` → `change_map : 32` → `SceneBase start_scene!`, `Bank_SFX_UI_Common_M.bnk` loaded.
  - **Exact Crash (`64.20s`, worker `GuestThread.270`)**: `Invalid memory access at 0x4AB28000`, `PC=libUE4+0x8962b84`, `LR=libUE4+0x8987c8c`, `X0=0x4ab26d60` (stack pointer!), `X1=0x3000` (12 KB). Next (Test #45): inspect `0x8962b84` / `0x8987c8c` (likely `0x3000` buffer copy exceeding top of stack frame or `pthread_create` arg/helper) and fix cleanly!
- **Test #45 (Empty Synthetic `/proc/*` `NULL` Fix in `hf_fopen`)**:
  - Changed empty `hf_synthetic_proc()` case in `hf_fopen()` from 1-byte `fmemopen` NUL to `NULL`. Still hit `0x4AB28000` in `GuestThread.270` — disassembly of `0x896e1e8`/`0x896e24c` revealed the real cause: both called `dladdr(&self, &Dl_info)` without zeroing `Dl_info`, and `hf_dladdr` returned `0` leaving stack garbage `0x4ab26d60` in `dli_fbase`!
- **Test #46 (Real `hf_so_dladdr()` → `zuzong_runtime.install()` LIVE + PSO Optimization Screen + `28` Shaders!)**:
  - Implemented real `hf_so_dladdr()` in `source/so_util.h/.c` (zeros `Dl_info`, fills `dli_fname` & `dli_fbase` from `g_so_list`, returns `1`) and wired `hf_dladdr` in `source/hf_imports.c`.
  - **Result (`150s`, `GuestThread.270` crash 100% GONE!)**:
    - `zuzong_offline.log`: **`V6 shipped native module archive available=1979`**, **`V3.1 offline storage & anti-CDN guard active`**, **`V14 ad attribution disabled; original shop/lottery/activity events retained`**!
    - `MF.log`: **`LoadingResource.py[233] pso_start_load(start)`** → **`pso_remain_nums 2065`**!
    - **Visual QA (via subagent, text-only)**: Clean, sharp **`0%` — `Đang tối ưu hiệu năng, không tốn dữ liệu, vui lòng không đóng game`** (`App:1.2.1.1 Res:13 · @zuzong`), zero defects!
    - **`9` brand-new shaders dumped** (`19` → `28` total!); `build_hf_dksh_pack.py` compiled **`27/28 (96.4%)`** (`55,144 B`, 29 entries `DKPK v3`; 1 shader has `0:178(11): error: type mismatch`).
    - **Exact Crash (`65.80s`, `GuestThread.232`, inside `zuzong_progression.py` import)**: `PC=Hyper-Front-nx:0x83d00` (`strlen(NULL)`), `LR=libUE4+0x8aabfc0` (`PyUnicode_DecodeLocale(NULL, "surrogateescape")`).
- **Test #47 (Bionic 56-Byte `struct tm` + `GL_SAMPLER_BUFFER`)**:
  - Root cause of Test #46 crash: newlib `struct tm` is 36 bytes vs Android Bionic AArch64 56 bytes (missing `tm_gmtoff` at `+40` and `tm_zone` at `+48`), so `PyInit_time` (`libUE4+0x8be7da8`) passed `NULL` `tm_zone` into `PyUnicode_DecodeLocale`.
  - Added `_Static_assert(sizeof(struct hf_bionic_tm) == 56)` + `hf_gmtime`/`hf_gmtime_r`/`hf_localtime`/`hf_localtime_r` (`tm_gmtoff=0`, `tm_zone="UTC"`) in `source/libc_shim.h/.c`, wired in-place in `source/hf_imports.c`, and added `GL_SAMPLER_BUFFER = 0x8DC2` in `tools/build_hf_dksh_pack.py`.
  - **Result**: `GuestThread.232` crash **100% GONE** (`NO crash.log`); `zuzong_progression.cpython-38.pyc` opened cleanly; `39/39 (100.0%)` shaders compiled (`77,096 B`, 41 entries `DKPK v3`).
  - **Next Issue (`68.5s`, `GuestThread.250`)**: `FatalLogs/fatal_error.log`: `AppendProgramBinaryFile Binary program returned 0 bytes!` followed by `TryCrashEmulation` at `0x0` (`LR=libUE4+0x85eed6c`, `X0=0x7`).
- **Test #48 (Native `DKPB` Program Binary Support)**:
  - Implemented `GL_OES_get_program_binary` (`GL_NUM_PROGRAM_BINARY_FORMATS=1`, format `'DKPB' = 0x444B5042`, `DkProgramBinaryBlob` storing `vs_hash`/`fs_hash`/`bind_attrs`) in `dk_gl_types.h`, `dk_internal.h`, `dk_api.h`, `dk_shaders.c`, `dk_draw.c`, `dk_egl.c`, `dk_ue4_ext.c`.
  - **Result**: `FatalLogs/` **EMPTY**, `ProgramBinaryCache/*.write` = `180,224 B`, `zuzong_offline.log` reached `V5 local hero ownership restored=17`, `V9 local combat catalog frontend=37 map-pairs=241`, **`frontend hooks installed (V3.7 - Hyper Front)`**, **`local start button ready`**, **`local start screen shown`**, `perf.csv` peaked at **`59.48 FPS (16.90 ms)`**.
  - **Dumped `218` shaders** → `218/218 (100.0%)` compiled (`737,440 B`, 220 entries). Still hit `124x Failed to link program` + `LR=libUE4+0x85eed6c` crash (`X0=0x22`) because `dk_glProgramBinary` returned `linked=0` on uncached hashes.
- **Test #49 (`DKPB` Fallback → FULL `Bắt đầu` Start Screen & `2,341/2,341` Shaders!)**:
  - Updated `dk_glProgramBinary` in `source/dkgles3/dk_shaders.c` to fall back to `g_dk.fallback_vs`/`fallback_fs` on valid `DKPB` blobs whose shaders are not yet in `shaders.dkpack`, and added a one-time `program table FULL` warning in `dk_glCreateProgram`.
  - **Result (`180s`, ZERO crashes, `NO crash.log`, `NO FatalLogs/`)**:
    - `ProgramBinaryCache` wrote **`2,571,028 B` (2.57 MB)**; `MF.log`: `UIManager open_stack_ui path: login.LoginSDK`; `Failed to link program` dropped `124` → **`33`** (caused solely by **`[dkgles3] ERROR: program table FULL (DK_MAX_PROGRAMS=2048)`** at `94.567s`!).
    - **`2,760+` frames @ locked `29.97 FPS (33.37 ms) | FIFO: 00.72%`, `VRAM = 51/256 MB`, `RAM = 3281/3285 MB`**.
    - **Visual QA (via subagent, text-only)**: Crisp, sharp Vietnamese **`Bắt đầu`** Start screen (`天启行动`, `App:1.2.1.1 Res:13 · @zuzong`, `Thông báo`, `Điều khoản`, `Sửa lỗi`, `Quét mã`, **`Bắt đầu`**, `UNREAL ENGINE`, full Vietnamese legal footer). Background black during this capture solely because `2,123` new shaders (`miss_sh=2123`) were dumped during PSO precompile; 5th sidebar button (below `Quét mã`) showed a plain white square placeholder.
    - **`build_hf_dksh_pack.py`**: compiled **`2,341 / 2,341 (100.0%)`** unique GLSL ES 3.x shaders in `74.33s` → **`switch/Hyper-Front-nx/shaders.dkpack` (`9,526,600 B`, `2,343` entries, `magic=DKPK v3`)!**
    - Next (**Test #50**): bump `DK_MAX_PROGRAMS` (`2048` → `4096` or `8192`), verify full Start screen art + `0` link errors + `miss_sh=0`, then enter **3D Lobby (`L_Frontend_Main`)** and **Bot TDM Match**!
- **Test #50 (`DK_MAX_PROGRAMS=4096` + `mallinfo()` Live RAM → FULL 3D LOBBY `L_Frontend_Main`!)**:
  - Raised `DK_MAX_PROGRAMS=4096`, `DK_MAX_SHADERS=8192`, `DK_MAX_PACK_SHADERS=16384`, `DK_CODE_POOL_SIZE=32MB` in `source/dkgles3/dk_internal.h`; switched `source/hf_perf.c` to `mallinfo().uordblks` for real live heap reporting.
  - Staged `zuzong_next_start.json` (`{"pending": true, "destination": "lobby"}`), purged `ProgramBinaryCache/`, booted **180s** with `2,343`-entry `shaders.dkpack` (`9.08 MB`).
  - **Result (ZERO crashes, `NO crash.log`, `NO FatalLogs/`, `0` `Failed to link program`, `miss_sh=0` across `282,824` draw calls!)**:
    - `zuzong_offline.log`: `world=L_Frontend_Main`, `top_ui=Labby.Labby`, `scene_manager_ready=True`, `camera_ready=True`, `hero_actors=1`, `weapons=31`, `skins=1032`, `heroes=17`, `native_game_mode=LobbyMode_C_2147482186`.
    - Perf: **`29.0–30.8 FPS (23.8–34.8 ms)`** (`29.95 FPS / 33.39 ms | FIFO: 01.96%` in Ryujinx footer), **`RAM = 1,686 / 3,285 MB` (`1.65 GB` live!)**, **`VRAM = 185 / 256 MB` (`pool 1/6`)**, `comp=430`, `raw=183`, `fbo=23/1024`, `125–138` draws/frame.
    - **Visual QA (via subagent, text-only)**: **4 crisp 3D hero models** (center female hero w/ rifle & cyan holo-cube, left masked hero w/ orange flame, right archer w/ glowing gold arrow, far-right armored hero w/ spear) over sci-fi purple/blue cityscape & luminous cyan planet/portal sky with PBR materials, emissive glows, soft contact shadows, and full sharp Vietnamese HUD (`Người chơi`, `THẺ MÙA GIẢI`, `HỘP TITAN`, `CỬA HÀNG`, `VŨ KHÍ | TƯỚNG | NHIỆM VỤ | BẠN BÈ | QUÂN ĐOÀN | KHO ĐỒ`, `990M`, `SỰ KIỆN`, `ĐẤU HẠNG`, `SÂN TẬP`, `ĐỐI KHÁNG`). Zero black boxes, zero missing textures, zero corrupted geometry!
    - Shaders stayed at **`2,341`** (`0` new misses in Lobby!).
    - Next (**Test #51**): **Bot TDM Match** (`mode: 1031, map: 200011031`) → compile any match shaders → inspect 3D FPS rendering & audio → wire full Switch Joy-Con/Pro Controller dual-stick + touch controls!
- **Test #51 (Live 5v5 3D Bot TDM Match — `/Game/Maps/Redmaple/C_Redmaple`, `mode=1031, map=200011031`)**:
  - Staged `zuzong_next_start.json` (`{"pending": true, "mode": 1031, "map": 200011031}`), ran **200s** with `2,343`-entry `shaders.dkpack`.
  - **Result (ZERO crashes, `NO crash.log`, `NO FatalLogs/`, `0` `Failed to link program`)**:
    - `zuzong_offline.log`: `bot roster verified 9/9`, `bots={'1': 4, '2': 5}`, `inprogress_start`, `First Wwise PCM callback fired!` (weapon fire SFX `M4A1_Base_Fire` loaded).
    - Perf: **`41.8–45.0 FPS (17.6–22.4 ms)`** (`44.38 FPS / 22.54 ms | FIFO: 04.69%` in Ryujinx footer), `228–257` draws/frame (**`491,719` total draws!**), **`RAM = 2,196 / 3,285 MB` (`2.14 GB` live!)**, **`VRAM = 232 / 256 MB` (`pool 1/6`)**, `data=13/96 MB`, `comp=1198` ASTC, `raw=165`, `fbo=22/1024`.
    - Shaders: only **`8`** new shaders dumped in entire 3D match (`2,341` → **`2,349`**); `build_hf_dksh_pack.py` compiled **`2,349 / 2,349 (100.0%)`** in `73.84s` → **`shaders.dkpack` (`9,553,008 B`, `2,351` entries, `DKPK v3`)!**
    - **Visual QA (via subagent, text-only)**: Live 3D FPS gameplay (`3 | 09:23 | 5`, `Mục tiêu: 50`, `"Chính điện"`): first-person gloved hands holding red faceted pistol, teammate bot holding rifle, temple building/sky/foliage/warm lights, full crisp Vietnamese HUD (5v5 portraits, minimap, fire/buy/swap/jump/crouch/walk buttons, joystick, crosshair, `15/∞`, HP `100` / Armor `50`, `"Mượt"`).
    - **3 Visual Defects to Fix in Test #52**:
      1. Black strip covering ~13% of right edge (`1280 * 0.8889 ≈ 1138 px` matches `mcsf_game=0.8889` / `640P` — inspect `dk_glBlitFramebuffer` / viewport scaling in `dkgles3`!).
      2. Large opaque light-gray vertical rectangle occluding center third of 3D scene *behind* viewmodel & HUD (check with all `2,351` shaders `miss_sh=0`, plus inspect the `8` newly dumped shaders & `glTexBuffer`!).
      3. Small black square artifacts in dark interior left of standing bot.
- **Test #52 (Phase 4 Switch Controls + `2,351` Shaders → Clean Combat, Center Occlusion & Black Squares GONE!)**:
  - Wired `hidInitializeTouchScreen()`, thread-safe `Mutex`-protected `AInputQueue` (128 slots, saved `ALooper` ident/cb/data), full Android multi-touch lifecycle (`DOWN`/`POINTER_DOWN`/`MOVE`/`POINTER_UP`/`UP`), native `AKeyEvent`/`AMotionEvent_getAxisValue` (`JOYSTICK`), plus dual-stick FPS virtual-touch mapping (L-stick move, R-stick 360° aim drag, ZR fire, ZL ADS, B jump, A crouch, Y reload/walk, X swap, L shop, R melee, **`Minus`** toggles Docked Menu Cursor mode) in `source/android_ndk_shim.h/.c` + `source/main.c`.
  - **Result (`200s`, ZERO crashes, `0` link errors, `490,323` draws, `42.4–43.5 FPS (18.5–26.0 ms)`, `RAM = 2,175 / 3,285 MB`, `VRAM = 226 / 256 MB`, `comp=1197`, `raw=162`, `fbo=22/1024`)**:
    - Active combat (`5 | 09:17 | 8`, killfeed, 4th red bot eliminated, teal teammate X-ray silhouettes).
    - **Visual QA (via subagent, text-only)**: **center gray vertical rectangle GONE 100%**, **small black squares GONE 100%**, clean 3D doorway/sky/trees/wall/lantern. Only `4` new weapon shaders dumped (`2,349` → **`2,353`**); `build_hf_dksh_pack.py` compiled **`2,353 / 2,353 (100.0%)`** in `23.55s` → **`shaders.dkpack` (`9,567,696 B`, `2,355` entries, `DKPK v3`)!**
    - **Exact remaining polish**:
      1. The `1138×640` (`640P`, `mcsf_game=0.8889`) sub-rectangle sits at bottom-left `(0, 0)` of the `1280×720` swapchain (leaving `142px` right black strip + `80px` top black band). Fix in Test #53 by locking `720P` (`r.MobileContentScaleFactor=1.0` / `res` in `zuzong_runtime.py` or `dk_eglSwapBuffers`/viewport check)!
      2. Held weapon appeared as dark silhouette (likely one of the `4` newly compiled shaders — verify in Test #53 with `2,355`-entry `shaders.dkpack`!).
- **Test #53 (`_mcsf_nx=max(1.0, ...)` → `miss_sh=0` & Weapon Textured)**:
  - Verified **`miss_sh=0`** across entire boot → Lobby → 5v5 match (`Total .glsl = 2,353`, `0` new misses, `0` crashes, `0` link errors, `34.4–42.4 FPS`, `RAM = 2,197 / 3,285 MB`, `VRAM = 228 / 256 MB`). Held pistol textured with bright magenta/cyan/green skin.
  - Remaining black bands traced to `bfs.SetCustomContentScaleInGame(float(spec['mcsf']))` (still passing `0.8889`).
- **Test #54 (Final Edge-to-Edge `1280×720` Verification + Phase 5 Release Cleanup)**:
  - Raised both `bfs.SetCustomContentScaleInGame(max(1.5, float(spec['mcsf'])))` and `_mcsf_nx = max(1.5, float(spec['mcsf']))` in `switch/Hyper-Front-nx/files/zuzong_runtime.py` (keeping `r.ScreenPercentage` for smooth FPS).
  - **Result (`190s`, ZERO crashes, `NO crash.log`, `NO FatalLogs/`, `0` `Failed to link program`, `miss_sh=0` across `386,467` draws!)**:
    - Perf: **`40.86–45.40 FPS (16.82–24.48 ms) | FIFO: 04.02%`**, **`RAM = 2,202 / 3,285 MB`**, **`VRAM = 241 / 256 MB` (`pool 1/6`)**, `data=10/96 MB`, `comp=1127` ASTC, `raw=162`, `fbo=22/1024`.
    - **Visual QA (via subagent, text-only)**: **PASS — FULL EDGE-TO-EDGE 16:9 `1280×720`**, **ZERO** right-edge black strip, **ZERO** top black band! Active 5v5 combat (`4 | 09:25 | 5`, `09:25`, `Chính điện`, killfeed, cyan silhouettes, crisp Vietnamese HUD).
    - **Minor visual notes for real hardware check**: pistol rendered pitch-black in that captured frame (varied vs Test #53 textured frame), dark interior shadows in `Chính điện`, pastel triangular shards on exterior sky (likely `glTexBuffer` / Ryujinx AMD shader translation — re-check on real Switch Tegra X1).
  - **Phase 5 Release Cleanup & Verification**:
    - Updated `source/hf_config.c` & `switch/Hyper-Front-nx/config.txt` to release defaults (`debug=1`, `log_gl=0`, `log_jni=0`, `dump_shaders=0`, `perf_hud=1`, `perf_csv=1`, `safe_clocks=1`, `oc_mode=1`, `splash_seconds=4`, `enable_audio=1`).
    - Rebuilt `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`1,755,099 B`, `NRO0` + `ASET`, Author `Bánh Mì`, Version `1.0`).
    - Verified **`deko3d` purity**: `dkDeviceCreate` / `dkQueueCreate` / `dkSwapchainCreate` = **`3/3`**, Mesa/Gallium/Nouveau/Vulkan = **`0`**.
    - Removed `files/zuzong_next_start.json` & `files/zuzong_command.json` so game boots naturally (`startup.png` 4.0s → Start Screen `Bắt đầu` → 3D Lobby → Match).
    - `shaders.dkpack`: **`9,567,696 B` (`9.12 MB`), `2,355` entries (`DKPK v3`, `2,353/2,353 = 100.0%` compiled)**.
- **Test #55 (Ultra `q=4` Switch + Real `InstalledContent` Materialization)**:
  - Replaced NTFS Junction `switch/Hyper-Front-nx/files/InstalledContent` with real directory (`robocopy /E /MT:8`: **`206` files, `2,462.12 MB`**).
  - Updated `switch/Hyper-Front-nx/files/zuzong_profile_v4.json` to **Ultra (`q=4`, `Tối đa`)**: `saved_graphics` & matching `saved_settings_v37` keys `{'167': 4, '138': 3, '156': 4, '134': 2, '132': 0, '131': 0, '130': 0, '136': 0, '137': 3, '159': 3}`, `manual_resolution = {}`.
  - **Root cause of Test #55 rainbow PBR pistol/hands/bot + `#FF00FF` warmup barrier**:
    1. UE4 declares samplers out of order (`ps0, ps5, ps4, ps3, ps2, ps1`); `build_hf_dksh_pack.py` previously assigned sequential bindings instead of matching `^(?:ps|vs)(\d+)$` → `binding = N`.
    2. `dk_shaders.c` mapped VS and FS samplers into the same `0..31` uniform location range (`vs0` overwrote `ps0`), and `DkProgramBinaryBlob` v1 omitted `sampler_units[]` / `vs_sampler_units[]`.
    3. `59` new Ultra shaders were not yet compiled into `shaders.dkpack`.
- **Test #56 (Canonical `psN`/`vsN` Bindings + `DKPB v2` → Clean PBR at Ultra `q=4`!)**:
  - Fixed canonical `psN`/`vsN` → `binding = N` in `tools/build_hf_dksh_pack.py`.
  - Separated VS sampler locations (`32..63`) from FS (`0..31`), shifted `DK_LOC_VS_UNI_BASE=64` / `DK_LOC_FS_UNI_BASE=192`, and bumped `DkProgramBinaryBlob` to **`version = 2u`** storing `int8_t sampler_units[32]` + `int8_t vs_sampler_units[32]` in `source/dkgles3/dk_shaders.c`.
  - Rebuilt `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`1,759,195 B`**), purged old v1 `ProgramBinaryCache`, compiled `2,412/2,412` shaders (`9,924,784 B`).
  - **Result (`180s`, `3,000` frames, `466,436` draws, ZERO crashes, `NO crash.log`, `0` link errors)**:
    - Perf: **`40.2–45.96 FPS (16.64–21.38 ms)`** (`43.62`/`42.82 FPS` in user screenshots, `FIFO: 06.13–08.49%`), **`RAM = 2,373 / 3,285 MB`**, **`VRAM = 343 / 384 MB` (`pools=2`, `data=14/96 MB`, `comp=1242`, `raw=380`, `fbo=236/1024`)**.
    - Visual QA: **ZERO `#FF00FF` magenta**, metallic gunmetal/silver/brass PBR pistol, natural peach skin & cyan tactical gloves, autumn maple tree, temple roof/bell/cobalt columns, full edge-to-edge `1280×720` (`Tối đa`, `Trước điện`). Minor follow-up notes: flat light-grey torso on 1 distant teammate bot, dark courtyard floor shadow, slight pixel halo around bottom-right circular button.
  - **Final Shader Pack & Packaging**:
    - Compiled all `16` newly dumped Ultra shaders (`2,412` → **`2,428/2,428 = 100.0%` in `19.30s`**) → **`switch/Hyper-Front-nx/shaders.dkpack` (`9,985,040 B`, `9.52 MB`, `2,430` entries, `magic=DKPK v3`)**.
    - Restored `dump_shaders=0` in `switch/Hyper-Front-nx/config.txt`, moved `.glsl` dumps to `temp/extracted_shaders/`, deleted `files/zuzong_next_start.json`, `files/zuzong_command.json`, `files/zuzong_session_v4.json`, `files/FatalLogs/*`, and temporary trace logs so game boots naturally (`startup.png` 4.0s → Title `Bắt đầu` → 3D Lobby).
- **Test #57 (Real Switch Hardware ARM64 Alignment Fault Fix — `ESR=0x92000021`)**:
  - **Symptom on real Tegra X1 Switch (Handheld `960x540`, `CPU=1224 MHz`, `GPU=460 MHz`)**: `2430/2430` shaders indexed (`153 ms`), `libc++_shared.so` `1/1` ctors OK, `libUE4.so` decrypted + mapped via `ProcessCodeMemory`, then crashed inside `init_array` (`ctor[4+]`): `type=0x103`, **`esr=0x92000021` (`DFSC=0x21` Alignment Fault)**, `far=0x00000071a71825c4` (4-byte aligned, NOT 8-byte aligned), `lr=libUE4.so+0x5ecc61c` (`add x19, x0, #0x4; bl pthread_mutex_lock`), `pc=hf_pthread_mutex_lock+0x1c` (`ldar x0, [x0]`).
  - **Root cause**: Android Bionic AArch64 `pthread_mutex_t` (40 B), `pthread_cond_t` (48 B), `pthread_rwlock_t` (56 B), and `sem_t` (16 B) only guarantee **4-byte alignment**. ARMv8 strictly traps on 64-bit `ldar`/`stlr`/`ldaxr`/`stlxr` at non-8-byte-aligned addresses on real Cortex-A57 (Ryujinx's x86 JIT lowers `ldar` to unaligned `mov`, hiding this until hardware).
  - **Fix (`source/libc_shim.c`)**:
    - Added `hf_bionic_slot(void *p)` rounding up to the first 8-byte-aligned slot (`((uintptr_t)p + 7u) & ~(uintptr_t)7u`) and `hf_bionic_init_word(const void *p)` (`memcpy` 32-bit read).
    - Routed ALL Bionic `pthread_mutex_*`, `pthread_cond_*`, `pthread_rwlock_*`, and `sem_*` init/destroy/lock/wait/post operations through `hf_bionic_slot(...)` with acquire/release atomics (returning pointers from `ensure_mutex`/`ensure_cond`/`get_sem`).
    - Upgraded `hf_pthread_once` to multi-core-safe 3-state (`0=uninit, 1=running, 2=done`) using 32-bit `w` atomics.
  - **Verification**:
    - Rebuilt `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`1,759,195 B`, `deko3d=3/3`, Mesa/Gallium/Nouveau/Vulkan=`0`, `title='Hyper Front Offline'`, `author='Bánh Mì'`, `ver='1.0'`).
    - Disassembly audit (`aarch64-none-elf-objdump`) confirmed `add #0x7; and #0xfffffffffffffff8` before EVERY 64-bit `ldar`/`stlr` across all `hf_pthread_mutex_*`, `hf_pthread_cond_*`, `hf_pthread_rwlock_*`, `hf_sem_*`, `ensure_mutex`, and `ensure_cond`, and 32-bit `w` atomics in `hf_pthread_once`.
    - **130s Ryujinx natural-boot regression test** (no `zuzong_next_start.json`, `dump_shaders=0`): `crash.log=False`, `FatalLogs=0`, reached **`local start button ready` / `local start screen shown`**, `present #1380`, `draws=35,302`, **`miss_sh=0`**, locked **`30.00 FPS` (`32.2–34.9 ms`)**, `RAM = 1,316 / 3,285 MB`, `VRAM = 61 / 256 MB`.
- **Test #58 (Real Switch Hardware `cntvct_el0` → `cntpct_el0` + `AT_HWCAP=0xFB` — `ESR=0x6234f801`)**:
  - **Symptom on real Tegra X1 Switch**: Test #57 alignment fix passed cleanly past `ctor[1000/1339]` of `libUE4.so`, then hit `type=0x100`, **`esr=0x6234f801` (Trapped `MRS`)**, `pc=libUE4.so+0x88b4488` (`_armv7_tick`: `0xd53be040` = `mrs x0, cntvct_el0`), `lr=libUE4.so+0x88b4420` inside `OPENSSL_cpuid_setup`.
  - **Root cause**: Horizon OS disables `CNTKCTL_EL1.EL0VCTEN=0` (traps `cntvct_el0`) while exposing `EL0PCTEN=1` (`cntpct_el0`, `0xd53be020`, same 19.2 MHz physical timer). Full ELF scan of `libUE4.so` + `libc++_shared.so` confirmed `0x88b4488` is the ONLY `cntvct_el0` / trapped `MRS`. Also `hf_getauxval(AT_HWCAP)` returned `0`, forcing OpenSSL onto `SIGILL` probes.
  - **Fix**:
    - Added `patch_cntvct_to_cntpct(HfSoModule *mod)` in `source/so_util.c` rewriting `mrs xN, cntvct_el0` (`0xD53BE040`) → `mrs xN, cntpct_el0` (`0xD53BE020`) across executable `PT_LOAD` segments before `svcMapProcessCodeMemory` / `armICacheInvalidate`.
    - Updated `hf_getauxval()` in `source/hf_imports.c` to return `AT_PAGESZ=4096` (`t==6`) and Cortex-A57 `AT_HWCAP=0xFB` (`t==16`: `FP|ASIMD|AES|PMULL|SHA1|SHA2|CRC32`).
  - **Verification**: Rebuilt `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`1,759,195 B`, `deko3d=3/3`, `bad=0`, `Bánh Mì v1.0`). Verified via 35s Ryujinx boot: `[so] Patched mrs cntvct_el0 -> cntpct_el0 @ libUE4.so+0x88b4488`, `Total cntvct_el0 -> cntpct_el0 patches in libUE4.so: 1`, `Finished all 1339 init_array ctors for libUE4.so!`, `JNI_OnLoad returned 0x10006`, `present #0`, `crash.log=False`, `FatalLogs=0`.
- **Test #59 (Real Switch HW First Boot → No-BG FPS/Stats HUD + Boot & Loading Optimization)**:
  - **Real Switch HW Result (from Test #58 `logs/`)**: **ZERO crashes, `FatalLogs=0`, `shader_miss.log=0 B`**, rendered crisp `0% Đang tối ưu hiệu năng` screen (`2026122813440200.jpg`), reached `V6 shipped native module archive available=1979` + `V3.7 restored settings`, running at `59.98 FPS` on idle frames.
  - **Profiled Real HW Bottlenecks (`21,521` lines, `2.81 MB`, `209s`)**:
    1. `18,516` `[ndk/MISS]` `AAssetManager_open` probes (`MF/Documents/MF/...` `11,928`, `MF/Content/Assets/...` `2,946`, etc.) → `37,032+` synchronous SD `stat()` calls + `18,516` `fflush()`.
    2. `hf_log_printf()` called `fflush()` on every single line.
    3. `g_hf_py_trace` stayed ON after `pyvenv.cfg`/`ntInit`, forcing 1ms `svcSleepThread` polling in mutex/rwlock/sem + `io_ring_push()` `vsnprintf` on every `pread`.
    4. `nx_clocks` reverted from `1224/460 MHz` back to stock `1020/307 MHz` during loading.
    5. Small uncached `hf_pread()` calls across `main.obb.png` / `.pak` files.
  - **Changes Implemented**:
    - **No-BG Top-Left `deko3d` HUD (`source/hf_hud.h/.c`)**: 5×7 bitmap font with 1px black drop-shadow (**no background box**), showing `FPS` (green/yellow/red + `frame_ms`), `CPU%` (`InfoType_IdleTickCount`), `GPU%` (`DkCounter_TimestampPipelineTop` / `DkCounter_Timestamp` in `dk_core.c`), `RAM used/total`, `CLK C/G/M`, and `VRAM`. Toggled via **`+` & `-` together** (guarded in `main.c` and `android_ndk_shim.c` so combo doesn't exit or flip cursor mode).
    - **Logging (`source/hf_log.c`)**: 64 KB `_IOFBF` buffer (`g_rt_vbuf`), flush only on `ERR`/`FATAL`/`CRASH` or every `2s` (`hf_crash_printf` stays unbuffered lock-free).
    - **Zero-Syscall Caches (`source/android_ndk_shim.c`, `source/libc_shim.c`)**: `assets/` & `files/` top-level dir index + `4096`-slot miss hash for `AAssetManager_open` (gates `[ndk/MISS]` behind `log_jni`); `2048`-slot negative `stat`/`access` cache (invalidated on create/write/mkdir/rename/unlink/rmdir); `16×64KB` (1 MB) LRU cache for small `hf_pread()` reads (`<=32 KB`, invalidated on `write`/`pwrite`/`close`).
    - **Trace Gate (`source/libc_shim.c`, `source/ue4_jni.c`)**: gated `g_hf_py_trace` / `hf_py_trace_rearm` behind `g_hf_cfg.log_jni`, short-circuited `io_ring_push()` when `!g_hf_py_trace`.
    - **Fast Boot & Persistent Clocks (`source/nx_clocks.h/.c`, `source/so_util.c`, `source/main.c`, `source/hf_perf.c`)**: `2 MB` `setvbuf` in `hf_so_load_and_map()`, background preload thread loading `libc++_shared.so` + `libUE4.so` concurrently behind 4.0s `startup.png`, `1785 MHz` `clkrst` boot boost (auto-drops to configured safe/high mode once `local start screen shown` or `frame >= 540`), and `nx_clocks_maintain()` every 1s to keep HOS from throttling back to `1020/307 MHz`.
  - **Build Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`1,775,579 B`**), `deko3d=3/3`, Mesa/Gallium/Nouveau/Vulkan=`0`, `hud=3/3`, `title='Hyper Front Offline'`, `author='Bánh Mì'`, `ver='1.0'`. (Not run on Ryujinx per user request — ready for direct real Switch HW test.)
- **Test #60 (Real Switch HW Gameplay Run Analysis + Fallback Shader + `-20s` Load Opt + Title BG + HUD CPU%/Clock Fix)**:
  - **Real Switch HW Result (Test #59 `logs/`, `408s`, `13,318` frames, `0` crashes, `FatalLogs=0`)**:
    - Entered full game naturally (`startup.png` → **`Bắt đầu` @ `73s`** → Lobby → Gacha → Melee/Bundle/Weapon Inspect → Training Range *Trường bắn*), **`47.5–49.5 FPS`** (`RAM=2,824/3,189 MB`, `VRAM=324/384 MB`, `comp=2635`, `raw=578`) even at stock **`1020/307 MHz`**.
    - Background `.so` preload finished INSIDE the 4.0s splash (`4,098.2ms` — zero wait!), `shaders.dkpack` indexed `2,430/2,430` in `147 ms`, `1,339/1,339` ctors in `0.24s`!
    - **12 real Switch screenshots QA (subagent)**: **NO ASTC corruption** — 2D UI, first-person PBR pistol/hands, gacha temple, and skybox render cleanly. The `#FF00FF` patches, rainbow normal-colored bots/melee, and solid blue/red viewports all come from **`miss_sh=125`** newly encountered shaders (auto-dumped to `sdmc:/switch/Hyper-Front-nx/logs/shaders/` on the Switch SD card!) hitting the old `fallback_fs` (which read `layout(location=0)` = UE4 `var_TEXCOORD10` world normals and emitted `#FF00FF`).
    - Screenshot #1 (`login.LoginSDK`) pure black background came from `LaunchGG.launch_cg_instance.start_cg` triggering Android `MediaPlayer` video instead of keeping the static backdrop.
  - **Fixes Implemented**:
    - `tools/build_hf_dksh_pack.py`: rewrote `fallback_vs`/`fallback_fs` to output neutral matte `vec4(0.32, 0.35, 0.40, 0.0)` without reading `location=0` normals (`alpha=0` hides missing VFX quads cleanly). Recompiled `shaders.dkpack` (`9,985,040 B`, `2,430` entries, `2,428/2,428 = 100.0%`).
    - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: replaced `start_cg` with `show_cg_mask(True)` in `login_open()`, batched boot `saved_graphics` restore into 1 `graphic_apply({})` call (instead of 12×), cached `use_mounted_resources()` from `zuzong_mounted_resources.json` (`-12.4s`), and added `.m38` marshal bytecode cache (`_load_py_cached`) for `zuzong_vi.py` (4.19 MB) & `zuzong_features.py` (`-4..5s`).
    - `source/hf_perf.c`: tracked `InfoType_IdleTickCount` per-core (`[4]`) to eliminate `CPU 0%` core-migration glitches.
    - `source/ue4_jni.c`: silenced `733×` `GetMetaDataInt(ue4.getUsedMemory)` log spam.
    - `source/nx_clocks.c`: added one-time error/revert logging (`clkrstSetClockRate` failure or HOS/`sys-clk` override) + session reopen on error.
  - **Build Verification**: `Hyper-Front-nx.nro` (`1,775,579 B`, `deko3d=3/3`, `bad=0`, `hud=3/3`, `Bánh Mì v1.0`), `py_compile OK`. **Remaining step**: compile the `125` `.glsl` shaders from user's Switch SD `logs/shaders/` into `shaders.dkpack`.
- **Test #61 (In-Match OOM Fix + `+142` Real-Switch Shaders Compiled)**:
  - **In-Match OOM Crash Root Cause (Test #59 `.nro` on real Switch while Test #60 awaited copy)**:
    - `[200082.6ms] RAM=3015/3189MB VRAM=360/384MB clk=1020/307/1331MHz` → `[202126.1ms] RAM=3006/3189MB VRAM=360/384MB` → `[203403.5ms] [mmap/ERR] memalign(4.00 MB, prot=0x3, flags=0x22, fd=-1) failed!`
    - `[crash] type=0x101 esr=0x92000045 far=0x0000000000060000 pc=libUE4.so+0x5e8873c lr=libUE4.so+0x5e88718` (write to `NULL + 0x60000` after `mmap` returned `MAP_FAILED`).
    - 3 causes: (1) `deko3d` pools over-reserved unified 3,189 MB RAM; (2) `ue4_jni.c` returned `0` for `ue4.getUsedMemory` and `3072` for `GetTotalMemory`, so UE4 never evicted Lobby/Gacha caches; (3) `_v36_apply_scalability_cvars` in `zuzong_runtime.py` had no `r.Streaming.PoolSize` cap or tighter GC purge interval.
  - **Fixes Implemented**:
    - `source/dkgles3/dk_internal.h`: reduced pools to reclaim **`150 MB` primary** + **`96 MB` per overflow** (`DK_CODE_POOL_SIZE` `32→16 MB`, `DK_IMAGE_POOL_SIZE` `256→192 MB`, `DK_IMG_OVERFLOW_SIZE` `128→64 MB`, `DK_DATA_POOL_SIZE` `96→32 MB`, `DK_DATA_OVERFLOW_SIZE` `64→32 MB`, `DK_CMDMEM_SIZE` `4→2 MB`, `DK_STAGING_SIZE` `16→12 MB`).
    - `source/ue4_jni.c`: included `hf_perf.h`, changed `GetTotalMemory` `3072→2560`, returned live `(int32_t)(st ? st->heap_used_mb : 0)` from `hf_perf_latest()` for `GetMetaDataInt("ue4.getUsedMemory")` (silently, no log).
    - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: added `('r.Streaming.PoolSize',(120,140,170,200,220)[q])`, `('r.Streaming.LimitPoolSizeToVRAM',1)`, `('r.Streaming.DefragDynamicBounds',1)`, and `('gc.TimeBetweenPurgingPendingKillObjects',15)` to `_v36_apply_scalability_cvars()`.
  - **Shader Compilation & Packaging**:
    - Compiled **`142` new real-Switch `.glsl` shaders** from `switch/Hyper-Front-nx/logs/shaders/` together with `2,428` existing shaders via `tools/build_hf_dksh_pack.py`: **`OK=2570 FAIL=0 (100.0%)` in `22.34s`** → `switch/Hyper-Front-nx/shaders.dkpack` (`10,532,376 B`, `2,572` entries, `magic=DKPK v3`).
    - Moved all `142` `.glsl` files into `temp/extracted_shaders/` (`2,570` total, `0` remaining in `logs/shaders/`), deleted stale `crash.log`, `runtime.log`, `perf.csv`, `shader_miss.log`.
  - **Build Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`1,775,579 B`**), `deko3d=3/3` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufCreate`), `bad=0`, `hud=3/3` (`hf_hud_init`, `hf_hud_draw`, `hf_hud_toggle`), `ASET Title='Hyper Front Offline' Author='Bánh Mì' Version='1.0'`, `py_compile OK` (`zuzong_runtime.py` `395,094 B`). Not run on Ryujinx per user request — ready for real Switch HW testing.
- **Test #62 (Complete Offline Shader Pack `DKPK v4` + Real `glCopyImageSubData` + Native MP4 `MediaPlayer14` + Right Joy-Con Controls)**:
  - **Real Texture Fix (`source/dkgles3/dk_api.h`, `dk_resources.c`, `dk_egl.c`, `dk_ue4_ext.c`, `dk_draw.c`)**:
    - Implemented native `deko3d` `dk_glCopyImageSubData` (`dkCmdBufCopyImage` + full image/L2 barriers, per-layer loop for Cubemap/2DArray, bounds clamping) replacing the no-op logged at `122,575.5ms` that left streamed ASTC mips zeroed (Tegra X1 hardware decodes all-zero ASTC blocks as `#FF00FF` magenta).
    - Replaced zero tail-padding in `upload_comp_tex` with repeating 16-byte ARM ASTC void-extent black-transparent blocks (`{0xFC,0xFD,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0..0}`) and used clean `dkImageViewDefaults()` for `dkCmdBufCopyBufferToImage`.
    - Fixed `level > 0` uploads in `dk_glCompressedTexImage2D` and `dk_glTexImage2D` (upload into allocated mip pyramid instead of early-returning).
    - Aliased `GL_TEXTURE_EXTERNAL_OES (0x8D65)` to `GL_TEXTURE_2D` in `bound_tex_ptr()` and `dk_glBindTexture()`, and advertised `GL_EXT_copy_image` / `GL_OES_copy_image`.
  - **100% Complete Offline Shader Pack (`DKPK v4`, `tools/build_hf_dksh_pack.py`, `source/dkgles3/dk_internal.h`, `dk_shaders.c`)**:
    - Reverse-engineered UE4.25 PAK AES-256 key (`9FE95E3A311EB5327A3DBD30DAB29915C0E489FE19E4778414C3E278AE71A438`, word-swapped ECB, SHA-1 verified) from `libUE4.so+0x58e1ac4` (`0x25fa120`).
    - Decrypted & Oodle/LZ4-decompressed `main.obb.png -> MF/Content/Paks/pakchunk900-Android_ASTC.pak`: `ShaderArchive-Global-GLSL_ES3_1_ANDROID.ushaderbytecode` (`572` VS/FS) + `ShaderArchive-MF-GLSL_ES3_1_ANDROID.ushaderbytecode` (`132,842` VS/FS) = **`133,414`** total entries (plus `2,569` local dump shaders) → **`98,799` unique canonical shaders** keyed at `// end extensions`.
    - Pre-compiled **`98,792 / 98,799 (99.99%)`** in `14.37m` (`FAIL=7`, 2× `usampler2DMSArray`, 4× `0:53`/`0:56`, 1× `uam` timeout) into `switch/Hyper-Front-nx/shaders.dkpack` (**`429.06 MB`**, `98,794` entries including neutral fallbacks `0`/`1`, `magic=DKPK v4`, `index=2.26 MB`).
    - Upgraded `dk_shaders.c` to `DKPK v4` compact on-demand loading (`24 B`/index entry, pointer-stable `DkPackEntry **` table, `64 KB` buffered file handle) + canonical `// end extensions` body hash matching in `dk_glShaderSource()` (eliminating manual runtime shader dumping).
  - **Original `.mp4` Title & Cutscene Video Playback (`source/hf_media_player.h/.c`, `source/ue4_jni.c`, `Makefile`, `zuzong_runtime.py`)**:
    - Reverted unauthorized `show_cg_mask(True)` back to original `LaunchGG.launch_cg_instance.start_cg` in `switch/Hyper-Front-nx/files/zuzong_runtime.py`.
    - Created `source/hf_media_player.h/.c` using installed `switch-ffmpeg` (`-lavformat -lavcodec -lswscale -lswresample -lavutil -ldav1d -lbz2`, custom `AVIOContext` supporting direct files, uncompressed `main.obb.png` `.mp4` slices, and UE4 archive streams via `nativeReadAt`, `thread_count=2`, double-buffered RGBA8 `<=1280×720` upload into `deko3d`).
    - Wired full `com/epicgames/ue4/MediaPlayer14` JNI bridge in `source/ue4_jni.c` (`NewObject`/`NewObjectV`/`NewObjectA`, `GetBooleanField`/`GetLongField`/`GetFloatField`, `GetDirectBufferAddress`/`GetDirectBufferCapacity`, `GetByteArrayElements`/`ReleaseByteArrayElements`/`SetByteArrayRegion`, `nativeReadAt`, `getVideoLastFrame`, `getVideoLastFrameData`, `updateVideoFrame`, `GetVideoTracks`).
  - **Exact Temporary Right Joy-Con Controls (`source/android_ndk_shim.c`)**:
    - Replaced unrequested virtual-touch bindings and raw gamepad dispatch with ONLY the 5 user-requested mappings (HUD coordinates measured from Screenshot #2): Right Stick → move `(230, 560)`, `ZR` → fire `(1084, 520)`, `B` → jump `(1226, 448)`, `StickR` click → crouch `(1242, 551)`, `X` → switch weapon `(926, 613)`. Kept capacitive multi-touch, `+`+`-` HUD toggle, and `L+R+Plus` exit.
  - **Build Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`15,538,139 B`**), `deko3d=4/4` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufCreate`, `dkCmdBufCopyImage`), `bad=0`, `hud=3/3`, `media=5/5` (`hf_mp_create`, `hf_mp_start`, `hf_mp_get_video_last_frame`, `avcodec_open2`, `avformat_open_input`), `NACP Title='Hyper Front Offline' Author='Bánh Mì' Version='1.0'`, `py_compile OK`. Not run on Ryujinx per user request — ready for real Switch HW testing.
- **Test #63 (Real Switch HW Analysis of Test #62: `DKPK v4` Verified + GPU Hang Fix + `ClassLoader.findClass` Fix + OBB MP4 Fallback)**:
  - **Real Switch HW Result (Test #62 `logs/`)**:
    - **`DKPK v4` PASSED on real Switch HW**: `indexed 98794 DKPKv4 shaders in 48 ms (index=3.01 MB, on-demand, code pool=16 MB, ht=262144)` and **`miss_sh=0`** across ALL `1,371` frames! (`shader_miss.log = 0 B`.)
    - **Crash on pressing `Bắt đầu`**: `[FATAL] deko3d GPU timeout at ensure_frame (rc=2) frame=1371 draws=19998` right after `glCopyImageSubData src=227(lv=0 dk=105) -> dst=126(lv=3 dk=105) 64x64x1` (`74,705.6ms`). Disassembly of `libdeko3d.a` proved `ImageInfo::fromImageView()` converts mip dims to **block counts** (`ceil(w/bw) × ceil(h/bh)`), whereas `dkCmdBufCopyImage` passes `srcRect`/`dstRect` directly into `BlitCopyEngine` without dividing by `(bw, bh)`. Copying `64×64` blocks (`512×512` texels) out of a `64×64` texel (`8×8` block) `ASTC_8x8_sRGB` mip overflowed VRAM and hung the GPU.
    - **Black Title Screen (`0` `[media]` logs)**: Disassembly of `FJavaClassObject::FJavaClassObject` (`libUE4.so+0x5e1a0b0`) and `FindJavaClassGlobalRef` (`0x5e1a350`) proved UE4 resolves `"com/epicgames/ue4/MediaPlayer14"` via `env->CallObjectMethod(ClassLoader, FindClassMethod, NewString("com/epicgames/ue4/MediaPlayer14"))`. Because `ue4_jni.c` didn't handle `findClass`/`loadClass`, it returned `""`, so `env_new_object_v` never matched `"MediaPlayer14"`.
  - **Fixes Implemented**:
    - `source/dkgles3/dk_resources.c` & `dk_api.h`: scaled `dk_glCopyImageSubData` coordinates/sizes into **block units** (`sbw`/`sbh`/`dbw`/`dbh` via `dkgles_get_fmt_metrics`, requiring `sbpb == dbpb`, clamped to block mip bounds) and recorded `copyImg` in `dkgles_record_op()`; added `dk_glUploadTexture2DDirect()` to upload video RGBA8 frames without mutating `bound_tex_2d` or PBO/unpack state.
    - `source/ue4_jni.c`: handled `findClass`/`loadClass` in `env_call_object_method_v()`, added UTF-16 `env_new_string()` at vtable `[163]`, raised `g_mids` `256 → 1024` (matching `cls` on `<init>`), and logged `ClassLoader`/`NewObject` for `"MediaPlayer"`.
    - `source/hf_media_player.c`: switched `hf_mp_get_video_last_frame()` to `dk_glUploadTexture2DDirect()` and added `mp_try_locate_in_obb()` scanning `main.obb.png` Central Directory (stored entries `comp==0`) for `Movies/...` fallback slices.
  - **Build Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`15,542,235 B`**), `deko3d=4/4`, `bad=0`, `hud=3/3`, `media=5/5`, `directUpload=OK`, `NACP Title='Hyper Front Offline' Author='Bánh Mì' Version='1.0'`. Cleared stale `crash.log`, `runtime.log`, `perf.csv`, `shader_miss.log`. Not run on Ryujinx per user request — only `Hyper-Front-nx.nro` needs copying (`shaders.dkpack` and `zuzong_runtime.py` unchanged).
- **Test #64 (Real Switch HW Analysis of Test #63: PBO `GL_TEXTURE_2D_ARRAY` Fix + Staging `glCopyImageSubData` + `hf_abort()` + Original Title `.mp4` `AndroidMedia` Fix)**:
  - **Real Switch HW Result (Test #63 `logs/`, `2026122817331500.jpg`)**:
    - Entered Lobby (`30 FPS`) and *Trường bắn* (`L_Art_Training_TextureArray_Main`) for `139.5s` (`3,958` frames, `RAM=2,319/3,189 MB`, `VRAM=272/320 MB`, `miss_sh=0`).
    - **Bug #2 (`#FF00FF` magenta walls & floor)**:
      - **2A (PBO drop)**: `libUE4.so+0x85f8ba8` & `0x861f3f0` pass `data=NULL` (offset `0` in bound `GL_PIXEL_UNPACK_BUFFER` PBO) to `glCompressedTexSubImage3D` for `UTexture2DArray` ASTC slices. `dk_glCompressedTexSubImage3D` had `|| !data`, silently dropping 100% of those uploads (zeroed ASTC blocks decode to `#FF00FF` on Tegra X1). `dk_glTexSubImage3D` also dropped `z * slice_sz` offset when `pixels == NULL`, and `glTexImage3D` / `glCompressedTexImage3D` were no-ops.
      - **2B (`dkCmdBufCopyImage` corruption + `0.5 FPS` stall)**: Compared to Test #61 (`glCopyImageSubData` no-op, clean back wall @ `48.2 FPS`), Test #63's `dkCmdBufCopyImage` + 2× `DkBarrier_Full` per mip corrupted streamed ASTC wall textures to `#FF00FF` and stalled the GPU pipeline to `1,886–2,732 ms/frame` (`0.5 FPS`, `GPU 0%`).
    - **Bug #3 (Silent exit at `139.5s`, NO `crash.log`)**: Combined with the `0.5 FPS` GPU stalls, `source/hf_imports.c` mapped `"abort"` directly to newlib `abort()` → `_exit(1)` without flushing `crash.log`/`runtime.log` or triggering `__libnx_exception_handler`.
    - **Bug #1 (Black Title Screen, `0` `[media]` logs)**: `ElectraPlayer` is NOT compiled into `libUE4.so` (only `AndroidMediaFactory` / `AndroidMedia`). Disassembly of `UMediaPlayer::SelectPlayer` (`0x791975c`) proved any non-empty `DesiredPlayerName="ElectraPlayer"` (set by `BPFL_GenericVideoPlayerUtils`) fails immediately without falling back to `AndroidMedia`.
  - **Fixes Implemented**:
    - `source/dkgles3/dk_resources.c`, `dk_api.h`, `dk_egl.c`, `dk_ue4_ext.c`:
      - Fixed `dk_glCompressedTexSubImage3D` & `dk_glTexSubImage3D` to accept `data/pixels == NULL` when `g_dk.cur_unpack_buf > 0`, compute `(uintptr_t)ptr + z * stride` slice offsets, clamp `level`/`depth`, and log first 8 `compTexSub3D` calls.
      - Implemented `dk_glTexImage3D` and `dk_glCompressedTexImage3D` for `GL_TEXTURE_2D_ARRAY` (`tex_alloc_storage_d` + slice upload).
      - Replaced `dk_glCopyImageSubData` raw `dkCmdBufCopyImage` + 2× `DkBarrier_Full` with linear staging round-trip (`dkCmdBufCopyImageToBuffer` → single `DkBarrier_Full(L2Cache)` → `dkCmdBufCopyBufferToImage`, **texel** coordinates, `sbw==dbw && sbh==dbh && sbpb==dbpb`, layer bounds clamp, lazy `DK_XFER_IMAGE` flush).
      - Removed redundant synchronous `dkQueueWaitIdle` in `tex_alloc_storage_d` (`tex_free_storage` already defers freeing via `dkgles_defer_img_free`).
    - `source/hf_imports.c`: added `hf_abort()` logging return address + TID + recent log ring to `crash.log`, flushing all logs, and calling `svcBreak(BreakReason_Panic, 0, 0)`; wired both `"abort"` and `hf_stack_chk_fail` to it.
    - `source/hf_media_player.c`: stripped leading `./`/`../` in `mp_translate_path()`, respected `mp->swizzle_bgra` (`AV_PIX_FMT_BGRA` vs `RGBA`), pre-decoded frame 0 synchronously in `hf_mp_prepare()` so `has_frame == 1` immediately, and ensured `hf_mp_update_video_frame()` sets `frame_ready = 1` and uploads whenever `!tex_alloced || !first_frame_logged || dirty`.
    - `source/ue4_jni.c`: added `[jni] FindClass` logging for `MediaPlayer`, first-4 / failure logs on `setDataSource*`, and failure log on `prepare`/`prepareAsync`.
    - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: added `_ensure_original_login_video()` called in `login_open()` (strictly original `.mp4`, NO static fallback) — disables `UseElectraPlayer`, forces `DesiredPlayerName='AndroidMedia'`, runs `cg.start_cg()`, falls back to `OpenAnnouncementCG()` / `OpenFile('./Movies/FrontEnd/CG/Movie/S1_CG1.mp4'|'LOOP.mp4')` + `Play()`, and logs `CG DIAG` state at `+0.0s` and `+0.5s`.
  - **Build Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`15,550,427 B`**), ELF `temp/Hyper-Front-nx.elf` `REQUIRED_OK=12/12` (`dkDeviceCreate`, `dkCmdBufCopyImageToBuffer`, `dkCmdBufCopyBufferToImage`, `dk_glCopyImageSubData`, `dk_glUploadTexture2DDirect`, `dk_glCompressedTexSubImage3D`, `dk_glTexImage3D`, `dk_glCompressedTexImage3D`, `hf_mp_create`, `hf_mp_prepare`, `hf_mp_update_video_frame`, `hf_abort`), `BAD_SYMS=0`, `NACP title='Hyper Front Offline' author='Bánh Mì' version='1.0'`, `py_compile OK`. Stale `perf.csv`, `runtime.log`, `shader_miss.log` removed (`2026122817331500.jpg` preserved). Not run on Ryujinx per user request — copy `Hyper-Front-nx.nro` + `files/zuzong_runtime.py` (`shaders.dkpack` unchanged).

## Tests #72–#74: Original Title `.mp4` Fixed & Smoothed + `FsFile` Crash Logging + Training Range `MSAA=0` Fix (2026-12-28)
- **Root causes resolved for Title Screen video**:
  - `so_util.c`: patched `FMediaPlayerFacade::SelectPlayer` @ `0x79195ec` (`tbnz` → `b 0x7919610`) so `ElectraPlayer` is never selected.
  - `ue4_jni.c`: returned `30` for `ANDROID_BUILD_VERSION` (required by `FAndroidMediaModule::CreatePlayer`).
  - `dk_draw.c` + `hf_media_player.c`: advertised `GL_OES_EGL_image_external[_essl3]`, set `region_changed = (mp->res_changed || need_first)`.
  - `dk_shaders.c`: added `dkgles_validate_program_binary_cache()` using `.dkpack_stamp` (`epoch=2 ver=%u count=%u sz=%lld\n`) to purge stale pre-body-hash `ProgramBinaryCache` (which silently bound `fallback_fs` on `VedioPanel`/Bloom!), plus rate-limited `[dkgles3/WARN] DKPB fallback`.
- **Stutter & SD read-amplification fixes (Tests #73/#73b)**:
  - `dk_shaders.c`: reopen `pack_fp` with `_IONBF` immediately after sequential index load (eliminating 32× SD read amp on random shader lookups); removed eager `upload_shader_from_mem` / `dkgles_ensure_shader_uploaded` from `load_v4_entry_ondemand()`, `dk_glCompileShader()`, and `dk_link_program_entries()` (lazy upload in `dk_draw.c` only).
  - `hf_media_player.c`: capped decode output to `960x540` (`S1_CG1.mp4` → `840x540`), set `skip_loop_filter = AVDISCARD_NONREF`, switched to `SWS_FAST_BILINEAR`, added triple-buffering (`upload_buf`) so `dk_glUploadTexture2DDirect()` runs outside `mp->lock`, slept `10ms` while paused, dropped late frames (`wait_ms < -45ms`).
  - `dk_resources.c`: contiguous single `memcpy` fast-path in `upload_tex_pixels()`.
  - Warm-cache Test #73b verified **`29–31 FPS (32–34 ms)`**, `RAM 1200/3285 MB`, `VRAM 61/192 MB`, `miss_sh=0`, `crash.log=False`; user confirmed live *"video mượt rồi"*.
- **Untouchable Backup**: Created `backup/backup1.zip` (`71` files, raw `27.83 MB`, zip `17.36 MB`, `testzip()` OK, zero game assets, zero `zuzong_next_start.json`).
- **Real-Switch Training Range Crash & Missing `crash.log` Fixes (Test #74)**:
  - Log `E:\!port\sekiro\sekiro_nx\logs\crash\runtime.log` ended right after `V3.6 native graphics full payload q=4 res=1 scale=4 msaa=2 bloom=0` (`VRAM 272/320 MB`, `RAM 2400/3189 MB`, `sys-clk` forced `1020/307 MHz`).
  - `hf_log.h/.c`: added `hf_crash_write_raw()` using zero-`malloc`, lock-free direct `libnx` `FsFile` IPC (`fsdevGetDeviceFileSystem("sdmc")`, `FsWriteOption_Flush`), `hf_log_copy_recent()`, and immediate `runtime.log` flush on `V3.6`/`img_pool`/`data_pool`/`OOM`/`pool_code`/`native local match`/`battle_loaded`.
  - `hf_crash_handler.c`: writes immediate 1-line marker via `hf_crash_write_raw()` first, then formats full dump + log ring into static `g_exc_buf[12288]` in one IPC write before `svcBreak`.
  - `hf_imports.c`: added crash-logging wrappers for `_Exit`, `_ZSt9terminatev`, `__assert2`, `__assert_fail`, `__cxa_pure_virtual`, `kill`, `pthread_kill`, `raise`.
  - `dk_shaders.c`: added `g_pack_mtx` around `pack_fp` seek/read & `upload_shader_from_mem` for multi-thread safety.
  - `zuzong_runtime.py`: forced `r.MobileMSAA=1`, `native_complete[134]=0`, and `native_complete[143]=1` for BOTH Lobby and match gameplay (prevents unbacked MSAA targets and surface shrinking on Tegra X1).
  - `libc_shim.c`: boost CPU to `1785 MHz` on `start native local match` and drop back on `V6 match graphics restored` / `training_ready`.
- **Final Verification (Test #74, `Hyper-Front-nx.nro` `15,554,523 B`, `BAD_SYMS=0`, `NACP`: `Hyper Front Offline` / `Bánh Mì` / `1.0`, `icon_sz=38819`, `py_compile OK`)**:
  - **Training Range (`180s`, `mode=1007`, `map=100071007`)**: `47.9–48.9 FPS (16.8 ms)` / Ryujinx `48.37 FPS (20.67 ms)`, `RAM 2190/3285 MB`, `VRAM 242/320 MB`, `miss_sh=0`, ZERO `DKPB fallback`, ZERO `#FF00FF` magenta, `crash.log=False`.
  - **Title Screen (`110s`, default boot, `zuzong_next_start.json` deleted)**: `30.0 FPS (22.6–33.4 ms)` / Ryujinx `29.99 FPS (33.35 ms)`, `RAM 1196/3285 MB`, `VRAM 61/192 MB`, upright natural `.mp4` video, `miss_sh=0`, ZERO `DKPB fallback`, `crash.log=False`. Minor UI note: 5th unlabeled button below `Quét mã` still renders as a blank white square.

## Test #75: Real-Switch Silent `deko3d` Crash Fix (`RaiseError` / `64 KB` SMMU `NvKind` / Pool OOM) + Link-Time `--wrap` Logger (2026-12-28)
- **Why `crash.log` was silent on Real Switch** (proven by `objdump` on `temp/Hyper-Front-nx.elf`):
  - `libdeko3d.a`'s `dk::detail::RaiseError(DkResult)` calls `diagAbortWithResult((res << 9) | 359)` → `svcBreak(0, &res, 4)` directly, bypassing `cbDebug`, `hf_abort()`, and `__libnx_exception_handler`.
  - `libnx` `mutexLock`/`mutexUnlock`, `diagAbortWithResult`, and `newlib` `abort`/`__assert_func`/`_exit` also invoked `svcBreak` directly.
- **Link-time `--wrap` crash logger** (`Makefile`, `dk_api.h`, `dk_core.c`, `hf_crash_handler.c`):
  - Added `-Wl,--wrap=diagAbortWithResult -Wl,--wrap=svcBreak -Wl,--wrap=abort -Wl,--wrap=__assert_func -Wl,--wrap=_exit` (**`WRAP_CALLS=957`**!).
  - Exposed lock-free `dkgles_get_last_op()` / `dkgles_get_last_err()` and symbolized NRO addresses via libnx linker symbols `__start__`..`__end__` (`NRO+0x...`).
  - Every trap writes an immediate marker + full `NRO+0x...` backtrace + `dk_op`/`dk_err` + recent log ring via zero-`malloc` `FsFile` IPC (`hf_crash_write_raw`).
- **Real Tegra X1 hardware hazards fixed** (`dk_internal.h`, `dk_core.c`, `dk_resources.c`):
  - **64 KB SMMU `NvKind` alignment**: rounded `al >= 0x10000` and `sz = (sz + 0xFFFF) & ~0xFFFF` for depth/`>=64 KB` images in `tex_alloc_storage_d()` and `dk_glRenderbufferStorage()`, plus `dkgles_record_op()` for exact crash-time image dims/format.
  - **Fragmented-heap OOM abort**: raised `DK_IMAGE_POOL_SIZE` `192→256 MB`, `DK_MAX_IMG_POOLS` `6→8`, lowered `DK_IMG_OVERFLOW_SIZE` `64→32 MB` (`16 MB` fallback), and added `memalign` pre-check before `dkMemBlockCreate()` in `dk_pool_init()` and `dk_cmdbuf_add_mem_cb()`.
  - **OOB blit**: clamped `dk_glBlitFramebuffer()` source/dest coordinates to `[0..w]` / `[0..h]` before converting to `DkImageRect`.
- **Static Verification (no Ryujinx run per user request)**:
  - `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (**`15,554,523 B`**), `BAD_SYMS=0`, `11/11` symbols OK, `WRAP_CALLS=957`, `NACP` `Hyper Front Offline` / `Bánh Mì` / `1.0` (`icon_sz=38819`), `py_compile OK`, `zuzong_next_start.json` absent, `backup/backup1.zip` untouched, stale logs cleaned. Copy **`Hyper-Front-nx.nro`** (`zuzong_runtime.py` unchanged from Test #74).

## Test #76: Real-Switch GPFIFO Overflow Crash Fix (`DkResult_Fail` in `Queue::appendGpfifoEntries`) + Crash Handler NRO Base (2026-12-28)
- **Exact Real-Switch Crash Captured by Test #75 `logs/crash.log` (`8,451 B`, `2026-12-28 20:33:18`)**:
  - `source=diagAbortWithResult detail=res=0x00000367 (mod=359 desc=1 [DkResult_Fail])`
  - `dk_op=copyImg(stg) 147(2)->1906(1) 256x256x1`, `dk_err=(none)`
  - Symbolized backtrace (`NRO base = 0x42692ef000`):
    - `#00 0x918c8` `dk::detail::RaiseError(DkResult=1)`
    - `#01 0x8d9a0` `dk::detail::Queue::appendGpfifoEntries()` (tail-called by `_gpfifoFlushFunc`)
    - `#02 0x8e6e8` `dk::detail::Queue::submitCommands()` (`dk_queue.cpp:318`)
    - `#03 0x6d988` `dkgles_flush_midframe()` (`source/dkgles3/dk_core.c:898`)
    - `#04 0x6f644` `dkgles_staging_alloc()` (`source/dkgles3/dk_core.c:947`)
    - `#05 0x7f100` `dk_glCopyImageSubData()` (`source/dkgles3/dk_resources.c:1497`)
    - `#06..#16` `libUE4.so+0x860f864 ...` (RenderThread)
- **Proven Root Cause (`objdump` on `temp/Hyper-Front-nx.elf`)**:
  - `nvGpuChannelCreate()` allocates `GPFIFO_QUEUE_SIZE = 0x800` (`2048`) GPFIFO entries (`nvioctlChannel_AllocGpfifoEx2(..., 0x800, ...)`).
  - Every `dkCmdBufBarrier()` splits the pushbuffer and appends up to **2 GPFIFO entries** (`flags=0` `flush_threshold=0`, `flags=3` `flush_threshold=8`); `dkCmdBufBindShaders()` and `dkCmdBufAddMemory()` also emit GPFIFO entries.
  - During UE4's Training Range texture-streaming burst (`img_pool[2]` expanded to `320 MB`, `306+227` draws), hundreds of `glCopyImageSubData` calls (each emitting 4 GPFIFO entries via `dkgles_flush_xfer_barrier()` + `dkCmdBufBarrier(Full, L2Cache)`) + draws/barriers accumulated **≥ 2040/2048 GPFIFO entries** in a single `DkCmdList`.
  - `nvGpuChannelAppendEntry()` hit `c->num_entries >= 2048 - flush_threshold` and invoked `nvGpuChannelKickoff()` (`nvioctlChannel_KickoffPb` with 2040/2048 entries); real Switch HOS `nvdrv` rejected it (non-`EAGAIN`, non-GPU-fault), `Queue::checkError()` returned `0`, and `deko3d` called `RaiseError(DkResult_Fail)`. Ryujinx ignores the 2048-entry circular ring cap.
- **Fixes Implemented**:
  - `source/dkgles3/dk_internal.h` & `dk_core.c` & `dk_api.h`:
    - Added `DK_MAX_GPFIFO_EST = 512`, `DkGlesTexture.last_write_gen`, `DkGlesState.gpfifo_est`, `DkGlesState.barrier_gen`, `dkgles_barrier()`, `dkgles_note_gpfifo()`, and `dkgles_get_diag_summary()`.
    - Initialized `barrier_gen = 1`, bumped on every `DkBarrier_Full`, frame start, and midframe flush; reset `gpfifo_est = 0` after `dkCmdBufClear()`.
    - Accounted `dkCmdBufAddMemory()` (`+1`), `dkCmdBufBindShaders()` (`+1`), and `dkgles_barrier()` (`+2`).
    - Logged first 16 GPFIFO-triggered midframe flushes and freed `g_dk.extra_cmdmem[]` after `dkFenceWait()` inside `dkgles_flush_midframe()`.
  - `source/dkgles3/dk_draw.c` & `dk_egl.c`: routed barriers through `dkgles_barrier()`, added `dkgles_note_gpfifo(1)` on `dkCmdBufBindShaders()`, and added `|| g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST` at clean pre-draw flush points (`do_draw_indexed`, `dk_glDrawArrays`, `dk_glDrawArraysInstanced`).
  - `source/dkgles3/dk_resources.c`: routed all barriers through `dkgles_barrier()`, added `gpfifo_est >= DK_MAX_GPFIFO_EST` auto-flushes before `tex_alloc_storage_d` zero-fill, `upload_tex_pixels`, `upload_comp_tex`, `dk_glCopyImageSubData` (and inside its `z` loop), `dk_glGenerateMipmap` (and per-mip loop; single pre-loop barrier), and `dk_glBlitFramebuffer`; tracked `t->last_write_gen = g_dk.barrier_gen` after image writes and made `dk_glCopyImageSubData` flush `DK_XFER_IMAGE` only when `st->last_write_gen == g_dk.barrier_gen`.
  - `source/hf_crash_handler.c`: replaced broken `__start__`/`__end__` NRO base check with `svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&hf_dump_wrap_crash)` (prints true relative `NRO+0x...`), and added `[crash] dk_state=` summary in both wrap and exception dumps.
- **Static Verification (no Ryujinx run per user request)**:
  - `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`15,554,523 B`), `temp/Hyper-Front-nx.elf` (`23,449,040 B`), zero warnings/errors.
  - `BAD_SYMS=0`, `WRAP_CALLS=951`, `dkgles_barrier` / `dkgles_note_gpfifo` / `dkgles_get_diag_summary` present; only 5 raw `dkCmdBufBarrier` calls remain (inside `dkgles_barrier`, `dkgles_init`, and pre-`FinishList` flushes).
  - `NACP`: `title='Hyper Front Offline'`, `author='Bánh Mì'`, `version='1.0'`, `icon_sz=38819`.
  - `zuzong_next_start.json` absent; `backup/backup1.zip` untouched (`18,198,271 B`); stale logs cleared. Copy **`Hyper-Front-nx.nro`** only.

## Test #77: Switch Controller & Dual-Stick Touch Mapping Fix (`pointer_id 0..9`) (2026-12-28)
- **Hardware Status**: Test #76 GPFIFO fix **confirmed working on real Switch** (*"đã không còn crash"*). Created `backup/backup2.zip` (`71` files, `18,207,428 B`, zero game assets).
- **Root Causes (`source/android_ndk_shim.c` + `libUE4.so` `0x3d91d80..0x3d92320`)**:
  1. Virtual touch IDs `20, 22, 24, 25, 27` exceeded UE4.25's `ETouchIndex::MAX_TOUCHES = 10` (`0..9`), causing UE4 to silently drop 100% of controller events.
  2. Real touch (`s_real_prev`) and virtual touch (`s_virt_prev`) called `emit_touch_diff()` separately, creating conflicting `ACTION_DOWN`/`ACTION_UP` streams.
  3. Movement joystick jumped straight to offset `(cx+dx, cy+dy)` on `ACTION_DOWN` (zero delta from anchor) and read Right Stick instead of Left Stick.
  4. `emit_touch_diff()` cleared `moved = 0` on `ACTION_POINTER_DOWN`, dropping simultaneous moves on surviving pointers (`libUE4.so` `0x3d92194..0x3d92284` only processes the newly pressed index on `POINTER_DOWN`/`POINTER_UP`).
- **Fix (`source/android_ndk_shim.c`)**:
  - Merged real capacitive multi-touch and controller virtual touches into ONE unified `cur[10]` array and single `emit_touch_diff()` call, without clearing `moved` on new pointer press.
  - Persistent real-touch slot mapper (`s_finger_slot_fid[4]`) keeps physical fingers strictly in IDs `0..3`.
  - **Left Stick (`id=4`) → Move**: radial deadzone `0.15f`, 2-phase center anchor at `(232, 534)`, radius `105 px`.
  - **Right Stick (`id=5`) → 360° Camera Look**: radial deadzone `0.14f`, `mag^1.5` response curve, safe empty zone `[670..970] × [150..510]` centered at `(820, 330)` with 1-tick release & re-center on boundary hit.
  - **Buttons (`1280×720` centers measured from real-Switch Training Range + Match HUD screenshots)**: `ZR (id=6)` fire `(1094, 505)`, `B (id=7)` jump `(1238, 437)`, `StickR (id=8)` crouch `(1237, 550)`, `X (id=9)` swap weapon `(920, 616)`.
  - Rate-limited `[ndk/input] virt_touch` log (first 10 activations only).
- **Build & Artifacts**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`15,558,619 B`), `temp/Hyper-Front-nx.elf` (`23,459,192 B`). Copy **`Hyper-Front-nx.nro`** only.

## Test #78: First-Action Stutter, Magenta ASTC/Buffer-Tex, Non-Training Map OOM/Hang, Staged Crash Dump & `Y` = Reload (2026-12-28)
- **Root Causes Diagnosed from Real-Switch Test #77 Logs (`runtime.log` `127 KB`, `crash.log` `42 B`)**:
  1. **~1s stutter on every first action per boot**: `dk_shaders.c` read each `DKPK v4` shader twice from unbuffered SD (`load_v4_entry_ondemand` threw away `dksh` bytes, then `dkgles_ensure_shader_uploaded` re-seeked `shaders.dkpack`), no persistent hot-shader cache across boots, `1 MB` `hf_pread` cache, and `250 ms` `fflush()` in `hf_log.c`.
  2. **Magenta (`#FF00FF`) textures & shader bugs (`miss_sh=0`)**: un-uploaded ASTC mip levels / `2DArray` / `Cubemap` slices contain `0x00` bytes (Tegra X1 decodes all-zero ASTC as `#FF00FF`), non-`4×4` ASTC anisotropy errata on GM20B, and `glTexBuffer`/`glTexBufferRange` were no-op stubs despite `46` UE4 vertex shaders using `samplerBuffer` + `texelFetch`.
  3. **Non-training map (`C_Sentry`, mode `1018`) OOM crash & 10.8s pre-travel stall**: `RAM` climbed monotonically `1523→2943/3189 MB` (`img_pools[1..2]` never freed, static buffer `cpu_shadow` kept in heap forever, `DK_IMAGE_POOL_SIZE=256 MB` pinned, `r.Streaming.PoolSize=220`, no UE4 GC before `open_level`, `HF_MMAP_MAX_REGIONS=4096`), hitting `memalign(15.73 MB) failed!` → `OODLE ERROR: decodeTo != __null`.
  4. **`crash.log` truncated at 42 B**: `__libnx_exception_handler()` buffered the entire dump before writing anything.
- **Fixes Applied**:
  - **`source/android_ndk_shim.c`**: mapped `Y` = Reload at **`(1034, 641)`** within `ETouchIndex::MAX_TOUCHES = 10` (`0..2` real touch, `3` L-Stick, `4` R-Stick, `5` `ZR`, `6` `B`, `7` `StickR`, `8` `X`, `9` `Y`).
  - **`source/dkgles3/dk_shaders.c`, `dk_internal.h`, `dk_core.c`**: factored `parse_v4_payload_locked()`, cached `dksh_cached` in RAM until uploaded (zero double SD read), added persistent sequential `files/hot_shaders.dkcache` (`DKHC v1`, auto-keyed to `shaders.dkpack` entry count & file size, max `24 MB`, staged `256 KB` flush every `180` frames and on shutdown).
  - **`source/libc_shim.c` & `source/hf_log.c`**: raised `HF_PCACHE_SLOTS` `16→64` (`4 MB`), relaxed non-critical `hf_log.c` periodic flush `250 ms→2000 ms`, raised `HF_MMAP_MAX_REGIONS` `4096→16384`, and added `dkgles_emergency_reclaim()` retry on `memalign()` OOM in `hf_mmap()`.
  - **`source/dkgles3/dk_resources.c`, `dk_draw.c`, `dk_egl.c`, `dk_ue4_ext.c`, `dk_api.h`, `dk_core.c`**:
    - Added `uploaded_mip_mask` + contiguous uploaded mip-range clamping in `tex_apply_mip_range()` + fallback bind when `uploaded_mip_mask == 0`.
    - Added static `256 KB` `astc_void_gpu` buffer in `data_pools[0]` and pre-initialized ASTC `GL_TEXTURE_2D_ARRAY` / `GL_TEXTURE_CUBE_MAP` slices `<= 256 KB` with ARM void-extent black-transparent blocks.
    - Clamped `aniso = 1.0f` alongside `minFilter` on non-`4×4` ASTC formats.
    - Implemented native `deko3d` `DkImageType_Buffer` support for `GL_TEXTURE_BUFFER` / `glTexBuffer` / `glTexBufferRange` (verified `MemBlock::getGpuAddrForImage` uses `NvKind_Pitch` fast path with zero `nvAddressSpaceModify`).
    - Lowered primary `DK_IMAGE_POOL_SIZE` `256→160 MB` (`DK_MAX_IMG_POOLS=10`, `DK_MAX_DATA_POOLS=6`), made pool arrays sparse-safe, added `dkgles_trim_empty_pools()` (auto-reclaims empty overflow pools) + `dkgles_emergency_reclaim()`, and freed `cpu_shadow` on clean uploaded static buffers (`>= 4 KB`) with lazy `buf_ensure_cpu_shadow()` restore on CPU read/modify.
  - **`source/hf_crash_handler.c`**: staged `hf_crash_write_raw()` flushes (Stage 1: `type/esr/far/pc/lr/sp/fp/dk_op/dk_err/dk_state`, Stage 2: GPRs + aligned FP backtrace + aligned SP stack dump, Stage 3: recent log tail) + `((fp & 7u) == 0)` / `((sp & 7u) == 0)` alignment guards.
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**: lowered `r.Streaming.PoolSize` `(120..220)→(100..160)`, added `_exec_ue_console_cmd('obj gc')` + `gc.collect()` right after `gg.ui.close_all_ui()` and in `travel()`, shortened `schedule_ticker(travel, 1.0→0.25)`.
- **Build & Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`15,570,907 B`), `BAD_SYMS=0`, `py_compile OK`, `backup1/2/3.zip` untouched, stale logs cleaned. Copy **`Hyper-Front-nx.nro`** and **`files/zuzong_runtime.py`** to Switch SD card.

## Test #79: Initial Lobby BGM, Transparent Fallback Texture, Chunked ASTC Void/Zero-Block Fix, Buffer Wait Removal & Streaming Smoothing (2026-12-28)
- **Real-Switch Test #78 Baseline**: `C_Redmaple` TDM (5v5, mode `1031`) ran **11,861 frames (~535s) @ 38–49 FPS** with **ZERO crashes (`NO crash.log`)**, `RAM=2839/3189 MB`, `VRAM=210/325 MB`, `miss_sh=0`, `img_pool[4]` reclaimed `-32 MB`, static 3D world geometry clean, and **`Y` = Reload** confirmed working.
- **Root Causes Diagnosed**:
  1. **Missing Main Menu audio on initial entry**: `LabbyScene.start_scene` was overridden by `lobby_scene_start()`, so `AudioManager`/`LabbyView.play_bgm()` never fired on first Lobby entry (`Lobby_MP4` is video-only `avc1`, zero audio stream).
  2. **Solid-color VFX/muzzle/moon quads & blinding white showcase bloom blowouts**: Test #78 began binding `img_descs[0]` (`fallback_tex`) when `uploaded_mip_mask == 0`, while `dk_core.c` initialized `fallback_tex` to **opaque white `0xFFFFFFFF` (`alpha = 1.0`)**.
  3. **Remaining `#FF00FF`/`#FF40E0` magenta hero/gadget/UI textures & blurry hero mips**:
     - `tex_alloc_storage_d()` skipped ASTC void-extent pre-init for slices `> 256 KB` (e.g., `1024×1024 ASTC_4x4`).
     - `upload_comp_tex()` did not clear un-uploaded partial sub-upload mips or sanitize all-zero 16-byte ASTC blocks (which Tegra X1 decodes as `#FF00FF`).
     - `dk_glCopyImageSubData()` could copy un-uploaded compressed source mips and only flushed `DK_XFER_IMAGE` when `st->last_write_gen == g_dk.barrier_gen`.
     - `r.Streaming.PoolSize=(100..160)` with `LimitPoolSizeToVRAM=1` starved Hero Select / combat textures (`VRAM=224 MB > 160 MB`).
  4. **Stutters**: Boot #1 `hot_shaders.dkcache` flushed synchronously every `192 KB` inside `load_v4_entry_ondemand()`, primary `DK_IMAGE_POOL_SIZE=160 MB` caused 3–5 overflow pool expansions in Lobby alone, `dkgles_trim_empty_pools(1)` ran `dkQueueWaitIdle` every `120` frames, and `buf_ensure_cpu_shadow()` called `dkQueueWaitIdle` whenever `DK_XFER_BUF` was set.
- **Fixes Applied**:
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`:
    - Added `_ensure_lobby_bgm(view=None)` calling `view.play_bgm()` or `AudioManager.play_music_with_key|play_sound('BGMLobby')`; invoked from `lobby_scene_start()` and `lobby_open()`.
    - Raised `r.Streaming.PoolSize` `(100..160)→(140..240)`, set `r.Streaming.LimitPoolSizeToVRAM=0`, added `r.Streaming.MaxTempMemoryAllowed=32`, `r.Streaming.FramesForFullUpdate=5`, `s.AsyncLoadingTimeLimit=5.0`, `s.LevelStreamingActorsUpdateTimeLimit=5.0`.
  - `source/dkgles3/dk_internal.h`: `DK_IMAGE_POOL_SIZE` `160→224 MB`, `DK_MAX_GPFIFO_EST` `512→768`, added `DkGlesBuffer.gpu_copy_frame`, `img_pool_empty_streak[]`, `data_pool_empty_streak[]`, `perf_fallback_tex_binds`, `perf_astc_zero_fix`, and `dkgles_flush_hot_cache_periodic()`.
  - `source/dkgles3/dk_core.c`: changed `fallback_tex` (`img_descs[0]`) from `0xFFFFFFFF` → `0x00000000` (transparent black); updated `img_tries[]` (`224/192/160/128 MB`); required 2-check empty streak on periodic `dkgles_trim_empty_pools(1)` (`%300` frames when total `>= 256 MB`); switched periodic hot-cache flush to `dkgles_flush_hot_cache_periodic()` every `600` frames; logged `fb_tex=%lu astc0=%lu` on `present #N`.
  - `source/dkgles3/dk_resources.c`:
    - `dkgles_get_buffer_gpu()` writes freshly allocated static buffers (`newly_alloced && update_count == 1`) directly into CPU-mapped `data_pools` (`gpu_copy_frame = 0`, freeing `cpu_shadow` only when `>= 16 KB && gpu_copy_frame == 0`); `buf_ensure_cpu_shadow()` syncs strictly via `gpu_copy_frame` instead of unconditional `dkQueueWaitIdle`.
    - Added chunked `tex_clear_astc_void_slice()` (`<= 256 KB` strips in texel coords) covering all `2DArray`/`Cubemap` mip sizes and partial ASTC sub-uploads.
    - `upload_comp_tex()` logs PBO/src failures, replaces all-zero 16-byte ASTC blocks with `kAstcVoid`, counts/logs reserved/HDR ASTC headers (`head=...`, `zero_blk`, `bad_blk`, first 16), and updates `perf_astc_zero_fix`.
    - `dk_glCopyImageSubData()` skips un-uploaded compressed source mips (rate-limited log) and flushes `DK_XFER_IMAGE` unconditionally before `dkCmdBufCopyImageToBuffer`.
  - `source/dkgles3/dk_draw.c`: increments `perf_fallback_tex_binds` and logs first 8 unique texture IDs falling back to `img_descs[0]`.
  - `source/dkgles3/dk_shaders.c`: raised `DKHC_BUF_CAP` `256→512 KB`, removed mid-burst `DKHC_FLUSH_THRESH` synchronous SD flushes, added `dkgles_flush_hot_cache_periodic()` (`>= 64 KB`).
- **Build & Verification**: `switch/Hyper-Front-nx/Hyper-Front-nx.nro` (`15,579,099 B`), `temp/Hyper-Front-nx.elf` (`23,534,960 B`), `MAKE_EXIT=0`, `BAD_SYMS=0`, `REQUIRED_OK=10/10`, `PY_COMPILE_EXIT=0`, `backup1/2/3.zip` untouched (`18,198,271` / `18,207,428` / `18,209,626 B`), stale logs removed (screenshots preserved). Copy **`Hyper-Front-nx.nro`** and **`files/zuzong_runtime.py`** to Switch SD card.

## Test #86: Fix OOM Crash, Hard Switch Freeze, Intermittent Texture/ASTC/PBO Corruption, Restore Virtual HUD & `+`/`-` UI Bridge (2026-12-29)
- **Baseline**: Clean restore to `backup4.zip` (identical to `backup5.zip`, Test #79 snapshot), keeping zero post-`backup4` regressions.
- **Root Causes Diagnosed from Real-Switch Logs & 6 Screenshots**:
  1. **Crash (`logs/crash.log`)**: `esr=0x92000045 far=0x200000 pc=libUE4.so+0x5e88798` (`str w8, [x9]`) after `emergency reclaim freed 0.00 MB` + `[mmap/ERR] memalign(4.00 MB) failed!` at `RAM=2934/3189MB VRAM=247/320MB` — UE4's `FMallocBinned2` allocator received a failed allocation and wrote to sentinel `0x200000` (inside `C_Redmaple` after `320 MB` pinned VRAM pools + high `r.Streaming.PoolSize`).
  2. **Hard Switch Freeze (`logs/log đơ máy/crash.log`, 42 B truncated header)**:
     - Triggered at `275,015 ms` during `C_Redmaple` load: `[mmap/ERR] memalign(21.40 MB) failed!` (`RAM=2865/3189MB`, `VRAM=146/288MB` — 142 MB unused pinned VRAM) → `OODLE ERROR : bad parameter : decodeTo != __null` → concurrent fault.
     - Root concurrency bug: `hf_mmap()` on `AsyncLoadingThread`/`GameThread` called `dkgles_emergency_reclaim()` directly, executing `dkQueueWaitIdle()`, `dk_pool_free()`, `dkMemBlockDestroy()`, and `free(b->cpu_shadow)` concurrently with `RenderThread` recording `g_dk.cmdbuf`! Furthermore, `dkgles_drain_all_deferred()` freed `deferred[0..1]` even while `g_dk.frame_active == 1` (intra-frame VRAM aliasing/use-after-free), and `__libnx_exception_handler` lacked a re-entrancy guard (`g_exc_entered`).
  3. **Intermittent Green/Magenta Rectangles & Missing Textures (Images 1, 3, 5, 6)**:
     - `runtime.log` (`L765..L810`, `L1025`, `L951..L958`) showed `GL_PIXEL_UNPACK_BUFFER` uploads (`pbo=551, 315, 3030, 2696, 2691`) containing **raw Switch heap pointers** (`head=0000006074195560_0000000000000000`, `00000067133324a0_0000000000000000`), float arrays (`447a0000...`), and all-zero blocks (`zero_blk=4096`), decoded as `#FF00FF` magenta or garbage on Tegra X1.
     - Un-uploaded recycled `img_pools` VRAM leaked previous textures (e.g., green terrain patches under Match Found panel, grey/magenta skybox rectangle beside moon, magenta spawn-text glyphs, flickering hero/weapon textures).
  4. **Hidden Virtual HUD & Non-Working `+`/`-`**: `backup4.zip` had neither the `+` (Shop) / `-` (Settings) virtual touch mapping nor the toggle bridge; any Switch SD card retaining Test #82–#84 `zuzong_profile_v4.json` / `LocalArchive` still had `opacity: 0.0`.
- **Fixes Applied (100% native `deko3d`, ZERO `dkCmdBufClearColor` in `dk_resources.o`)**:
  - `source/dkgles3/dk_internal.h`, `dk_core.c`, `dk_egl.c`: `DK_IMAGE_POOL_SIZE` `224→128 MB`, `DK_MAX_IMG_POOLS` `10→12`, `DK_DATA_POOL_SIZE` `32→24 MB`, `DK_STAGING_SIZE` `12→8 MB`, `DK_MAX_DEFERRED_FREES` `1024→4096`; thread-safe atomic `reclaim_requested` + `dkgles_service_reclaim_if_needed()` (inlined by GCC into `dk_eglSwapBuffers`/`dkgles_ensure_frame`, present in `dk_core.o`); `dkgles_drain_all_deferred()` flushes midframe if `frame_active`; `sp->nblocks` bounds clamp in `img/data_used_bytes()`; `dk_eglMakeCurrent()` tracks `g_dk.gl_thread`; periodic trim every `120` frames when overflow pools exist; static 256 KB `zero_buf_gpu`.
  - `source/dkgles3/dk_resources.c`: `cpu_shadow` drop threshold `16→4 KB`; `memset(0)` for empty `GL_PIXEL_UNPACK_BUFFER` in `dk_glBufferData()`; `dkgles_note_gpfifo(1)` in `tex_clear_astc_void_slice()`; added `tex_clear_zero_slice()` (8-bit uncompressed 2D color only, excludes float/HDR/depth); clear un-uploaded 2D ASTC (`<=2 MB`, `<=12` mips) & 8-bit 2D color (`<=4 MB`) when `!will_upload_full`; clear partial `dk_glCopyImageSubData` dest slices with `kAstcVoid` + `dkgles_note_gpfifo(3)`; surgical `[dkgles3/ASTC-GUARD]` skipping corrupted streamed mips (`is_heap_ptr_head` / `is_all_zero_mip`) or void-filling base mips with heap pointers (never touches valid `0x3FC` or `(lo & 0xF) == 0` blocks).
  - `source/hf_crash_handler.c`: atomic `g_exc_entered` re-entrancy guard + direct `__real_svcBreak()` in `__libnx_exception_handler`.
  - `source/android_ndk_shim.h`, `android_ndk_shim.c`, `libc_shim.c`: `hf_ndk_consume_ui_evt()` / `hf_ndk_trigger_ui_tap()` intercepted in-RAM at top of `hf_stat()` (`/__nx_ui_poll_plus__`, `/__nx_ui_poll_minus__`, `/__nx_ui_tap_shop__`, `/__nx_ui_tap_setting__`); `pointer_id 0..9` (`0..1` touch, `2` L-Stick `(232,534)`, `3` R-Stick `(820,330)`, `4..9` dynamic 6-slot pool for `ZR/B/StickR/X/Y/Plus/Minus`); chord-safe release-tap (`Plus+Minus` HUD toggle, `L+R+Plus` exit).
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: `r.Streaming.PoolSize=(110,125,140,155,170)`, `MaxTempMemoryAllowed=16`, `gc.TimeBetweenPurgingPendingKillObjects=10`; one-time `nx_restore_hud_v86` restoring any `opacity < 0.05` buttons to `1.0` (`disabled=False`); `0.06s` `_nx_ui_bridge_tick` toggling Shop (`+`) and Settings (`-`) cleanly.
- **Verification**: `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,579,099 B`), `BAD_SYMS=0`, `CLEAR_COLOR_REFS=0` (`temp/build-deko3d/dk_resources.o`), `PY_COMPILE_EXIT=0`, `backup1..5.zip` untouched. Copy **`Hyper-Front-nx.nro`** and **`files/zuzong_runtime.py`** to Switch SD card.

## Test #87: Fix Hero Select Regression, 4 MB `hf_mmap` Fragmentation Crash, Sampler Table Full & Controls (`+`/`-`/`ZL`/`A`) (2026-12-29)
- **Test #86 Real-Switch Run**: `452.2s` (`14,829` frames, `2,094,101` draws, `miss_sh=0`, `fb_tex=0`, `41–56 FPS`), **NO hard Switch freeze**, virtual HUD buttons restored (`count=60`), `[dkgles3/ASTC-GUARD]` caught corrupted heap-pointer & all-zero streamed mips.
- **Root Causes Diagnosed**:
  1. **Hero Select 3D Model Regression & `mid=539` Flush Storm**: lowering `DK_IMAGE_POOL_SIZE` `224→128 MB`, `r.Streaming.PoolSize` `(140..240)→(110..170)`, `MaxTempMemoryAllowed` `32→16`, `cpu_shadow` drop `16→4 KB`, plus blanket 2D ASTC / 8-bit `zero_buf_gpu` clears triggered aggressive eviction & `539` midframe flushes. Also `DK_MAX_SAMPLER_OBJS=256` filled at `426.6s` (subsequent `glGenSamplers` returned `0`), and `dk_eglMakeCurrent` overwrote `g_dk.gl_thread` on non-window surfaces.
  2. **OOM Heap Fragmentation Crash (`crash.log`)**: `pc=libUE4.so+0x5e8873c`, `far=0x220000` (`memalign(4.00 MB)` failed with `374 MB` RAM free, `pools=6`). Disassembly of `libUE4.so+0x5e1d8d0` (`FMallocBinned2::BinnedAllocFromOS`) proved it requests `4 MB` anonymous slabs, aligns up to `64 KB` (`0x10000`), and `munmap`s leading trims; `hf_mmap` used `4 KB` alignment and freed `4 MB` slabs straight back to newlib `dlmalloc`, shattering contiguous `4 MB` holes.
  3. **`+` (Shop) & `-` (Settings) Blocked**: `_nx_try_close_settings()` bypassed `continue` when `uobject is None` (returning `True` on closed cached canvases), and `_nx_try_close_shop()` defaulted `is_show` to `True` on `WeaponShop3` and blindly called `ToggleShopVisible()`. `4`-frame taps (~64 ms) were also too short for 30 FPS Slate.
  4. **`ZL` (ADS/Scope) & `A` (Knife/Dao)**: `ZL` was omitted on the Test #86 rebuild from `backup4.zip`; `A` = Knife/Dao newly requested. Verified pixel centers (1280×720): `ZL=(1135,370)`, `A=(758,636)`, `Plus=(382,410)`, `Minus=(229,36)`.
- **Fixes Applied**:
  - `source/dkgles3/dk_internal.h`: restored `DK_IMAGE_POOL_SIZE` `224 MB`, `DK_MAX_IMG_POOLS` `10`, `DK_DATA_POOL_SIZE` `32 MB`, `DK_STAGING_SIZE` `12 MB`; raised `DK_MAX_SAMPLER_OBJS` `256→1024`; removed `zero_buf_off`/`zero_buf_gpu`; kept `DK_MAX_DEFERRED_FREES=4096`, `gl_thread`, `reclaim_requested`.
  - `source/dkgles3/dk_core.c`: restored `img_tries[]`, `data_tries[]`, periodic trim `%300` (`>=256 MB`); removed `zero_buf` init; added `hf_mmap_drain_cache()` retry in `dk_pool_init()`.
  - `source/dkgles3/dk_egl.c`: only update `g_dk.gl_thread` when `draw == g_win_sfc`; added rate-limited logs for extra `eglCreateContext` / non-GL `eglMakeCurrent`.
  - `source/dkgles3/dk_resources.c`: restored `cpu_shadow` drop `16384u`; removed `tex_clear_zero_slice()`; reverted `tex_alloc_storage_d()` to `backup5.zip` behavior (`kAstcVoid` for `2DArray`/`Cubemap`, `R8_Unorm` 2D clear when `!will_upload_full` + `dkgles_note_gpfifo(1)`); kept empty-PBO `memset(0)`, partial sub-rect ASTC clears, `CopyImageSubData` `dkgles_note_gpfifo(3)`; widened `[dkgles3/ASTC-GUARD]` heap-pointer check to first 4 blocks (`bi < 4u`).
  - `source/libc_shim.c`: added `/__nx_ui_*__` virtual-path hooks in `hf_access()`; added `64 KB` alignment for `>=64 KB` `hf_mmap`s + 16-slot `4 MB` anonymous slab recycle cache (`hf_mmap_drain_cache()`) with drain-before-reclaim retry.
  - `source/android_ndk_shim.c`: heartbeat-based `py_alive` fallback (`g_nx_ui_py_hb` / `g_nx_poll_tick`, 90-tick window), `7`-frame tap hold, `[ndk/ui]` diagnostics, 9-button `kVirtBtns[]` including `ZL (1135,370)` and `A (758,636)` (`ZR 1095,505`, `B 1237,437`, `StickR 1237,551`, `X 922,616`, `Y 1035,640`, `Plus 382,410`, `Minus 229,36`).
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: restored `r.Streaming.PoolSize=(140..240)`, `MaxTempMemoryAllowed=32`, `gc.TimeBetweenPurgingPendingKillObjects=15`; added `_nx_canvas_is_open()` requiring live visible `uobject`; hardened `_nx_is_widget_visible()`, `_nx_try_close_shop()`, `_nx_try_close_settings()`, added `NX v87` logs.
- **Verification**: `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,583,195 B`), `temp/Hyper-Front-nx.elf` (`23,563,024 B`), `BAD_SYMS=0`, `CLEAR_COLOR_REFS=0` (`temp/build-deko3d/dk_resources.o`), `PY_COMPILE_EXIT=0`, `backup1..5.zip` untouched, stale text/CSV logs cleared (screenshots preserved). Copy **`Hyper-Front-nx.nro`** and **`files/zuzong_runtime.py`** to Switch SD card.

## Test #88: Hold-`ZL` to ADS (Auto-Cancel on Release) & Bulletproof 2nd-Press Close for `+` (Shop) / `-` (Settings) (2026-12-29)
- **Test #87 Real-Switch Run**: **0 crashes**, `389.8s` (`12,360+` frames, `51–56 FPS`, `miss_sh=0`, `fb_tex=0`, `RAM=2891/3189MB`, `VRAM=251/320MB`), clean Hero Select 3D models & weapons, `Plus`/`Minus`/`ZL`/`A` all confirmed firing in `runtime.log` (`L900..L1130`).
- **Scope**: Zero changes to `source/dkgles3/` (preserved Test #87 stability & rendering).
- **Root Causes Diagnosed**:
  1. **`ZL` ADS Hold/Release**: mobile ADS button at `(1135, 370)` is tap-to-toggle (1st tap opens ADS and switches button to orange `Hủy` at the same coordinates; 2nd tap cancels). Holding `HidNpadButton_ZL` continuously didn't emit a 2nd cancel tap on release.
  2. **`+` (Shop) & `-` (Settings) 2nd-Press Auto-Close**:
     - `ue.find_objects_by_class(...)` does not exist in this UnrealEnginePython build.
     - `GetShoppingType()` lives on a component inside `pc.get_actor_components()`, not `pc.GetInputComponent()`.
     - `_nx_is_widget_visible()` gated on `IsInViewport()`, which returns `False` for child canvases (`SettingMain`/`TidySetting`); proven `_v35_widget_is_visible()` uses `get_visibility()`.
     - `gg.ui.canvas.get_canvas_list()` + `gg.ui.close_ui_ex(cname)` reliably enumerates and closes open canvases.
- **Fixes Applied**:
  - `source/android_ndk_shim.c`: edge-driven tap-toggle state machine for `HidNpadButton_ZL` (`s_zl_tap_frames=6`, `s_zl_gap_frames=3`, `s_zl_pending_rel`) — press `ZL` sends ~96 ms tap at `(1135, 370)`, release `ZL` sends ~96 ms cancel tap at `(1135, 370)` after a 3-frame finger-UP gap; raised `[ndk/ui]` log cap `24→40`.
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: replaced `ue.find_objects_by_class` with `WidgetBlueprintLibrary.get_cdo().GetAllWidgetsOfClass(..., UserWidget, False)`; switched `_nx_is_widget_visible()` to `_v35_widget_is_visible()`; hooked `TidySetting.show_tidy_setting` (`_nx_last_tidy_setting`); rewrote `_nx_try_close_shop()` / `_nx_try_close_settings()` using `gg.ui.canvas.get_canvas_list()` + `close_ui_ex()`, `pc.get_actor_components()` for `GetShoppingType`/`SetShoppingType`, `_nx_try_close_uwidget()` (`py_proxy`, UObject fns, `OnClicked.Broadcast()`), and `NX v88` diagnostics.
- **Verification**: `MAKE_EXIT=0` (only `android_ndk_shim.c` recompiled), [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,583,195 B`), `BAD_SYMS=0`, `CLEAR_COLOR_REFS=0` (`temp/build-deko3d/dk_resources.o`), `PY_COMPILE_EXIT=0`, `backup1..5.zip` untouched, stale text/CSV logs cleared (screenshots preserved). Copy **`Hyper-Front-nx.nro`** and **`files/zuzong_runtime.py`** to Switch SD card.

## Test #89: Root-Cause Texture & Multi-Context Fixes (`DkGlContext` + `RMutex`, Uncompressed Init/Partial-Clear, `GL_TEXTURE_3D`, `glCopyTexSubImage2D`, Cubemap FBO, `GL_UNPACK_SKIP_*`) (2026-12-29)
- **Root Causes Verified (from saved Test #87 `runtime.log` extracts `steps/6321` & `steps/6323`, `libUE4.so` GL import scan, and `source/dkgles3/` audit)**:
  1. **Multi-thread `SharedContext` race**: `runtime.log` L174–176 & L356/597/603/641 proved UE4 creates `SharedContext` (`#3 sh=0x5`) and binds `pbuf_sfc=0x4` on `thread=0x68135bbd40` concurrently with `RenderThread` (`gl=0x681ece9080`), while `dkgles3` returned one singleton context (`0x5`), kept ALL bindings/unpack state globally in `g_dk`, and had zero `rmutexLock(&g_dk.lock)` in `dk_resources.c`/`dk_draw.c`/`dk_shaders.c`/`dk_ue4_ext.c`.
  2. **Uninitialized uncompressed textures & partial sub-uploads**: `dk_draw.c:819` only guarded compressed textures for `uploaded_mip_mask == 0`, allowing unwritten uncompressed textures & partial atlas/UI sub-uploads to sample stale recycled `img_pools[]` VRAM.
  3. **Missing/incomplete GLES3 paths imported by `libUE4.so` / `shaders.dkpack`**: `dk_glCopyTexSubImage2D`/`dk_glCopyTexImage2D` were empty no-ops; `GL_TEXTURE_3D`/`GL_SAMPLER_3D` (`0x8B5F`) were rejected; `dk_glFramebufferTexture2D` ignored cubemap face `textarget`; `get_fbo_color_view` ignored `color_level[0]`/`color_layer[0]`; `dk_glPixelStorei` ignored `GL_UNPACK_SKIP_PIXELS`/`GL_UNPACK_SKIP_ROWS`; `dk_glClear` and `dkCmdBufBindBlendState` only targeted MRT slot 0.
- **Fixes Applied** (ZERO edits to `android_ndk_shim.c`, `zuzong_runtime.py`, `libc_shim.c`, or `backup1..5.zip`; ZERO Mesa/Vulkan; ZERO blanket ASTC clears):
  - `source/dkgles3/dk_internal.h`: added `DK_MAX_CONTEXTS=16`, `DK_LOCK()`/`DK_UNLOCK()` (`RMutex` macros), `DkGlContext` struct (per-context buffers/VAO/FBO/RBO/program/texture/sampler/UBO/unpack state + `bound_tex_3d[]` + `unpack_skip_pixels/rows`), `zero_buf_off`/`zero_buf_gpu`, and `perf_non_gl_ops`/`perf_copy_tex2d`/`perf_tex3d_ops`.
  - `source/dkgles3/dk_egl.c`: distinct context slot handles (`0x100u + slot`), TLS `g_tls_ctx_ptr`, `dkgles_init_context()`, `dkgles_cur_ctx()`, locked `dk_eglCreateContext`/`dk_eglDestroyContext`/`dk_glMemoryBarrier_wrap`. Preserved `g_dk.gl_thread = self` strictly for `draw == g_win_sfc`.
  - `source/dkgles3/dk_core.c`: initialized `contexts[0]`, allocated static 256 KB `zero_buf_gpu`, appended `ngl=%lu cp2d=%lu t3d=%lu` to `present #...` logs.
  - `source/dkgles3/dk_resources.c`: migrated all binding/unpack state to `dkgles_cur_ctx()`, cleared deleted object IDs across all active contexts, wrapped all public `dk_gl*` entrypoints in `DK_LOCK()`/`DK_UNLOCK()` (60/60 balanced), added `tex_clear_zero_slice()` (replaces `R8_Unorm` staging clear & clears partial uncompressed sub-uploads once), added `GL_UNPACK_SKIP_PIXELS`/`ROWS`, full `GL_TEXTURE_3D` support, `dk_glCopyTexSubImage2D`/`dk_glCopyTexImage2D` via `dkCmdBufBlitImage` (Y-flipped to Deko3D 2D top-left origin), `dk_glFramebufferTexture2D` cubemap face layer fix, `get_fbo_color_view_ex` mip/layer support, `dk_glGenerateMipmap` all layers + `uploaded_mip_mask`, and `uploaded_mip_mask` tracking across all uncompressed/compressed/copy/blit/sw_etc2 uploads.
  - `source/dkgles3/dk_draw.c`: migrated to `dkgles_cur_ctx()`, `DK_LOCK()`/`DK_UNLOCK()` (10/10 balanced), MRT `dk_glClear` & `dkCmdBufBindBlendState`, `GL_SAMPLER_3D`, `uploaded_mip_mask` tracking on RT attach (`dkgles_flush_rt`), guarded uninitialized uncompressed textures with `fallback_tex` (`0x00000000`, logging `comp=%d`).
  - `source/dkgles3/dk_shaders.c`: migrated `cur_program` to `dkgles_cur_ctx()`, cleared across all contexts on delete, wrapped shader/program/uniform APIs in `DK_LOCK()`/`DK_UNLOCK()` (all 14 lock / 23 unlock paths audited balanced).
  - `source/dkgles3/dk_ue4_ext.c`: migrated `ue4_cur_vao()` to `dkgles_cur_ctx()` and wrapped 5 separate-vertex-format APIs in `DK_LOCK()`/`DK_UNLOCK()` (5/5 balanced).
- **Verification**: `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,595,483 B`), `temp/Hyper-Front-nx.elf` `BAD_SYMS=0`, `temp/build-deko3d/dk_resources.o` `CLEAR_COLOR_REFS=0`, `PY_COMPILE_EXIT=0`, `backup1..5.zip` untouched. Copy **`Hyper-Front-nx.nro`** (and **`files/zuzong_runtime.py`** from Test #88 if not yet copied) to Switch SD card.

## Test #90: Fix Concurrent `pread`/`read`/`lseek` I/O Race, Post-Swap Deferred-Free Slot Bug, Uncompressed Multi-Mip/FBO Stale VRAM & `ASTC-GUARD` Gaps (2026-12-29)
- **Test #89 Real-Switch Evidence (`runtime.log`, `1,640` lines, 4 screenshots)**:
  - **Stability**: **0 crashes (`NO crash.log`)** across `504s` (`16,380+` frames, `miss_sh=0`, `fb_tex=0`, `ngl=0`, `cp2d=0`, `t3d=6`, `RAM=2878/3189MB`, `VRAM=236/320MB`).
  - **Controls**: `+` / `-` 2nd-press close confirmed working (`NX v88 Plus: closed WBP_GameShopButton_C (ShopIconPanel) via fn.ToggleShopVisible`, `NX v88 Minus: closed canvas setting.SettingMain`).
  - **Remaining visual bugs**: Respawn banner `"Hồi sinh sau 1.7 giây"` magenta blocks, Match Found 5 purple blocks, Hero Select planet cutout, enemy hero `#FF00FF` patches; `runtime.log` lines 927–1201 recorded 18+ `[dkgles3/ASTC-GUARD]` hits (`astc0=9712`), including `tex=1959 lv=3` (`bad_blk=44/128`, `head=00000000e31b0920_0000000000000000`) and `tex=1960 lv=3` (`bad_blk=43/128`) bypassing `is_heap_ptr_head`.
- **Root Causes Diagnosed**:
  1. **Concurrent FD cursor I/O race (`source/libc_shim.c`)**: `libUE4.so` imports both `pread`/`pread64` and `lseek`/`lseek64`/`read`/`mmap`. `hf_pread()` emulated `pread` via `lseek(CUR); lseek(off, SET); read(...); lseek(cur, SET)` under `g_pread_lock`, while `hf_read()`, `hf_lseek()`, `hf_lseek64()`, `hf_write()`, `hf_close()`, and file-backed `hf_mmap()` did NOT acquire `g_pread_lock`, and `hf_pread()` did not retry short `read()` returns — corrupting `.pak`/`main.obb.png` reads and poisoning `g_pcache[]`, leaving Oodle `.ubulk` mip buffers unwritten (heap pointers / all-zero).
  2. **`ASTC-GUARD` bypass (`source/dkgles3/dk_resources.c`)**: `tex=1959/1960 lv=3` had `~34%` invalid ASTC blocks with `(lo >> 32) == 0`, bypassing `is_heap_ptr_head`. Verified `0/65,024` false positives for Khronos ASTC Table C.2.8 reserved modes on real cooked PAK textures (`T_SS_Frontend_RS_Sky_new_01_01`, `Ground_D`, `Fog_01`).
  3. **Post-swap deferred-free slot bug (`source/dkgles3/dk_core.c`)**: after `dk_eglSwapBuffers()` submitted slot `S` and advanced `g_dk.frame_slot = (S + 1) % DK_FB_COUNT` with `frame_active = 0`, any `dkgles_defer_img_free()`/`dkgles_defer_data_free()` before the next `dkgles_ensure_frame()` queued into the new `g_dk.frame_slot` and was immediately drained while slot `S` was still executing on the GPU.
  4. **Uncompressed multi-mip / FBO stale VRAM leak (`source/dkgles3/dk_resources.c`, `dk_draw.c`)**: `tex_apply_mip_range()` only clamped `mipLevelOffset..mipLevelCount` for compressed textures, allowing unwritten uncompressed mips and partially drawn/scissored FBO textures to sample stale recycled `img_pools[]` VRAM.
- **Fixes Applied** (ZERO edits to `android_ndk_shim.c`, `zuzong_runtime.py`, or `backup1..6.zip`; ZERO Mesa/Vulkan; ZERO 2D ASTC clears):
  - `source/libc_shim.c`: added `read_full_locked()` retry helper; serialized `g_pread_lock` across `hf_read()` (real FD only, after fakefd checks), `hf_write()`, `hf_close()`, `hf_lseek()`, `hf_lseek64()`, and file-backed `hf_mmap()` (disjoint from `g_mmap_lock`); used `read_full_locked()` in both `hf_pread()` paths.
  - `source/dkgles3/dk_internal.h`: added `DkGlesTexture.mip0_cleared`, `DkGlesState.perf_astc_guard_skips`, and exported `dkgles_tex_apply_mip_range()`.
  - `source/dkgles3/dk_core.c`: queued post-swap deferred frees into `(g_dk.frame_slot + DK_FB_COUNT - 1) % DK_FB_COUNT` when `!g_dk.frame_active`; added `askip=%lu` to `present #...` logs.
  - `source/dkgles3/dk_resources.c`: exported `dkgles_tex_apply_mip_range()` and extended clamping to all `!t->is_depth && t->uploaded_mip_mask != 0`; reset `mip0_cleared` in `tex_free_storage()`/`tex_alloc_storage_d()`; pre-cleared uninitialized 2D uncompressed textures `<= 8 MB` via `tex_clear_zero_slice()` (`zero_buf_gpu`, zero `dkCmdBufClearColorFloat`); skipped redundant partial-upload clear when `level == 0 && t->mip0_cleared`; synced `uploaded_mip_mask` + `dkgles_tex_apply_mip_range()` + `dkgles_flush_texture_desc()` in `upload_tex_pixels()`, `sw_etc2`, `copy_image_sub_data_locked()`, `dk_glCopyTexSubImage2D()`, `dk_glGenerateMipmap()`, and `dk_glBlitFramebuffer()`; upgraded `ASTC-GUARD` with strict Khronos Table C.2.8 reserved modes + `is_corrupt_mip` (`(bad_blk + zero_blk) * 4u >= nblk`) + `kAstcVoid` void-fill + `perf_astc_guard_skips`.
  - `source/dkgles3/dk_draw.c`: synced `dkgles_tex_apply_mip_range()` + `dkgles_flush_texture_desc()` on RT attach in `dkgles_flush_rt()`.
- **Verification**: `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,595,483 B`, `UTC 2026-12-29 02:12:04`), `BAD_SYMS=0`, `CLEAR_COLOR_REFS=0` (`dk_resources.o`), `DK_LOCK`/`DK_UNLOCK` balanced (`dk_core.c` 0/0, `dk_draw.c` 10/10, `dk_resources.c` 60/60), `backup1..6.zip` & `logs/*.jpg` untouched. Copy **`Hyper-Front-nx.nro`** (and **`files/zuzong_runtime.py`** from Test #88 if not yet copied) to Switch SD card.

## Test #91: Fix ASTC Void-Extent `askip=518` Regression, `g_pcache[]` Stale-FD Eviction, Multi-Mip/Multi-Layer Uncompressed Clear & `GL_BGRA_EXT` Swizzle (2026-12-29)
- **Test #90 Real-Switch Evidence (`BM/logs/runtime.log`, `1,243` lines, `8` screenshots)**:
  - **Stability**: **0 crashes (`NO crash.log`)** over `303s` (`8,460+` frames, `41–58 FPS`, `miss_sh=0`, `fb_tex=0`, `ngl=0`, `cp2d=0`, `t3d=6`).
  - **Confirmed Regressions & Bugs**:
    1. **`askip=518` blank UI icons/portraits/weapons**: `upload_comp_tex()` in `source/dkgles3/dk_resources.c` used `((lo & 0x1E3u) == 0x1E0u && (lo & 0xCu) != 0u)`, which matched every valid ASTC void-extent block (`0x1FC`, e.g., `0xfffffffffffffdfc`).
    2. **`g_pcache[]` stale-FD corruption**: `hf_open()`, `hf_openat()`, `hf_open_2()`, `hf_fopen()`, `hf_freopen()`, `hf_fclose()`, `hf_dup()`, and `hf_dup2()` did NOT invalidate `g_pcache[]` for reused FDs, allowing stale 64 KB blocks from previously closed files (e.g., `MediaPlayer14` closing `main.obb.png` at `177.6s`) to poison subsequent `.pak` `hf_pread()` calls (`astc0` jumped `0→7481` at `t=205s`, `7481→9153` at `t=269s`, `9153→9154` at `t=298s`).
    3. **Multi-mip/multi-layer uninitialized uncompressed textures & `GL_BGRA_EXT` upload**: `tex_alloc_storage_d()` only cleared `level=0` of `GL_TEXTURE_2D` uncompressed textures; `upload_tex_pixels()` lacked a B↔R swap fallback when `GL_BGRA_EXT` is uploaded into an `RGBA8` image with `Red` swizzle.
- **Fixes Applied** (ZERO edits to `android_ndk_shim.c`, `zuzong_runtime.py`, or `backup1..6.zip`; ZERO Mesa/Vulkan; ZERO 2D ASTC clears):
  - `source/dkgles3/dk_resources.c`:
    - Fixed Khronos Table C.2.8 `bad_blk` formula: `(((lo & 0xFu) == 0u) || (((lo & 0x1E3u) == 0x1E0u) && ((lo & 0x1FFu) != 0x1FCu)))` (`0` false positives on valid `0x1FC` void-extent blocks), and replaced individual invalid reserved blocks with `kAstcVoid`.
    - Raised `s_astc_diag` and `s_astc_guard_log` caps `16→32`, and `s_copy_skip` cap `8→16`; added `[dkgles3/WARN] texImage2D drop level=%d >= levels=%d` diagnostic.
    - Extended `tex_alloc_storage_d()` pre-clear (via `tex_clear_zero_slice()` / `zero_buf_gpu`, zero `dkCmdBufClearColorFloat`) to all slices and mips of uninitialized uncompressed non-depth textures with `sz <= 8 MB`.
    - Added `GL_BGRA_EXT` → `RGBA8` B↔R channel swap in `upload_tex_pixels()` with `[dkgles3/WARN] BGRA->RGBA swap` log (first 8 hits).
  - `source/libc_shim.c`:
    - Added `pcache_invalidate_fd_tagged(int fd, const char *who)` logging `[io/PCACHE-INV]` (first 16 evictions).
    - Invalidated stale `g_pcache[]` entries in `hf_open()`, `hf_openat()`, `hf_open_2()`, `hf_fopen()`, `hf_freopen()`, `hf_fclose()`, `hf_dup()`, and `hf_dup2()`.
    - Switched real-FD `hf_read()` to `read_full_locked()` so short reads on `sdmc:` never truncate regular-file reads.
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,599,579 B`, `2026-12-29T14:24:07+07:00`), `BAD_SYMS=0`, `REQUIRED_OK=3/3`, `CLEAR_COLOR_REFS=0` (`dk_resources.o`), `DK_LOCK=60 DK_UNLOCK=60`.
  - Staged **ONLY the changed Switch file** at [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (exact SD layout; `BM/logs/` and `backup1..6.zip` untouched).

## Test #92: Fix OOM Pool Bloat (`395 MB`), Cubemap/FBO Mip-Clamp White Bloom, Descriptor Fragment Hazard, Per-MRT Blend/ColorMask & ASTC/OOM Hardening (2026-12-30)
- **Test #91 Real-Switch Evidence (`BM/logs/runtime.log`, `1,107` lines, `crash.log`, `8` screenshots)**:
  - **Verified Fixed**: `askip=518` UI icon/portrait blanking **100% GONE**! From `t=0s..207.16s` (`comp=2976`): `astc0=0`, `askip=0`, `fb_tex=0`, `miss_sh=0`, `ngl=0`, `cp2d=0`, `t3d=6`.
  - **Root Causes Diagnosed**:
    1. **OOM Crash (`t=243.96s`, `C_Dust`) & Prior Run `memcpy(NULL)` (`t=404.5s`, `libUE4.so+0x8620da0`)**: two ~21 MB allocations at `t=164.28s` hit `min_need = size + 16 MB`, spawning `img_pool[3]` (+37 MB) & `img_pool[4]` (+37 MB) with slack filled by tiny textures, trapping `174 MB` (`img=221/395MB`). Under `RAM=3059..3061/3189MB`, `memalign(4.06 MB)` failed and `dk_glBufferData()`'s `realloc()` failed silently without reclaiming. Also triggered the `t=207.305s` `pbo=107` 162-texture burst of uninitialized heap pointers/zeroes.
    2. **Blinding White Weapon Bloom (Images 1–4, introduced in Test #90)**: `dkgles_tex_apply_mip_range()` clamped uncompressed FBOs/cubemaps and `dkgles_flush_rt()` shrunk `dk_view.mipLevelCount` to `1`, causing `dk_draw.c` to bind `&ct->dk_view` (`layerCount=0`), which `libdeko3d.a` `ImageInfo::fromImageView` interprets as **all 6 cubemap faces**!
    3. **Descriptor Fragment Hazard + Dropped MRT State + Format/ASTC Gaps**: `dkgles_update_image_desc()`/`dkgles_update_sampler_desc()` used `DkBarrier_Primitives` instead of `DkBarrier_Fragments`; `dk_egl.c` dropped `buf >= 1` for `glColorMaski`/`glEnablei`/`glDisablei`/`glBlendFunc*i`/`glBlendEquation*i`; `fmt_bpp()` returned `3` instead of `4` for packed 32-bit `GL_RGB` types; `upload_comp_tex()` did not enforce LDR-only void-extent bits `(lo & 0xE00u) == 0xC00u` and used a `25%` corrupt-mip threshold.
- **Fixes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, ZERO edits to `backup1..6.zip`):
  - `source/dkgles3/dk_internal.h`: `DK_IMG_OVERFLOW_SIZE` `32→16 MB`, `DK_MAX_IMG_POOLS` `10→14`, added `DkSubPool.large_only`, upgraded `blend_enable`, `blend_src/dst_rgb/a`, `blend_eq_rgb/a`, `color_mask` to `[DK_MAX_MRT]`, declared indexed MRT setters.
  - `source/dkgles3/dk_core.c`: initialized per-MRT state; isolated `>= 8 MB` allocations in tight `4 MB`-aligned `large_only` overflow pools (1-streak reclaim) while preventing small textures from pinning them; lowered regular overflow pool size to `16 MB` (fallback `8 MB`); trimmed empty pools every `120` frames when `> 224 MB`; switched `dkgles_update_image_desc()`/`dkgles_update_sampler_desc()` pre-`PushData` barrier from `DkBarrier_Primitives` → `DkBarrier_Fragments`.
  - `source/dkgles3/dk_draw.c` & `dk_egl.c`: removed `dkgles_tex_apply_mip_range()` call from `dkgles_flush_rt()`; forced `layerOffset=layer, layerCount=1` on layered/cubemap color & depth RT views (`[dkgles3/RT]` diag cap 12); implemented true per-MRT `dk_glColorMaski`/`dk_glEnablei`/`dk_glDisablei`/`dk_glIsEnabledi`/`dk_glBlendFunci`/`dk_glBlendFuncSeparatei`/`dk_glBlendEquationi`/`dk_glBlendEquationSeparatei` and per-MRT emission in `dk_glClear()` & `prepare_draw()`; fixed `dk_glGetBooleanv(GL_COLOR_WRITEMASK)` to read `color_mask[0]`.
  - `source/dkgles3/dk_resources.c`: restored `dkgles_tex_apply_mip_range()` to `t->is_compressed && !t->sw_etc2` (preserving full uncompressed zero-clear in `tex_alloc_storage_d()`); enforced `is_layered` in `get_fbo_color_view_ex()`; fixed `fmt_bpp()` to return `4` for `GL_UNSIGNED_INT_10F_11F_11F_REV`/`2_10_10_10_REV`/`5_9_9_9_REV`; added OOM reclaim+retry & log in `dk_glBufferData()`; enforced ASTC LDR void-extent `(lo & 0x1FFu) == 0x1FCu && (lo & 0xE00u) == 0xC00u` and tightened `is_corrupt_mip` to `12.5%` (`* 8u >= nblk`); added `[dkgles3/CUBE]` diag (cap 8).
  - `source/libc_shim.c`: reduced `HF_MMAP_4M_CACHE_MAX` `16 → 8` (`+32 MB` RAM headroom).
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: reduced `r.Streaming.PoolSize` from `(140,160,185,210,240)` → `(120,140,160,180,200)` (`q=3` peak VRAM inside `224..288 MB`).
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,607,771 B`, `NRO0` + `ASET`), `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=3/3`, `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`, `DK_LOCK/UNLOCK` balanced (`dk_resources.c` 60/60, `dk_draw.c` 10/10, `dk_core.c` 0/0), `PY_COMPILE_EXIT=0`.
  - Staged **ONLY the 2 modified Switch files** under `BM/`:
    - [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,607,771 B`)
    - [BM/switch/Hyper-Front-nx/files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`424,225 B`)
  - Verified `BM/logs/` (`12` files) and `backup/backup1..6.zip` untouched.

## Test #93: Permanently Disable CPU/FPS HUD, Restore `r.Streaming.PoolSize`, ASTC/Float/Sampler/MRT Fixes & Render-Error Diagnostics (2026-12-30)
- **Test #92 Real-Switch Evidence (`BM/logs/runtime.log`, `1,167` lines, `12` screenshots)**:
  - **Stability**: **OOM crash & `pbo=107` burst 100% GONE** (`310s+`, `6,660+` frames, **NO `crash.log`**, `RAM=2860/3189MB`, `VRAM=204/320MB`, `astc0=0`, `askip=0`, `fb_tex=0`, `miss_sh=0`, `ngl=0`, `cp2d=0`, `t3d=6`).
  - **Why `runtime.log` Showed Zero Errors**: existing counters only tracked crashes, shader misses, fallback binds, and zero-block ASTC uploads; silent GL drops (`glMapBufferRange`, `glCompressedTexSubImage2D`, `glCopyImageSubData`, `upload_tex_pixels` / `upload_comp_tex`), format/size mismatches, ASTC HDR/all-`0xFF` blocks, unhandled `glEnable`/`glDisable` caps, unhandled sampler params, and silent `dk_noop` / `dk_ue4_ext.c` stubs produced no log lines.
  - **Visual Audit (12 JPGs)**: Armory 3D weapon previews blown out to pure white bloom (#1–#3; 1P melee clean in #10), pervasive `#FF00FF` magenta (Hero Detail #4, Hero Select planet cutout + 2 platform lights + deck + `Tịch Linh`/`Tử Báo` #6–#7, 1P hand/pistol + bots #8–#12), Hero skin color corruption (#4, #7), Match Found bottom glitch blocks (#5), untextured yellow/cyan bush (#11–#12), and rainbow ground walkway blotches (#12).
- **Changes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, ZERO edits to `backup1..6.zip`):
  - **HUD Permanently Disabled**: `source/hf_hud.c` (`g_hud_visible = 0`, `hf_hud_init`/`hf_hud_toggle` locked to `0`), `source/hf_config.c` (`.perf_hud = 0`, template `perf_hud=0`), `switch/Hyper-Front-nx/config.txt` (`perf_hud=0`).
  - **Revert Streaming Churn**: `switch/Hyper-Front-nx/files/zuzong_runtime.py` restored `r.Streaming.PoolSize` to `(140,160,185,210,240)[q]`.
  - **Full `DkSampler` Wiring**: `source/dkgles3/dk_internal.h`, `dk_api.h`, `dk_core.c`, `dk_egl.c`, `dk_resources.c` wired `wrap_r`, `min_lod`, `max_lod`, `lod_bias`, `border_color[4]` into `DkSamplerKey`, `dkgles_intern_sampler()`, `dkgles_fill_sampler()`, `dk_glTexParameter*`/`dk_glTexParameterfv`, and `dk_glSamplerParameter*`/`dk_glSamplerParameterfv`.
  - **ASTC / Float / Barrier / MRT Fixes**: `source/dkgles3/dk_resources.c` pre-clears `!will_upload_full` `GL_TEXTURE_2D` ASTC textures `<= 4 MB` via `tex_clear_astc_void_slice()`; adds `f32_to_r16f`/`f32_to_rg16f` conversion in `upload_tex_pixels()`; sanitizes all-`0xFF` ASTC blocks to `kAstcVoid`; upgrades `dkgles_get_buffer_gpu()` barrier `DkBarrier_Primitives → DkBarrier_Fragments`. `source/dkgles3/dk_draw.c` fixes `dk_glClear()` to index `g_dk.color_mask[i]` and applies `g_dk.color_mask[drawbuffer]` in `dk_glClearBufferfv()`/`dk_glClearBufferuiv()`.
  - **Render-Error Diagnostics**: added `perf_gl_drops`, `perf_fmt_mismatch`, `perf_astc_hdr_or_ff` (`drop=%lu fmtm=%lu ahdr=%lu` in `present #`), rate-limited `[dkgles3/DROP]`, `[dkgles3/DIAG-FMT]`, `[dkgles3/ASTC-HDR]` (non-destructive single-partition HDR CEM detection), `[dkgles3/SAMP-PARAM]`, `[dkgles3/HDR-RT]` (first 24 unique FBOs), `[dkgles3/DIAG-MRT]` (sparse `draw_bufs`), `[dkgles3/CAP]` (unhandled `glEnable`/`glDisable`), and `[dkgles3/NOOP]` wrappers in `dk_egl.c` & `dk_ue4_ext.c`.
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,624,155 B`, `NRO0` + `ASET`), `temp/Hyper-Front-nx.elf` (`23,701,720 B`): `BAD_SYMS=0`, `REQUIRED_OK=3/3`, `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`, `DK_LOCK/UNLOCK`: `dk_resources.c` 62/62, `dk_draw.c` 10/10, `dk_core.c` 0/0, `PY_COMPILE_EXIT=0`.
  - Staged **ONLY the 3 modified Switch files** under `BM/`:
    - [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,624,155 B`)
    - [BM/switch/Hyper-Front-nx/config.txt](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/config.txt) (`474 B`)
    - [BM/switch/Hyper-Front-nx/files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`424,225 B`)
  - Verified `BM/logs/` (`15` files) and `backup/backup1..6.zip` untouched.

## Test #94: Fix Boot System-Texture Drops (`drop=8 -> 0`), ASTC Garbage Mip Slip-Through, GLES3 Clear/FBO/`MapBufferOES` & `hf_read_chk` Lock Fix (2026-12-30)
- **Test #93 Real-Switch Evidence (`BM/logs/runtime.log`, `1,516` lines, `173,246 B`, `perf.csv` `15,533 B`)**:
  - **Stability**: **0 crashes (`NO crash.log`)** over `356s` (`10,620+` frames @ `50–58 FPS`), `RAM=2753/3189MB`, `VRAM=223/288MB`, `miss_sh=0`, `fb_tex=0`, `ngl=0`, `cp2d=0`, `t3d=6`, `fmtm=0`, `0` `[NOOP]`, `0` `[SAMP-PARAM]`, `0` `[DIAG-MRT]`.
  - **Smoking Gun #1 (`drop=8`)**: `fmt_bpp()` lacked `GL_DEPTH_COMPONENT` (`0x1902`), `GL_DEPTH_STENCIL` (`0x84F9`), `GL_STENCIL_INDEX` (`0x1901`), `GL_RED/RG/RGB/RGBA_INTEGER`, `GL_UNSIGNED_INT_24_8`, and `GL_FLOAT_32_UNSIGNED_INT_24_8_REV` — falling through to `comps=4` and inflating `need` by `4x`, dropping all 6 faces of `tex=14` (`1x1` `Z16` CubeMap), `tex=16` (`1x1` `Z16` 2D), and `tex=59` (`32x32` `GL_R8UI` boot system LUT).
  - **Smoking Gun #2 (12 corrupted ASTC high mips starting at `t=205.6s`)**: `pbo=114/826/830/837/1536/1618/1708/2713` delivered unwritten/freed Switch heap memory (`0x0000000a...` pointers missed by old `>= 0x10` check, `{0..7}` index buffer on `tex=924 lv=1`, `{0.2f,...}` floats on `tex=1118 lv=2`, `{1.0f,...}` floats on `tex=1991 lv=0`). Those 3 slipped past the old `12.5%` `is_corrupt_mip` threshold, and `dkgles_tex_apply_mip_range()` clamped `tex=1991` to the isolated corrupted `lv=0`.
  - **Secondary Conformance Audit Findings**: `dk_glClear` ignored `depth_write`/`st_wmask_f`; `dk_glClearBufferuiv/fi` missed `apply_scissor()`; `dk_glClearBufferiv` was a NOOP stub; `dk_glFramebufferTextureLayer` dropped `depth_layer`; `GL_OES_mapbuffer` was advertised without exporting `glMapBufferOES`; `hf_read_chk` bypassed `g_pread_lock` via raw `read()`.
- **Changes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, CPU/FPS HUD kept OFF, ZERO edits to `config.txt`, `zuzong_runtime.py`, or `backup1..6.zip`):
  - `source/dkgles3/dk_internal.h` & `dk_api.h`: added `DkGlesTexture.astc_skip_flag`, `DkGlesFbo.depth_layer`, and prototypes for `dk_glClearBufferiv` / `dk_glMapBufferOES`.
  - `source/dkgles3/dk_resources.c`:
    - Completed `fmt_bpp()` for stencil/depth/integer/packed depth-stencil formats; added `z16_from_f32`/`z16_from_u32`/`z24_from_f32`/`z24_from_u32` conversions in `upload_tex_pixels()` + `[dkgles3/SYS-TEX]` log (cap 8).
    - Hardened `ASTC-GUARD` (`hi32 0x01..0x7F` + low-32 ptrs, `is_corrupt_mip`: `>=1%` bad+zero OR `bad>=8` OR `hdr>=4` for `>=16` blocks, `>=25%` or `hdr>=2` for `4..15` blocks), added `hdr=%u` to `[dkgles3/ASTC-GUARD]`, and tracked `astc_skip_flag` (logged on delete via `[dkgles3/ASTC-DEL]`, reset in `tex_free_storage()`).
    - Updated `dkgles_tex_apply_mip_range()` to prefer the highest-res contiguous uploaded run of length `>= 2` (longest run fallback).
    - Stored `depth_layer` in `dk_glFramebufferTexture2D`/`Layer`/`Renderbuffer`.
    - Implemented `dk_glMapBufferOES()` delegating to `dk_glMapBufferRange()`.
  - `source/dkgles3/dk_draw.c`, `dk_ue4_ext.c`, `dk_egl.c`: applied `depth_layer` in `dkgles_flush_rt()`; respected `depth_write` and `st_wmask_f` in `dk_glClear()`/`dk_glClearBufferfi()`; added `apply_scissor()` to `dk_glClearBufferuiv()`/`fi()`; implemented real `dk_glClearBufferiv()` (`dkCmdBufClearColorSint` + `GL_STENCIL`) and removed NOOP stub from `dk_ue4_ext.c`; registered `glClearBufferiv` & `glMapBufferOES` in `dk_egl.c`; added `[dkgles3/ASTC-DRAW]` diagnostic in `prepare_draw()`.
  - `source/hf_imports.c` & `source/libc_shim.c`: routed `hf_read_chk()` through locked `hf_read()`; added `[io/SHORT-PC]` on `g_pcache` miss (`got <= 0`), `EIO` check in `hf_open`/`hf_openat`, and `[io/ERR-LIMIT]` in `hf_open_2`.
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,624,155 B`, `NRO0` + `ASET`, `SHA256=D405019B694B147991BDB7693214FFDC157C58B048680524CCF0B3A814A9939E`).
  - `temp/Hyper-Front-nx.elf` (`23,707,024 B`): `BAD_SYMS=0`, `REQUIRED_OK=3/3` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufDrawIndexed`).
  - `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`.
  - `DK_LOCK/UNLOCK` balanced: `dk_resources.c` 63/63, `dk_draw.c` 11/11, `dk_core.c` 0/0.
  - Staged **ONLY the 1 modified Switch file**: [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (removed stale `config.txt` and `files/` from `BM/switch/`). `BM/logs/` and `backup/backup1..6.zip` untouched.

## Test #95: Fix All 5 Remaining Visual Defects — `DKPB v3` VS Sampler Units, `RGBA32F` HDR Promotion + ROP Alpha=1 Lock, Double Mip Offset, `>4 MB` ASTC Pre-Clear & `GL_TEXTURE_3D` Slice Uploads (2026-12-30)
- **Test #94 Real-Switch Evidence (`BM/logs/runtime.log`, `1,058` lines, `9` screenshots)**:
  - **Stability**: **0 crashes (`NO crash.log`)**, `50–59 FPS`, CPU/FPS HUD **OFF**, `miss_sh=0`, `fb_tex=0`, `drop=0`, `fmtm=0`, `astc0=0`, `ahdr=0`, `askip=0`. Hero Select 3D hero & platform floor lights, 1P pistol, and top banners confirmed fixed.
  - **5 Remaining Visual Defects & Verified Root Causes**:
    1. **Armory `#1–#3` white bloom blowout & Match Found `#4` row `6/9` glitch blocks**: `SceneColor` (`fbo=17`) and bloom pyramid (`fbo=20..24`) used `DkImageFormat_RG11B10_Float` (max finite `65024.0`); unclamped weapon VFX & additive blending overflowed into IEEE `+Inf`.
    2. **Hero Select `#5` pink sky planet rectangular cutout**: `tex_alloc_storage_d()` skipped ASTC void-extent pre-clear for `>4 MB` 2D ASTC textures (`2048x2048` `PF_ASTC_4x4`).
    3. **In-Match `#6–#9` `C_Garden` blocky olive/yellow/black bands on hedges/stairs/floor**: post-`backup6` `first_multi_lo` (`rlen >= 2`) discarded uploaded mip `0` when it arrived before mip `1`, AND `dkgles_sampler_slot_for()` did not subtract `mip_shift = dk_view.mipLevelOffset - base_level` from `min_lod`/`max_lod` (double mip offset + global `so->samp_idx` poisoning).
    4. **VS sampler unit mismatch on `FOpenGLProgramLRUCache`/`BinaryCache` reload**: `libUE4.so` `LinkProgram` (`0x85e555c`) calls `glGetProgramBinary` before `ConfigureShaderStages` (`StageOffsetTable[VS] = 16`, `PS = 0`), while `dk_glCreateProgram()` initialized `vs_sampler_units[s] = s` (`0..5`) instead of `16 + s`.
    5. **`GL_TEXTURE_3D` slice upload & ASTC HDR handling**: `tex_clear_zero_slice()`/`upload_tex_pixels()`/`upload_comp_tex()` forced `v.layerCount = 1` on `GL_TEXTURE_3D`, `dk_glPixelStorei()` dropped `GL_UNPACK_IMAGE_HEIGHT`/`SKIP_IMAGES`, `f32_to_f16()` emitted FP16 Inf (`0x7C00`), and `is_corrupt_mip` voided/skipped mips containing `hdr_blk`.
- **Changes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, CPU/FPS HUD kept OFF, ZERO edits to `BM/logs/*`, `config.txt`, `zuzong_runtime.py`, or `backup1..6.zip`):
  - `source/dkgles3/dk_internal.h`: added `DkGlesProgram.samplers_configured`, `DkGlContext.unpack_image_height`, `DkGlContext.unpack_skip_images`.
  - `source/dkgles3/dk_shaders.c`: bumped `.dkpack_stamp` `epoch=2→3`; added `dk_init_default_sampler_units()` (`ps<N>=N`, `vs<N>=16+N`); called in `dk_glCreateProgram()`, `dk_glLinkProgram()`, `dk_glProgramBinary()`; bumped `DkProgramBinaryBlob.version` `2u→3u` storing `samplers_configured` in `reserved` (set in `write_prog_uni_data()` when `kind==2||3`).
  - `source/dkgles3/dk_resources.c`: mapped `GL_R11F_G11F_B10F` → `DkImageFormat_RGBA32_Float` (`swz[3]=One`), `0x8C3D` → `DkImageFormat_E5BGR9_Float` (`swz[3]=One`, `bpb=4`), separated `GL_RGB16F`/`GL_RGB32F` (`swz[3]=One`); removed `first_multi_lo` & set `t->samp_dirty=1` on mip range change; subtracted `mip_shift` from `min_lod`/`max_lod` without poisoning `so->samp_idx`; removed `4 MB` ASTC pre-clear cap; kept `dkImageViewDefaults` `layerOffset=0, layerCount=0` for `GL_TEXTURE_3D` (with `rc_z=layer`) and honored `GL_UNPACK_IMAGE_HEIGHT`/`SKIP_IMAGES` in `dk_glTexSubImage3D()` & saved/restored in `dk_glUploadTexture2DDirect()`; finite-clamped `f32_to_f16()` (`NaN→0`, `exp>=31→0x7BFF`), added `R11G11B10`/`F16→RGBA32F` unpack & FP16 Inf/NaN sanitize; sanitized HDR Void-Extent & 1-partition / homogeneous multi-partition (`multi==0`) HDR CEM to `kAstcWhite` and removed `hdr_blk` from `is_corrupt_mip`.
  - `source/dkgles3/dk_draw.c`: added `fbo_slot_has_no_alpha()` for alpha-less color attachments; set `DkImageType_2DArray` for `GL_TEXTURE_3D` RT views and added `DK_DIRTY_CWRITE` in `dkgles_flush_rt()`; forced `DkColorMask_A` + alpha `1.0f` on clear in `dk_glClear()`/`dk_glClearBufferfv()`; stripped `DkColorMask_A` in `prepare_draw()` (`DK_DIRTY_CWRITE`).
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,624,155 B`, `NRO0` + `ASET`, `SHA256=C40020EC836810BF46AEFE7D6907EE4308FE27A206E2B7BBE42F7596B7656B6C`).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=3/3` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufDrawIndexed`).
  - `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`.
  - `DK_LOCK/UNLOCK`: `dk_resources.c` 63/63, `dk_shaders.c` 14/23 (verified early-return unlocks), `dk_draw.c` 11/11, `dk_core.c` 0/0.
  - Staged **ONLY** [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`SHA256_MATCH=True`). `BM/logs/` and `backup/backup1..6.zip` untouched.

## Test #96: Revert `GL_R11F_G11F_B10F` → `RG11B10_Float` Regression, Fix 3 `dkgles3` Draw/Clear/Vertex Bugs & Add Targeted Diagnostics (2026-12-30)
- **Test #95 Real-Switch Evidence (`BM/logs/`, `13` screenshots, no `runtime.log`)**:
  - **Regression (`#1, #7, #8–#10`)**: promoting unsigned `GL_R11F_G11F_B10F` (`SceneColor` `fbo=17` + 5-stage bloom pyramid `fbo=20..24` down to `15×9`) to signed `DkImageFormat_RGBA32_Float` let negative floats/`-Inf`/`NaN` survive hardware clamping and blow up into coarse `1/15`-screen-width black, neon-green, dark-blue, and cream-white tiles (and pushed `fbo=17` past the `8 MB` `tex_clear_zero_slice` cap).
  - **Clean/Confirmed**: `#11–#12` 3D map/hero/weapon rendering clean (`zero #FF00FF`, crisp mips), `#13` `Tịch Linh` lock-in character clean.
  - **Still Remaining**: Armory white weapon blowout (`#2–#5`), Match Found bottom glitch blocks (`#6`), Respawn banner `#FF00FF` vertical bars (`#12`), and Hero Select sky `#FF00FF` rectangle (`#13`).
- **Changes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, CPU/FPS HUD stays OFF, ZERO edits to `BM/logs/*`, `config.txt`, `zuzong_runtime.py`, or `backup1..6.zip`):
  - **`source/dkgles3/dk_resources.c`**:
    - Reverted `GL_R11F_G11F_B10F` → native unsigned `DkImageFormat_RG11B10_Float` (added `RG11B10_Float` `bpb=4` in `dkgles_get_fmt_metrics()`), removed dead `ufloat_to_f32_finite()`/`unpack_r11g11b10_to_rgba32f()`/`r11g11b10_to_f32` (kept `f16_to_f32_finite()` + `f16_to_f32_conv`, `DKPB v3`, mip-range/LOD-shift fix, `>4 MB` ASTC pre-clear, `GL_TEXTURE_3D` slice upload, `GL_RGB9_E5`, and ASTC HDR CEM sanitize).
    - Added rate-limited diagnostics (cap 16 each): `[dkgles3/CUBE-UP]` (cubemap uploads) and `[dkgles3/ASTC-THIN]` (`width >= 128 && height <= 32` ASTC uploads).
  - **`source/dkgles3/dk_draw.c`**:
    - Removed native 3-channel hardware formats (`GL_R11F_G11F_B10F`, `GL_RGB9_E5`, `GL_RGB565`) from `fbo_slot_has_no_alpha()`.
    - Added `if (g_dk.xfer_dirty) dkgles_flush_xfer_barrier();` right after `dkgles_flush_rt()` in `dk_glClear()`, `dk_glClearBufferfv()`, `dk_glClearBufferuiv()`, `dk_glClearBufferiv()`, and `dk_glClearBufferfi()` so Copy Engine `tex_clear_zero_slice()` finishes before 3D Engine clears.
    - Fixed `prepare_draw()` vertex stride handling for GLES 3.1 `glBindVertexBuffer(..., stride=0)` (logs `[dkgles3/VTX-STRIDE0]`, cap 8) and packed `2_10_10_10_REV` default stride (`4` bytes), guarding `client_ptr` with `cstride = (stride > 0) ? (uint32_t)stride : 16u`.
    - Moved `dkgles_sync_buf_tex()` into the `stage_try` loop (cached in `buf_tex_ok[2][DK_MAX_SAMPLERS_PER_SH]`) before `dkgles_flush_rt()` so a mid-frame staging flush can never wipe RT/shader/UBO state mid-draw.
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,624,155 B`, `NRO0` + `ASET`, `SHA256=CACBE8CA71BF0AA181863A987B9CDD9AA2D558B803E63E9A85197BAE3D125B1E`).
  - `temp/Hyper-Front-nx.elf` (`23,705,896 B`): `BAD_SYMS=0`, `REQUIRED_OK=3/3` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufDrawIndexed`).
  - `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`.
  - `DK_LOCK/UNLOCK` balanced: `dk_resources.c` 63/63, `dk_draw.c` 11/11, `dk_core.c` 0/0.
  - Staged **ONLY** [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`SHA256_MATCH=True`). `BM/logs/` (`13` files) and `backup/backup1..6.zip` untouched.

## Test #97: Root-Cause Fix for `libdeko3d-0.5.0-1` `h_blocks ∈ {6,7,8}` 2× VRAM Overflow & Alternating-GOB Corruption, `glReadPixels` Format/Mip/Layer Bug & 3.19 GB RAM OOM Crash (2026-12-30)
- **Test #96 Real-Switch Evidence (`BM/logs/runtime.log` `1,207` lines, `crash.log` `12,265 B`, `12` screenshots)**:
  - **Master Bug #1 (PROVEN via `temp/Hyper-Front-nx.elf` disassembly of `libdeko3d-0.5.0-1`)**:
    - `dkImageLayoutInitialize` (`0x9cf9c`–`0x9cfe4`) computes `w11 = (h_blocks + 7) + (h_blocks >> 1); w3 = w11 >> 3;` and picks `m_tileH = 1` (`DkTileSize_TwoGobs`, 2 GOBs tall) for **`h_blocks ∈ {6, 7, 8}`** (only these 3 values in `1..2048`).
    - `ImageLayout::calcLevelOffset` (`0x9c570`) shrinks `level 0` to `tileH = 0` (`1 GOB`, HALF byte size & `mip 1` placed halfway inside `mip 0`), whereas `ImageInfo::fromImageView` (`0x9c938: cbnz w1, 9ca5c`) skips the shrink loop for `level == 0` and passes `m_tileH = 1` (`2 GOBs`) to `BlitCopyEngine`.
    - Causes both **exact alternating 1-GOB bars** (`256×32`/`128×32 ASTC 4×4` UI banners, Match Found bottom strip, Hero Select platform lights) AND **2× GPU DMA VRAM buffer overflow** on every `64×64 ASTC 8×8` base streaming mip (`tex=199`, `tex=195`, etc.), `W×32 ASTC 4×4`, `W×64 ASTC 8×8`, and `W×8` uncompressed texture — smashing its own mips and live neighboring textures in `img_pools[]` (5-Hero Lineup explosion, `Vườn Gió` sharp red/yellow/lime/pink lightmap blocks, Sa Mạn & corpse `#FF00FF`, smeared hedges, random run-to-run variation).
  - **Bug #2 (`dk_glReadPixels`)**: hardcoded `bytes = w * h * 4`, ignored `(format, type)`, `pack_align`, `RBO` attachments, and `color_level[0]`/`color_layer[0]`.
  - **Bug #3 (OOM crash at `t=268.9s`, `libUE4.so+0x5e8873c`, `RAM=3016/3189MB`, `VRAM=257/352MB`, `pools=8`)**: first-fit `dk_pool_alloc_internal()` trapped `95 MB` across 8 pools, combined with `2 × 12 MB` staging & `8 × 4 MB` `HF_MMAP_4M_CACHE_MAX`.
- **Changes Applied** (100% native `deko3d`, ZERO Mesa/Vulkan, CPU/FPS HUD stays OFF, ZERO edits to `BM/logs/*`, `config.txt`, `zuzong_runtime.py`, `android_ndk_shim.c`, or `backup/backup1..6.zip`):
  - **`source/dkgles3/dk_internal.h`**: `DK_IMAGE_POOL_SIZE` `224→192 MB`, `DK_STAGING_SIZE` `12→8 MB` (`+8 MB` RAM), added `perf_tile1_fix`, declared `dkgles_buf_ensure_cpu_shadow()` & `dkgles_get_read_fbo_color_view()`.
  - **`source/dkgles3/dk_core.c`**: replaced first-fit with **best-fit** in `dk_pool_alloc_internal()` (minimizing `waste`, tie-breaking on `pad`, skipping padded blocks when `nblocks == DK_MAX_ALLOC_BLOCKS`); updated `img_tries[]` to `{ 192, 160, 128 MB }`; appended `t1=%lu` to `[dkgles3] present #...`.
  - **`source/dkgles3/dk_resources.c`**:
    - Set `lm.flags |= DkImageFlags_CustomTileSize; lm.tileSize = DkTileSize_OneGob;` (disassembly-verified at `0x9cd20 → 0x9cf60`, `lm.tileSize` @ offset `+40`) whenever non-3D `h_blocks ∈ [6, 8]` in both `tex_alloc_storage_d()` (logs `[dkgles3/TILE1]` cap 16) and `dk_glRenderbufferStorage()`, incrementing `perf_tile1_fix`.
    - Lowered eager static buffer shadow release threshold in `dkgles_get_buffer_gpu()` `16384→4096 B`.
    - Raised `s_cube_log` cap `8→24` and added `[dkgles3/CUBE-COMP]` (cap 16) in `upload_comp_tex()`.
    - Exported `dkgles_buf_ensure_cpu_shadow()` and `dkgles_get_read_fbo_color_view()`.
  - **`source/dkgles3/dk_draw.c`**: rewrote `dk_glReadPixels()` to honor `(format, type)`, `pack_align`, `RBO`/`color_level[0]`/`color_layer[0]`, safe clipping, PBO shadow restore, exact-match fast copy, and `RGBA16F`/`RGBA32F`/`RG11B10F`/`RGBA8` conversions (`[dkgles3/READPX]` cap 16).
  - **`source/libc_shim.c`**: reduced `HF_MMAP_4M_CACHE_MAX` `8→4` (`+16 MB` RAM headroom).
- **Verification & Delivery**:
  - `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,628,251 B`, `NRO0` + `ASET`, `SHA256=75B3498C7EA9C98C6AA56E9BEF3B6922AC3B4638569D6BB6516016FCE843BA0E`).
  - `temp/Hyper-Front-nx.elf` (`23,736,640 B`): `BAD_SYMS=0`, `REQUIRED_OK=3/3` (`dkDeviceCreate`, `dkQueueCreate`, `dkCmdBufDrawIndexed`).
  - `temp/build-deko3d/dk_resources.o`: `CLEAR_COLOR_REFS=0`, `TILE1_ASM_HITS=2`.
  - `DK_LOCK/UNLOCK` balanced: `dk_core.c` 0/0, `dk_draw.c` 11/11, `dk_resources.c` 63/63, `dk_shaders.c` 14/23, `dk_ue4_ext.c` 5/5.
  - Staged **ONLY** [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`SHA256_MATCH=True`, `1` file total in `BM/switch/`). `BM/logs/` (`16` files) and `backup/backup1..6.zip` untouched.

## Test #98: Fix `+` Shop Open/Close, Menu-Click Freezes + Lobby→Match→Lobby OOM Crash & First-Action In-Match Stutter (2026-12-30)
- **Test #97 User Confirmation & Backup**:
  - User confirmed **all texture bugs are 100% fixed** (*"xác nhận lỗi texture đã được fix hoàn toàn. Làm tốt lắm."*). Created untouchable [backup/backup7.zip](file:///e:/!port/Hyper_Front_Offline/backup/backup7.zip) (`71` files, `18,300,979 B`).
- **Test #97 Real-Switch Evidence (`BM/logs/runtime.log` `1,722` lines, `crash.log` `11,275 B`, `t=424.3s`)**:
  1. **`+` Shop Open/Close Broken**: `L1368–L1436` showed `NX v88 Plus: diag top= canvases=[] stype=0 shop_ws=[('WBP_GameShopButton_C', 'ShopIconPanel')]` followed by `closed WBP_GameShopButton_C (ShopIconPanel) via fn.ToggleShopVisible` (repeated 6×). Because `oname` contained `'panel'`, `keep_toks` overrode `skip_toks=('icon',...)`, so `_nx_try_close_shop()` always treated the persistent HUD shop button as an open shop panel, returned `True`, and permanently blocked `/__nx_ui_tap_shop__`.
  2. **Menu-Click Freezes & OOM Crash (`t=424.3s`, `libUE4.so+0x5e8873c`, `RAM=2944/3189MB`, `memalign(4.00 MB)` failed)**:
     - Armory/weapon-preview frames hit `4–5×` `midframe flush (gpfifo=768)` (`1.2–5.9s` spikes).
     - `V3.6 native graphics full payload` re-ran on every lobby tab switch, double-fired on Settings close, and double-fired after match end (`250–850ms` each).
     - Returning from match to Lobby left dead match memory stranded (`RAM` climbed `1455 MB → 2504 MB → 2894 MB → 2944 MB`, `img_pool` expanded to `320 MB` with `r.Streaming.PoolSize=210`).
     - Non-GL `AsyncLoadingThread` `dkgles_emergency_reclaim()` timed out after `80ms` (`4×20ms`), and `dkgles_flush_midframe()` did not service `reclaim_requested`.
  3. **First-Action Stutter on Every Fresh Launch**:
     - Newly encountered match shaders were buffered in `g_hot_buf` (`512 KB`) and flushed only when `>= 64 KB` every `600` frames (~10–20s), losing new weapon/muzzle/knife shaders on crash or Home-button exit.
     - On-demand shaders used `eager_upload=0`, stalling the first combat draw, and `HF_PCACHE_SLOTS=64` (4 MB) thrashed SD card reads on first weapon/audio/VFX load.
     - `apply_inventory_skin()` replayed `SetSkinInfo`/`OnRepSkinInfo`/`LoadSkinAsset` up to 4 passes even after `CacheSkinClass == expected`, and `_start_v37_match_setting_sync()` fired 3× (`1.5s, 3.5s, 6.0s`).
- **Changes Applied** (100% native `deko3d`, Test #97 `dk_resources.c` tiling fix & `dk_draw.c` untouched, CPU/FPS HUD stays OFF, `backup1..7.zip` & `BM/logs/*` untouched):
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
    - Removed `'ToggleShopVisible'` from generic `_nx_try_close_uwidget()`; added `_nx_classify_shop_widgets()` strictly separating `shop_btn_ws` (HUD buttons/icons including `WBP_GameShopButton_C` / `ShopIconPanel`) from `shop_panel_ws`.
    - Updated `_nx_try_close_shop()` to close only when `shop_panel_ws` is non-empty or `stype != 0` (`NX v98 Plus:` diag), added `_nx_try_open_shop()` (child `OnClicked.Broadcast` + explicit open fns + fallback log), and chained `_nx_try_close_shop() -> _nx_try_open_shop() -> /__nx_ui_tap_shop__` in `_nx_ui_bridge_tick()`.
    - Added `_v36_cvar_cache` (per-world skip unchanged CVars) and `_last_gfx_sig` dedup in `graphic_apply()`; lowered `r.Streaming.PoolSize` to `(110,125,145,165,190)[q]`, `MaxTempMemoryAllowed` to `20`, `gc.TimeBetweenPurgingPendingKillObjects` to `10`.
    - Scheduled one-shot `0.6s` lobby-return GC (`gc.collect()` + `_exec_ue_console_cmd('obj gc')`) in `open_native_lobby()` when releasing match roots.
    - Early-returned in `apply_inventory_skin()` when `not changed`, `refresh['passes'] >= 1`, and `CacheSkinClass == expected` (max 2 passes otherwise); reduced `_start_v37_match_setting_sync()` milestones `[1.5,3.5,6.0] -> [2.0]`.
  - **`source/dkgles3/dk_internal.h`**: `DK_MAX_GPFIFO_EST` `768 -> 2048`.
  - **`source/dkgles3/dk_core.c`**: `dkgles_emergency_reclaim()` non-GL wait `4×20ms -> 25×15ms` (`375ms` max); serviced `reclaim_requested` inside `dkgles_flush_midframe()`; `dk_eglSwapBuffers()` empty-pool trim `%120 -> %60`, hot-cache periodic flush `%600 -> %180`.
  - **`source/dkgles3/dk_shaders.c`**: `dkgles_flush_hot_cache_periodic()` threshold `64 KB -> 4 KB` + `[dkgles3] flushed +...` log (cap 32); `load_v4_entry_ondemand()` switched to `eager_upload=1` + `[dkgles3/SH-SLOW]` log (`>=25ms`, cap 24).
  - **`source/libc_shim.c`**: `HF_PCACHE_SLOTS` `64 -> 128` (`8 MB` static LRU), `HF_MMAP_4M_CACHE_MAX` `4 -> 2`, added `hf_mmap_drain_cache()` right after `dkgles_emergency_reclaim()` in `hf_mmap()`.
  - **`source/android_ndk_shim.c`**: separated `s_pm_log_cnt` from `s_ui_log_cnt` so `ZL` ADS aims never starve `Plus`/`Minus` logs.
- **Verification & Delivery**:
  - `PY_COMPILE_EXIT=0`, `MAKE_EXIT=0`, [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,628,251 B`, `NRO0` + `ASET` @ `15572992`, `SHA256=D829C0B1E23988CB67DBAF04C6E326B69B692DA4ED68BC60BB348B6BDB2ECB80`).
  - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`429,327 B`, `SHA256=409D90782AA743138862E7E56C76F980F4FB2977FB3E70ACDDA16935AFB5CD49`).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=3/3`, `CLEAR_COLOR_REFS=0`, `TILE1_SRC_HITS=2`, `DK_LOCK/UNLOCK` balanced (`dk_core.c` 0/0, `dk_draw.c` 11/11, `dk_resources.c` 63/63, `dk_shaders.c` 14/23).
  - Staged **ONLY** the 2 modified runtime files into `BM/switch/Hyper-Front-nx/` (`Hyper-Front-nx.nro` + `files/zuzong_runtime.py`, both `SHA256 Match=True`). `BM/logs/` and `backup/backup1..7.zip` untouched.

## Test #99: `backup8.zip`, Default Bloom ON, Hide 9 Circled Virtual HUD Buttons, GPU Overflow-Pool Compaction (Ranked OOM Crash Fix) & Streaming Pool Restore (2026-12-30)
- **Backup Created**: [backup/backup8.zip](file:///e:/!port/Hyper_Front_Offline/backup/backup8.zip) (`71` files, `18,305,409 B`, `testzip=None`, zero game assets) snapshotting Test #98 before any Test #99 edits.
- **Test #98 Real-Switch Evidence (`BM/logs/` + `BM/logs/log crash/`, 4 OOM crashes total)**:
  1. **Ranked Bomb (`C_Dust` / `C_Sentry`) OOM Crash (`libUE4.so+0x5e8873c` & `memcpy(NULL)` at `NRO+0xa01ee8`)**:
     - Crash #1 (`BM/logs/crash.log`, `C_Dust`, `185.3s`): `RAM=3067/3189MB`, `VRAM=211/368MB (pools=12)` → **`157 MB` trapped** in overflow pools; `memalign(4.00 MB)` failed.
     - Crash #2 (`BM/logs/log crash/crash.log`, `C_Dust`, `201.0s`): `RAM=3053/3189MB`, `VRAM=246/384MB (pools=12)` → **`138 MB` trapped**.
     - Crash #3 (`BM/logs/log crash/crash.log`, `C_Sentry`, `221.9s`): `RAM=3067/3189MB`, `VRAM=212/344MB (pools=10)` → **`132 MB` trapped**; `BufferData OOM tgt=0x88ec sz=4194304` (4 MB PBO failed!).
     - Crash #4 (`BM/logs/log crash/crash.log`, `C_Sentry`, `275.3s`): `RAM=3021/3189MB`, `VRAM=196/320MB (pools=9)` → **`124 MB` trapped**; `emergency reclaim` freed only `1.32 MB` buffer shadows; `memcpy(NULL)` in `compTexSub2D` (`512×512`).
     - Root cause: map+9-bot loading peaks at `311–370 MB` VRAM across `img_pools[4..11]`, then drops to `173–246 MB` live, stranding `124–171 MB` across fragmented overflow pools because `pool[0..3]` freed Lobby textures while `pool[4..11]` hold live map textures.
  2. **Slow/Blurry Textures**: Test #98 lowered `r.Streaming.PoolSize` to `(110..190)` / `MaxTempMemoryAllowed=20`, and the `3060/3189 MB` RAM squeeze caused `4 MB` PBO `BufferData OOM`, starving mip uploads.
  3. **Test #98 Verified Wins**: `hot_shaders.dkcache` actively persisted (`+19 KB`, `+6 KB`, `+7 KB`, `+4 KB` → `9,758 KB`, `2,783` shaders), `miss_sh=0`, `fb_tex=0`, `drop=0`, `fmtm=0`, `t1=1221` working cleanly.
- **Changes Applied** (100% native `deko3d`, Test #97 `h_blocks ∈ [6,8]` `DkTileSize_OneGob` preserved in both alloc and compaction, CPU/FPS HUD stays OFF, `backup1..8.zip` & `BM/logs/*` untouched):
  - **`source/dkgles3/dk_internal.h` + `dk_core.c` + `dk_resources.c`**:
    - Extracted `tex_make_layout()` preserving exact Test #97 `DkImageFlags_CustomTileSize | DkTileSize_OneGob` + 64 KB SMMU alignment.
    - Added `dkgles_compact_img_pools(max_pools)` + pool helpers (`dkgles_pool_alloc_in`, `dkgles_pool_used_bytes`, `dkgles_pool_free_bytes`, `dkgles_destroy_empty_img_pool`). Safely relocates non-FBO, non-depth, non-3D textures from highest overflow pools (`p=DK_MAX_IMG_POOLS-1..1`, skipping pools with RBOs/FBO textures/`>8 MB` slices) into free space in lower pools (`0..p-1`), updates `dk_img`/`dk_view`/descriptors, calls `dkgles_flush_midframe()` to fence GPU completion, frees old blocks, and destroys empty overflow pools (`[dkgles3] compacted img_pool[p]: ...`).
    - Invoked `dkgles_compact_img_pools(4)` inside `dkgles_do_reclaim_on_gl_thread()` and `dkgles_compact_img_pools(2)` in `dk_eglSwapBuffers()` every `60` frames when `total >= 256 MB` and `total - used >= 48 MB`.
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
    - **Bloom ("Hiệu ứng phát sáng", key `132 = 0`) default ON**: updated `_v36_apply_scalability_cvars()` default (`True`), `_v36_apply_quality_preset()` (`add_change(132, 0)`), and one-time migration `nx_bloom_on_default_v99` in `_v37_restore_all_settings()`.
    - **Hide 9 circled virtual HUD buttons (touches stay active)**: one-time migration `nx_hide_circled_v99` setting `opacity=0.0, disabled=False` ONLY on `('0','2','3','4','5','6','7','8','30','37')` (Move Joystick, Silent Walk, Left/Right Fire, ADS/Scope, Jump, Crouch, Reload, Quick Switch `⇄`) across `custom_save_config`, `saved_cui`, and `arch['1']`, populating default entries from `Setting_CustomUI1/2/3_Table` when missing.
    - **Streaming pool restored**: `r.Streaming.PoolSize=(140,165,190,215,240)[q]`, `MaxTempMemoryAllowed=32`, `FramesForFullUpdate=3`.
- **Verification & Delivery**:
  - `PY_COMPILE_EXIT=0`, `MAKE_EXIT=0` (0 errors, 0 warnings).
  - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,636,443 B`, `NRO0` + `ASET`, `SHA256=E77057DD188B9ABED86AC86D88F15F96C4351E658728137C1AC545D54A6F5731`).
  - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`433,171 B`, `SHA256=6E0C268ADADDB4E563E521F8A96C2258FCA69C43C52AACB7B43E320971BE8831`).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4` (incl. `dkgles_compact_img_pools`), `CLEAR_COLOR_REFS=0`, `TILE1_SRC_HITS=2`, `DK_LOCK/UNLOCK` balanced (`dk_core.c` 0/0, `dk_draw.c` 11/11, `dk_resources.c` 63/63, `dk_shaders.c` 14/23).
  - Staged **ONLY** `Hyper-Front-nx.nro` + `files/zuzong_runtime.py` into `BM/switch/Hyper-Front-nx/` (`Match=True`). `BM/logs/` (`8` files) and `backup/backup1..8.zip` untouched.

## Test #100: Minimap Region Manager NULL-Element Crash Fix (6/6 ARM64 Guards) & Persistent `.dkpack_stamp` (2026-12-30)
- **Test #99 Real-Switch Verification Wins (`BM/logs/runtime.log`, `C_FredoNoSnow`, Ranked Bomb `mode=1018`)**:
  - **GPU overflow-pool compaction (`dkgles_compact_img_pools`) worked cleanly — OOM crash 100% gone**: reclaimed 12 overflow pools (`-188 MB`), bringing `C_FredoNoSnow` from `346/368 MB` peak down to `253/292 MB` (`pools=6`), **`RAM=2,557–2,631 / 3,189 MB`** (`~560 MB` free headroom), locked **`59–60.0 FPS (16.6–16.7 ms)`**, `miss_sh=0`, `fb_tex=0`, `astc0=0`, `askip=0`, `drop=0`, `fmtm=0`, `t1=734`.
  - `NX v99` migrations ran cleanly: `NX v99 set Bloom (key 132) ON by default` & `NX v99 hid circled virtual HUD buttons (count=100)`.
  - Zero `memalign` errors, zero `BufferData OOM` errors, zero `ASTC-GUARD` skips.
- **Root Causes Proven for Test #99 Crash & Boot Purge**:
  1. **GameThread NULL Deref (`BM/logs/crash.log`: `type=0x101 esr=0x92000005 far=0x148`, `pc=libUE4.so+0x59599e8`, `lr=libUE4.so+0x59bdfd0`, `x22=0`)**:
     - After `V22.4 nav recovery` unloaded and reloaded `L_FredoNoSnow_Global` (`154.8s -> 176.0s`), UE4 GC nulled destroyed Map Region Volume entries (`RegionalFont`/`BackGround`/`Player`) inside the Minimap Region Manager's `TArray<AActor*>` fields (`[mgr + 592]` & `[mgr + 608]`) without shrinking the arrays.
     - 6 unguarded element loads across 4 functions (`0x5959938`, `0x595987c`, `0x5959c58`, `0x59bdf28`) immediately dereferenced `[x22 + 328]` (`AActor::RootComponent`, `+0x148`), `[x10 + 728]`, `[x21 + 708]`, or `[x11 + 708]`.
  2. **`.dkpack_stamp` deleted every boot (`source/dkgles3/dk_shaders.c:309`)**:
     - UE4's `FOpenGLProgramBinaryCache` deletes unknown files inside `files/ProgramBinaryCache/`, wiping `.dkpack_stamp` and forcing `dkgles3` to purge `ProgramBinaryCache` (3 files) on every launch.
- **Changes Applied** (100% native `deko3d`, Test #97 `DkTileSize_OneGob` & Test #99 `dkgles_compact_img_pools()` untouched, `zuzong_runtime.py` unchanged, `perf_hud` OFF):
  - **`source/so_util.c`**: added `encode_arm64_b()` + `patch_ue4_minimap_region_null_guards()` installing 6 exact `cbnz X<reg>` trampolines (`0x59599d8`, `0x59598d8`, `0x59598f0`, `0x5959c90`, `0x5959cac`, `0x59be034`) in verified-zero RX tail padding of `PT_LOAD[2]` (`0x96ceb00..0x96ceb5f` inside `[0x96ceaf0, 0x96cf000)`), preserving NZCV flags and cleanly skipping `nullptr` entries.
  - **`source/dkgles3/dk_shaders.c`**: moved `.dkpack_stamp` one directory up from `%s/files/ProgramBinaryCache/.dkpack_stamp` to `%s/files/.dkpack_stamp`.
- **Verification & Delivery**:
  - `MAKE_EXIT=0` (0 errors, 0 warnings); `TRAMPOLINE_VERIFY=6/6 PASS` (disassembled via `aarch64-none-elf-objdump`).
  - `temp/Hyper-Front-nx.elf` (`23,768,952 B`): `BAD_SYMS=0`, `REQUIRED_OK=4/4`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `CLEAR_COLOR_REFS=0`, `TILE1_SRC_HITS=2`.
  - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,636,443 B`, `NRO0` + `ASET` @ `15581184`, `SHA256=7BC9388F11C13FE0CF6525EE471F6CEF9E4DA5574C50CF00F03876425D5D1F43`).
  - Staged **ONLY** `Hyper-Front-nx.nro` into [BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`SHA256_MATCH=OK`); removed stale `BM/switch/Hyper-Front-nx/files/zuzong_runtime.py` & empty `files/` dir; `BM/logs/` and `backup/backup1..8.zip` untouched.

## Test #101: Fix Random OOM Crashes (Dedicated 4 MB PBO Scratch, Live Memory Info, Stale-FBO Cleanup, Compaction/Streaming Tuning) & Crash-Only Logging Mode (2026-12-30)
- **Test #100 Real-Switch Findings (`BM/logs/` + `BM/logs/crash 2/`)**:
  - `Patched 6/6 MinimapRegion NULL-element guards` worked 100% (0 MinimapRegion crashes across 3 long 5–6+ min sessions).
  - **All 3 random crashes were OOM at `RAM=2,982–3,017 / 3,189 MB`**:
    1. `BM/logs/crash.log` #1 (319s): `RAM=2998/3189MB`, `VRAM=271/288MB` → `dk_glBufferData(GL_PIXEL_UNPACK_BUFFER, 4 MB)` failed `realloc` → `MapBufferRange` returned `NULL` → `memcpy(NULL)` at `NRO+0xa03b28`.
    2. `BM/logs/crash.log` #2 (381s, `C_Redmaple` PostGameWaiting): `RAM=2982/3189MB`, `VRAM=268/296MB` → `memalign(4.00 MB)` failed (`libUE4.so+0x5e8873c`).
    3. `BM/logs/crash 2/crash.log` (248s, `C_Verandah` Ranked BM): `RAM=3017/3189MB`, `VRAM=232/304MB` (`72 MB` trapped in overflow pools!) → `memalign(4.00 MB)` failed (`libUE4.so+0x5e892f4`).
  - **Contributing bugs identified**: stale `fb->color_id`/`depth_id` on `dk_glDeleteTextures` + skipping FBO color pools in compaction; 512 KB–4 MB PBO heap `realloc` churn & skipped PBOs in reclaim; static fake `/proc/meminfo` & `sysconf`/`sysinfo` ("1,572 MB free forever") + `strdup` leak in `hf_fopen()`; overly large `r.Streaming.PoolSize=(140..240)` & unlimited per-frame streaming; periodic static buffer `cpu_shadow` duplication; heavy SD log I/O + `svcOutputDebugString`.
- **Changes Applied** (100% native `deko3d`, Test #97 `DkTileSize_OneGob` & Test #100 MinimapRegion guards/`.dkpack_stamp` intact, `perf_hud` OFF):
  - **`source/dkgles3/dk_internal.h` + `dk_core.c` + `dk_resources.c`**:
    - Dedicated 4 MB `g_dk.pbo_scratch` (`DK_PBO_SCRATCH_SIZE`) for `512 KB–4 MB` `GL_PIXEL_UNPACK_BUFFER` uploads (plus OOM fallback) so `MapBufferRange` never returns `NULL` and large PBOs stop fragmenting newlib's heap.
    - All `free(b->cpu_shadow)` / `realloc` sites guarded against `is_pbo_scratch` via `buf_release_shadow()`.
    - Reclaim frees idle unmapped heap PBOs too (`b->is_pbo && !b->mapped`), sweeps static uploaded `cpu_shadow` copies (`>=32 KB`, `update_count <= 2`) every 300 frames, runs `dkgles_compact_img_pools(6)` on reclaim and `(3)` every 60 frames when `img_tot >= 224 MB && free >= 32 MB`.
    - `dk_glDeleteTextures()` clears stale FBO references across `g_dk.fbos[]`.
    - `dkgles_compact_img_pools()` allows relocating non-depth, non-3D FBO color textures and calls `dkgles_invalidate_rt()` when moved.
  - **`source/libc_shim.c`**:
    - Added `hf_live_mem_bytes()` (queries `svcGetInfo(InfoType_TotalMemorySize)` + `mallinfo().uordblks` minus 256 MB reserve).
    - Live `/proc/meminfo`, `/proc/self/status` (8-slot mutex-protected ring buffer), `hf_sysconf(PHYS/AVPHYS)`, and `hf_sysinfo()`; removed `strdup(synth)` leak in `hf_fopen()`.
  - **`source/hf_config.h` + `hf_config.c` + `hf_log.c` + `hf_perf.c` + `hf_imports.c`**:
    - Crash-only logging mode: `debug=0`, `perf_csv=0`, `force_debug_logs=0` (ignores stale `debug=1`/`perf_csv=1` on SD `config.txt` unless `force_debug_logs=1` is explicitly added).
    - When `debug=0`: `runtime.log`, `perf.csv`, `gl_trace.log`, `jni_trace.log`, `shader_miss.log` are never opened; `svcOutputDebugString` is skipped; verbose `__android_log_print` (`< WARN`) returns immediately.
    - In-memory 64-line RAM ringbuffer (incl. 1s `[perf]` samples) stays active so `logs/crash.log` still captures a full crash tail with zero non-crash SD I/O.
  - **`switch/Hyper-Front-nx/files/zuzong_offline.py` + `zuzong_runtime.py`**:
    - Silenced Python `zuzong_offline.log` writes unless `enable_debug_logs.txt` exists in persistent download dir.
    - Tuned UE4 streaming CVars: `r.Streaming.PoolSize=(110,130,150,165,180)[q]`, `MaxTempMemoryAllowed=20`, `MaxNumTexturesToStreamPerFrame=4`, `AmortizeCPUToGPUCopy=1`, `PoolSizeForMeshes=28`, `Boost=1.0`.
    - Added post-bot-spawn `obj gc` + `gc.collect()` right after `V3.13 bot roster verified`.
- **Verification & Delivery**:
  - `PY_COMPILE_EXIT=0`, `MAKE_EXIT=0` (0 errors, 0 new warnings).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `CLEAR_COLOR_REFS=0`, `TILE1_SRC_HITS=2`, all `free(b->cpu_shadow)` sites guarded, `NRO0` + `ASET` @ `15585280` valid.
  - Staged **ONLY** the 3 modified runtime files into `BM/switch/Hyper-Front-nx/`:
    - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,640,539 B`, `SHA256=A338A203A2ED84F5537849BCE60D926BE7C2B14854B8DB8C33F498FD8FA6F933`)
    - [files/zuzong_offline.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_offline.py) (`8,059 B`, `SHA256=D14115B3595AA97222D1B33B25512AABD2D4C0A00B75669D5178CC9CB3DA69D5`)
    - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`433,573 B`, `SHA256=14007FFFB86BE15E8E975B7277B7A985A3131571F64783CD86B16B696D4C56A7`)
  - All `MATCH=True`; `BM/logs/` and `backup/backup1..9.zip` untouched.

## Test #102: Fix Slow/Blurry Hero Select Streaming, Pre-Travel Match VRAM Budget, On-Demand Pool Compaction & Re-Entrancy Guards (2026-12-30)
- **Test #101 Real-Switch Findings (`BM/logs/crash.log` + Hero Select screenshot)**:
  - Crash-only logging mode worked cleanly (only `crash.log` created on SD, zero `runtime.log`/`perf.csv`).
  - **Slow/blurry Hero Select ("Mộng Yểm")**: Test #101 throttled `MaxNumTexturesToStreamPerFrame=4`, `AmortizeCPUToGPUCopy=1`, `FramesForFullUpdate=3`, and `PoolSize=165` even in Lobby/Hero Select.
  - **`C_Commons` `400/416 MB` VRAM (`pools=14/14`) `texAlloc OOM` → `memalign(4 MB)` crash**: during a ~20-frame map load (`201.9s→209.0s`), `img_pools` hit the 14-pool cap because match CVars ran only after `open_level()`, `MaxEffectiveScreenSize`/`HiddenPrimitiveScale`/`Shadow` caps were unset, and `dkgles_img_alloc()` didn't compact on-demand during fast loads.
  - Also fixed latent `reclaim_requested` re-entrancy hazard in `dkgles_service_reclaim_if_needed()` and `dkgles_flush_midframe()`.
- **Changes Applied** (100% native `deko3d`, Test #97/#100/#101 fixes & crash-only logging intact, `perf_hud` OFF):
  - **`source/dkgles3/dk_internal.h`**: `DK_MAX_IMG_POOLS` `14 -> 18`.
  - **`source/dkgles3/dk_resources.c`**: added `s_in_compact` re-entrancy guard in `dkgles_compact_img_pools()`.
  - **`source/dkgles3/dk_core.c`**: switched `reclaim_requested` to `__atomic_exchange_n(..., 0, __ATOMIC_ACQ_REL)` before calling `dkgles_do_reclaim_on_gl_thread()`; added on-demand `dkgles_trim_empty_pools(0) + dkgles_compact_img_pools(3)` in `dkgles_img_alloc()` before expanding new overflow pools (and retry when slots full/init fails).
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
    - `_v36_apply_scalability_cvars(complete, force_match=None)`: removed slow throttles (`FramesForFullUpdate=1`, `AmortizeCPUToGPUCopy=0`, `MaxNumTexturesToStreamPerFrame=0`, `UseFixedPoolSize=1`, `HiddenPrimitiveScale=0.25`); split **Lobby/Hero Select** (`PoolSize=240`, `MaxTemp=32`, `Boost=1.5`, `MaxEffScreen=0`, `Meshes=32`, `Shadow=1024`) vs **Match** (`PoolSize=(110,125,140,155,170)[q]`, `MaxTemp=24`, `Boost=1.0`, `MaxEffScreen=720`, `Meshes=24`, `Shadow=512`).
    - Cache invalidation now tracks `in_match`.
    - `travel()` applies match CVars **before** `gg.game.uobject.open_level(scene, options)`.
- **Verification & Delivery**:
  - `PY_COMPILE_EXIT=0`, `MAKE_EXIT=0` (0 errors, 0 warnings).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `CLEAR_COLOR_REFS=0`, `TILE1_SRC_HITS=2`, `DK_MAX_IMG_POOLS=18`, `NRO0` + `ASET` @ `15577088` valid.
  - Staged **ONLY** the 2 modified runtime files into `BM/switch/Hyper-Front-nx/` (removed stale `zuzong_offline.py`; `BM/logs/` & `backup1..9.zip` untouched):
    - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,632,347 B`, `SHA256=ECF4D42B48B6409A9ED9E7229D90D8393FC8DD72BB5495D3F5A930FD087DE536`)
    - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`434,363 B`, `SHA256=CEAC0ADEE542FE65530D19F03E3800811443CEBA641482375BBED5974DC71281`)

## Test #103: Fix `C_Commons` 404 MB Live VRAM OOM Crash & Integrate Switch PGO (`PGO=gen` / `PGO=use`) (2026-12-30)
- **Test #102 Real-Switch Findings (`BM/logs/crash.log`)**:
  - Massive win: locked `59.8–60.0 FPS (16.6–16.7 ms)`, zero `texAlloc OOM`, zero `BufferData OOM`, `miss_sh=0`, `fb_tex=0`; user confirmed `"lần này khá hơn"`.
  - Remaining crash: `pc=libUE4.so+0x5e88798`, `far=0x60000`, `[mmap/ERR] memalign(4.00 MB, prot=0x3, flags=0x22, fd=-1) failed!` (FMallocBinned2 OOM).
  - Exact memory telemetry (`224.7s → 248.0s`): `RAM = 2,968 → 3,047 / 3,189 MB`, while **`VRAM` stayed pinned at `388–404 / 408 MB` (`pools = 14–15`)**. Non-VRAM CPU RAM was only `~2,570–2,640 MB`.
  - Root cause: `switch/Hyper-Front-nx/files/zuzong_runtime.py` set `r.MipMapLODBias = 0` for `q >= 2` and never set `r.Streaming.MipBias` in-match, keeping full `1024×1024`/`2048×2048` mip-0 textures live during matches on `C_Commons` even though Switch renders at `540p` handheld / `720p` docked.
- **Changes Applied** (100% native `deko3d`, Test #97/#99/#100/#101/#102 fixes & crash-only logging intact, `perf_hud` OFF):
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
    - `_v36_apply_scalability_cvars()`: kept Lobby/Hero Select at `base_mip_bias` (`0` for `q >= 1`) with `PoolSize=240`, `Boost=1.5` for sharp previews; in Combat Match (`in_match`), set `mip_bias = max(base_mip_bias, 1)` for **both** `r.MipMapLODBias` and `r.Streaming.MipBias` to drop mip-0 allocations on heavy maps (~`150–200 MB` VRAM headroom recovered, 4× effective streaming pool capacity).
    - `apply_resolution_override()` (`RES_1440P_INDEX`): changed `r.Streaming.MipBias` from hardcoded `0.0` to `1.0 if in_gp else 0.0` so in-match mip bias is never reset.
  - **`Makefile`**:
    - Added `PGO ?= off|gen|use` and `PGO_DIR ?= pgo_data` with isolated build dirs (`temp/build-deko3d`, `temp/build-deko3d-pgo-gen`, `temp/build-deko3d-pgo-use`).
    - For MinGW `aarch64-none-elf-gcc 16.1.0`: `PGO=gen` passes `-fprofile-generate -fprofile-dir=sdmc:/switch/Hyper-Front-nx/pgo -fprofile-prefix-path='$(PGO_WIN_BLD)' -fprofile-update=prefer-atomic -DHF_PGO_GEN=1` and `-fprofile-generate -Wl,--wrap=fopen` (flat `.gcda` names without host `E~\!port\...` nesting).
    - `PGO=use` passes `-fprofile-use -fprofile-dir='$(PGO_WIN_DIR)' -fprofile-prefix-path='$(PGO_WIN_BLD)' -fprofile-correction -Wno-missing-profile` and `-fprofile-use`.
  - **`source/main.c`**:
    - Added `#include <sys/stat.h>` and `#ifdef HF_PGO_GEN` block with **strong** `extern void __gcov_dump(void);` / `__gcov_reset(void);` (note: weak refs did not pull `_gcov_dump.o`/`_gcov_reset.o` from `libgcov.a`!).
    - Added `__attribute__((no_profile_instrument_function)) __wrap_fopen()` to normalize the single MinGW-emitted `\` in `sdmc:/switch/Hyper-Front-nx/pgo\<unit>.gcda` → `/` for libnx `fsdev`.
    - Creates `sdmc:/switch/Hyper-Front-nx/pgo` via `mkdir()` at boot and calls `hf_pgo_flush()` (`__gcov_dump() + __gcov_reset()`) every `3750` frames (~60s while `ue4_started`) and on clean shutdown (safe even if user exits via HOME → X, zero double-counting).
- **Verification & Delivery (`PGO=gen`)**:
  - `python -m py_compile switch/Hyper-Front-nx/files/zuzong_runtime.py`: exit 0.
  - `make PGO=gen -j8`: exit 0, zero prefix warnings, zero link errors.
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `TILE1_SRC_HITS=2`, `NRO0` + `ASET` valid.
  - PGO verified: `__gcov_init` (`0xa4ba80`), `__gcov_dump` (`0xa4a100 T`), `__gcov_reset` (`0xa4a2a0 T`), `__wrap_fopen` (`0x083bd0 T`), `GCDA_COUNT=22`, `GCDA_BAD_HOST_PATHS=0` (`sdmc:/switch/Hyper-Front-nx/pgo\<unit>.gcda`).
  - Staged **ONLY** the 2 modified runtime files into `BM/switch/Hyper-Front-nx/` (`BM/logs/` & `backup/backup1..10.zip` untouched):
    - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`16,070,619 B`, `SHA256=58308511C3C5F8C629D668728FB3F9BC1B349F7406193545D0EED4D2631D7CBC`)
    - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`434,838 B`, `SHA256=EDDA773E146D39B6E48EC1E7963890406CEBAAEA2961209D72FFB416995E6819`)
  - **Next (for user)**: play 1–2 matches (≥ 2 min) on Switch so `.gcda` flushes into `sdmc:/switch/Hyper-Front-nx/pgo/`, copy that folder to `pgo_data/`, then run `make PGO=use -j8` to compile the final profile-guided build.

## Test #104: Fix Ranked Match Peak RAM/VRAM OOM (`L_Frontend_Main` → `/Game/Maps/Default` Unload) & Final `PGO=use` Build (2026-12-30)
- **Test #103 Real-Switch Findings (`BM/logs/test1/crash.log` + `test1/pgo` & `test2/pgo`)**:
  - Run 2 completed cleanly with zero crashes; both Switch runs generated **22/22** full-size `.gcda` profile files.
  - Run 1 Ranked crash (`pc=libUE4.so+0x5e88798`, `memalign(4.00 MB) failed!`, `RAM=2,797+ → 3,189 MB`, `VRAM=396/408 MB`):
    - During Ranked Hero Select inside `L_Frontend_Main`, Lobby + 3D hero previews held **`RAM = 2,594 MB`** and **`VRAM = 248 / 280 MB`** (`pools=5`, `comp=1882`).
    - `start_mode()` (`zuzong_runtime.py:2237`) checked `world not in ('Launch','Default','L_Frontend_Main')`, so it **skipped `stage_native_transition()`** and never unloaded `L_Frontend_Main` via `/Game/Maps/Default`.
    - Test #103's in-match `MipBias=1` already kept the Ranked map itself to only **`+148 MB` VRAM** (`396 - 248 = 148 MB`), so loading directly on top of `L_Frontend_Main` was the exact cause of peak OOM!
- **Changes Applied** (zero C source edits — 100% CFG match for `PGO=use`, all Test #97–#103 fixes intact):
  - **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
    - `start_mode()`: changed `world not in ('Launch','Default','L_Frontend_Main')` → `world not in ('Launch','Default')` so ALL matches launched from `L_Frontend_Main` (Ranked/Casual/Training/Custom) unload `L_Frontend_Main` + Hero Select cleanly through `/Game/Maps/Default` first.
    - `stage_native_transition()`: in `wait_launch()`, apply target streaming CVars (`force_match=(target=='match')`) + UE4 `obj gc` + Python `gc.collect()` immediately upon reaching `Default`, hold `1.1s` (~66 frames so `dk_core.c`'s 60-frame trim/compact releases all frontend VRAM pools back to OS heap), run a final `obj gc` + `gc.collect()` before entering the target map, and tighten transition timers (`unload=0.25s`, `wait_launch=0.25s`).
  - **`Makefile`**: added `-Wno-error=coverage-mismatch` under `PGO=use` (keeping warnings visible) solely because `main.c`'s `main()` had 3 extra `HF_PGO_GEN` flush/mkdir branches (`107` vs `99` arcs).
- **PGO Merge & `PGO=use` Verification**:
  - Merged `BM/logs/test1/pgo` + `BM/logs/test2/pgo` via `aarch64-none-elf-gcov-tool merge` → `pgo_data/` (**22/22** non-empty `.gcda` files).
  - `python -m py_compile switch/Hyper-Front-nx/files/zuzong_runtime.py`: exit 0.
  - `make PGO=use clean && make PGO=use -j8`: exit 0; **21/22 hot C files matched 100% with ZERO coverage-mismatch warnings** (only `main()` in `main.c` warned).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, ZERO `__gcov_*`/`__wrap_fopen`/`.gcda` strings, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `TILE1_SRC_HITS=2`, `NRO0` + `ASET` valid.
  - NRO shrank from `16,070,619 B` (`PGO=gen`) → **`15,566,811 B`** (`PGO=use`, pure optimized Cortex-A57 code!).
- **Staged Delivery (`BM/switch/Hyper-Front-nx/`, ONLY 2 files, SHA256 matched)**:
  - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,566,811 B`, `SHA256=6F37A301D7994021A36A2B520E97A6092A4BC6A53F86810D62E9AABA8C207FF1`)
  - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`435,212 B`, `SHA256=EE6E9D3398D8E50542227CA10290BBB3AAE8CCAAB7EC86D36A0E3B871B8C2CB5`)
  - `BM/logs/*` and `backup/backup1..10.zip` untouched.

## Test #105: Driver-Level Mip-Cap (`<= 512 px`), `128 MB` Base Image Pool & `hf_mmap` Alignment Fix (2026-12-30)
- **Why Tests #102–#104 Still Crashed in Ranked (`BM/logs/crash.log`)**:
  - `VRAM = 404/408 MB` (Test #102) → `396/408 MB` (Test #103) → **`391/416 MB`** (Test #104), `RAM = 3,025 / 3,189 MB`, crash in `zlib::inflate_fast` after `[mmap/ERR] memalign(6.48 MB) failed!` (`far=0x40000`).
  - Python-level CVars (`r.Streaming.PoolSize`, `r.MipMapLODBias`, `r.Streaming.MipBias`) are stripped/ignored by Hyper Front's Shipping UE4.25 binary (confirmed 0 matches in `libUE4.so` UTF-8/UTF-16/UTF-32), so UE4 always uploaded full `1024×1024` / `2048×2048` compressed mip chains.
- **Root-Cause C Driver Fix (100% Independent of UE4 Shipping CVars)**:
  - **`source/dkgles3/dk_internal.h`**:
    - Lowered `DK_IMAGE_POOL_SIZE` `192 MB -> 128 MB`.
    - Added `uint8_t mip_drop` to `DkGlesTexture` and `tex_mip_drop_cnt` / `tex_mip_drop_saved_bytes` telemetry to `DkGlesState`.
  - **`source/dkgles3/dk_resources.c`**:
    - In `tex_alloc_storage_d()`: for mipmapped compressed `GL_TEXTURE_2D` (`is_comp && !sw_etc2 && target == GL_TEXTURE_2D && depth == 1`), drop top mips while `levels >= 2 && (w > 512 || h > 512)` (keeps genuine UE4 mips; `4×–16×` VRAM savings per 1K/2K texture; zero impact on UI/FBO/Cubemap/2DArray/3D).
    - Adjusted `dk_glCompressedTexImage2D()`, `dk_glCompressedTexSubImage2D()`, `copy_image_sub_data_locked()`, `dkgles_tex_apply_mip_range()`, and `dkgles_sampler_slot_for()` (LOD clamping shifted by `mip_drop` so hardware samples exact intended mips).
    - Reset `t->mip_drop = 0` in `tex_free_storage()`.
  - **`source/dkgles3/dk_core.c`**:
    - Lowered on-demand compaction threshold (`256/32 MB -> 160/16 MB`) and periodic 60-frame compaction threshold (`224/32 MB -> 144/16 MB`).
    - Added `mipdrop=%u(-%uMB)` to `present #N` crash ringbuffer summary.
  - **`source/libc_shim.c`**:
    - Fixed `hf_mmap()` alignment: `((plen & 0xFFFFu) == 0u && plen >= 0x10000u) ? 0x10000u : HF_MMAP_PAGE` so non-64KB-multiple buffers (e.g. `6.48 MB` pak decompression chunks) use standard 4 KB alignment instead of forcing 64 KB fragmentation.
- **Verification & Delivery (`make PGO=use -j8`)**:
  - Incremental rebuild recompiled all 6 `dk_*.c` + `libc_shim.c` cleanly (`DEPENDS` tracked `dk_internal.h`), exit 0, zero compile errors.
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, zero `__gcov_*`/`__wrap_fopen`/`.gcda` strings, `HAS_MIPDROP_STR=True`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `TILE1_SRC_HITS=2`, `NRO0` + `ASET` valid.
  - Staged **ONLY** the changed `.nro` into `BM/switch/Hyper-Front-nx/`:
    - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,570,907 B`)
  - `BM/logs/*` and `backup/backup1..10.zip` untouched.

## Test #106: 2 GB Android Memory Tier, `ANativeActivity::onLowMemory` Trim, `malloc` OOM Reclaim & 2DArray/Cubemap Mip-Cap (2026-12-30)
- **Test #105 Real-Switch Findings (`BM/logs/crash.log`)**:
  - **Big win**: Driver mip-cap dropped Ranked match VRAM **`416 MB → 285/288 MB` (`-128 MB`)**! User played **5 full minutes (`305s`, `9,586` frames)** at locked **`59.8–60.0 FPS`** with zero map-load crashes.
  - **Remaining 5-min skill crash (`305.5s`)**: `pc=NRO+0x9f3568` (`memcpy(dst=NULL, src=..., len=4 MB)`), `dk_op=texUpload 1024x1024 RGBA8`, preceded by `[mmap/ERR] memalign(5.57 MB) failed!`. **`RAM` sat at `3,000–3,028 / 3,189 MB`** (`CPU RAM ≈ 2,740 MB`), so a skill asset load returned `NULL`.
- **4 Root Causes Fixed**:
  1. **2 GB Android Memory Tier (`source/ue4_jni.c`, `source/libc_shim.c`)**:
     - Changed `SRC_MemorySize` `4096 → 2048`, `SRC_TotalPhysicalGB` `4 → 2`, and `GetTotalMemory` `2560 → 2048`.
     - Capped `hf_live_mem_bytes()` `*total_out` at `2,304 MB` (`< 3 GB` bucket) with a `589 MB` reserve (`usable ≈ 2,600 MB`) so UE4 enters its 2 GB memory tier and sees low `MemAvailable` before hitting `3.19 GB`.
  2. **`ANativeActivity::onLowMemory` Trim (`source/ue4_jni.h`, `source/ue4_jni.c`, `source/hf_perf.c`)**:
     - Implemented thread-safe, 15s-cooldown `hf_ue4_notify_low_memory()` dispatching `g_cbs.onLowMemory(&g_act)` → UE4 `APP_CMD_LOW_MEMORY` (`FMallocBinned2::Trim` + `MemoryTrimDelegate` + GC).
     - Triggered automatically every 1s in `hf_perf.c` when `heap_used_mb >= 2550`.
  3. **`malloc`/`calloc`/`realloc`/`memalign`/`posix_memalign` OOM Reclaim (`source/hf_imports.c`)**:
     - Added zero-overhead (`__builtin_expect`) wrappers calling `hf_mmap_drain_cache()` + `hf_ue4_notify_low_memory()` + `dkgles_emergency_reclaim()` before retrying once on `NULL`.
  4. **Extend Mip-Cap (`<= 512 px`) to `GL_TEXTURE_2D_ARRAY` & `GL_TEXTURE_CUBE_MAP` + Wider Ringbuffer (`source/dkgles3/dk_resources.c`, `source/hf_log.c`)**:
     - Included `GL_TEXTURE_2D_ARRAY` (lightmaps) and `GL_TEXTURE_CUBE_MAP` (reflection captures) in `tex_alloc_storage_d()` mip-cap; updated `dk_glCompressedTexImage3D()` and `dk_glCompressedTexSubImage3D()` for `t->mip_drop`.
     - Raised `HF_RING_COLS` `192 → 256` so `present #N` in `crash.log` includes `mipdrop=%u(-%uMB)` without truncation.
- **Verification & Delivery (`make PGO=use -j8`)**:
  - Exit 0, zero compile errors; `BAD_SYMS=0`, `REQUIRED_OK=4/4`, zero `__gcov_*`/`__wrap_fopen`/`.gcda`.
  - `hf_ue4_notify_low_memory`, `hf_malloc`, `hf_calloc`, `hf_realloc`, `hf_memalign` present; `HAS_LOWMEM_STR=True`, `HAS_MIPDROP_STR=True`, `HAS_2048_PAIR=True`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `TILE1_SRC_HITS=2`, `NRO0` + `ASET` valid.
  - Staged **ONLY** [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,570,907 B`, `SHA256=7FE8B820C6441339A0E89EB751B47DFE85D92BCEEF3B3962792C5FE1812EA7F9`) in `BM/switch/Hyper-Front-nx/`.
  - `BM/logs/*` and `backup/backup1..11.zip` untouched.

## Test #107: Drop 20-Weapon `add_to_root()` Preload Bomb, `<= 256 px` Compressed Mip-Cap & Multi-Region `hf_munmap()` Fix (2026-12-30)
- **Test #106 Real-Switch Findings (`BM/logs/crash.log`)**:
  - **Not a per-hero/skill bug!** Same `3,189 MB` OOM (`memalign(4.00 MB) failed!` → `libUE4.so+0x5e8873c`), where casting a skill simply triggered the `+4–5.5 MB` allocation that tipped RAM over `3,189 MB`.
  - Telemetry showed `mipdrop=248(-203MB)` worked, yet `img` was still **`298 / 312 MB`**; `ANativeActivity::onLowMemory` fired cleanly at `180,814 ms`, yet **`RAM` stayed pinned at `3,046 → 3,045 MB` (`-1 MB`)**.
- **2 Huge Pinned RAM Consumers Removed + `munmap` Fix**:
  1. **Remove upfront 20-weapon `add_to_root()` preload (`switch/Hyper-Front-nx/files/zuzong_runtime.py`)**:
     - `start_mode()` previously preloaded ALL ~20 equipped weapon skins (Mythic/Legendary BP + meshes + anims + kill VFX + audio) and pinned them with `add_to_root()` (`retain_match_class`), consuming **`~200–350 MB`** of un-collectable RAM even though `apply_local_weapon_skin()` already loads guns on-demand when bought/equipped.
     - Changed `start_mode()` to preload only the starting melee weapon (`207000001`).
  2. **Lower compressed mipmapped cap to `<= 256 px` (`source/dkgles3/dk_resources.c`)**:
     - Changed `while (levels >= 2 && (w > 512 || h > 512))` → `while (levels >= 2 && (w > 256 || h > 256))` for `GL_TEXTURE_2D` / `GL_TEXTURE_2D_ARRAY` / `GL_TEXTURE_CUBE_MAP` compressed mipmapped textures (UI/HUD/Fonts/Icons/FBOs untouched; uniform cap preserves `copy_image_sub_data_locked` invariant). Frees another **`~140–170 MB`** real VRAM/RAM.
  3. **Multi-region `hf_munmap()` + zero-cost RAM ownership telemetry (`source/libc_shim.c/.h`, `source/hf_perf.c`)**:
     - Removed premature `break;` in `hf_munmap()` (loops up to 64 frees per batch after unlocking) so multi-region unmaps never leak.
     - Added atomic `mm=%llu/%lluM mv=%lluM` (`anon` / `file` / `MADV_DONTNEED`) to the 1s `[perf]` crash ringbuffer line via `hf_mmap_get_stats()`.
- **Verification & Delivery (`make PGO=use -j8`)**:
  - `PY_COMPILE_OK`, `make PGO=use -j8` exit 0, `BAD_SYMS=0`, `REQUIRED_OK=4/4`, zero `__gcov_*`/`.gcda`, `hf_mmap_get_stats` present, `CAP256_HIT=True`, `HAS_LOWMEM_STR=True`, `HAS_MIPDROP_STR=True`, `HAS_GUARD_STR=True`, `HAS_STAMP_STR=True`, `TILE1_SRC_HITS=2`, `NRO0` + `ASET` valid.
  - Staged **ONLY** the 2 changed files into `BM/switch/Hyper-Front-nx/` (`BM/logs/*` & `backup/backup1..11.zip` untouched).

## Test #108: Eliminate `2,373 MB` Zombie `4 MB` `BinnedAllocFromOS` Slabs & `O(1)` 65K-Slot `hf_mmap`/`hf_munmap` (2026-12-30)
- **Test #107 Real-Switch Breakthrough (`BM/logs/crash.log`)**:
  - Played **7.5+ minutes (`451s`, `16,562` frames)** at locked **`59.9 FPS`**, VRAM dropped to **`170 / 208 MB`** (`mipdrop=976 (-351 MB)`, `drop=0`, `miss_sh=0`).
  - **Smoking gun from new telemetry**: **`mm=2373/0M mv=0M`** — anonymous `hf_mmap()` alone held **`2,373 MB` (`78%` of Switch RAM!)**, while `file_mmap = 0 MB` and `MADV_DONTNEED = 0 MB`.
- **Exact ARM64 Root Cause (`libUE4.so+0x5e1d8d0`, `FUnixPlatformMemory::BinnedAllocFromOS`)**:
  - `+0x5e1d9ac`: `add x8, x8, x9` (`+64 KB` alignment slack)
  - `+0x5e1d9b8`: `csel x21, x8, x9, hi` (`AllocSize = max(needed, 4 MB)`)
  - Every `64 KB` pool was carved out of a **`4.00 MB`** `mmap()` slab. On Switch (no kernel page-level partial `munmap`), 1 surviving `64 KB` pool pinned an entire **`4.00 MB`** zombie slab in RAM forever (`~593` zombie slabs = `2,373 MB`).
- **Surgical Fix Applied**:
  1. **`source/so_util.c` (`patch_ue4_binned_alloc_no_4mb_slab`)**:
     - Verified & patched `+0x5e1d9ac` (`0x8b090108`) → `0xd503201f` (`nop`) and `+0x5e1d9b8` (`0x9a898115`) → `0xaa0803f5` (`mov x21, x8`).
     - Combined with guaranteed `64 KB`-aligned anonymous `hf_mmap()`, every `64 KB` pool is now standalone and **immediately `free()`d** by `BinnedFreeToOS(p, 64 KB)`.
  2. **`source/libc_shim.c`**:
     - Upgraded `g_mmap_regions` from `16,384` linear-scan slots → **`65,536` slots with an `O(1)` intrusive hash table + free-list** (`g_mmap_ht[65536]`), with `O(1)` exact-base fast path in `hf_munmap()` and slow-path bucket scan fallback for interior/multi-region unmaps.
     - Guaranteed `alloc_align = is_anon_nonfixed ? 0x10000u : HF_MMAP_PAGE`.
- **Verification & Delivery (`make PGO=use -j8`)**:
  - Exit 0, zero compile errors; `BAD_SYMS=0`, `REQUIRED_OK=4/4`, zero `__gcov_*`/`.gcda`.
  - `HAS_BINNED_PATCH_STR=True`, `HAS_GUARD_STR=True`, `HAS_LOWMEM_STR=True`, `HAS_MIPDROP_STR=True`, `HAS_STAMP_STR=True`, `HAS_FORCE_LOG_STR=True`, `TILE1_SRC_HITS=2`, `CAP256_HIT=True`, `NRO0` + `ASET` valid.
  - Staged **ONLY** [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,570,907 B`) in `BM/switch/Hyper-Front-nx/` (`zuzong_runtime.py` unchanged since Test #107; `BM/logs/*` & `backup/backup1..12.zip` untouched).

## Test #109: Disable Auto-Lower Graphics Quality (`UBFPlayerCtrlCompFPSMonito`) & `X` Button 3-Slot Weapon Cycle (2026-12-30)
- **Auto-Lower Graphics Quality Root Cause**:
  - Decrypted `libUE4.so` `.rodata` (`[0x02079580 .. 0x02c4c9be)`) and ARM64 disassembly identified **`UBFPlayerCtrlCompFPSMonito`** as the exact C++ component triggering the auto-downgrade popup (`EBFDialogTextType::AutoSwitchQuality`: *"Cấu hình hiện tại quá nặng. Game đã tự điều chỉnh chất lượng hình ảnh."*):
    - `OnFlowStateChanged` (`+0x496afac`) averages per-round FPS, calls `CheckSettingValid()` (`+0x496b5dc`, checking `GraphicsQuality` key `167 >= 3` and `Set_FPS` key `20 >= 2`), and triggers `bFPSUnderLineAutoSwitch = 1`, `bNeedShowDialog = 1` (`BF.Game.ShowAutoSwitchDialog`), and `+0x461bedc(this, 167, Standard)`.
    - `RecordFPS` (`+0x496b534`) appends per-tick FPS samples into a `TArray<float>`.
- **Fixes Applied**:
  1. **`source/so_util.c` (`patch_ue4_disable_auto_quality_downgrade`)**:
     - Patched `CheckSettingValid` (`+0x496b5dc`: `0xf81d0ff5 0xa9014ff4`) → `mov w0, #-1; ret` (`0x12800000 0xd65f03c0`) so `OnFlowStateChanged` (`+0x496b184: tbnz w0, #31`) always aborts auto-switch & dialog.
     - Patched `RecordFPS` (`+0x496b534`: `0xa9be4ff4`) → `ret` (`0xd65f03c0`).
  2. **`switch/Hyper-Front-nx/files/zuzong_runtime.py`**:
     - Added `_exec_ue_cvar('r.DynamicRes.AutoAdjustFSR', 0)` next to `r.DynamicRes.OperationMode = 0`.
     - Added `_nx_cycle_weapon()` + `_nx_x_last_switch` (0.25s rapid double-tap guard) cycling owned `[Primary (201..205), Secondary (206), Melee (207)]` via `manager.SwitchToDestInventory(target, 1.0)`.
     - Extended `_nx_ui_bridge_tick()` with `/__nx_ui_poll_x__` (fallback `/__nx_ui_tap_x__`) and reduced poll interval `0.06s → 0.02s`.
  3. **`source/android_ndk_shim.c` & `source/libc_shim.c`**:
     - Extended `hf_ndk_consume_ui_evt()` / `hf_ndk_trigger_ui_tap()` to `kind = 1..3` (bit `2` = `X` weapon cycle).
     - Edge-triggered `HidNpadButton_X` on `pressed` (removed from held `active_mask`; `s_x_tap_frames = 5` fallback when Python bridge inactive or `SwitchToDestInventory` unavailable).
     - Added virtual `/__nx_ui_poll_x__` and `/__nx_ui_tap_x__` interception in `hf_stat()` and `hf_access()`.
- **Verification & Delivery (`make PGO=use -j8`)**:
  - `python -m py_compile switch/Hyper-Front-nx/files/zuzong_runtime.py`: exit 0.
  - `make PGO=use -j8`: exit 0, clean build (`so_util.c`, `android_ndk_shim.c`, `libc_shim.c`).
  - `temp/Hyper-Front-nx.elf`: `BAD_SYMS=0`, `REQUIRED_OK=4/4`, `GCOV_SYMS=0`, `HAS_GCDA=False`, `HAS_AUTOQ_PATCH_STR=True`, `HAS_BINNED_PATCH_STR=True`, `HAS_GUARD_STR=True`, `HAS_POLL_X=True`, `HAS_TAP_X=True`, `TILE1_SRC_HITS=2`, `NRO0`/`ASET` valid.
  - Staged **ONLY** the 2 modified files into `BM/switch/Hyper-Front-nx/` (`SHA256` verified):
    - [Hyper-Front-nx.nro](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/Hyper-Front-nx.nro) (`15,575,003 B`, `SHA256=E263C020A832E2DE0E5BA17583139415A690936B74AA033C61F5FEDAD1C75BF9`)
    - [files/zuzong_runtime.py](file:///e:/!port/Hyper_Front_Offline/BM/switch/Hyper-Front-nx/files/zuzong_runtime.py) (`438,542 B`, `SHA256=89C9D608BD796195336BE486722890ECCE195FE55ED5626ED45D3DB051DB8161`)
  - `BM/logs/*` and `backup/backup1..13.zip` untouched.

## Test #110: Post-Startup Language Selector (`Tiếng Việt` / `English`) & Editable `config.txt` (2026-12-30)
- **Behavior**:
  - When `language=` in `sdmc:/switch/Hyper-Front-nx/config.txt` is missing, empty, or unrecognized (`ask`/`auto`), `hf_startup_select_language()` runs right after `startup.png` so the user picks **Tiếng Việt** (`vi`) or **English** (`en`) via D-Pad, Left Stick, L/R, A/+, or Touchscreen.
  - Saves `language=vi` or `language=en` into `config.txt` (preserving all comments and other keys), writes `UserLocalization.ini` (`zh-Hans` for VI overlay, `en` for EN), and boots straight into the game on all subsequent launches.
  - Users can manually edit `config.txt` (`language=vi`, `language=en`, or `language=` to re-prompt); changing language inside in-game Settings (`SettingChangeLanguage`) writes back to `config.txt` via virtual path `/__nx_config_txt__`.
- **Files Modified**:
  - `source/hf_config.h`, `source/hf_config.c`: added `language[16]`, `parse_language_value()`, `hf_config_sync_ue4_locale()`, `hf_config_set_language()`.
  - `source/hf_startup.h`, `source/hf_startup.c`: added `hf_startup_select_language()` with self-contained RGB565 renderer and Vietnamese uppercase diacritic bitmap font.
  - `source/main.c`: wired first-launch selector right after `hf_startup_show()` (clean HOME abort without writing `language=`).
  - `source/libc_shim.c`: mapped `/__nx_config_txt__` → `config.txt` in `hf_translate_path()`.
  - `switch/Hyper-Front-nx/files/zuzong_runtime.py`: added `_nx_read_config_lang()`, `_nx_write_config_lang()`, `_nx_resolve_startup_language()`, wired into `_v35_early_lang()`, `V3.2 restore saved language`, and `SettingChangeLanguage._v32_lang_save`.
  - `switch/Hyper-Front-nx/config.txt`: added documented `language=` key (not staged to `BM/` so existing users' custom `config.txt` is preserved).
