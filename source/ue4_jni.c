/* ue4_jni.c -- Complete fake JavaVM / JNIEnv / ANativeActivity bridge for UE4.25.
 * Handles UE4 GameActivity metadata, paths, OBB mount location, and cleanly
 * stubs all NetEase UniSDK / anti-cheat / Google Play / Firebase calls. */
#include "ue4_jni.h"
#include "android_ndk_shim.h"
#include "hf_config.h"
#include "hf_log.h"
#include "hf_media_player.h"
#include "hf_perf.h"
#include "hf_root.h"
#include "libc_shim.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

extern void hf_py_trace_rearm(int budget);
static uintptr_t g_ue4_base = 0;

/* Android ANativeActivityCallbacks (NDK native_activity.h layout, arm64) */
typedef struct HfNativeActivity {
  void *callbacks;
  void *vm;
  void *env;
  void *clazz;
  const char *internalDataPath;
  const char *externalDataPath;
  int32_t sdkVersion;
  void *instance;
  void *assetManager;
  const char *obbPath;
} HfNativeActivity;

typedef struct HfNativeActivityCallbacks {
  void (*onStart)(HfNativeActivity *);
  void (*onResume)(HfNativeActivity *);
  void *(*onSaveInstanceState)(HfNativeActivity *, size_t *);
  void (*onPause)(HfNativeActivity *);
  void (*onStop)(HfNativeActivity *);
  void (*onDestroy)(HfNativeActivity *);
  void (*onWindowFocusChanged)(HfNativeActivity *, int);
  void (*onNativeWindowCreated)(HfNativeActivity *, void *);
  void (*onNativeWindowResized)(HfNativeActivity *, void *);
  void (*onNativeWindowRedrawNeeded)(HfNativeActivity *, void *);
  void (*onNativeWindowDestroyed)(HfNativeActivity *, void *);
  void (*onInputQueueCreated)(HfNativeActivity *, void *);
  void (*onInputQueueDestroyed)(HfNativeActivity *, void *);
  void (*onContentRectChanged)(HfNativeActivity *, const void *);
  void (*onConfigurationChanged)(HfNativeActivity *);
  void (*onLowMemory)(HfNativeActivity *);
} HfNativeActivityCallbacks;

static void *g_jvm_vtable[16];
static void *g_env_vtable[256];
static void *g_fake_jvm = g_jvm_vtable;
static void *g_fake_env = g_env_vtable;

static HfNativeActivity          g_act;
static HfNativeActivityCallbacks g_cbs;
static char g_internal_path[640];
static char g_external_path[640];
static char g_obb_path[640];
static char g_obb_file[640];
static char g_native_lib_dir[640];

/* Simple tracked string objects so GetStringUTFChars works cleanly */
typedef struct { char magic[4]; char str[640]; } HfFakeStr;
static HfFakeStr *make_jstr(const char *s) {
  HfFakeStr *o = (HfFakeStr *)calloc(1, sizeof(HfFakeStr));
  if (!o) return NULL;
  memcpy(o->magic, "JSTR", 4);
  snprintf(o->str, sizeof(o->str), "%s", s ? s : "");
  return o;
}

static int is_jstr(const void *p) {
  return p && ((uintptr_t)p > 0x10000) && memcmp(p, "JSTR", 4) == 0;
}

/* Simple fake method ID table so Call*Method can respond to UE4 queries */
#define HF_MAX_MIDS 1024
typedef struct { char cls[96]; char name[96]; char sig[128]; } HfFakeMid;
static HfFakeMid g_mids[HF_MAX_MIDS];
static int g_num_mids = 1;

static void *alloc_mid(const char *cls, const char *name, const char *sig) {
  const char *cn = cls ? cls : "";
  const char *nn = name ? name : "";
  const char *sn = sig ? sig : "";
  int is_init = (strcmp(nn, "<init>") == 0);
  for (int i = 1; i < g_num_mids; i++) {
    if (strcmp(g_mids[i].name, nn) == 0 && strcmp(g_mids[i].sig, sn) == 0 &&
        (!is_init || strcmp(g_mids[i].cls, cn) == 0))
      return &g_mids[i];
  }
  if (g_num_mids >= HF_MAX_MIDS) {
    static int s_mid_warn = 0;
    if (!s_mid_warn) {
      s_mid_warn = 1;
      hf_log_printf("[jni/WARN] g_mids table FULL (%d)\n", HF_MAX_MIDS);
    }
    return &g_mids[1];
  }
  HfFakeMid *m = &g_mids[g_num_mids++];
  snprintf(m->cls, sizeof(m->cls), "%s", cn);
  snprintf(m->name, sizeof(m->name), "%s", nn);
  snprintf(m->sig, sizeof(m->sig), "%s", sn);
  return m;
}

static const char *mid_name(void *mid) {
  uintptr_t a = (uintptr_t)mid;
  if (a >= (uintptr_t)&g_mids[1] && a < (uintptr_t)&g_mids[HF_MAX_MIDS])
    return ((HfFakeMid *)mid)->name;
  return "";
}
static const char *mid_sig(void *mid) {
  uintptr_t a = (uintptr_t)mid;
  if (a >= (uintptr_t)&g_mids[1] && a < (uintptr_t)&g_mids[HF_MAX_MIDS])
    return ((HfFakeMid *)mid)->sig;
  return "";
}
static const char *mid_cls(void *mid) {
  uintptr_t a = (uintptr_t)mid;
  if (a >= (uintptr_t)&g_mids[1] && a < (uintptr_t)&g_mids[HF_MAX_MIDS])
    return ((HfFakeMid *)mid)->cls;
  return "";
}

#define HF_JOBJ_FRAME_INFO 0x48464649u /* 'HFFI' */
#define HF_JOBJ_VID_TRACK  0x48465654u /* 'HFVT' */
#define HF_JOBJ_DIRECT_BUF 0x48464442u /* 'HFDB' */
#define HF_JBYTEARR_MAGIC  0x48464241u /* 'HFBA' */

typedef struct {
  uint32_t magic;
  HfMpFrameUpdateInfo info;
} HfFakeFrameInfo;

typedef struct {
  uint32_t magic;
  int32_t index;
  int32_t bit_rate;
  int32_t width;
  int32_t height;
  float   frame_rate;
  float   frame_rate_raw;
  void   *mime_type;
  void   *display_name;
  void   *language;
} HfFakeVideoTrack;

typedef struct {
  uint32_t magic;
  void    *ptr;
  int64_t  cap;
} HfFakeDirectBuf;

typedef struct {
  uint32_t magic;
  int32_t  len;
  uint8_t *data;
} HfFakeByteArray;

static int is_mp_obj(const void *p) {
  return p && ((uintptr_t)p > 0x10000) && (*(const uint32_t *)p == HF_MP_MAGIC);
}
static HfFakeDirectBuf g_mp_dbuf = { HF_JOBJ_DIRECT_BUF, NULL, 0 };
static HfFakeFrameInfo g_mp_frame_info = { HF_JOBJ_FRAME_INFO, { 0, 0, 0, 1.0f, 0.0f, 1.0f, 0.0f } };
static HfMpNativeReadAtFn g_raw_mp_native_read_at = NULL;
static int32_t g_mp_read_adapter(void *env, void *thiz, int64_t pos, void *buf, int32_t off, int32_t size) {
  if (!g_raw_mp_native_read_at || !buf || size <= 0) return 0;
  HfFakeByteArray ba = { HF_JBYTEARR_MAGIC, size, (uint8_t *)buf + off };
  return g_raw_mp_native_read_at(env, thiz, pos, &ba, 0, size);
}

