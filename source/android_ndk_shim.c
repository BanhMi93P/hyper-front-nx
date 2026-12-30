/* android_ndk_shim.c -- Complete Android NDK ABI shims for UE4.25 libUE4.so
 * (AAssetManager, AConfiguration, ALooper, ANativeWindow, AInputQueue/Events). */
#include "android_ndk_shim.h"
#include "hf_config.h"
#include "hf_log.h"
#include "hf_root.h"
#include "libc_shim.h"

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <sys/stat.h>
#include <unistd.h>

extern int screen_width;
extern int screen_height;

typedef struct { int dummy; } HfAssetManager;
typedef struct {
  uint8_t *buf;
  size_t   len;
  size_t   pos;
  char     path[640];
} HfAsset;
typedef struct {
  DIR *dir;
  char last[256];
} HfAssetDir;
typedef struct {
  int sdk_version;
} HfConfigNdk;
typedef struct {
  int dummy;
} HfLooper;
typedef struct {
  int width;
  int height;
  int format;
} HfNativeWindow;
typedef struct {
  int type;
  int source;
  int device_id;
  int action;
  int key_code;
  int meta_state;
  int flags;
  int button_state;
  int pointer_count;
  int pointer_id[10];
  float x[10];
  float y[10];
  float axes[24]; /* AXIS_X=0, Y=1, Z=11, RZ=14, HAT_X=15, HAT_Y=16, LTRIGGER=17, RTRIGGER=18 */
} HfInputEvent;
typedef int (*HfLooperCb)(int fd, int events, void *data);
typedef struct {
  HfInputEvent q[128];
  int head;
  int tail;
  Mutex lock;
  HfLooper *looper;
  int looper_ident;
  HfLooperCb looper_cb;
  void *looper_data;
} HfInputQueue;

static HfAssetManager g_am;
static HfLooper       g_looper;
static HfNativeWindow g_win = { 1280, 720, 1 };
static HfInputQueue   g_inq;

/* Zero-syscall directory & negative-lookup caches for AAssetManager_open */
static char     g_assets_names[64][128];
static int      g_assets_cnt = 0;
static char     g_files_top[128][64];
static int      g_files_top_cnt = 0;
static uint64_t g_ndk_miss_ht[4096];
static Mutex    g_ndk_miss_lock;

static uint64_t ndk_fnv1a(const char *s) {
  uint64_t h = 14695981039346656037ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= (uint64_t)*p;
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}

static void ndk_scan_dir_names(const char *sub, char *dst, int stride, int max_n, int *out_n) {
  char dirp[640];
  hf_root_path(dirp, sizeof(dirp), sub);
  DIR *d = opendir(dirp);
  *out_n = 0;
  if (!d) return;
  struct dirent *e;
  while ((e = readdir(d)) != NULL && *out_n < max_n) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
    snprintf(dst + (size_t)(*out_n) * (size_t)stride, (size_t)stride, "%s", e->d_name);
    (*out_n)++;
  }
  closedir(d);
}

void hf_ndk_init(void) {
  memset(&g_inq, 0, sizeof(g_inq));
  mutexInit(&g_inq.lock);
  mutexInit(&g_ndk_miss_lock);
  memset(g_ndk_miss_ht, 0, sizeof(g_ndk_miss_ht));
  ndk_scan_dir_names("assets", &g_assets_names[0][0], 128, 64, &g_assets_cnt);
  ndk_scan_dir_names("files",  &g_files_top[0][0],     64, 128, &g_files_top_cnt);
  hidInitializeTouchScreen();
  g_win.width  = screen_width > 0 ? screen_width : 1280;
  g_win.height = screen_height > 0 ? screen_height : 720;
  hf_log_printf("[ndk] Initialized AAssetManager(assets=%d files_top=%d)/ALooper/ANativeWindow(%dx%d)/AInputQueue.\n",
                g_assets_cnt, g_files_top_cnt, g_win.width, g_win.height);
}

void *hf_ndk_get_asset_manager(void) { return &g_am; }
void *hf_ndk_get_native_window(void) { return &g_win; }
void *hf_ndk_get_input_queue(void)   { return &g_inq; }

static void enqueue_event(const HfInputEvent *ev) {
  mutexLock(&g_inq.lock);
  int next = (g_inq.head + 1) & 127;
  if (next != g_inq.tail) {
    g_inq.q[g_inq.head] = *ev;
    g_inq.head = next;
  }
  mutexUnlock(&g_inq.lock);
}

typedef struct {
  int   id;
  float x;
  float y;
} HfTouchPt;

static inline float hf_absf(float v) { return v < 0.0f ? -v : v; }

static void emit_touch_event(int action, const HfTouchPt *pts, int count) {
  if (count <= 0) return;
  if (count > 10) count = 10;
  HfInputEvent ev;
  memset(&ev, 0, sizeof(ev));
  ev.type = 2;      /* AINPUT_EVENT_TYPE_MOTION */
  ev.source = 4098; /* AINPUT_SOURCE_TOUCHSCREEN */
  ev.action = action;
  ev.pointer_count = count;
  for (int i = 0; i < count; i++) {
    ev.pointer_id[i] = pts[i].id;
    ev.x[i] = pts[i].x;
    ev.y[i] = pts[i].y;
  }
  enqueue_event(&ev);
}

