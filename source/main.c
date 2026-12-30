/* main.c -- Hyper Front Offline Nintendo Switch Port (100% native deko3d).
 * Author: Banh Mi | Version: 1.0 | Path: sdmc:/switch/Hyper-Front-nx/Hyper-Front-nx.nro */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

#include "android_ndk_shim.h"
#include "dkgles3/dk_api.h"
#include "error.h"
#include "hf_config.h"
#include "hf_hud.h"
#include "hf_log.h"
#include "hf_opensles.h"
#include "hf_perf.h"
#include "hf_root.h"
#include "hf_startup.h"
#include "libc_shim.h"
#include "nx_clocks.h"
#include "so_util.h"
#include "ue4_jni.h"

extern void hf_io_dump_ring(void);
extern volatile int g_hf_py_trace;

int screen_width = 1280;
int screen_height = 720;

static HfSoModule g_mod_cpp;
static HfSoModule g_mod_ue4;
static uint8_t g_main_bionic_tls[HF_BIONIC_TLS_SIZE] __attribute__((aligned(16)));

void fatal_error(const char *fmt, ...) {
  char buf[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt ? fmt : "fatal error", ap);
  va_end(ap);

  hf_crash_printf("\n[FATAL] %s\n", buf);
  hf_log_dump_recent_to_crash();
  hf_log_shutdown();

  consoleInit(NULL);
  printf("\n\n  [Hyper Front Offline - FATAL ERROR]\n\n");
  printf("  %s\n\n", buf);
  printf("  Log saved to: sdmc:/switch/Hyper-Front-nx/logs/crash.log\n");
  printf("  Press + (Plus) to exit.\n");
  consoleUpdate(NULL);

  PadState pad;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pad);
  while (appletMainLoop()) {
    padUpdate(&pad);
    if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
      break;
    consoleUpdate(NULL);
  }
  consoleExit(NULL);
  exit(1);
}

static int file_exists(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp) return 0;
  fclose(fp);
  return 1;
}

typedef struct {
  char path_cpp[640];
  char path_ue4[640];
  int  ok_cpp;
  int  ok_ue4;
} HfPreloadArgs;

static void preload_so_thread(void *arg) {
  HfPreloadArgs *a = (HfPreloadArgs *)arg;
  if (hf_so_load_and_map(&g_mod_cpp, a->path_cpp, "libc++_shared.so") == 0) {
    a->ok_cpp = 1;
    if (hf_so_load_and_map(&g_mod_ue4, a->path_ue4, "libUE4.so") == 0) {
      a->ok_ue4 = 1;
    }
  }
}

#ifdef HF_PGO_GEN
extern void __gcov_dump(void);
extern void __gcov_reset(void);
extern FILE *__real_fopen(const char *path, const char *mode);

__attribute__((no_profile_instrument_function))
FILE *__wrap_fopen(const char *path, const char *mode) {
  if (path && strchr(path, '\\')) {
    char fixed[1024];
    size_t n = strlen(path);
    if (n < sizeof(fixed)) {
      for (size_t i = 0; i <= n; i++)
        fixed[i] = (path[i] == '\\') ? '/' : path[i];
      return __real_fopen(fixed, mode);
    }
  }
  return __real_fopen(path, mode);
}

static void hf_pgo_flush(void) {
  __gcov_dump();
  __gcov_reset();
}
#endif