/* ---- JavaVM vtable ---- */
static int32_t jvm_destroy(void *vm) { (void)vm; return 0; }
static int32_t jvm_attach(void *vm, void **penv, void *args) {
  (void)vm; (void)args;
  if (penv) *penv = &g_fake_env;
  return 0;
}
static int32_t jvm_detach(void *vm) { (void)vm; return 0; }
static int32_t jvm_get_env(void *vm, void **penv, int32_t ver) {
  (void)vm; (void)ver;
  if (penv) *penv = &g_fake_env;
  return 0;
}

/* ---- JNIEnv vtable (standard JNI 1.6 slot indices) ---- */
static int32_t env_get_version(void *e) { (void)e; return 0x00010006; }
static void *env_find_class(void *e, const char *name) {
  (void)e;
  if (name && strstr(name, "MediaPlayer")) hf_log_printf("[jni] FindClass(%s)\n", name);
  hf_log_jni("FindClass(%s)\n", name ? name : "?");
  return make_jstr(name ? name : "java/lang/Object");
}
static int32_t env_exc_check(void *e) { (void)e; return 0; }
static void    env_exc_clear(void *e) { (void)e; }
static void   *env_exc_occurred(void *e) { (void)e; return NULL; }
static void   *env_new_global_ref(void *e, void *o) { (void)e; return o; }
static void    env_del_global_ref(void *e, void *o) { (void)e; (void)o; }
static void    env_del_local_ref(void *e, void *o)  { (void)e; (void)o; }
static void   *env_new_local_ref(void *e, void *o)  { (void)e; return o; }
static int32_t env_is_same_obj(void *e, void *a, void *b) { (void)e; return a == b; }
static int32_t env_get_java_vm(void *e, void **vm) { (void)e; if (vm) *vm = &g_fake_jvm; return 0; }

static void *env_get_method_id(void *e, void *cls, const char *name, const char *sig) {
  (void)e;
  const char *cn = is_jstr(cls) ? ((HfFakeStr *)cls)->str : "cls";
  hf_log_jni("GetMethodID(%s.%s %s)\n", cn, name ? name : "?", sig ? sig : "");
  return alloc_mid(cn, name, sig);
}
static void *env_get_static_method_id(void *e, void *cls, const char *name, const char *sig) {
  (void)e;
  const char *cn = is_jstr(cls) ? ((HfFakeStr *)cls)->str : "cls";
  hf_log_jni("GetStaticMethodID(%s.%s %s)\n", cn, name ? name : "?", sig ? sig : "");
  return alloc_mid(cn, name, sig);
}
static void *env_get_object_class(void *e, void *obj) {
  (void)e;
  return obj ? obj : make_jstr("java/lang/Object");
}
static void *env_get_field_id(void *e, void *cls, const char *name, const char *sig) {
  (void)e; (void)cls; (void)name; (void)sig;
  return alloc_mid("field", name, sig);
}
static void *env_get_object_field(void *e, void *obj, void *fid) {
  (void)e;
  const char *fn = mid_name(fid);
  if (obj && ((uintptr_t)obj > 0x10000) && (*(const uint32_t *)obj == HF_JOBJ_VID_TRACK)) {
    const HfFakeVideoTrack *vt = (const HfFakeVideoTrack *)obj;
    if (strcmp(fn, "MimeType") == 0) return vt->mime_type ? vt->mime_type : make_jstr("video/avc");
    if (strcmp(fn, "DisplayName") == 0) return vt->display_name ? vt->display_name : make_jstr("Video");
    if (strcmp(fn, "Language") == 0) return vt->language ? vt->language : make_jstr("und");
  }
  return make_jstr("");
}
static uint8_t env_get_boolean_field(void *e, void *obj, void *fid) {
  (void)e;
  const char *fn = mid_name(fid);
  if (obj && ((uintptr_t)obj > 0x10000) && (*(const uint32_t *)obj == HF_JOBJ_FRAME_INFO)) {
    const HfFakeFrameInfo *fi = (const HfFakeFrameInfo *)obj;
    if (strcmp(fn, "FrameReady") == 0) return fi->info.frame_ready;
    if (strcmp(fn, "RegionChanged") == 0) return fi->info.region_changed;
  }
  return 0;
}
static int32_t env_get_int_field(void *e, void *obj, void *fid) {
  (void)e;
  const char *fn = mid_name(fid);
  if (obj && ((uintptr_t)obj > 0x10000)) {
    uint32_t m = *(const uint32_t *)obj;
    if (m == HF_JOBJ_FRAME_INFO) {
      const HfFakeFrameInfo *fi = (const HfFakeFrameInfo *)obj;
      if (strcmp(fn, "CurrentPosition") == 0) return fi->info.current_pos_ms;
    } else if (m == HF_JOBJ_VID_TRACK) {
      const HfFakeVideoTrack *vt = (const HfFakeVideoTrack *)obj;
      if (strcmp(fn, "Index") == 0) return vt->index;
      if (strcmp(fn, "BitRate") == 0) return vt->bit_rate;
      if (strcmp(fn, "Width") == 0) return vt->width;
      if (strcmp(fn, "Height") == 0) return vt->height;
    }
  }
  return 0;
}
static int64_t env_get_long_field(void *e, void *obj, void *fid) {
  (void)e; (void)obj; (void)fid;
  return 0;
}
static float env_get_float_field(void *e, void *obj, void *fid) {
  (void)e;
  const char *fn = mid_name(fid);
  if (obj && ((uintptr_t)obj > 0x10000)) {
    uint32_t m = *(const uint32_t *)obj;
    if (m == HF_JOBJ_FRAME_INFO) {
      const HfFakeFrameInfo *fi = (const HfFakeFrameInfo *)obj;
      if (strcmp(fn, "UScale") == 0) return fi->info.u_scale;
      if (strcmp(fn, "UOffset") == 0) return fi->info.u_offset;
      if (strcmp(fn, "VScale") == 0) return fi->info.v_scale;
      if (strcmp(fn, "VOffset") == 0) return fi->info.v_offset;
    } else if (m == HF_JOBJ_VID_TRACK) {
      const HfFakeVideoTrack *vt = (const HfFakeVideoTrack *)obj;
      if (strcmp(fn, "FrameRate") == 0) return vt->frame_rate;
      if (strcmp(fn, "FrameRateRaw") == 0) return vt->frame_rate_raw;
    }
  }
  return 0.0f;
}
static void *env_new_object_v(void *e, void *cls, void *mid, va_list ap) {
  (void)e;
  const char *cn = is_jstr(cls) ? ((HfFakeStr *)cls)->str : mid_cls(mid);
  if (cn && strstr(cn, "MediaPlayer")) {
    hf_log_printf("[jni] NewObjectV(%s, %s)\n", cn, mid_sig(mid));
    int a0 = va_arg(ap, int);
    int a1 = va_arg(ap, int);
    int a2 = va_arg(ap, int);
    return hf_mp_create(a0, a1, a2);
  }
  return make_jstr(cn ? cn : "java/lang/Object");
}
static void *env_new_object(void *e, void *cls, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  void *r = env_new_object_v(e, cls, mid, ap);
  va_end(ap);
  return r;
}
static void *env_new_object_a(void *e, void *cls, void *mid, const uint64_t *args) {
  (void)e;
  const char *cn = is_jstr(cls) ? ((HfFakeStr *)cls)->str : mid_cls(mid);
  if (cn && strstr(cn, "MediaPlayer")) {
    hf_log_printf("[jni] NewObjectA(%s, %s)\n", cn, mid_sig(mid));
    int a0 = args ? (int)(args[0] & 0xFF) : 0;
    int a1 = args ? (int)(args[1] & 0xFF) : 0;
    int a2 = args ? (int)(args[2] & 0xFF) : 0;
    return hf_mp_create(a0, a1, a2);
  }
  return make_jstr(cn ? cn : "java/lang/Object");
}
static void *env_new_string(void *e, const uint16_t *unicode, int32_t len) {
  (void)e;
  char utf8[640];
  int o = 0;
  if (unicode && len > 0) {
    for (int32_t i = 0; i < len && o < (int)sizeof(utf8) - 4; i++) {
      uint16_t c = unicode[i];
      if (c < 0x80) {
        utf8[o++] = (char)c;
      } else if (c < 0x800) {
        utf8[o++] = (char)(0xC0 | (c >> 6));
        utf8[o++] = (char)(0x80 | (c & 0x3F));
      } else {
        utf8[o++] = (char)(0xE0 | (c >> 12));
        utf8[o++] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[o++] = (char)(0x80 | (c & 0x3F));
      }
    }
  }
  utf8[o] = '\0';
  return make_jstr(utf8);
}
static void *env_get_direct_buf_addr(void *e, void *buf) {
  (void)e;
  if (buf && ((uintptr_t)buf > 0x10000) && (*(const uint32_t *)buf == HF_JOBJ_DIRECT_BUF))
    return ((HfFakeDirectBuf *)buf)->ptr;
  return NULL;
}
static int64_t env_get_direct_buf_cap(void *e, void *buf) {
  (void)e;
  if (buf && ((uintptr_t)buf > 0x10000) && (*(const uint32_t *)buf == HF_JOBJ_DIRECT_BUF))
    return ((HfFakeDirectBuf *)buf)->cap;
  return 0;
}
static int8_t *env_get_byte_array_elements(void *e, void *arr, uint8_t *isCopy) {
  (void)e;
  if (isCopy) *isCopy = 0;
  if (arr && (*(const uint32_t *)arr == HF_JBYTEARR_MAGIC))
    return (int8_t *)((HfFakeByteArray *)arr)->data;
  return NULL;
}
static void env_release_byte_array_elements(void *e, void *arr, int8_t *elems, int32_t mode) {
  (void)e; (void)arr; (void)elems; (void)mode;
}
static void env_set_byte_array_region(void *e, void *arr, int32_t start, int32_t len, const int8_t *buf) {
  (void)e;
  if (!arr || !buf || len <= 0 || *(const uint32_t *)arr != HF_JBYTEARR_MAGIC) return;
  HfFakeByteArray *ba = (HfFakeByteArray *)arr;
  if (start < 0 || start >= ba->len || !ba->data) return;
  int32_t avail = ba->len - start;
  if (len > avail) len = avail;
  memcpy(ba->data + start, buf, (size_t)len);
}
static void *env_get_static_field_id(void *e, void *cls, const char *name, const char *sig) {
  (void)e;
  const char *cn = is_jstr(cls) ? ((HfFakeStr *)cls)->str : "cls";
  hf_log_jni("GetStaticFieldID(%s.%s %s)\n", cn, name ? name : "?", sig ? sig : "");
  return alloc_mid(cn, name, sig);
}
static void *env_get_static_object_field(void *e, void *cls, void *fid) {
  (void)e; (void)cls;
  const char *fn = mid_name(fid);
  hf_log_jni("GetStaticObjectField(%s)\n", fn);
  if (strcmp(fn, "MANUFACTURER") == 0 || strcmp(fn, "BRAND") == 0) return make_jstr("Nintendo");
  if (strcmp(fn, "MODEL") == 0) return make_jstr("Nintendo Switch");
  if (strcmp(fn, "HARDWARE") == 0 || strcmp(fn, "BOARD") == 0 || strcmp(fn, "DEVICE") == 0) return make_jstr("tegra210");
  if (strcmp(fn, "RELEASE") == 0) return make_jstr("11");
  if (strcmp(fn, "AUDIO_SERVICE") == 0) return make_jstr("audio");
  if (strcmp(fn, "PROPERTY_OUTPUT_SAMPLE_RATE") == 0) return make_jstr("android.media.property.OUTPUT_SAMPLE_RATE");
  if (strcmp(fn, "PROPERTY_OUTPUT_FRAMES_PER_BUFFER") == 0) return make_jstr("android.media.property.OUTPUT_FRAMES_PER_BUFFER");
  return make_jstr("");
}
static int32_t env_get_static_int_field(void *e, void *cls, void *fid) {
  (void)e; (void)cls;
  const char *fn = mid_name(fid);
  hf_log_jni("GetStaticIntField(%s)\n", fn);
  if (strcmp(fn, "SDK_INT") == 0 || strcmp(fn, "ANDROID_BUILD_VERSION") == 0) return 30;
  if (strcmp(fn, "STREAM_MUSIC") == 0) return 3;
  if (strcmp(fn, "MODE_NORMAL") == 0) return 0;
  return 0;
}