static void emit_touch_diff(HfTouchPt *prev, int *prev_cnt, const HfTouchPt *cur, int cur_cnt) {
  int pc = *prev_cnt;
  if (pc == 0 && cur_cnt == 0) return;

  /* 1. Handle releases (build working list starting from prev) */
  HfTouchPt work[10];
  int wc = pc;
  for (int i = 0; i < pc; i++) work[i] = prev[i];

  for (int i = 0; i < wc; ) {
    int still = 0;
    for (int j = 0; j < cur_cnt; j++) {
      if (cur[j].id == work[i].id) { still = 1; break; }
    }
    if (!still) {
      int act = (wc == 1) ? 1 /* ACTION_UP */ : (6 /* ACTION_POINTER_UP */ | (i << 8));
      emit_touch_event(act, work, wc);
      for (int k = i; k < wc - 1; k++) work[k] = work[k + 1];
      wc--;
    } else {
      i++;
    }
  }

  /* 2. Handle moves among surviving pointers */
  int moved = 0;
  for (int i = 0; i < wc; i++) {
    for (int j = 0; j < cur_cnt; j++) {
      if (cur[j].id == work[i].id) {
        if (hf_absf(cur[j].x - work[i].x) > 0.5f || hf_absf(cur[j].y - work[i].y) > 0.5f) {
          work[i].x = cur[j].x;
          work[i].y = cur[j].y;
          moved = 1;
        }
        break;
      }
    }
  }

  /* 3. Handle new presses */
  for (int j = 0; j < cur_cnt; j++) {
    int found = 0;
    for (int i = 0; i < wc; i++) {
      if (work[i].id == cur[j].id) { found = 1; break; }
    }
    if (!found && wc < 10) {
      int idx = wc;
      work[wc++] = cur[j];
      int act = (wc == 1) ? 0 /* ACTION_DOWN */ : (5 /* ACTION_POINTER_DOWN */ | (idx << 8));
      emit_touch_event(act, work, wc);
    }
  }

  if (moved && wc > 0) {
    emit_touch_event(2 /* ACTION_MOVE */, work, wc);
  }

  for (int i = 0; i < wc; i++) prev[i] = work[i];
  *prev_cnt = wc;
}

static __attribute__((unused)) void emit_key_event(int action, int key_code) {
  HfInputEvent ev;
  memset(&ev, 0, sizeof(ev));
  ev.type = 1;       /* AINPUT_EVENT_TYPE_KEY */
  ev.source = 0x401; /* AINPUT_SOURCE_GAMEPAD */
  ev.device_id = 1;
  ev.action = action; /* 0=DOWN, 1=UP */
  ev.key_code = key_code;
  enqueue_event(&ev);
}

static volatile int g_nx_ui_evt = 0;          /* bit 0 = Plus/Shop, bit 1 = Minus/Settings, bit 2 = X/Weapon Cycle */
static volatile uint32_t g_nx_ui_py_hb = 0;   /* poll tick observed on last Python poll */
static volatile uint32_t g_nx_poll_tick = 0;  /* incremented on each hf_ndk_poll_input */
static volatile int g_nx_tap_req = 0;         /* bit 0 = tap Shop, bit 1 = tap Settings, bit 2 = tap Quick Switch */

int hf_ndk_consume_ui_evt(int kind) {
  if (kind < 1 || kind > 3) return 0;
  uint32_t tick = __atomic_load_n(&g_nx_poll_tick, __ATOMIC_RELAXED);
  __atomic_store_n(&g_nx_ui_py_hb, tick ? tick : 1u, __ATOMIC_RELAXED);
  int bit = 1 << (kind - 1);
  int prev = __atomic_fetch_and(&g_nx_ui_evt, ~bit, __ATOMIC_ACQ_REL);
  return (prev & bit) ? 1 : 0;
}

void hf_ndk_trigger_ui_tap(int kind) {
  if (kind < 1 || kind > 3) return;
  int bit = 1 << (kind - 1);
  __atomic_fetch_or(&g_nx_tap_req, bit, __ATOMIC_ACQ_REL);
}

