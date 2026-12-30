#include "hf_log.h"
#include "hf_config.h"
#include "hf_root.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#define HF_RING_LINES 64
#define HF_RING_COLS  256

static Mutex g_log_mtx;
static int   g_log_inited = 0;

static FILE *g_fp_runtime = NULL;
static char  g_rt_vbuf[65536];
static u64   g_last_rt_flush_tick = 0;
static FILE *g_fp_gl      = NULL;
static FILE *g_fp_jni     = NULL;
static FILE *g_fp_shmiss  = NULL;
static char  g_crash_path[640];
static char  g_crash_fs_path[640];

static char     g_ring[HF_RING_LINES][HF_RING_COLS];
static unsigned g_ring_idx = 0;
static u64      g_boot_tick = 0;

static double elapsed_ms(void) {
  if (!g_boot_tick) return 0.0;
  return (double)(armTicksToNs(armGetSystemTick() - g_boot_tick)) / 1000000.0;
}

static void ring_push_line(const char *line) {
  unsigned slot = g_ring_idx % HF_RING_LINES;
  g_ring_idx++;
  size_t n = strlen(line);
  if (n >= HF_RING_COLS) n = HF_RING_COLS - 1;
  memcpy(g_ring[slot], line, n);
  g_ring[slot][n] = '\0';
}

void hf_log_init(void) {
  if (g_log_inited) return;
  mutexInit(&g_log_mtx);
  g_boot_tick = armGetSystemTick();

  hf_root_path(g_crash_path, sizeof(g_crash_path), "logs/crash.log");
  if (strncmp(g_crash_path, "sdmc:", 5) == 0) {
    snprintf(g_crash_fs_path, sizeof(g_crash_fs_path), "%s", g_crash_path + 5);
  } else {
    g_crash_fs_path[0] = '\0';
  }

  char path[640];
  if (g_hf_cfg.debug && hf_root_path(path, sizeof(path), "logs/runtime.log") == 0) {
    g_fp_runtime = fopen(path, "wb");
    if (g_fp_runtime) setvbuf(g_fp_runtime, g_rt_vbuf, _IOFBF, sizeof(g_rt_vbuf));
  }
  g_last_rt_flush_tick = armGetSystemTick();
  if (g_hf_cfg.debug && g_hf_cfg.log_gl && hf_root_path(path, sizeof(path), "logs/gl_trace.log") == 0) {
    g_fp_gl = fopen(path, "wb");
  }
  if (g_hf_cfg.debug && g_hf_cfg.log_jni && hf_root_path(path, sizeof(path), "logs/jni_trace.log") == 0) {
    g_fp_jni = fopen(path, "wb");
  }
  if (g_hf_cfg.debug && hf_root_path(path, sizeof(path), "logs/shader_miss.log") == 0) {
    g_fp_shmiss = fopen(path, "wb");
  }

  g_log_inited = 1;
  hf_log_printf("[log] Hyper-Front-nx v1.0 (Banh Mi) logger ready (debug=%d log_gl=%d log_jni=%d dump_shaders=%d)\n",
                g_hf_cfg.debug, g_hf_cfg.log_gl, g_hf_cfg.log_jni, g_hf_cfg.dump_shaders);
}

void hf_log_flush_all(void) {
  if (!g_log_inited) return;
  mutexLock(&g_log_mtx);
  if (g_fp_runtime) fflush(g_fp_runtime);
  if (g_fp_gl) fflush(g_fp_gl);
  if (g_fp_jni) fflush(g_fp_jni);
  if (g_fp_shmiss) fflush(g_fp_shmiss);
  mutexUnlock(&g_log_mtx);
}

void hf_log_shutdown(void) {
  if (!g_log_inited) return;
  hf_log_printf("[log] Shutdown clean.\n");
  mutexLock(&g_log_mtx);
  if (g_fp_runtime) { fclose(g_fp_runtime); g_fp_runtime = NULL; }
  if (g_fp_gl) { fclose(g_fp_gl); g_fp_gl = NULL; }
  if (g_fp_jni) { fclose(g_fp_jni); g_fp_jni = NULL; }
  if (g_fp_shmiss) { fclose(g_fp_shmiss); g_fp_shmiss = NULL; }
  mutexUnlock(&g_log_mtx);
  g_log_inited = 0;
}

int hf_log_printf(const char *fmt, ...) {
  char body[1024];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  if (n < 0) return 0;

  char full[1100];
  int fn = snprintf(full, sizeof(full), "[%9.1fms] %s", elapsed_ms(), body);
  if (fn < 0) fn = 0;
  if (fn >= (int)sizeof(full)) fn = (int)sizeof(full) - 1;

  if (g_hf_cfg.debug) {
    svcOutputDebugString(full, (size_t)fn);
  }

  if (!g_log_inited) return fn;

  mutexLock(&g_log_mtx);
  ring_push_line(full);
  if (g_fp_runtime && g_hf_cfg.debug) {
    fwrite(full, 1, (size_t)fn, g_fp_runtime);
    u64 now = armGetSystemTick();
    if (elapsed_ms() < 30000.0 ||
        strstr(body, "ERR") || strstr(body, "FATAL") || strstr(body, "CRASH") ||
        strstr(body, "EXIT") || strstr(body, "OOM") || strstr(body, "pool_code") ||
        strstr(body, "img_pool") || strstr(body, "data_pool") ||
        strstr(body, "native local match") || strstr(body, "battle_loaded") ||
        armTicksToNs(now - g_last_rt_flush_tick) >= 2000000000ULL) {
      fflush(g_fp_runtime);
      g_last_rt_flush_tick = now;
    }
  }
  mutexUnlock(&g_log_mtx);
  return fn;
}