static void *env_new_string_utf(void *e, const char *bytes) {
  (void)e;
  return make_jstr(bytes ? bytes : "");
}
static const char *env_get_string_utf_chars(void *e, void *str, uint8_t *isCopy) {
  (void)e;
  if (isCopy) *isCopy = 0;
  if (is_jstr(str)) return ((HfFakeStr *)str)->str;
  return "";
}
static void env_release_string_utf_chars(void *e, void *str, const char *chars) {
  (void)e; (void)str; (void)chars;
}
static int32_t env_get_string_utf_len(void *e, void *str) {
  (void)e;
  return is_jstr(str) ? (int32_t)strlen(((HfFakeStr *)str)->str) : 0;
}

#define HF_JOBJARR_MAGIC 0x48464F41u /* 'HFOA' */
#define HF_JINTARR_MAGIC 0x48464941u /* 'HFIA' */
typedef struct { uint32_t magic; int32_t len; void **items; } HfFakeObjArray;
typedef struct { uint32_t magic; int32_t len; int32_t *items; } HfFakeIntArray;

static int32_t env_get_array_length(void *e, void *arr) {
  (void)e;
  if (!arr) return 0;
  uint32_t m = *(const uint32_t *)arr;
  if (m == HF_JOBJARR_MAGIC) return ((const HfFakeObjArray *)arr)->len;
  if (m == HF_JINTARR_MAGIC) return ((const HfFakeIntArray *)arr)->len;
  if (m == HF_JBYTEARR_MAGIC) return ((const HfFakeByteArray *)arr)->len;
  return 0;
}
static void *env_get_object_array_element(void *e, void *arr, int32_t idx) {
  (void)e;
  if (!arr || *(const uint32_t *)arr != HF_JOBJARR_MAGIC) return NULL;
  const HfFakeObjArray *oa = (const HfFakeObjArray *)arr;
  if (idx < 0 || idx >= oa->len || !oa->items) return NULL;
  return oa->items[idx];
}
static int32_t *env_get_int_array_elements(void *e, void *arr, uint8_t *isCopy) {
  (void)e;
  if (isCopy) *isCopy = 0;
  if (!arr || *(const uint32_t *)arr != HF_JINTARR_MAGIC) return NULL;
  return ((HfFakeIntArray *)arr)->items;
}
static void env_release_int_array_elements(void *e, void *arr, int32_t *elems, int32_t mode) {
  (void)e; (void)arr; (void)elems; (void)mode;
}
static void env_get_int_array_region(void *e, void *arr, int32_t start, int32_t len, int32_t *buf) {
  (void)e;
  if (!arr || !buf || len <= 0 || *(const uint32_t *)arr != HF_JINTARR_MAGIC) return;
  const HfFakeIntArray *ia = (const HfFakeIntArray *)arr;
  if (start < 0 || start >= ia->len || !ia->items) return;
  int32_t avail = ia->len - start;
  if (len > avail) len = avail;
  memcpy(buf, ia->items + start, (size_t)len * sizeof(int32_t));
}
static int32_t env_register_natives(void *e, void *cls, const void *methods, int32_t n) {
  (void)e; (void)cls; (void)methods;
  hf_log_jni("RegisterNatives(count=%d) -> OK\n", n);
  return 0;
}