void hf_ndk_poll_input(const void *pad_state) {
  /* Unified multi-touch state strictly within UE4's ETouchIndex::MAX_TOUCHES (0..9):
   *   IDs 0..1 : Real Switch capacitive multi-touch (persistent slot remap)
   *   ID 2     : Left Stick  -> Move joystick (2-phase center anchor @ 232, 534)
   *   ID 3     : Right Stick -> 360 camera look (safe empty zone center 820, 330)
   *   IDs 4..9 : Dynamic 6-slot virtual button pool (ZR, ZL, B, StickR, X, Y, A, Plus, Minus)
   * (All coordinates in 1280x720 space, scaled to active g_win dimensions.) */
  static HfTouchPt s_unified_prev[10];
  static int s_unified_cnt = 0;
  static int s_finger_slot_fid[2] = { -1, -1 };
  static u64 s_btn_slot_mask[6] = { 0, 0, 0, 0, 0, 0 };
  static int s_move_active = 0;
  static int s_look_active = 0;
  static int s_look_recenter = 0;
  static float s_look_x = 820.0f;
  static float s_look_y = 330.0f;
  static u64 s_prev_held = 0;
  static int s_plus_armed = 0;
  static int s_minus_armed = 0;
  static int s_plus_tap_frames = 0;
  static int s_minus_tap_frames = 0;
  static int s_x_tap_frames = 0;
  static int s_zl_tap_frames = 0;
  static int s_zl_gap_frames = 0;
  static int s_zl_pending_rel = 0;
  static int s_virt_log_cnt = 0;
  static int s_ui_log_cnt = 0;
  static int s_pm_log_cnt = 0;

  uint32_t now_tick = __atomic_add_fetch(&g_nx_poll_tick, 1u, __ATOMIC_RELAXED);
  uint32_t hb = __atomic_load_n(&g_nx_ui_py_hb, __ATOMIC_RELAXED);
  int py_alive = (hb != 0 && (now_tick - hb) <= 90u);

  HfTouchPt cur[10];
  int cnt = 0;
  float sx = (float)g_win.width / 1280.0f;
  float sy = (float)g_win.height / 720.0f;

  /* 1. Real Switch capacitive multi-touch -> persistent slot IDs 0..1 */
  HidTouchScreenState ts;
  int raw_cnt = 0;
  if (hidGetTouchScreenStates(&ts, 1) > 0 && ts.count > 0) {
    raw_cnt = ts.count > 10 ? 10 : (int)ts.count;
  }
  for (int s = 0; s < 2; s++) {
    if (s_finger_slot_fid[s] < 0) continue;
    int alive = 0;
    for (int i = 0; i < raw_cnt; i++) {
      if ((int)ts.touches[i].finger_id == s_finger_slot_fid[s]) { alive = 1; break; }
    }
    if (!alive) s_finger_slot_fid[s] = -1;
  }
  for (int i = 0; i < raw_cnt && cnt < 2; i++) {
    int fid = (int)ts.touches[i].finger_id;
    int slot = -1;
    for (int s = 0; s < 2; s++) {
      if (s_finger_slot_fid[s] == fid) { slot = s; break; }
    }
    if (slot < 0) {
      for (int s = 0; s < 2; s++) {
        if (s_finger_slot_fid[s] < 0) { slot = s; s_finger_slot_fid[s] = fid; break; }
      }
    }
    if (slot >= 0) {
      cur[cnt].id = slot;
      cur[cnt].x = (float)ts.touches[i].x * sx;
      cur[cnt].y = (float)ts.touches[i].y * sy;
      cnt++;
    }
  }

  /* 2. Switch Joy-Con / Pro Controller -> virtual touch IDs 2..9 */
  if (pad_state) {
    const PadState *pad = (const PadState *)pad_state;
    u64 held = padGetButtons(pad);

    /* Left Stick (id=2) -> 2-phase anchored movement joystick (232, 534) */
    HidAnalogStickState ls = padGetStickPos(pad, 0);
    float lx = (float)ls.x / 32767.0f;
    float ly = -(float)ls.y / 32767.0f;
    float lmag = sqrtf(lx * lx + ly * ly);
    if (lmag > 0.15f) {
      float tx, ty;
      if (!s_move_active) {
        tx = 232.0f * sx;
        ty = 534.0f * sy;
        s_move_active = 1;
        if (s_virt_log_cnt < 10) {
          s_virt_log_cnt++;
          hf_log_printf("[ndk/input] virt_touch id=%d pos=(%.0f,%.0f) win=%dx%d\n",
                        2, tx, ty, g_win.width, g_win.height);
        }
      } else {
        float rmag = (lmag - 0.15f) / 0.85f;
        if (rmag > 1.0f) rmag = 1.0f;
        float nx = (lx / lmag) * rmag;
        float ny = (ly / lmag) * rmag;
        tx = (232.0f + nx * 105.0f) * sx;
        ty = (534.0f + ny * 105.0f) * sy;
      }
      if (cnt < 10) {
        cur[cnt].id = 2;
        cur[cnt].x = tx;
        cur[cnt].y = ty;
        cnt++;
      }
    } else {
      s_move_active = 0;
    }

    /* Right Stick (id=3) -> 360 camera look in safe empty zone [670..970] x [150..510] */
    HidAnalogStickState rs = padGetStickPos(pad, 1);
    float rx = (float)rs.x / 32767.0f;
    float ry = -(float)rs.y / 32767.0f;
    float rmag_raw = sqrtf(rx * rx + ry * ry);
    if (rmag_raw > 0.14f) {
      if (s_look_recenter) {
        /* Omit pointer 3 for 1 tick so UE4 releases before re-anchoring at center */
        s_look_recenter = 0;
        s_look_active = 0;
      } else {
        if (!s_look_active) {
          s_look_x = 820.0f;
          s_look_y = 330.0f;
          s_look_active = 1;
          if (s_virt_log_cnt < 10) {
            s_virt_log_cnt++;
            hf_log_printf("[ndk/input] virt_touch id=%d pos=(%.0f,%.0f) win=%dx%d\n",
                          3, s_look_x * sx, s_look_y * sy, g_win.width, g_win.height);
          }
        } else {
          float rmag = (rmag_raw - 0.14f) / 0.86f;
          if (rmag > 1.0f) rmag = 1.0f;
          float curve = rmag * sqrtf(rmag);
          s_look_x += (rx / rmag_raw) * curve * 20.0f;
          s_look_y += (ry / rmag_raw) * curve * 13.0f;
          if (s_look_x < 670.0f || s_look_x > 970.0f ||
              s_look_y < 150.0f || s_look_y > 510.0f) {
            if (s_look_x < 670.0f) s_look_x = 670.0f;
            if (s_look_x > 970.0f) s_look_x = 970.0f;
            if (s_look_y < 150.0f) s_look_y = 150.0f;
            if (s_look_y > 510.0f) s_look_y = 510.0f;
            s_look_recenter = 1;
          }
        }
        if (cnt < 10) {
          cur[cnt].id = 3;
          cur[cnt].x = s_look_x * sx;
          cur[cnt].y = s_look_y * sy;
          cnt++;
        }
      }
    } else {
      s_look_active = 0;
      s_look_recenter = 0;
    }

    /* Chord-safe release-tap for Plus (Shop) & Minus (Settings).
     * Chords reserved by main.c: Plus+Minus = toggle FPS HUD, L+R+Plus = exit. */
    const u64 pressed = held & ~s_prev_held;
    const u64 released = s_prev_held & ~held;
    /* Hold ZL to ADS, release ZL to auto-cancel (mobile button at 1135,370 is tap-to-toggle). */
    if (pressed & HidNpadButton_ZL) {
      if (s_zl_tap_frames == 0 && s_zl_gap_frames == 0) {
        s_zl_tap_frames = 6;
      } else if (s_zl_pending_rel) {
        s_zl_pending_rel = 0;
      }
      if (s_ui_log_cnt < 40) {
        s_ui_log_cnt++;
        hf_log_printf("[ndk/ui] ZL down -> tap ADS (1135,370)\n");
      }
    }
    if (released & HidNpadButton_ZL) {
      if (s_zl_tap_frames > 0 || s_zl_gap_frames > 0) {
        s_zl_pending_rel = 1;
      } else {
        s_zl_tap_frames = 6;
      }
      if (s_ui_log_cnt < 40) {
        s_ui_log_cnt++;
        hf_log_printf("[ndk/ui] ZL up -> tap cancel ADS (1135,370)\n");
      }
    }
    const int hud_chord = ((held & HidNpadButton_Plus) && (held & HidNpadButton_Minus));
    const int exit_chord = ((held & HidNpadButton_L) && (held & HidNpadButton_R) &&
                            (held & HidNpadButton_Plus));
    if (hud_chord) {
      s_plus_armed = 0;
      s_minus_armed = 0;
    } else {
      if (exit_chord) s_plus_armed = 0;
      if ((pressed & HidNpadButton_Plus) && !(held & HidNpadButton_Minus) &&
          !((held & HidNpadButton_L) && (held & HidNpadButton_R))) {
        s_plus_armed = 1;
      }
      if ((pressed & HidNpadButton_Minus) && !(held & HidNpadButton_Plus)) {
        s_minus_armed = 1;
      }
    }
    if (released & HidNpadButton_Plus) {
      if (s_plus_armed) {
        if (py_alive) {
          __atomic_fetch_or(&g_nx_ui_evt, 1, __ATOMIC_ACQ_REL);
        } else {
          s_plus_tap_frames = 7;
        }
        if (s_pm_log_cnt < 40) {
          s_pm_log_cnt++;
          hf_log_printf("[ndk/ui] Plus -> %s\n", py_alive ? "py_evt" : "direct_tap(382,410)");
        }
      }
      s_plus_armed = 0;
    }
    if (released & HidNpadButton_Minus) {
      if (s_minus_armed) {
        if (py_alive) {
          __atomic_fetch_or(&g_nx_ui_evt, 2, __ATOMIC_ACQ_REL);
        } else {
          s_minus_tap_frames = 7;
        }
        if (s_pm_log_cnt < 40) {
          s_pm_log_cnt++;
          hf_log_printf("[ndk/ui] Minus -> %s\n", py_alive ? "py_evt" : "direct_tap(229,36)");
        }
      }
      s_minus_armed = 0;
    }

    if (pressed & HidNpadButton_X) {
      if (py_alive) {
        __atomic_fetch_or(&g_nx_ui_evt, 4, __ATOMIC_ACQ_REL);
      } else {
        s_x_tap_frames = 5;
      }
    }

    int tap_req = __atomic_exchange_n(&g_nx_tap_req, 0, __ATOMIC_ACQ_REL);
    if (tap_req) {
      if (tap_req & 1) s_plus_tap_frames = 7;
      if (tap_req & 2) s_minus_tap_frames = 7;
      if (tap_req & 4) s_x_tap_frames = 5;
      if (s_pm_log_cnt < 40) {
        s_pm_log_cnt++;
        hf_log_printf("[ndk/ui] tap_req=0x%x\n", tap_req);
      }
    }

    /* Dynamic 6-slot virtual buttons (IDs 4..9, exact pixel-verified 1280x720 HUD centers) */
    static const struct { u64 mask; float x, y; } kVirtBtns[] = {
      { HidNpadButton_ZR,     1095.0f, 505.0f }, /* Fire */
      { HidNpadButton_ZL,     1135.0f, 370.0f }, /* ADS / Iron-sight / Scope */
      { HidNpadButton_B,      1237.0f, 437.0f }, /* Jump */
      { HidNpadButton_StickR, 1237.0f, 551.0f }, /* Crouch */
      { HidNpadButton_X,       922.0f, 616.0f }, /* Switch weapon */
      { HidNpadButton_Y,      1035.0f, 640.0f }, /* Reload */
      { HidNpadButton_A,       758.0f, 636.0f }, /* Knife / Dao */
      { HidNpadButton_Plus,    382.0f, 410.0f }, /* Shop */
      { HidNpadButton_Minus,   229.0f,  36.0f }, /* Settings */
    };
    u64 active_mask = held & (HidNpadButton_ZR | HidNpadButton_B |
                              HidNpadButton_StickR | HidNpadButton_Y |
                              HidNpadButton_A);
    if (s_zl_tap_frames > 0) {
      active_mask |= HidNpadButton_ZL;
      s_zl_tap_frames--;
      if (s_zl_tap_frames == 0 && s_zl_pending_rel) {
        s_zl_gap_frames = 3;
      }
    } else if (s_zl_gap_frames > 0) {
      s_zl_gap_frames--;
      if (s_zl_gap_frames == 0 && s_zl_pending_rel) {
        s_zl_pending_rel = 0;
        s_zl_tap_frames = 6;
      }
    }
    if (s_x_tap_frames > 0) {
      active_mask |= HidNpadButton_X;
      s_x_tap_frames--;
    }
    if (s_plus_tap_frames > 0) {
      active_mask |= HidNpadButton_Plus;
      s_plus_tap_frames--;
    }
    if (s_minus_tap_frames > 0) {
      active_mask |= HidNpadButton_Minus;
      s_minus_tap_frames--;
    }
    for (int s = 0; s < 6; s++) {
      if (s_btn_slot_mask[s] && !(active_mask & s_btn_slot_mask[s])) {
        s_btn_slot_mask[s] = 0;
      }
    }
    for (size_t i = 0; i < sizeof(kVirtBtns) / sizeof(kVirtBtns[0]) && cnt < 10; i++) {
      u64 m = kVirtBtns[i].mask;
      if (!(active_mask & m)) continue;
      int slot = -1;
      int is_new = 0;
      for (int s = 0; s < 6; s++) {
        if (s_btn_slot_mask[s] == m) { slot = s; break; }
      }
      if (slot < 0) {
        for (int s = 0; s < 6; s++) {
          if (s_btn_slot_mask[s] == 0) {
            s_btn_slot_mask[s] = m;
            slot = s;
            is_new = 1;
            break;
          }
        }
      }
      if (slot >= 0) {
        float bx = kVirtBtns[i].x * sx;
        float by = kVirtBtns[i].y * sy;
        cur[cnt].id = 4 + slot;
        cur[cnt].x = bx;
        cur[cnt].y = by;
        cnt++;
        if (is_new && (m & (HidNpadButton_Plus | HidNpadButton_Minus)) &&
            s_pm_log_cnt < 40) {
          s_pm_log_cnt++;
          hf_log_printf("[ndk/ui] virt_btn mask=0x%llx id=%d pos=(%.0f,%.0f) win=%dx%d\n",
                        (unsigned long long)m, 4 + slot, bx, by, g_win.width, g_win.height);
        } else if (is_new && (m & (HidNpadButton_ZL | HidNpadButton_A)) &&
                   s_ui_log_cnt < 40) {
          s_ui_log_cnt++;
          hf_log_printf("[ndk/ui] virt_btn mask=0x%llx id=%d pos=(%.0f,%.0f) win=%dx%d\n",
                        (unsigned long long)m, 4 + slot, bx, by, g_win.width, g_win.height);
        } else if (is_new && s_virt_log_cnt < 10) {
          s_virt_log_cnt++;
          hf_log_printf("[ndk/input] virt_touch id=%d pos=(%.0f,%.0f) win=%dx%d\n",
                        4 + slot, bx, by, g_win.width, g_win.height);
        }
      }
    }
    s_prev_held = held;
  }

  emit_touch_diff(s_unified_prev, &s_unified_cnt, cur, cnt);
}