int main(int argc, char **argv) {
  hf_root_init(argc, argv);
#ifdef HF_PGO_GEN
  {
    char pgo_dir[512];
    hf_root_path(pgo_dir, sizeof(pgo_dir), "pgo");
    mkdir(pgo_dir, 0777);
  }
#endif
  hf_config_load();
  hf_log_init();

  /* Select active resolution based on docked/handheld mode */
  if (appletGetOperationMode() == AppletOperationMode_Console) {
    screen_width  = g_hf_cfg.res_docked_w;
    screen_height = g_hf_cfg.res_docked_h;
  } else {
    screen_width  = g_hf_cfg.res_handheld_w;
    screen_height = g_hf_cfg.res_handheld_h;
  }

  hf_log_printf("================================================================\n");
  hf_log_printf(" Hyper Front Offline (Hyper-Front-nx) v1.0 by Banh Mi\n");
  hf_log_printf(" Root: %s\n", hf_root_dir());
  hf_log_printf(" Backend: 100%% Native deko3d (ZERO Mesa / ZERO Vulkan)\n");
  hf_log_printf(" Active Res: %dx%d (HH=%dx%d Docked=%dx%d fps_cap=%d oc=%d)\n",
                screen_width, screen_height,
                g_hf_cfg.res_handheld_w, g_hf_cfg.res_handheld_h,
                g_hf_cfg.res_docked_w, g_hf_cfg.res_docked_h,
                g_hf_cfg.fps_cap, g_hf_cfg.oc_mode);
  hf_log_printf(" Language: %s\n", g_hf_cfg.language[0] ? g_hf_cfg.language : "prompt");
  hf_log_printf("================================================================\n");

  AppletType at = appletGetAppletType();
  if (at != AppletType_Application && at != AppletType_SystemApplication) {
    hf_log_printf("[boot/WARN] Applet Mode detected (type=%d) - Title Override (hold R) REQUIRED for UE4.25!\n",
                  (int)at);
  }

  /* 1. Init clocks (with 1785 MHz boot boost), HUD, perf, NDK & JNI bridge */
  nx_clocks_init();
  nx_clocks_set_game_active(1);
  nx_clocks_set_boot_boost(1);
  nx_clocks_apply_game();
  hf_hud_init(g_hf_cfg.perf_hud);
  hf_perf_init();
  hf_ndk_init();
  hf_ue4_jni_init();

  /* 2. Overlap libc++_shared.so + libUE4.so SD read/decrypt/map behind startup.png */
  HfPreloadArgs pre;
  memset(&pre, 0, sizeof(pre));
  hf_root_path(pre.path_cpp, sizeof(pre.path_cpp), "libc++_shared.so");
  hf_root_path(pre.path_ue4, sizeof(pre.path_ue4), "libUE4.so");
  int has_cpp = file_exists(pre.path_cpp);
  int has_ue4 = file_exists(pre.path_ue4);
  hf_log_printf("[boot] Binary check: libc++_shared.so=%d libUE4.so=%d\n", has_cpp, has_ue4);

  Thread preload_thr;
  int preload_started = 0;
  if (has_cpp && has_ue4) {
    if (R_SUCCEEDED(threadCreate(&preload_thr, preload_so_thread, &pre, NULL, 512u * 1024u, 0x2C, -2))) {
      if (R_SUCCEEDED(threadStart(&preload_thr))) {
        preload_started = 1;
        hf_log_printf("[boot] Background .so preload started behind startup.png\n");
      }
    }
  }

  /* 3. Display user's custom startup.png for configured duration (default 4.0 seconds) */
  hf_startup_show(g_hf_cfg.splash_seconds, g_hf_cfg.splash_skip);

  /* 3b. First-launch language selector (only when config.txt language is unset) */
  if (g_hf_cfg.language[0] == '\0') {
    int picked = hf_startup_select_language();
    if (picked < 0) {
      if (preload_started) {
        threadWaitForExit(&preload_thr);
        threadClose(&preload_thr);
      }
      nx_clocks_shutdown();
      hf_log_shutdown();
      return 0;
    }
    hf_config_set_language(picked ? "en" : "vi");
  } else {
    hf_config_sync_ue4_locale();
  }

  /* 4. Wait for background preload (if running) & init native deko3d EGL/GLES3 backend */
  if (preload_started) {
    threadWaitForExit(&preload_thr);
    threadClose(&preload_thr);
    hf_log_printf("[boot] Background .so preload finished (cpp=%d ue4=%d)\n", pre.ok_cpp, pre.ok_ue4);
  }

  EGLDisplay dpy = dk_eglGetDisplay((EGLNativeDisplayType)0);
  EGLint maj = 0, min = 0;
  if (!dk_eglInitialize(dpy, &maj, &min)) {
    fatal_error("Failed to initialize native deko3d EGL display.");
  }
  EGLConfig cfg = NULL;
  EGLint ncfg = 0;
  dk_eglChooseConfig(dpy, NULL, &cfg, 1, &ncfg);
  EGLSurface surf = dk_eglCreateWindowSurface(dpy, cfg, (EGLNativeWindowType)nwindowGetDefault(), NULL);
  EGLContext ctx  = dk_eglCreateContext(dpy, cfg, NULL, NULL);
  dk_eglMakeCurrent(dpy, surf, surf, ctx);
  hf_log_printf("[boot] Native deko3d EGL %d.%d active!\n", maj, min);

  /* 5. Run init_array & boot UE4 (load synchronously only if background thread wasn't started) */
  int ue4_started = 0;
  if (has_cpp && has_ue4) {
    hf_install_bionic_tls(g_main_bionic_tls);
    hf_log_printf("[tls] Installed Bionic TLS @ %p (tpidr_el0, guard=0x0)\n",
                  (void *)g_main_bionic_tls);

    if (!preload_started) {
      preload_so_thread(&pre);
    }
    if (pre.ok_cpp) {
      hf_so_run_init_array(&g_mod_cpp);
      if (pre.ok_ue4) {
        /* UE4.25 init_array calls AndroidJavaEnv::GetJavaEnv() before JNI_OnLoad;
         * supply our JavaVM temporarily during init_array, then clear so JNI_OnLoad
         * runs full InitializeJavaEnv (FindClass / ClassLoader setup). */
        if (g_mod_ue4.load_size > 0xab21c10u) {
          *(void **)(g_mod_ue4.load_virtbase + 0xab21c08u) = hf_ue4_get_java_vm();
          *(uint32_t *)(g_mod_ue4.load_virtbase + 0xab21bccu) = 0x00010006u;
          hf_log_printf("[ue4] Pre-bound JavaVM @ libUE4.so+0xab21c08 for init_array\n");
        }
        hf_so_run_init_array(&g_mod_ue4);
        if (g_mod_ue4.load_size > 0xab21c10u) {
          *(void **)(g_mod_ue4.load_virtbase + 0xab21c08u) = NULL;
        }
        if (hf_ue4_boot(&g_mod_ue4) == 0) {
          ue4_started = 1;
        }
      }
    }
  } else {
    hf_log_printf("[boot] Missing libc++_shared.so or libUE4.so in %s; running deko3d diagnostic loop.\n",
                  hf_root_dir());
  }

  PadState pad;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pad);

  uint32_t frame = 0;
  int s_hud_combo_latched = 0;
  const u64 kHudCombo = HidNpadButton_Plus | HidNpadButton_Minus;
  while (appletMainLoop()) {
    padUpdate(&pad);
    hf_ndk_poll_input(&pad);
    u64 kdown = padGetButtonsDown(&pad);
    u64 kheld = padGetButtons(&pad);
    if ((kheld & kHudCombo) == kHudCombo) {
      if (!s_hud_combo_latched) {
        s_hud_combo_latched = 1;
        hf_hud_toggle();
      }
    } else {
      s_hud_combo_latched = 0;
    }
    if ((kdown & HidNpadButton_Plus) && !(kheld & HidNpadButton_Minus) &&
        ((kheld & (HidNpadButton_L | HidNpadButton_R)) == (HidNpadButton_L | HidNpadButton_R) || !ue4_started)) {
      break;
    }

    if (!ue4_started) {
      hf_perf_begin_frame();
      float pulse = 0.08f + 0.06f * (float)((frame % 60) < 30 ? (frame % 30) : (30 - (frame % 30))) / 30.0f;
      dk_glClearColor(0.05f, pulse, 0.14f, 1.0f);
      dk_glClear(GL_COLOR_BUFFER_BIT);
      dk_eglSwapBuffers(dpy, surf);
      hf_perf_end_frame(0, 0, 0, 0, 0);
    } else {
      if ((frame == 4000 || frame == 4800) && g_hf_py_trace) {
        hf_log_printf("[watchdog] frame=%u dumping thread waits & recent I/O ring:\n", frame);
        hf_dump_thread_waits();
        hf_io_dump_ring();
      }
#ifdef HF_PGO_GEN
      if (frame > 0u && (frame % 3750u) == 0u) {
        hf_pgo_flush();
      }
#endif
      svcSleepThread(16000000ULL);
    }
    frame++;
  }

  /* Clean shutdown */
  hf_opensles_shutdown();
  hf_so_unload_all();
  dkgles_shutdown();
  hf_perf_shutdown();
  nx_clocks_shutdown();
#ifdef HF_PGO_GEN
  hf_pgo_flush();
#endif
  hf_log_shutdown();
  return 0;
}