typedef void (*InitHmdsFn)(void *env, void *thiz);
static InitHmdsFn g_native_init_hmds = NULL;

typedef void (*UniSdkCodeFn)(void *env, void *obj, int32_t code);
static UniSdkCodeFn g_unisdk_on_finish_init = NULL;
typedef void (*UniSdkVoidFn)(void *env, void *obj);
static UniSdkVoidFn g_unisdk_on_download_inited = NULL;
static int g_unisdk_inited = 0;

static int g_jni_py_left = 150;
static inline void jni_py_log(const char *mn) {
  if (!g_hf_py_trace || g_jni_py_left <= 0 || !mn) return;
  if (strcmp(mn, "currentThread") == 0 || strcmp(mn, "setName") == 0 ||
      strcmp(mn, "AndroidThunkJava_PushSensorEvents") == 0 ||
      strcmp(mn, "AndroidThunkJava_GetDeviceOrientation") == 0 ||
      strcmp(mn, "AndroidThunkJava_IsGamepadAttached") == 0 ||
      strcmp(mn, "AndroidThunkJava_GetMetaDataInt") == 0 ||
      strcmp(mn, "setPropStr") == 0 ||
      strcmp(mn, "setPropInt") == 0 ||
      strcmp(mn, "getPropStr") == 0) return;
  g_jni_py_left--;
  hf_log_printf("[jni/py] %s\n", mn);
}

static void *env_call_object_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e; (void)obj;
  const char *mn = mid_name(mid);
  hf_log_jni("CallObjectMethod(%s)\n", mn);
  jni_py_log(mn);
  if (strcmp(mn, "findClass") == 0 || strcmp(mn, "loadClass") == 0) {
    void *arg0 = va_arg(ap, void *);
    const char *cn = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    if (strstr(cn, "MediaPlayer")) hf_log_printf("[jni] ClassLoader.%s(%s)\n", mn, cn);
    return make_jstr(cn);
  }
  if (is_mp_obj(obj)) {
    HfMediaPlayer *mp = (HfMediaPlayer *)obj;
    if (strcmp(mn, "getVideoLastFrameData") == 0) {
      void *p = NULL; int64_t cap = 0;
      if (hf_mp_get_video_last_frame_data(mp, &p, &cap)) {
        g_mp_dbuf.ptr = p;
        g_mp_dbuf.cap = cap;
        return &g_mp_dbuf;
      }
      return NULL;
    }
    if (strcmp(mn, "updateVideoFrame") == 0) {
      int32_t ext_tex = va_arg(ap, int32_t);
      hf_mp_update_video_frame(mp, ext_tex, &g_mp_frame_info.info);
      return &g_mp_frame_info;
    }
    if (strcmp(mn, "GetVideoTracks") == 0) {
      static HfFakeVideoTrack s_vt;
      static void *s_vt_items[1];
      static HfFakeObjArray s_vt_arr = { HF_JOBJARR_MAGIC, 1, s_vt_items };
      memset(&s_vt, 0, sizeof(s_vt));
      s_vt.magic = HF_JOBJ_VID_TRACK;
      s_vt.index = 0;
      s_vt.width = hf_mp_get_video_width(mp);
      s_vt.height = hf_mp_get_video_height(mp);
      s_vt.frame_rate = hf_mp_get_frame_rate(mp);
      s_vt.frame_rate_raw = s_vt.frame_rate;
      s_vt.mime_type = make_jstr("video/avc");
      s_vt.display_name = make_jstr("Video");
      s_vt.language = make_jstr("und");
      s_vt_items[0] = &s_vt;
      return &s_vt_arr;
    }
    if (strcmp(mn, "GetAudioTracks") == 0 || strcmp(mn, "GetCaptionTracks") == 0) {
      static HfFakeObjArray s_empty = { HF_JOBJARR_MAGIC, 0, NULL };
      return &s_empty;
    }
  }
  if (strstr(mn, "ExternalStoragePath") || strstr(mn, "ExternalFilePath") ||
      strstr(mn, "getExternalFilesDir") || strstr(mn, "getExternalStorageDirectory") ||
      strstr(mn, "GetFontDirectory") || strcmp(mn, "getPath") == 0)
    return make_jstr(g_external_path);
  if (strstr(mn, "InternalFilePath"))
    return make_jstr(g_internal_path);
  if (strstr(mn, "ObbFilePath"))
    return make_jstr(g_obb_path);
  if (strstr(mn, "PackageName"))
    return make_jstr("com.zuzong.thienkhai.offline.v3");
  if (strstr(mn, "NativeLibraryDir"))
    return make_jstr(g_native_lib_dir);
  if (strstr(mn, "DeviceMake"))
    return make_jstr("Nintendo");
  if (strstr(mn, "DeviceModel"))
    return make_jstr("Nintendo Switch");
  if (strstr(mn, "AndroidVersion"))
    return make_jstr("11");
  if (strstr(mn, "GetAssetManager"))
    return hf_ndk_get_asset_manager();
  if (strcmp(mn, "getSystemService") == 0)
    return make_jstr("android/media/AudioManager");
  if (strcmp(mn, "getApplicationContext") == 0 || strcmp(mn, "getApplication") == 0)
    return g_act.clazz;
  if (strcmp(mn, "getPropStr") == 0) {
    static int s_prop_cnt = 0;
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    if (s_prop_cnt++ < 5) hf_log_printf("[jni/prop] getPropStr(\"%s\")\n", key);
    return make_jstr("");
  }
  if (strstr(mn, "GetSupportedNativeDisplayRefreshRates")) {
    static int32_t s_rates[1] = { 60 };
    static HfFakeIntArray s_rate_arr = { HF_JINTARR_MAGIC, 1, s_rates };
    return &s_rate_arr;
  }
  if (strcmp(mn, "getProperty") == 0) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    if (strstr(key, "SAMPLE_RATE")) return make_jstr("48000");
    if (strstr(key, "FRAMES_PER_BUFFER")) return make_jstr("256");
    return make_jstr("");
  }
  if (strstr(mn, "GetMetaDataString")) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    hf_log_printf("[jni] GetMetaDataString(%s)\n", key);
    if (strstr(key, "ProjectName")) return make_jstr("MF");
    if (strstr(key, "CookedFlavors")) return make_jstr("ASTC");
    if (strstr(key, "EngineVersion")) return make_jstr("4.25.0");
    if (strstr(key, "EngineBranch")) return make_jstr("++UE4+Release-4.25-6");
    if (strstr(key, "displaymetrics.dpi")) return make_jstr("240.0,240.0,240.0");
    return make_jstr("");
  }
  return make_jstr("");
}
static void *env_call_object_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  void *r = env_call_object_method_v(e, obj, mid, ap);
  va_end(ap);
  return r;
}