/* ---- AAssetManager ---- */
static void *shim_AAssetManager_fromJava(void *env, void *mgr) {
  (void)env; (void)mgr;
  return &g_am;
}

static void *shim_AAssetManager_open(void *mgr, const char *filename, int mode) {
  (void)mgr; (void)mode;
  if (!filename || !filename[0]) return NULL;

  uint64_t h = ndk_fnv1a(filename);
  mutexLock(&g_ndk_miss_lock);
  int cached_miss = (g_ndk_miss_ht[h & 4095u] == h);
  mutexUnlock(&g_ndk_miss_lock);
  if (cached_miss) return NULL;

  char rel[512], path[640];
  struct stat st;
  int found = 0;

  if (strncmp(filename, "sdmc:/", 6) == 0 || filename[0] == '/') {
    if (strncmp(filename, "/switch/", 8) == 0)
      snprintf(path, sizeof(path), "sdmc:%s", filename);
    else
      snprintf(path, sizeof(path), "%s", filename);
    if (stat(path, &st) == 0 && st.st_size >= 0) found = 1;
  }
  if (!found && g_assets_cnt > 0) {
    for (int i = 0; i < g_assets_cnt; i++) {
      if (strcmp(g_assets_names[i], filename) == 0) {
        snprintf(rel, sizeof(rel), "assets/%s", filename);
        hf_root_path(path, sizeof(path), rel);
        if (stat(path, &st) == 0 && st.st_size >= 0) found = 1;
        break;
      }
    }
  }
  if (!found && (strstr(filename, "obb") || strcmp(filename, "main.obb.png") == 0)) {
    const char *base = strrchr(filename, '/');
    snprintf(rel, sizeof(rel), "obb/%s", base ? base + 1 : filename);
    hf_root_path(path, sizeof(path), rel);
    if (stat(path, &st) == 0 && st.st_size >= 0) found = 1;
  }
  if (!found) {
    int check_files = 1;
    if (g_files_top_cnt > 0) {
      const char *slash = strchr(filename, '/');
      size_t tlen = slash ? (size_t)(slash - filename) : strlen(filename);
      check_files = 0;
      for (int i = 0; i < g_files_top_cnt; i++) {
        if (strlen(g_files_top[i]) == tlen && strncmp(g_files_top[i], filename, tlen) == 0) {
          check_files = 1;
          break;
        }
      }
    }
    if (check_files) {
      snprintf(rel, sizeof(rel), "files/%s", filename);
      hf_root_path(path, sizeof(path), rel);
      if (stat(path, &st) == 0 && st.st_size >= 0) found = 1;
    }
  }
  if (!found) {
    mutexLock(&g_ndk_miss_lock);
    g_ndk_miss_ht[h & 4095u] = h;
    mutexUnlock(&g_ndk_miss_lock);
    if (g_hf_cfg.log_jni) {
      const char *ext = strrchr(filename, '.');
      if (!(ext && strcmp(ext, ".ues") == 0)) {
        hf_log_printf("[ndk/MISS] AAssetManager_open(%s)\n", filename);
      }
    }
    return NULL;
  }

  HfAsset *a = (HfAsset *)calloc(1, sizeof(HfAsset));
  if (!a) return NULL;
  a->len = (size_t)st.st_size;
  a->pos = 0;
  a->buf = NULL; /* LAZY: never malloc a 2 GB OBB on open! */
  snprintf(a->path, sizeof(a->path), "%s", path);
  hf_log_printf("[ndk] AAssetManager_open(%s) -> %s (size=%zu)\n", filename, path, a->len);
  return a;
}