/* Lock-free, zero-malloc raw append to logs/crash.log via direct libnx FsFile IPC */
void hf_crash_write_raw(const char *buf, size_t len) {
  if (!buf || len == 0) return;
  svcOutputDebugString(buf, len);

  FsFileSystem *fs = fsdevGetDeviceFileSystem("sdmc");
  if (fs && g_crash_fs_path[0] == '/') {
    fsFsCreateFile(fs, g_crash_fs_path, 0, 0); /* ok if already exists */
    FsFile f;
    if (R_SUCCEEDED(fsFsOpenFile(fs, g_crash_fs_path, FsOpenMode_Write | FsOpenMode_Append, &f))) {
      s64 off = 0;
      fsFileGetSize(&f, &off);
      fsFileWrite(&f, off, buf, len, FsWriteOption_Flush);
      fsFileClose(&f);
      return;
    }
  }
  if (g_crash_path[0]) {
    FILE *fp = fopen(g_crash_path, "ab");
    if (fp) {
      fwrite(buf, 1, len, fp);
      fflush(fp);
      fclose(fp);
    }
  }
}

int hf_crash_printf(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n < 0) return 0;
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
  hf_crash_write_raw(buf, (size_t)n);
  return n;
}

size_t hf_log_copy_recent(char *dst, size_t cap) {
  if (!dst || cap == 0) return 0;
  size_t off = 0;
  const char *hdr = "[crash] ---- Recent runtime log tail ----\n";
  size_t hl = strlen(hdr);
  if (off + hl < cap) { memcpy(dst + off, hdr, hl); off += hl; }

  unsigned idx = g_ring_idx;
  unsigned count = idx < HF_RING_LINES ? idx : HF_RING_LINES;
  unsigned start = idx > HF_RING_LINES ? (idx - HF_RING_LINES) : 0;
  for (unsigned i = 0; i < count; i++) {
    const char *line = g_ring[(start + i) % HF_RING_LINES];
    if (!line[0]) continue;
    size_t ll = strnlen(line, HF_RING_COLS);
    if (off + ll >= cap) break;
    memcpy(dst + off, line, ll);
    off += ll;
  }

  const char *ftr = "[crash] ---- End recent tail ----\n";
  size_t fl = strlen(ftr);
  if (off + fl < cap) { memcpy(dst + off, ftr, fl); off += fl; }
  dst[off] = '\0';
  return off;
}

void hf_log_dump_recent_to_crash(void) {
  static char s_tail[HF_RING_LINES * HF_RING_COLS + 128];
  size_t n = hf_log_copy_recent(s_tail, sizeof(s_tail));
  if (n > 0) hf_crash_write_raw(s_tail, n);
}

void hf_log_gl(const char *fmt, ...) {
  if (!g_log_inited || !g_fp_gl) return;
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
  mutexLock(&g_log_mtx);
  fwrite(buf, 1, (size_t)n, g_fp_gl);
  fflush(g_fp_gl);
  mutexUnlock(&g_log_mtx);
}

void hf_log_jni(const char *fmt, ...) {
  if (!g_log_inited || !g_fp_jni) return;
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n >= (int)sizeof(buf)) n = (int)sizeof(buf) - 1;
  mutexLock(&g_log_mtx);
  fwrite(buf, 1, (size_t)n, g_fp_jni);
  fflush(g_fp_jni);
  mutexUnlock(&g_log_mtx);
}

void hf_log_shader_miss(uint64_t hash, const char *stage, const char *info) {
  if (!g_log_inited || !g_fp_shmiss) return;
  mutexLock(&g_log_mtx);
  fprintf(g_fp_shmiss, "MISS hash=0x%016llx stage=%s %s\n",
          (unsigned long long)hash, stage ? stage : "?", info ? info : "");
  fflush(g_fp_shmiss);
  mutexUnlock(&g_log_mtx);
}

void hf_log_dump_shader(uint64_t hash, unsigned gl_type, const char *src, size_t len) {
  if (!g_hf_cfg.dump_shaders || !src || len == 0) return;
  const char *ext = "glsl";
  if (gl_type == 0x8B31u) ext = "vert";
  else if (gl_type == 0x8B30u) ext = "frag";
  else if (gl_type == 0x91B9u) ext = "comp";

  char rel[128], path[640];
  snprintf(rel, sizeof(rel), "logs/dumped_shaders/%016llx.%s",
           (unsigned long long)hash, ext);
  if (hf_root_path(path, sizeof(path), rel) != 0)
    return;

  /* Skip if already dumped */
  FILE *chk = fopen(path, "rb");
  if (chk) { fclose(chk); return; }

  FILE *fp = fopen(path, "wb");
  if (fp) {
    fwrite(src, 1, len, fp);
    fclose(fp);
  }
}

int debugPrintf(const char *fmt, ...) {
  char body[1024];
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  if (n < 0) return 0;
  return hf_log_printf("%s", body);
}

void debug_log_flush(void) {
  hf_log_flush_all();
}