static uint8_t env_call_boolean_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e;
  const char *mn = mid_name(mid);
  hf_log_jni("CallBooleanMethod(%s)\n", mn);
  jni_py_log(mn);
  if (is_mp_obj(obj)) {
    HfMediaPlayer *mp = (HfMediaPlayer *)obj;
    if (strcmp(mn, "isLooping") == 0) return (uint8_t)hf_mp_is_looping(mp);
    if (strcmp(mn, "isPlaying") == 0) return (uint8_t)hf_mp_is_playing(mp);
    if (strcmp(mn, "isPrepared") == 0) return (uint8_t)hf_mp_is_prepared(mp);
    if (strcmp(mn, "isBuffering") == 0) return (uint8_t)hf_mp_is_buffering(mp);
    if (strcmp(mn, "didComplete") == 0) return (uint8_t)hf_mp_did_complete(mp);
    if (strcmp(mn, "didResolutionChange") == 0) return (uint8_t)hf_mp_did_resolution_change(mp);
    if (strcmp(mn, "getVideoLastFrame") == 0) {
      int32_t dest_tex = va_arg(ap, int32_t);
      return (uint8_t)hf_mp_get_video_last_frame(mp, dest_tex);
    }
    if (strcmp(mn, "setDataSourceURL") == 0 || strcmp(mn, "setDataSourceURLWithoutHttpCheck") == 0) {
      static int s_ds_log = 0;
      void *arg0 = va_arg(ap, void *);
      const char *url = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
      int ok = hf_mp_set_data_source_url(mp, url);
      if (!ok || s_ds_log++ < 4) hf_log_printf("[jni] MediaPlayer14.%s(\"%s\") -> %d\n", mn, url, ok);
      return (uint8_t)ok;
    }
    if (strcmp(mn, "setDataSourceArchive") == 0) {
      static int s_dsa_log = 0;
      int64_t off = va_arg(ap, int64_t);
      int64_t sz  = va_arg(ap, int64_t);
      int ok = hf_mp_set_data_source_archive(mp, &g_fake_env, obj, off, sz);
      if (!ok || s_dsa_log++ < 4) hf_log_printf("[jni] MediaPlayer14.setDataSourceArchive(off=%lld sz=%lld) -> %d\n", (long long)off, (long long)sz, ok);
      return (uint8_t)ok;
    }
    if (strcmp(mn, "setDataSource") == 0) {
      static int s_dsf_log = 0;
      const char *sig = mid_sig(mid);
      if (sig && strstr(sig, "AssetManager")) {
        (void)va_arg(ap, void *); /* assetMgr */
        void *arg1 = va_arg(ap, void *);
        int64_t off = va_arg(ap, int64_t);
        int64_t len = va_arg(ap, int64_t);
        const char *path = is_jstr(arg1) ? ((HfFakeStr *)arg1)->str : "";
        int ok = hf_mp_set_data_source_file(mp, path, off, len);
        if (!ok || s_dsf_log++ < 4) hf_log_printf("[jni] MediaPlayer14.setDataSource(asset,\"%s\",off=%lld,len=%lld) -> %d\n", path, (long long)off, (long long)len, ok);
        return (uint8_t)ok;
      } else {
        void *arg0 = va_arg(ap, void *);
        int64_t off = va_arg(ap, int64_t);
        int64_t len = va_arg(ap, int64_t);
        const char *path = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
        int ok = hf_mp_set_data_source_file(mp, path, off, len);
        if (!ok || s_dsf_log++ < 4) hf_log_printf("[jni] MediaPlayer14.setDataSource(\"%s\",off=%lld,len=%lld) -> %d\n", path, (long long)off, (long long)len, ok);
        return (uint8_t)ok;
      }
    }
  }
  if (strcmp(mn, "checkPermission") == 0 || strcmp(mn, "CheckPermission") == 0) return 1;
  if (strcmp(mn, "isInit") == 0) return (uint8_t)g_unisdk_inited;
  if (strstr(mn, "GetMetaDataBoolean")) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    hf_log_printf("[jni] GetMetaDataBoolean(%s)\n", key);
    if (strstr(key, "bSupportsVulkan")) return 0; /* FORCE OpenGL ES 3.1 -> deko3d! */
    if (strstr(key, "bUseExternalFilesDir")) return 1;
    if (strstr(key, "bHasOBBFiles")) return 1;
    if (strstr(key, "bPackageDataInsideApk")) return 1;
    if (strstr(key, "bVerifyOBBOnStartUp")) return 0;
    return 0;
  }
  if (strstr(mn, "IsObbInAPK")) return 1;
  if (strstr(mn, "HasMetaDataKey")) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    int has = 0;
    if (strstr(key, "ProjectName") ||
        strstr(key, "CookedFlavors") ||
        strstr(key, "EngineVersion") ||
        strstr(key, "EngineBranch") ||
        strstr(key, "bSupportsVulkan") ||
        strstr(key, "bUseExternalFilesDir") ||
        strstr(key, "bHasOBBFiles") ||
        strstr(key, "bPackageDataInsideApk") ||
        strstr(key, "bVerifyOBBOnStartUp") ||
        strstr(key, "displaymetrics.dpi")) {
      has = 1;
    }
    hf_log_printf("[jni] HasMetaDataKey(%s) -> %d\n", key, has);
    return (uint8_t)has;
  }
  return 0;
}
static uint8_t env_call_boolean_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  uint8_t r = env_call_boolean_method_v(e, obj, mid, ap);
  va_end(ap);
  return r;
}

static int32_t env_call_int_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e;
  const char *mn = mid_name(mid);
  jni_py_log(mn);
  if (is_mp_obj(obj)) {
    HfMediaPlayer *mp = (HfMediaPlayer *)obj;
    if (strcmp(mn, "getDuration") == 0) return hf_mp_get_duration(mp);
    if (strcmp(mn, "getCurrentPosition") == 0) return hf_mp_get_current_position(mp);
    if (strcmp(mn, "getVideoWidth") == 0) return hf_mp_get_video_width(mp);
    if (strcmp(mn, "getVideoHeight") == 0) return hf_mp_get_video_height(mp);
    if (strcmp(mn, "getExternalTextureId") == 0) return hf_mp_get_external_tex_id(mp);
  }
  if (strstr(mn, "GetNativeDisplayRefreshRate")) return 60;
  if (strstr(mn, "DepthBufferPreference")) return 0;
  if (strstr(mn, "GetAndroidVersion")) return 30;
  if (strstr(mn, "GetTotalMemory")) return 2048;
  if (strstr(mn, "GetMetaDataInt")) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    if (strcmp(key, "ue4.getUsedMemory") == 0) {
      const HfPerfStats *st = hf_perf_latest();
      return (int32_t)(st ? st->heap_used_mb : 0);
    }
    hf_log_printf("[jni] GetMetaDataInt(%s)\n", key);
    return 0;
  }
  if (strstr(mn, "show"))
    hf_log_printf("[jni] CallIntMethod(%s)\n", mn);
  return 0;
}
static int32_t env_call_int_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  int32_t r = env_call_int_method_v(e, obj, mid, ap);
  va_end(ap);
  return r;
}