static void *shim_AAssetManager_openDir(void *mgr, const char *dirName) {
  (void)mgr;
  char rel[512], path[640];
  if (dirName && dirName[0])
    snprintf(rel, sizeof(rel), "assets/%s", dirName);
  else
    snprintf(rel, sizeof(rel), "assets");
  hf_root_path(path, sizeof(path), rel);
  DIR *d = opendir(path);
  if (!d) return NULL;
  HfAssetDir *ad = (HfAssetDir *)calloc(1, sizeof(HfAssetDir));
  if (!ad) { closedir(d); return NULL; }
  ad->dir = d;
  return ad;
}

static const char *shim_AAssetDir_getNextFileName(void *adp) {
  HfAssetDir *ad = (HfAssetDir *)adp;
  if (!ad || !ad->dir) return NULL;
  struct dirent *ent;
  while ((ent = readdir(ad->dir)) != NULL) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
      continue;
    snprintf(ad->last, sizeof(ad->last), "%s", ent->d_name);
    return ad->last;
  }
  return NULL;
}

static void shim_AAssetDir_close(void *adp) {
  HfAssetDir *ad = (HfAssetDir *)adp;
  if (!ad) return;
  if (ad->dir) closedir(ad->dir);
  free(ad);
}

static const void *shim_AAsset_getBuffer(void *ap) {
  HfAsset *a = (HfAsset *)ap;
  if (!a) return NULL;
  if (!a->buf && a->len > 0) {
    if (a->len > (64u * 1024u * 1024u)) {
      hf_log_printf("[ndk/ERR] AAsset_getBuffer refused huge asset %s (%zu B)\n", a->path, a->len);
      return NULL;
    }
    FILE *fp = fopen(a->path, "rb");
    if (!fp) return NULL;
    a->buf = (uint8_t *)malloc(a->len);
    if (!a->buf || fread(a->buf, 1, a->len, fp) != a->len) {
      free(a->buf); a->buf = NULL;
      fclose(fp);
      return NULL;
    }
    fclose(fp);
  }
  return a->buf;
}

static long shim_AAsset_getLength(void *ap) {
  HfAsset *a = (HfAsset *)ap;
  return a ? (long)a->len : 0;
}

static long shim_AAsset_getRemainingLength(void *ap) {
  HfAsset *a = (HfAsset *)ap;
  return (a && a->len >= a->pos) ? (long)(a->len - a->pos) : 0;
}

static int shim_AAsset_read(void *ap, void *buf, size_t count) {
  HfAsset *a = (HfAsset *)ap;
  if (!a || !buf || count == 0) return 0;
  hf_log_printf("[ndk] AAsset_read(%s, pos=%zu, n=%zu)\n", a->path, a->pos, count);
  if (a->pos >= a->len) return 0;
  size_t rem = a->len - a->pos;
  if (count > rem) count = rem;
  if (a->buf) {
    memcpy(buf, a->buf + a->pos, count);
    a->pos += count;
    return (int)count;
  }
  FILE *fp = fopen(a->path, "rb");
  if (!fp) return -1;
  fseeko(fp, (off_t)a->pos, SEEK_SET);
  size_t got = fread(buf, 1, count, fp);
  fclose(fp);
  a->pos += got;
  return (int)got;
}

static off_t shim_AAsset_seek(void *ap, off_t offset, int whence) {
  HfAsset *a = (HfAsset *)ap;
  if (!a) return -1;
  int64_t np = (int64_t)a->pos;
  if (whence == SEEK_SET) np = (int64_t)offset;
  else if (whence == SEEK_CUR) np += (int64_t)offset;
  else if (whence == SEEK_END) np = (int64_t)a->len + (int64_t)offset;
  if (np < 0) return -1;
  a->pos = (size_t)np;
  return (off_t)a->pos;
}

static int shim_AAsset_openFileDescriptor(void *ap, off_t *outStart, off_t *outLen) {
  HfAsset *a = (HfAsset *)ap;
  if (!a) return -1;
  int fd = open(a->path, O_RDONLY);
  if (fd < 0) {
    hf_log_printf("[ndk/ERR] AAsset_openFileDescriptor(%s) open failed!\n", a->path);
    return -1;
  }
  if (outStart) *outStart = 0;
  if (outLen) *outLen = (off_t)a->len;
  hf_log_printf("[ndk] AAsset_openFileDescriptor(%s) -> fd=%d len=%lld\n",
                a->path, fd, (long long)a->len);
  return fd;
}

static void shim_AAsset_close(void *ap) {
  HfAsset *a = (HfAsset *)ap;
  if (!a) return;
  free(a->buf);
  free(a);
}

/* ---- AConfiguration ---- */
static void *shim_AConfiguration_new(void) {
  HfConfigNdk *c = (HfConfigNdk *)calloc(1, sizeof(HfConfigNdk));
  if (c) c->sdk_version = 30;
  return c;
}
static void shim_AConfiguration_delete(void *c) { free(c); }
static void shim_AConfiguration_fromAssetManager(void *c, void *am) { (void)c; (void)am; }
static void shim_AConfiguration_getLanguage(void *c, char *out) { (void)c; if (out) { out[0] = 'e'; out[1] = 'n'; } }
static void shim_AConfiguration_getCountry(void *c, char *out) { (void)c; if (out) { out[0] = 'U'; out[1] = 'S'; } }
static int32_t shim_AConfiguration_getSdkVersion(void *c) { (void)c; return 30; }

/* ---- ALooper ---- */
#define HF_MAX_LOOPER_FDS 16
static struct {
  int        in_use;
  int        fd;
  int        ident;
  int        events;
  HfLooperCb cb;
  void      *data;
} g_looper_fds[HF_MAX_LOOPER_FDS];