static float env_call_float_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e; (void)obj;
  const char *mn = mid_name(mid);
  if (strstr(mn, "GetMetaDataFloat")) {
    void *arg0 = va_arg(ap, void *);
    const char *key = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "";
    hf_log_printf("[jni] GetMetaDataFloat(%s)\n", key);
    if (strstr(key, "getRefreshRate")) return 60.0f;
  }
  return 0.0f;
}
static float env_call_float_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  float r = env_call_float_method_v(e, obj, mid, ap);
  va_end(ap);
  return r;
}

static double env_call_double_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e; (void)obj; (void)mid; (void)ap;
  return 0.0;
}
static double env_call_double_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  double r = env_call_double_method_v(e, obj, mid, ap);
  va_end(ap);
  return r;
}

static void env_call_void_method_v(void *e, void *obj, void *mid, va_list ap) {
  (void)e;
  const char *mn = mid_name(mid);
  jni_py_log(mn);
  if (is_mp_obj(obj)) {
    HfMediaPlayer *mp = (HfMediaPlayer *)obj;
    if (strcmp(mn, "prepare") == 0 || strcmp(mn, "prepareAsync") == 0) {
      int ok = hf_mp_prepare(mp);
      if (!ok) hf_log_printf("[jni/ERR] MediaPlayer14.%s FAILED\n", mn);
      return;
    }
    if (strcmp(mn, "start") == 0) { hf_mp_start(mp); return; }
    if (strcmp(mn, "pause") == 0) { hf_mp_pause(mp); return; }
    if (strcmp(mn, "stop") == 0) { hf_mp_stop(mp); return; }
    if (strcmp(mn, "reset") == 0) { hf_mp_reset(mp); return; }
    if (strcmp(mn, "release") == 0) { hf_mp_destroy(mp); return; }
    if (strcmp(mn, "seekTo") == 0) { hf_mp_seek_to(mp, va_arg(ap, int32_t)); return; }
    if (strcmp(mn, "setLooping") == 0) { hf_mp_set_looping(mp, va_arg(ap, int)); return; }
    if (strcmp(mn, "setVideoEnabled") == 0) { hf_mp_set_video_enabled(mp, va_arg(ap, int)); return; }
    if (strcmp(mn, "setAudioEnabled") == 0) { hf_mp_set_audio_enabled(mp, va_arg(ap, int)); return; }
    if (strcmp(mn, "setAudioVolume") == 0) { hf_mp_set_audio_volume(mp, (float)va_arg(ap, double)); return; }
    if (strcmp(mn, "selectTrack") == 0) return;
  }
  if (strcmp(mn, "AndroidThunkJava_InitHMDs") == 0) {
    hf_log_printf("[jni] AndroidThunkJava_InitHMDs -> calling nativeInitHMDs()\n");
    if (g_native_init_hmds) {
      g_native_init_hmds(&g_fake_env, g_act.clazz);
    }
    return;
  }
  if (strcmp(mn, "AndroidThunkJava_DismissSplashScreen") == 0) {
    hf_log_printf("[jni] AndroidThunkJava_DismissSplashScreen()\n");
    return;
  }
  if (strcmp(mn, "ntInit") == 0) {
    hf_log_printf("[jni] UniSDK ntInit -> calling NativeOnFinishInit(0)\n");
    hf_set_game_thread_info((uintptr_t)pthread_self(), g_ue4_base);
    if (g_hf_cfg.log_jni) {
      hf_py_trace_rearm(600);
      g_jni_py_left = 300;
    }
    g_unisdk_inited = 1;
    if (g_unisdk_on_finish_init) {
      g_unisdk_on_finish_init(&g_fake_env, g_act.clazz, 0);
    }
    return;
  }
  if (strcmp(mn, "initDownload") == 0) {
    hf_log_printf("[jni] UniSDK initDownload -> calling NativeOnDownloadInited()\n");
    if (g_unisdk_on_download_inited) {
      g_unisdk_on_download_inited(&g_fake_env, g_act.clazz);
    }
    return;
  }
  if (strcmp(mn, "setCaption") == 0 || strcmp(mn, "setText") == 0 || strcmp(mn, "addButton") == 0) {
    void *arg0 = va_arg(ap, void *);
    const char *txt = is_jstr(arg0) ? ((HfFakeStr *)arg0)->str : "?";
    hf_log_printf("[jni/MSG] %s(\"%s\")\n", mn, txt);
    if (strcmp(mn, "setText") == 0) {
      extern void hf_io_dump_ring(void);
      hf_io_dump_ring();
    }
  }
}
static void env_call_void_method(void *e, void *obj, void *mid, ...) {
  va_list ap; va_start(ap, mid);
  env_call_void_method_v(e, obj, mid, ap);
  va_end(ap);
}
static void *env_noop_null(void) { return NULL; }

static void strip_device_prefix(char *path) {
  if (path && strncmp(path, "sdmc:", 5) == 0) {
    size_t len = strlen(path + 5);
    memmove(path, path + 5, len + 1);
  }
}