static void *shim_ALooper_prepare(int opts) { (void)opts; return &g_looper; }
static void shim_ALooper_acquire(void *l) { (void)l; }
static void shim_ALooper_release(void *l) { (void)l; }
static int shim_ALooper_addFd(void *l, int fd, int ident, int ev, void *cb, void *data) {
  (void)l;
  for (int i = 0; i < HF_MAX_LOOPER_FDS; i++) {
    if (g_looper_fds[i].in_use && g_looper_fds[i].fd == fd) {
      g_looper_fds[i].ident = ident;
      g_looper_fds[i].events = ev;
      g_looper_fds[i].cb = (HfLooperCb)cb;
      g_looper_fds[i].data = data;
      return 1;
    }
  }
  for (int i = 0; i < HF_MAX_LOOPER_FDS; i++) {
    if (!g_looper_fds[i].in_use) {
      g_looper_fds[i].in_use = 1;
      g_looper_fds[i].fd = fd;
      g_looper_fds[i].ident = ident;
      g_looper_fds[i].events = ev;
      g_looper_fds[i].cb = (HfLooperCb)cb;
      g_looper_fds[i].data = data;
      hf_log_printf("[ndk] ALooper_addFd(fd=0x%x, ident=%d, data=%p)\n", fd, ident, data);
      return 1;
    }
  }
  return -1;
}
static int shim_ALooper_pollAll(int timeoutMs, int *outFd, int *outEvents, void **outData) {
  int waited = 0;
  int max_wait = (timeoutMs < 0) ? 16 : (timeoutMs > 16 ? 16 : timeoutMs);
  for (;;) {
    for (int i = 0; i < HF_MAX_LOOPER_FDS; i++) {
      if (!g_looper_fds[i].in_use) continue;
      if (hf_fakefd_available(g_looper_fds[i].fd) > 0) {
        if (g_looper_fds[i].cb) {
          g_looper_fds[i].cb(g_looper_fds[i].fd, 1, g_looper_fds[i].data);
          continue;
        }
        if (outFd) *outFd = g_looper_fds[i].fd;
        if (outEvents) *outEvents = 1; /* ALOOPER_EVENT_INPUT */
        if (outData) *outData = g_looper_fds[i].data;
        {
          static int s_lcnt = 0;
          if (s_lcnt++ < 20)
            hf_log_printf("[ndk] ALooper_pollAll -> ident=%d fd=0x%x\n", g_looper_fds[i].ident, g_looper_fds[i].fd);
        }
        return g_looper_fds[i].ident;
      }
    }
    mutexLock(&g_inq.lock);
    int has_in = (g_inq.head != g_inq.tail);
    mutexUnlock(&g_inq.lock);
    if (has_in) {
      if (g_inq.looper_cb) {
        g_inq.looper_cb(-1, 1, g_inq.looper_data);
        continue;
      }
      if (outFd) *outFd = -1;
      if (outEvents) *outEvents = 1;
      if (outData) *outData = g_inq.looper_data;
      return g_inq.looper_ident ? g_inq.looper_ident : 2; /* LOOPER_ID_INPUT */
    }
    if (waited >= max_wait) break;
    svcSleepThread(2000000ULL); /* 2 ms poll slice */
    waited += 2;
  }
  return -3; /* ALOOPER_POLL_TIMEOUT */
}
static void shim_ALooper_wake(void *l) { (void)l; }

/* ---- ANativeWindow / ANativeActivity ---- */
static void shim_ANativeWindow_acquire(void *w) { (void)w; }
static void shim_ANativeWindow_release(void *w) { (void)w; }
static int32_t shim_ANativeWindow_getWidth(void *w)  { (void)w; return g_win.width; }
static int32_t shim_ANativeWindow_getHeight(void *w) { (void)w; return g_win.height; }
static int32_t shim_ANativeWindow_setBuffersGeometry(void *w, int32_t rw, int32_t rh, int32_t fmt) {
  (void)w; (void)rw; (void)rh;
  /* Keep ANativeWindow locked to full swapchain dimensions so UE4 mcsf_game < 1.0
   * doesn't clip the right edge of the 1280x720 framebuffer. */
  g_win.width  = screen_width > 0 ? screen_width : 1280;
  g_win.height = screen_height > 0 ? screen_height : 720;
  if (fmt > 0) g_win.format = fmt;
  return 0;
}
static void shim_ANativeActivity_setWindowFormat(void *a, int32_t fmt) { (void)a; g_win.format = fmt; }

/* ---- AInputQueue / AInputEvent ---- */
static void shim_AInputQueue_attachLooper(void *q, void *l, int ident, void *cb, void *data) {
  HfInputQueue *iq = (HfInputQueue *)q;
  if (iq) {
    iq->looper = (HfLooper *)l;
    iq->looper_ident = ident;
    iq->looper_cb = (HfLooperCb)cb;
    iq->looper_data = data;
  }
}
static void shim_AInputQueue_detachLooper(void *q) {
  HfInputQueue *iq = (HfInputQueue *)q;
  if (iq) {
    iq->looper = NULL;
    iq->looper_cb = NULL;
    iq->looper_data = NULL;
  }
}
static int32_t shim_AInputQueue_getEvent(void *q, void **outEvent) {
  HfInputQueue *iq = (HfInputQueue *)q;
  if (!iq) return -1;
  mutexLock(&iq->lock);
  if (iq->head == iq->tail) {
    mutexUnlock(&iq->lock);
    return -1;
  }
  static HfInputEvent cur;
  cur = iq->q[iq->tail];
  iq->tail = (iq->tail + 1) & 127;
  mutexUnlock(&iq->lock);
  if (outEvent) *outEvent = &cur;
  return 0;
}
static int32_t shim_AInputQueue_preDispatchEvent(void *q, void *ev) { (void)q; (void)ev; return 0; }
static void shim_AInputQueue_finishEvent(void *q, void *ev, int handled) { (void)q; (void)ev; (void)handled; }

static int32_t shim_AInputEvent_getType(const void *e)     { return e ? ((const HfInputEvent *)e)->type : 0; }
static int32_t shim_AInputEvent_getSource(const void *e)   { return e ? ((const HfInputEvent *)e)->source : 0; }
static int32_t shim_AInputEvent_getDeviceId(const void *e) { return e ? ((const HfInputEvent *)e)->device_id : 0; }
static int32_t shim_AKeyEvent_getAction(const void *e)     { return e ? ((const HfInputEvent *)e)->action : 0; }
static int32_t shim_AKeyEvent_getFlags(const void *e)      { return e ? ((const HfInputEvent *)e)->flags : 0; }
static int32_t shim_AKeyEvent_getKeyCode(const void *e)    { return e ? ((const HfInputEvent *)e)->key_code : 0; }
static int32_t shim_AKeyEvent_getMetaState(const void *e)  { return e ? ((const HfInputEvent *)e)->meta_state : 0; }
static int32_t shim_AMotionEvent_getAction(const void *e)      { return e ? ((const HfInputEvent *)e)->action : 0; }
static int32_t shim_AMotionEvent_getButtonState(const void *e) { return e ? ((const HfInputEvent *)e)->button_state : 0; }
static size_t  shim_AMotionEvent_getPointerCount(const void *e){ return e ? (size_t)((const HfInputEvent *)e)->pointer_count : 0; }
static int32_t shim_AMotionEvent_getPointerId(const void *e, size_t idx) {
  return (e && idx < 10) ? ((const HfInputEvent *)e)->pointer_id[idx] : 0;
}
static float shim_AMotionEvent_getX(const void *e, size_t idx) {
  return (e && idx < 10) ? ((const HfInputEvent *)e)->x[idx] : 0.0f;
}
static float shim_AMotionEvent_getY(const void *e, size_t idx) {
  return (e && idx < 10) ? ((const HfInputEvent *)e)->y[idx] : 0.0f;
}
static float shim_AMotionEvent_getAxisValue(const void *e, int32_t axis, size_t idx) {
  if (!e) return 0.0f;
  const HfInputEvent *ev = (const HfInputEvent *)e;
  if (axis >= 0 && axis < 24) {
    if (ev->source == 0x1000010 /* JOYSTICK */) return ev->axes[axis];
    if (idx == 0 && axis == 0) return ev->x[0];
    if (idx == 0 && axis == 1) return ev->y[0];
    return ev->axes[axis];
  }
  return 0.0f;
}

void *hf_ndk_resolve(const char *name) {
  if (!name || name[0] != 'A') return NULL;
  static const struct { const char *n; void *fn; } kNdk[] = {
      { "AAssetDir_close",                 (void *)shim_AAssetDir_close },
      { "AAssetDir_getNextFileName",       (void *)shim_AAssetDir_getNextFileName },
      { "AAssetManager_fromJava",          (void *)shim_AAssetManager_fromJava },
      { "AAssetManager_open",              (void *)shim_AAssetManager_open },
      { "AAssetManager_openDir",           (void *)shim_AAssetManager_openDir },
      { "AAsset_close",                    (void *)shim_AAsset_close },
      { "AAsset_getBuffer",                (void *)shim_AAsset_getBuffer },
      { "AAsset_getLength",                (void *)shim_AAsset_getLength },
      { "AAsset_getRemainingLength",       (void *)shim_AAsset_getRemainingLength },
      { "AAsset_openFileDescriptor",       (void *)shim_AAsset_openFileDescriptor },
      { "AAsset_openFileDescriptor64",     (void *)shim_AAsset_openFileDescriptor },
      { "AAsset_read",                     (void *)shim_AAsset_read },
      { "AAsset_seek",                     (void *)shim_AAsset_seek },
      { "AConfiguration_delete",           (void *)shim_AConfiguration_delete },
      { "AConfiguration_fromAssetManager", (void *)shim_AConfiguration_fromAssetManager },
      { "AConfiguration_getCountry",       (void *)shim_AConfiguration_getCountry },
      { "AConfiguration_getLanguage",      (void *)shim_AConfiguration_getLanguage },
      { "AConfiguration_getSdkVersion",    (void *)shim_AConfiguration_getSdkVersion },
      { "AConfiguration_new",              (void *)shim_AConfiguration_new },
      { "AInputEvent_getDeviceId",         (void *)shim_AInputEvent_getDeviceId },
      { "AInputEvent_getSource",           (void *)shim_AInputEvent_getSource },
      { "AInputEvent_getType",             (void *)shim_AInputEvent_getType },
      { "AInputQueue_attachLooper",        (void *)shim_AInputQueue_attachLooper },
      { "AInputQueue_detachLooper",        (void *)shim_AInputQueue_detachLooper },
      { "AInputQueue_finishEvent",         (void *)shim_AInputQueue_finishEvent },
      { "AInputQueue_getEvent",            (void *)shim_AInputQueue_getEvent },
      { "AInputQueue_preDispatchEvent",    (void *)shim_AInputQueue_preDispatchEvent },
      { "AKeyEvent_getAction",             (void *)shim_AKeyEvent_getAction },
      { "AKeyEvent_getFlags",              (void *)shim_AKeyEvent_getFlags },
      { "AKeyEvent_getKeyCode",            (void *)shim_AKeyEvent_getKeyCode },
      { "AKeyEvent_getMetaState",          (void *)shim_AKeyEvent_getMetaState },
      { "ALooper_acquire",                 (void *)shim_ALooper_acquire },
      { "ALooper_addFd",                   (void *)shim_ALooper_addFd },
      { "ALooper_pollAll",                 (void *)shim_ALooper_pollAll },
      { "ALooper_prepare",                 (void *)shim_ALooper_prepare },
      { "ALooper_release",                 (void *)shim_ALooper_release },
      { "ALooper_wake",                    (void *)shim_ALooper_wake },
      { "AMotionEvent_getAction",          (void *)shim_AMotionEvent_getAction },
      { "AMotionEvent_getAxisValue",       (void *)shim_AMotionEvent_getAxisValue },
      { "AMotionEvent_getButtonState",     (void *)shim_AMotionEvent_getButtonState },
      { "AMotionEvent_getPointerCount",    (void *)shim_AMotionEvent_getPointerCount },
      { "AMotionEvent_getPointerId",       (void *)shim_AMotionEvent_getPointerId },
      { "AMotionEvent_getX",               (void *)shim_AMotionEvent_getX },
      { "AMotionEvent_getY",               (void *)shim_AMotionEvent_getY },
      { "ANativeActivity_setWindowFormat", (void *)shim_ANativeActivity_setWindowFormat },
      { "ANativeWindow_acquire",           (void *)shim_ANativeWindow_acquire },
      { "ANativeWindow_getHeight",         (void *)shim_ANativeWindow_getHeight },
      { "ANativeWindow_getWidth",          (void *)shim_ANativeWindow_getWidth },
      { "ANativeWindow_release",           (void *)shim_ANativeWindow_release },
      { "ANativeWindow_setBuffersGeometry",(void *)shim_ANativeWindow_setBuffersGeometry },
      { NULL, NULL }
  };
  for (int i = 0; kNdk[i].n; i++) {
    if (strcmp(kNdk[i].n, name) == 0)
      return kNdk[i].fn;
  }
  return NULL;
}