void hf_ue4_jni_init(void) {
  hf_root_path(g_internal_path, sizeof(g_internal_path), "files");
  hf_root_path(g_external_path, sizeof(g_external_path), "files");
  hf_root_path(g_obb_path, sizeof(g_obb_path), "obb");
  hf_root_path(g_obb_file, sizeof(g_obb_file), "obb/main.obb.png");
  hf_root_path(g_native_lib_dir, sizeof(g_native_lib_dir), "");
  strip_device_prefix(g_internal_path);
  strip_device_prefix(g_external_path);
  strip_device_prefix(g_obb_path);
  strip_device_prefix(g_obb_file);
  strip_device_prefix(g_native_lib_dir);

  for (int i = 0; i < 16; i++) g_jvm_vtable[i] = (void *)jvm_get_env;
  g_jvm_vtable[3] = (void *)jvm_destroy;
  g_jvm_vtable[4] = (void *)jvm_attach;
  g_jvm_vtable[5] = (void *)jvm_detach;
  g_jvm_vtable[6] = (void *)jvm_get_env;

  for (int i = 0; i < 256; i++) g_env_vtable[i] = (void *)env_noop_null;
  /* Core JNIEnv function table offsets (official JNI 1.6 spec) */
  g_env_vtable[4]   = (void *)env_get_version;
  g_env_vtable[6]   = (void *)env_find_class;
  g_env_vtable[15]  = (void *)env_exc_occurred;
  g_env_vtable[17]  = (void *)env_exc_clear;
  g_env_vtable[21]  = (void *)env_new_global_ref;
  g_env_vtable[22]  = (void *)env_del_global_ref;
  g_env_vtable[23]  = (void *)env_del_local_ref;
  g_env_vtable[24]  = (void *)env_is_same_obj;
  g_env_vtable[25]  = (void *)env_new_local_ref;
  g_env_vtable[28]  = (void *)env_new_object;
  g_env_vtable[29]  = (void *)env_new_object_v;
  g_env_vtable[30]  = (void *)env_new_object_a;
  g_env_vtable[31]  = (void *)env_get_object_class;
  g_env_vtable[33]  = (void *)env_get_method_id;
  g_env_vtable[34]  = (void *)env_call_object_method;
  g_env_vtable[35]  = (void *)env_call_object_method_v;
  g_env_vtable[37]  = (void *)env_call_boolean_method;
  g_env_vtable[38]  = (void *)env_call_boolean_method_v;
  g_env_vtable[49]  = (void *)env_call_int_method;
  g_env_vtable[50]  = (void *)env_call_int_method_v;
  g_env_vtable[55]  = (void *)env_call_float_method;
  g_env_vtable[56]  = (void *)env_call_float_method_v;
  g_env_vtable[58]  = (void *)env_call_double_method;
  g_env_vtable[59]  = (void *)env_call_double_method_v;
  g_env_vtable[61]  = (void *)env_call_void_method;  /* CallVoidMethod */
  g_env_vtable[62]  = (void *)env_call_void_method_v;/* CallVoidMethodV */
  g_env_vtable[94]  = (void *)env_get_field_id;
  g_env_vtable[95]  = (void *)env_get_object_field;
  g_env_vtable[96]  = (void *)env_get_boolean_field;
  g_env_vtable[100] = (void *)env_get_int_field;
  g_env_vtable[101] = (void *)env_get_long_field;
  g_env_vtable[102] = (void *)env_get_float_field;
  g_env_vtable[113] = (void *)env_get_static_method_id;
  g_env_vtable[114] = (void *)env_call_object_method;
  g_env_vtable[115] = (void *)env_call_object_method_v;
  g_env_vtable[117] = (void *)env_call_boolean_method;
  g_env_vtable[118] = (void *)env_call_boolean_method_v;
  g_env_vtable[129] = (void *)env_call_int_method;
  g_env_vtable[130] = (void *)env_call_int_method_v;
  g_env_vtable[135] = (void *)env_call_float_method;
  g_env_vtable[136] = (void *)env_call_float_method_v;
  g_env_vtable[138] = (void *)env_call_double_method;
  g_env_vtable[139] = (void *)env_call_double_method_v;
  g_env_vtable[141] = (void *)env_call_void_method;  /* CallStaticVoidMethod */
  g_env_vtable[142] = (void *)env_call_void_method_v;/* CallStaticVoidMethodV */
  g_env_vtable[144] = (void *)env_get_static_field_id;
  g_env_vtable[145] = (void *)env_get_static_object_field;
  g_env_vtable[150] = (void *)env_get_static_int_field;
  g_env_vtable[163] = (void *)env_new_string;
  g_env_vtable[167] = (void *)env_new_string_utf;
  g_env_vtable[168] = (void *)env_get_string_utf_len;
  g_env_vtable[169] = (void *)env_get_string_utf_chars;
  g_env_vtable[170] = (void *)env_release_string_utf_chars;
  g_env_vtable[171] = (void *)env_get_array_length;
  g_env_vtable[173] = (void *)env_get_object_array_element;
  g_env_vtable[184] = (void *)env_get_byte_array_elements;
  g_env_vtable[187] = (void *)env_get_int_array_elements;
  g_env_vtable[192] = (void *)env_release_byte_array_elements;
  g_env_vtable[195] = (void *)env_release_int_array_elements;
  g_env_vtable[203] = (void *)env_get_int_array_region;
  g_env_vtable[208] = (void *)env_set_byte_array_region;
  g_env_vtable[215] = (void *)env_register_natives;
  g_env_vtable[219] = (void *)env_get_java_vm;
  g_env_vtable[228] = (void *)env_exc_check;
  g_env_vtable[230] = (void *)env_get_direct_buf_addr;
  g_env_vtable[231] = (void *)env_get_direct_buf_cap;

  memset(&g_act, 0, sizeof(g_act));
  memset(&g_cbs, 0, sizeof(g_cbs));
  g_act.callbacks        = &g_cbs;
  g_act.vm               = &g_fake_jvm;
  g_act.env              = &g_fake_env;
  g_act.clazz            = make_jstr("com/epicgames/ue4/GameActivity");
  g_act.internalDataPath = g_internal_path;
  g_act.externalDataPath = g_external_path;
  g_act.obbPath          = g_obb_path;
  g_act.sdkVersion       = 30;
  g_act.assetManager     = hf_ndk_get_asset_manager();

  hf_log_printf("[jni] UE4 GameActivity JNI bridge ready (bSupportsVulkan=false, ASTC, paths -> %s)\n",
                hf_root_dir());
}

void *hf_ue4_get_java_vm(void) { return &g_fake_jvm; }
void *hf_ue4_get_jni_env(void) { return &g_fake_env; }

int hf_ue4_boot(HfSoModule *ue4_mod) {
  if (!ue4_mod || !ue4_mod->finalized) {
    hf_log_printf("[ue4] ERR: libUE4.so module not ready\n");
    return -1;
  }
  g_ue4_base = (uintptr_t)ue4_mod->load_virtbase;

  /* 1. JNI_OnLoad */
  typedef int32_t (*JniOnLoadFn)(void *vm, void *reserved);
  JniOnLoadFn jni_onload = (JniOnLoadFn)hf_so_symbol(ue4_mod, "JNI_OnLoad");
  if (jni_onload) {
    hf_log_printf("[ue4] Calling JNI_OnLoad @ %p...\n", (void *)jni_onload);
    int32_t ver = jni_onload(&g_fake_jvm, NULL);
    hf_log_printf("[ue4] JNI_OnLoad returned 0x%x\n", ver);
  } else {
    hf_log_printf("[ue4/WARN] JNI_OnLoad not found\n");
  }

  /* 2. GameActivity native path/version hooks (exact UE4.25 ARM64 JNI signatures!) */
  typedef void (*SetActFn)(void *env, void *thiz,
                           uint8_t bUseExternalFilesDir, uint8_t bPublicLogFiles,
                           void *internalFilePath, void *externalFilePath,
                           uint8_t bIsShipping, void *apkFilePath,
                           void *externalStoragePath);
  SetActFn set_act = (SetActFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetGlobalActivity");
  if (set_act) {
    hf_log_printf("[ue4] Calling nativeSetGlobalActivity (9 args)...\n");
    hf_log_flush_all();
    set_act(&g_fake_env, g_act.clazz,
            1, 1,
            make_jstr(g_internal_path),
            make_jstr(g_external_path),
            0,
            make_jstr(g_external_path),
            make_jstr(g_internal_path));
  }

  typedef void (*SetVerFn)(void *env, void *thiz,
                           void *androidVersion, void *targetSdk,
                           void *deviceMake, void *deviceModel,
                           void *deviceBuildNumber, void *osLanguage);
  SetVerFn set_ver = (SetVerFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetAndroidVersionInformation");
  if (set_ver) {
    hf_log_printf("[ue4] Calling nativeSetAndroidVersionInformation...\n");
    hf_log_flush_all();
    set_ver(&g_fake_env, g_act.clazz,
            make_jstr("11"), make_jstr("30"),
            make_jstr("Nintendo"), make_jstr("Switch"),
            make_jstr("1.0"), make_jstr("en_US"));
  }

  typedef void (*SetObbFn)(void *env, void *thiz, void *obbMain, void *obbPatch);
  SetObbFn set_obb = (SetObbFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetObbFilePaths");
  if (set_obb) {
    hf_log_printf("[ue4] Calling nativeSetObbFilePaths(%s)...\n", g_obb_file);
    hf_log_flush_all();
    set_obb(&g_fake_env, g_act.clazz, make_jstr(g_obb_file), make_jstr(""));
  }

  typedef void (*SetObbInfoFn)(void *env, void *thiz, void *pkgName, void *obbName,
                               int32_t mainVer, int32_t patchVer, void *appType);
  SetObbInfoFn set_obb_info = (SetObbInfoFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetObbInfo");
  if (set_obb_info) {
    hf_log_printf("[ue4] Calling nativeSetObbInfo(MF, com.zuzong.thienkhai.offline.v3, v1, p0)...\n");
    hf_log_flush_all();
    set_obb_info(&g_fake_env, g_act.clazz,
                 make_jstr("MF"),
                 make_jstr("com.zuzong.thienkhai.offline.v3"), 1, 0, make_jstr(""));
  }

  typedef void (*SetWinInfoFn)(void *env, void *thiz, uint8_t isPortrait, int32_t depthPref);
  SetWinInfoFn set_win = (SetWinInfoFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetWindowInfo");
  if (set_win) {
    hf_log_printf("[ue4] Calling nativeSetWindowInfo(portrait=0, depth=0)...\n");
    set_win(&g_fake_env, g_act.clazz, 0, 0);
  }

  typedef void (*SetSurfInfoFn)(void *env, void *thiz, int32_t w, int32_t h);
  SetSurfInfoFn set_surf = (SetSurfInfoFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetSurfaceViewInfo");
  if (set_surf) {
    extern int screen_width, screen_height;
    hf_log_printf("[ue4] Calling nativeSetSurfaceViewInfo(%dx%d)...\n", screen_width, screen_height);
    set_surf(&g_fake_env, g_act.clazz, screen_width, screen_height);
  }

  typedef void (*SetConfigRulesFn)(void *env, void *thiz, void *kv_arr);
  SetConfigRulesFn set_rules = (SetConfigRulesFn)hf_so_symbol(
      ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeSetConfigRulesVariables");
  if (set_rules) {
    static const char *const kCfgPairs[] = {
      "hardware", "Tegra X1",
      "gpu", "NVIDIA Tegra",
      "chipset", "Tegra X1",
      "cpu", "ARM Cortex-A57",
      "brand", "Nintendo",
      "device", "Switch",
      "manufacturer", "Nintendo",
      "model", "Nintendo Switch",
      "buildmodel", "Nintendo Switch",
      "board", "nx",
      "product", "Switch",
      "os", "11",
      "SRC_GpuFamily", "NVIDIA Tegra",
      "SRC_GlVersion", "OpenGL ES 3.2",
      "SRC_AndroidVersion", "11",
      "SRC_DeviceMake", "Nintendo",
      "SRC_DeviceModel", "Switch",
      "SRC_DeviceBuildNumber", "1.0",
      "SRC_VulkanAvailable", "false",
      "SRC_VulkanVersion", "0.0.0",
      "SRC_UsingHoudini", "false",
      "SRC_SDKLevel", "30",
      "SRC_MemorySize", "2048",
      "SRC_Chipset", "Tegra X1",
      "SRC_TotalPhysicalGB", "2",
    };
    enum { N_ITEMS = (int)(sizeof(kCfgPairs) / sizeof(kCfgPairs[0])) };
    void *items[N_ITEMS];
    for (int i = 0; i < N_ITEMS; i++) items[i] = make_jstr(kCfgPairs[i]);
    HfFakeObjArray arr = { HF_JOBJARR_MAGIC, N_ITEMS, items };
    hf_log_printf("[ue4] Calling nativeSetConfigRulesVariables(%d pairs)...\n", N_ITEMS / 2);
    hf_log_flush_all();
    set_rules(&g_fake_env, g_act.clazz, &arr);
  }

  g_native_init_hmds = (InitHmdsFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeInitHMDs");
  hf_log_printf("[ue4] Resolved nativeInitHMDs @ %p\n", (void *)g_native_init_hmds);
  g_unisdk_on_finish_init = (UniSdkCodeFn)hf_so_symbol(
      ue4_mod, "Java_com_netease_neox_PluginUniSDK_NativeOnFinishInit");
  hf_log_printf("[ue4] Resolved UniSDK NativeOnFinishInit @ %p\n", (void *)g_unisdk_on_finish_init);
  g_unisdk_on_download_inited = (UniSdkVoidFn)hf_so_symbol(
      ue4_mod, "Java_com_netease_neox_PluginUniSDK_NativeOnDownloadInited");
  hf_log_printf("[ue4] Resolved UniSDK NativeOnDownloadInited @ %p\n",
                (void *)g_unisdk_on_download_inited);
  g_raw_mp_native_read_at = (HfMpNativeReadAtFn)hf_so_symbol(
      ue4_mod, "Java_com_epicgames_ue4_MediaPlayer14_nativeReadAt");
  hf_mp_set_native_read_at(g_mp_read_adapter);
  hf_log_printf("[ue4] Resolved MediaPlayer14_nativeReadAt @ %p\n",
                (void *)g_raw_mp_native_read_at);

  /* 3. ANativeActivity_onCreate + Android lifecycle */
  typedef void (*OnCreateFn)(HfNativeActivity *, void *, size_t);
  OnCreateFn on_create = (OnCreateFn)hf_so_symbol(ue4_mod, "ANativeActivity_onCreate");
  if (!on_create) {
    hf_log_printf("[ue4] ERR: ANativeActivity_onCreate not found in libUE4.so!\n");
    return -2;
  }

  hf_log_printf("[ue4] Calling ANativeActivity_onCreate @ %p...\n", (void *)on_create);
  on_create(&g_act, NULL, 0);

  if (g_cbs.onStart) { hf_log_printf("[ue4] cb: onStart\n"); g_cbs.onStart(&g_act); }
  if (g_cbs.onResume) { hf_log_printf("[ue4] cb: onResume\n"); g_cbs.onResume(&g_act); }
  if (g_cbs.onNativeWindowCreated) { hf_log_printf("[ue4] cb: onNativeWindowCreated\n"); g_cbs.onNativeWindowCreated(&g_act, hf_ndk_get_native_window()); }
  if (g_cbs.onInputQueueCreated) { hf_log_printf("[ue4] cb: onInputQueueCreated\n"); g_cbs.onInputQueueCreated(&g_act, hf_ndk_get_input_queue()); }
  if (g_cbs.onWindowFocusChanged) { hf_log_printf("[ue4] cb: onWindowFocusChanged(1)\n"); g_cbs.onWindowFocusChanged(&g_act, 1); }

  typedef void (*ResumeInitFn)(void *env, void *thiz);
  ResumeInitFn resume_init = (ResumeInitFn)hf_so_symbol(ue4_mod, "Java_com_epicgames_ue4_GameActivity_nativeResumeMainInit");
  if (resume_init) {
    hf_log_printf("[ue4] Calling nativeResumeMainInit() -> UNLOCKING FEngineLoop!\n");
    hf_log_flush_all();
    resume_init(&g_fake_env, g_act.clazz);
  }

  hf_log_printf("[ue4] ANativeActivity lifecycle dispatched cleanly!\n");
  return 0;
}

void hf_ue4_notify_low_memory(void) {
  static u64 s_last_tick = 0;
  if (!g_cbs.onLowMemory) return;
  u64 now = armGetSystemTick();
  u64 prev = __atomic_load_n(&s_last_tick, __ATOMIC_RELAXED);
  if (prev != 0 && armTicksToNs(now - prev) < 15000000000ULL) return;
  if (!__atomic_compare_exchange_n(&s_last_tick, &prev, now, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
    return;
  const HfPerfStats *st = hf_perf_latest();
  hf_log_printf("[ue4/mem] dispatching ANativeActivity::onLowMemory (RAM=%llu/%lluMB)\n",
                (unsigned long long)(st ? st->heap_used_mb : 0),
                (unsigned long long)(st ? st->heap_total_mb : 0));
  g_cbs.onLowMemory(&g_act);
}
