/* libc_shim.c -- Android Bionic TLS & ABI shims + SD path virtualization
 * for Hyper-Front-nx (UE4.25 + libc++_shared.so on Horizon OS / libnx).
 * Bionic ABI patterns adapted from BanhMi93P/megabonk-nx. */
#include "libc_shim.h"
#include "android_ndk_shim.h"
#include "hf_config.h"
#include "hf_log.h"
#include "hf_root.h"
#include "nx_clocks.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <sys/stat.h>
#include <unistd.h>

/* =========================================================================
 * Bionic TLS (tpidr_el0) & Stack Guard
 * ========================================================================= */
uint64_t hf_stack_chk_guard = 0ULL; /* matches zeroed tpidr_el0+0x28 */

void hf_install_bionic_tls(void *tls_buf) {
  if (!tls_buf) return;
  memset(tls_buf, 0, HF_BIONIC_TLS_SIZE);
  uintptr_t *slots = (uintptr_t *)tls_buf;
  slots[0] = (uintptr_t)tls_buf; /* TLS_SLOT_SELF */
  slots[5] = 0;                  /* TLS_SLOT_STACK_GUARD (+0x28) */
  __asm__ volatile("msr tpidr_el0, %0" :: "r"(tls_buf) : "memory");
}

/* =========================================================================
 * Bionic Fake __sF (stdin/stdout/stderr)
 * ========================================================================= */
uint8_t hf_bionic_sF[3][0x100];

static inline int is_fake_file(const void *f) {
  const uint8_t *p = (const uint8_t *)f;
  const uint8_t *base = &hf_bionic_sF[0][0];
  return p >= base && p < base + sizeof(hf_bionic_sF);
}

/* =========================================================================
 * Android -> Switch SD Path Virtualization
 * ========================================================================= */
static const char *const kAndroidPrefixes[] = {
    "/sdcard/Android/data/com.zuzong.thienkhai.offline.v3/files/",
    "/storage/emulated/0/Android/data/com.zuzong.thienkhai.offline.v3/files/",
    "/data/user/0/com.zuzong.thienkhai.offline.v3/files/",
    "/data/data/com.zuzong.thienkhai.offline.v3/files/",
    "/data/user/0/com.zuzong.thienkhai.offline.v3/",
    "/data/data/com.zuzong.thienkhai.offline.v3/",
    "/data/data//files/",
    "/data/user/0//files/",
    "/data/data/",
    "/sdcard/Android/obb/com.zuzong.thienkhai.offline.v3/",
    "/storage/emulated/0/Android/obb/com.zuzong.thienkhai.offline.v3/",
    "/sdcard/UE4Game/MF/",
    "/storage/emulated/0/UE4Game/MF/",
};

int hf_translate_path(const char *android_path, char *out, size_t cap) {
  if (!android_path || !out || cap == 0)
    return -1;
  if (strcmp(android_path, "/__nx_config_txt__") == 0) {
    return hf_root_path(out, cap, "config.txt");
  }

  int rc = 0;
  int matched = 0;
  for (size_t i = 0; i < sizeof(kAndroidPrefixes) / sizeof(kAndroidPrefixes[0]); i++) {
    size_t plen = strlen(kAndroidPrefixes[i]);
    if (strncmp(android_path, kAndroidPrefixes[i], plen) == 0) {
      const char *rel = android_path + plen;
      char sub[640];
      if (strstr(kAndroidPrefixes[i], "/obb/"))
        snprintf(sub, sizeof(sub), "obb/%s", rel);
      else if (strstr(kAndroidPrefixes[i], "/UE4Game/MF/"))
        snprintf(sub, sizeof(sub), "files/UE4Game/MF/%s", rel);
      else
        snprintf(sub, sizeof(sub), "files/%s", rel);
      rc = hf_root_path(out, cap, sub);
      matched = 1;
      break;
    }
  }

  if (!matched) {
    if (strncmp(android_path, "/switch/", 8) == 0)
      snprintf(out, cap, "sdmc:%s", android_path);
    else
      snprintf(out, cap, "%s", android_path);
  }

  for (char *q = out; *q; q++) {
    if (*q == '\\') *q = '/';
  }
  return rc;
}

/* =========================================================================
 * Bionic Open Flags Translation
 * ========================================================================= */
#define BIONIC_O_RDONLY    0x0000
#define BIONIC_O_WRONLY    0x0001
#define BIONIC_O_RDWR      0x0002
#define BIONIC_O_ACCMODE   0x0003
#define BIONIC_O_CREAT     0x0040
#define BIONIC_O_EXCL      0x0080
#define BIONIC_O_TRUNC     0x0200
#define BIONIC_O_APPEND    0x0400
#define BIONIC_O_NONBLOCK  0x0800
#define BIONIC_O_DIRECTORY 0x4000
#define BIONIC_O_CLOEXEC   0x80000

static int translate_open_flags(int bf) {
  int nf = 0;
  int acc = bf & BIONIC_O_ACCMODE;
  if (acc == BIONIC_O_WRONLY) nf |= O_WRONLY;
  else if (acc == BIONIC_O_RDWR) nf |= O_RDWR;
  else nf |= O_RDONLY;

  if (bf & BIONIC_O_CREAT)  nf |= O_CREAT;
  if (bf & BIONIC_O_EXCL)   nf |= O_EXCL;
  if (bf & BIONIC_O_TRUNC)  nf |= O_TRUNC;
  if (bf & BIONIC_O_APPEND) nf |= O_APPEND;
#ifdef O_NONBLOCK
  if (bf & BIONIC_O_NONBLOCK) nf |= O_NONBLOCK;
#endif
#ifdef O_DIRECTORY
  if (bf & BIONIC_O_DIRECTORY) nf |= O_DIRECTORY;
#endif
  return nf;
}

/* =========================================================================
 * Bionic stat / dirent
 * ========================================================================= */
static void convert_stat(const struct stat *in, struct hf_bionic_stat *out) {
  memset(out, 0, sizeof(*out));
  out->st_dev          = (uint64_t)in->st_dev;
  out->st_ino          = (uint64_t)in->st_ino;
  out->st_mode         = (uint32_t)in->st_mode;
  out->st_nlink        = (uint32_t)in->st_nlink;
  out->st_uid          = (uint32_t)in->st_uid;
  out->st_gid          = (uint32_t)in->st_gid;
  out->st_rdev         = (uint64_t)in->st_rdev;
  out->st_size         = (int64_t)in->st_size;
  out->st_blksize      = (int32_t)in->st_blksize;
  out->st_blocks       = (int64_t)in->st_blocks;
  out->st_atim.tv_sec  = (int64_t)in->st_atime;
  out->st_mtim.tv_sec  = (int64_t)in->st_mtime;
  out->st_ctim.tv_sec  = (int64_t)in->st_ctime;
}

#define BIONIC_ETIMEDOUT 110

volatile int g_hf_py_trace = 0;
/* Keep libnx __nx_dev_path_buf past tp+0x200 so long SD paths never overwrite
 * nn::os::ThreadType::name_pointer (tp+0x1A8) and crash Ryujinx's KThread.GetThreadName(). */
__attribute__((used)) _Thread_local uint64_t hf_ryujinx_tls_guard[64];
static int g_py_trace_left = 250;
static int g_zuzong_log_fd = -1;
static int g_mf_log_fd = -1;

static void *g_wait_seen[24];
static int g_wait_seen_cnt = 0;

typedef struct {
  volatile uintptr_t tid;
  const char *op;
  void *obj;
  void *ra;
  uint64_t count;
  uint64_t last_ms;
  volatile int blocked;
} HfThrWaitSlot;

static HfThrWaitSlot g_thr_waits[32];
static volatile uintptr_t g_game_tid = 0;
static volatile uintptr_t g_ue4_base_addr = 0;
static volatile int g_lock_stall_log_cnt = 0;

static inline uint64_t thr_now_ms(void) {
  return armTicksToNs(armGetSystemTick()) / 1000000ULL;
}

static inline uintptr_t thr_ue4_off(void *ra) {
  uintptr_t a = (uintptr_t)ra;
  uintptr_t b = g_ue4_base_addr;
  if (b && a >= b && a < b + 0x10000000u) return a - b;
  return 0;
}

void hf_set_game_thread_info(uintptr_t tid, uintptr_t ue4_base) {
  g_game_tid = tid;
  g_ue4_base_addr = ue4_base;
  hf_log_printf("[thr-wait] Tracked GAME tid=0x%lx ue4_base=0x%lx\n",
                (unsigned long)tid, (unsigned long)ue4_base);
}

static HfThrWaitSlot *thr_wait_slot(void) {
  uintptr_t tid = (uintptr_t)pthread_self();
  if (!tid) return NULL;
  for (int i = 0; i < 32; i++) {
    if (g_thr_waits[i].tid == tid) return &g_thr_waits[i];
  }
  for (int i = 0; i < 32; i++) {
    if (g_thr_waits[i].tid == 0 &&
        __sync_bool_compare_and_swap(&g_thr_waits[i].tid, 0, tid)) {
      return &g_thr_waits[i];
    }
  }
  return NULL;
}

static inline void thr_wait_enter(HfThrWaitSlot *s, const char *op, void *obj, void *ra) {
  if (!s) return;
  s->op = op;
  s->obj = obj;
  s->ra = ra;
  s->last_ms = thr_now_ms();
  s->count++;
  __atomic_store_n(&s->blocked, 1, __ATOMIC_RELEASE);
}

static inline void thr_wait_leave(HfThrWaitSlot *s) {
  if (!s) return;
  __atomic_store_n(&s->blocked, 0, __ATOMIC_RELEASE);
}

void hf_dump_thread_waits(void) {
  uint64_t now = thr_now_ms();
  uintptr_t gtid = g_game_tid;
  hf_log_printf("[thr-wait] === Thread Wait Dump (now=%llums game_tid=0x%lx) ===\n",
                (unsigned long long)now, (unsigned long)gtid);
  for (int i = 0; i < 32; i++) {
    uintptr_t tid = g_thr_waits[i].tid;
    if (!tid) continue;
    const char *tag = (tid == gtid) ? "[GAME]" : "[work]";
    void *ra = g_thr_waits[i].ra;
    unsigned long off = (unsigned long)thr_ue4_off(ra);
    hf_log_printf("[thr-wait] %s tid=0x%lx op=%s obj=%p ra=%p (libUE4+0x%lx) blocked=%d cnt=%llu last=%llums (age=%lldms)\n",
                  tag, (unsigned long)tid,
                  g_thr_waits[i].op ? g_thr_waits[i].op : "?",
                  g_thr_waits[i].obj, ra, off,
                  g_thr_waits[i].blocked,
                  (unsigned long long)g_thr_waits[i].count,
                  (unsigned long long)g_thr_waits[i].last_ms,
                  (long long)(now - g_thr_waits[i].last_ms));
  }
}

void hf_py_trace_rearm(int budget) {
  g_hf_py_trace = 1;
  g_py_trace_left = budget;
  g_wait_seen_cnt = 0;
  g_lock_stall_log_cnt = 0;
}

static void py_wait_probe(const char *tag, void *ra, long ms_or_us) {
  if (!g_hf_py_trace) return;
  for (int i = 0; i < g_wait_seen_cnt; i++) {
    if (g_wait_seen[i] == ra) return;
  }
  if (g_wait_seen_cnt < 24) {
    g_wait_seen[g_wait_seen_cnt++] = ra;
    hf_log_printf("[wait] %s(%ld) ra=%p\n", tag, ms_or_us, ra);
  }
}

int hf_usleep(unsigned int usec) {
  void *ra = __builtin_return_address(0);
  py_wait_probe("usleep", ra, (long)usec);
  HfThrWaitSlot *s = g_hf_py_trace ? thr_wait_slot() : NULL;
  thr_wait_enter(s, "usleep", (void *)(uintptr_t)usec, ra);
  int r = usleep(usec);
  thr_wait_leave(s);
  return r;
}

int hf_nanosleep(const struct timespec *req, struct timespec *rem) {
  void *ra = __builtin_return_address(0);
  long ms = req ? (long)(req->tv_sec * 1000L + req->tv_nsec / 1000000L) : -1L;
  py_wait_probe("nanosleep", ra, ms);
  HfThrWaitSlot *s = g_hf_py_trace ? thr_wait_slot() : NULL;
  thr_wait_enter(s, "nanosleep", (void *)(uintptr_t)ms, ra);
  int r = nanosleep(req, rem);
  thr_wait_leave(s);
  return r;
}

static void io_ring_push(const char *fmt, ...);
static int fakefd_open_special(const char *p);
static int fakefd_fstat_special(int fd, struct hf_bionic_stat *st);

/* ---- Negative stat/access cache (2048-slot FNV-1a) ---- */
static uint64_t g_neg_stat_ht[2048];
static Mutex    g_neg_stat_lock;

static uint64_t neg_stat_hash(const char *s) {
  uint64_t h = 14695981039346656037ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    h ^= (uint64_t)*p;
    h *= 1099511628211ULL;
  }
  return h ? h : 1ULL;
}
static int neg_stat_lookup(const char *m) {
  uint64_t h = neg_stat_hash(m);
  mutexLock(&g_neg_stat_lock);
  int hit = (g_neg_stat_ht[h & 2047u] == h);
  mutexUnlock(&g_neg_stat_lock);
  return hit;
}
static void neg_stat_insert(const char *m) {
  uint64_t h = neg_stat_hash(m);
  mutexLock(&g_neg_stat_lock);
  g_neg_stat_ht[h & 2047u] = h;
  mutexUnlock(&g_neg_stat_lock);
}
static void neg_stat_invalidate_all(void) {
  mutexLock(&g_neg_stat_lock);
  memset(g_neg_stat_ht, 0, sizeof(g_neg_stat_ht));
  mutexUnlock(&g_neg_stat_lock);
}

/* ---- 128-slot x 64 KB (8 MB) LRU cache for small hf_pread() calls ---- */
#define HF_PCACHE_SLOTS 128
#define HF_PCACHE_BLKSZ 65536u
typedef struct {
  int      fd;
  int64_t  block_off;
  ssize_t  valid_len;
  uint64_t stamp;
  uint8_t  data[HF_PCACHE_BLKSZ];
} HfPreadSlot;
static HfPreadSlot g_pcache[HF_PCACHE_SLOTS];
static uint64_t    g_pcache_stamp = 1;
static Mutex       g_pread_lock;

static void pcache_invalidate_fd_locked(int fd) {
  for (int i = 0; i < HF_PCACHE_SLOTS; i++) {
    if (g_pcache[i].fd == fd && g_pcache[i].valid_len > 0)
      g_pcache[i].valid_len = 0;
  }
}

static void pcache_invalidate_fd_tagged(int fd, const char *who) {
  if (fd < 0) return;
  int evicted = 0;
  mutexLock(&g_pread_lock);
  for (int i = 0; i < HF_PCACHE_SLOTS; i++) {
    if (g_pcache[i].fd == fd && g_pcache[i].valid_len > 0) {
      g_pcache[i].valid_len = 0;
      evicted++;
    }
  }
  mutexUnlock(&g_pread_lock);
  if (evicted > 0 && who) {
    static int s_pinv_log = 0;
    if (s_pinv_log++ < 16) {
      hf_log_printf("[io/PCACHE-INV] %s evicted %d stale slot(s) for fd=%d\n", who, evicted, fd);
    }
  }
}

static ssize_t read_full_locked(int fd, void *buf, size_t n) {
  uint8_t *dst = (uint8_t *)buf;
  size_t total = 0;
  while (total < n) {
    ssize_t r = read(fd, dst + total, n - total);
    if (r > 0) {
      total += (size_t)r;
    } else if (r == 0) {
      break;
    } else {
      if (errno == EINTR) continue;
      return (total > 0) ? (ssize_t)total : -1;
    }
  }
  return (ssize_t)total;
}

#define HF_SOCK_FD_BASE 512
#define HF_MAX_SOCK_FDS 128
static inline int hf_is_sockfd(int fd) {
  return fd >= HF_SOCK_FD_BASE && fd < HF_SOCK_FD_BASE + HF_MAX_SOCK_FDS;
}

#define HF_EPOLL_FD_BASE 640
#define HF_MAX_EPOLL_FDS 32
static inline int hf_is_epollfd(int fd) {
  return fd >= HF_EPOLL_FD_BASE && fd < HF_EPOLL_FD_BASE + HF_MAX_EPOLL_FDS;
}

#define HF_EFD_FD_BASE 704
#define HF_MAX_EFD_FDS 64
static inline int hf_is_eventfd(int fd) {
  return fd >= HF_EFD_FD_BASE && fd < HF_EFD_FD_BASE + HF_MAX_EFD_FDS;
}

static int py_path_interesting(const char *p) {
  if (!p) return 0;
  return strstr(p, ".py") || strstr(p, ".zip") || strstr(p, ".so") ||
         strstr(p, "python") || strstr(p, "Python") || strstr(p, "zuzong");
}

int hf_open(const char *p, int bionic_flags, ...) {
  int sfd = fakefd_open_special(p);
  if (sfd >= 0) {
    if (g_hf_py_trace && g_py_trace_left > 0) {
      g_py_trace_left--;
      hf_log_printf("[py] open(%s, 0x%x) -> fakefd=0x%x\n", p ? p : "?", bionic_flags, sfd);
    }
    return sfd;
  }
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int nf = translate_open_flags(bionic_flags);
  mode_t md = 0666;
  if (bionic_flags & BIONIC_O_CREAT) {
    va_list ap;
    va_start(ap, bionic_flags);
    md = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  int fd = open(m, nf, md);
  if (fd >= 0) pcache_invalidate_fd_tagged(fd, "open");
  if (fd >= 0 && (bionic_flags & BIONIC_O_CREAT)) neg_stat_invalidate_all();
  if (fd < 0 && (errno == EMFILE || errno == ENFILE || errno == ENOMEM || errno == EIO)) {
    hf_log_printf("[io/ERR-LIMIT] open(%s) FAILED errno=%d\n", m, errno);
  }
  {
    static int s_hifd = 0;
    if (fd >= 200 && s_hifd++ < 20) {
      hf_log_printf("[io/HI-FD] open(%s) -> fd=%d\n", m, fd);
    }
  }
  if (fd >= 0 && strstr(m, "zuzong_offline.log")) g_zuzong_log_fd = fd;
  if (fd >= 0 && strstr(m, "MF.log")) g_mf_log_fd = fd;
  io_ring_push("open(%s flags=0x%x) -> %d err=%d", m, bionic_flags, fd, errno);
  if (g_hf_py_trace && g_py_trace_left > 0) {
    g_py_trace_left--;
    hf_log_printf("[py] open(%s, 0x%x) -> fd=%d err=%d\n", m, bionic_flags, fd, errno);
  } else if (fd < 0) {
    static int s_omiss = 0;
    if (s_omiss++ < 40) hf_log_printf("[io/MISS] open(%s, 0x%x) -> -1 (errno=%d)\n", m, bionic_flags, errno);
  } else {
    static int s_ohit = 0;
    if (s_ohit++ < 40) hf_log_printf("[io/OK] open(%s, 0x%x) -> fd=%d\n", m, bionic_flags, fd);
  }
  return fd;
}

int hf_openat(int dirfd, const char *p, int bionic_flags, ...) {
  (void)dirfd;
  int sfd = fakefd_open_special(p);
  if (sfd >= 0) {
    if (g_hf_py_trace && g_py_trace_left > 0) {
      g_py_trace_left--;
      hf_log_printf("[py] openat(%s, 0x%x) -> fakefd=0x%x\n", p ? p : "?", bionic_flags, sfd);
    }
    return sfd;
  }
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int nf = translate_open_flags(bionic_flags);
  mode_t md = 0666;
  if (bionic_flags & BIONIC_O_CREAT) {
    va_list ap;
    va_start(ap, bionic_flags);
    md = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  int fd = open(m, nf, md);
  if (fd >= 0) pcache_invalidate_fd_tagged(fd, "openat");
  if (fd >= 0 && (bionic_flags & BIONIC_O_CREAT)) neg_stat_invalidate_all();
  if (fd < 0 && (errno == EMFILE || errno == ENFILE || errno == ENOMEM || errno == EIO)) {
    hf_log_printf("[io/ERR-LIMIT] open(%s) FAILED errno=%d\n", m, errno);
  }
  {
    static int s_hifd = 0;
    if (fd >= 200 && s_hifd++ < 20) {
      hf_log_printf("[io/HI-FD] open(%s) -> fd=%d\n", m, fd);
    }
  }
  if (fd >= 0 && strstr(m, "zuzong_offline.log")) g_zuzong_log_fd = fd;
  if (fd >= 0 && strstr(m, "MF.log")) g_mf_log_fd = fd;
  io_ring_push("open(%s flags=0x%x) -> %d err=%d", m, bionic_flags, fd, errno);
  if (g_hf_py_trace && g_py_trace_left > 0) {
    g_py_trace_left--;
    hf_log_printf("[py] openat(%s, 0x%x) -> fd=%d err=%d\n", m, bionic_flags, fd, errno);
  } else if (fd < 0) {
    static int s_omiss = 0;
    if (s_omiss++ < 40) hf_log_printf("[io/MISS] open(%s, 0x%x) -> -1 (errno=%d)\n", m, bionic_flags, errno);
  } else {
    static int s_ohit = 0;
    if (s_ohit++ < 40) hf_log_printf("[io/OK] open(%s, 0x%x) -> fd=%d\n", m, bionic_flags, fd);
  }
  return fd;
}

int hf_open_2(const char *p, int bionic_flags) {
  int sfd = fakefd_open_special(p);
  if (sfd >= 0) return sfd;
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int fd = open(m, translate_open_flags(bionic_flags), 0666);
  if (fd >= 0) pcache_invalidate_fd_tagged(fd, "open_2");
  if (fd < 0 && (errno == EMFILE || errno == ENFILE || errno == ENOMEM || errno == EIO)) {
    hf_log_printf("[io/ERR-LIMIT] open_2(%s) FAILED errno=%d\n", m, errno);
  }
  if (fd >= 0 && (bionic_flags & BIONIC_O_CREAT)) neg_stat_invalidate_all();
  return fd;
}

int hf_stat(const char *p, struct hf_bionic_stat *st) {
  if (!p || !st) { errno = EINVAL; return -1; }
  if (strcmp(p, "/__nx_ui_poll_plus__") == 0) {
    if (hf_ndk_consume_ui_evt(1)) {
      memset(st, 0, sizeof(*st));
      st->st_mode = S_IFREG | 0666;
      return 0;
    }
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_poll_minus__") == 0) {
    if (hf_ndk_consume_ui_evt(2)) {
      memset(st, 0, sizeof(*st));
      st->st_mode = S_IFREG | 0666;
      return 0;
    }
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_tap_shop__") == 0) {
    hf_ndk_trigger_ui_tap(1);
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG | 0666;
    return 0;
  }
  if (strcmp(p, "/__nx_ui_tap_setting__") == 0) {
    hf_ndk_trigger_ui_tap(2);
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG | 0666;
    return 0;
  }
  if (strcmp(p, "/__nx_ui_poll_x__") == 0) {
    if (hf_ndk_consume_ui_evt(3)) {
      memset(st, 0, sizeof(*st));
      st->st_mode = S_IFREG | 0666;
      return 0;
    }
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_tap_x__") == 0) {
    hf_ndk_trigger_ui_tap(3);
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFREG | 0666;
    return 0;
  }
  if (strcmp(p, "/dev/urandom") == 0 || strcmp(p, "/dev/random") == 0 || strcmp(p, "/dev/null") == 0) {
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFCHR | 0666;
    st->st_nlink = 1;
    st->st_blksize = 4096;
    st->st_rdev = 0x0109;
    return 0;
  }
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  if (neg_stat_lookup(m)) {
    errno = ENOENT;
    return -1;
  }
  hf_ryujinx_tls_guard[0] = 0;
  struct stat nst;
  int r = stat(m, &nst);
  if (r == 0) {
    convert_stat(&nst, st);
    if (g_hf_py_trace && g_py_trace_left > 0) {
      g_py_trace_left--;
      hf_log_printf("[py] stat(%s) -> sz=%lld\n", m, (long long)nst.st_size);
    } else {
      static int s_shit = 0;
      if (s_shit++ < 25) hf_log_printf("[io/OK] stat(%s) -> sz=%lld\n", m, (long long)nst.st_size);
    }
  } else {
    if (errno == ENOENT) neg_stat_insert(m);
    if (g_hf_py_trace && g_py_trace_left > 0 && py_path_interesting(m) &&
        !strstr(m, "ue_site.py") && !strstr(m, "zuzong_offline.py")) {
      g_py_trace_left--;
      hf_log_printf("[py/MISS] stat(%s)\n", m);
    } else if (!strstr(m, "ue_site.py") && !strstr(m, "zuzong_offline.py")) {
      static int s_smiss = 0;
      if (s_smiss++ < 40) hf_log_printf("[io/MISS] stat(%s)\n", m);
    }
  }
  return r;
}

int hf_lstat(const char *p, struct hf_bionic_stat *st) {
  return hf_stat(p, st);
}

int hf_fstat(int fd, struct hf_bionic_stat *st) {
  if (!st) { errno = EINVAL; return -1; }
  if (fd == 0 || fd == 1 || fd == 2) {
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFCHR | 0666;
    st->st_nlink = 1;
    st->st_blksize = 4096;
    return 0;
  }
  if (hf_fakefd_is_fake(fd)) return fakefd_fstat_special(fd, st);
  if (hf_is_sockfd(fd)) {
    memset(st, 0, sizeof(*st));
    st->st_mode = 0140777u; /* S_IFSOCK | 0777 */
    st->st_nlink = 1;
    st->st_blksize = 4096;
    return 0;
  }
  if (hf_is_epollfd(fd) || hf_is_eventfd(fd)) {
    memset(st, 0, sizeof(*st));
    st->st_mode = S_IFCHR | 0666;
    st->st_nlink = 1;
    st->st_blksize = 4096;
    return 0;
  }
  struct stat nst;
  memset(&nst, 0, sizeof(nst));
  int r = fstat(fd, &nst);
  if (r == 0) convert_stat(&nst, st);
  static int s_fs = 0;
  if (r != 0 || s_fs++ < 10) {
    hf_log_printf("[io] fstat(fd=%d) -> r=%d sz=%lld\n", fd, r, (long long)(r == 0 ? nst.st_size : 0));
  }
  return r;
}

int hf_fstatat(int dirfd, const char *p, struct hf_bionic_stat *st, int flags) {
  (void)dirfd; (void)flags;
  return hf_stat(p, st);
}

void *hf_opendir(const char *p) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  void *d = opendir(m);
  if (!d && (errno == EMFILE || errno == ENFILE || errno == ENOMEM)) {
    hf_log_printf("[io/ERR-LIMIT] opendir(%s) FAILED errno=%d\n", m, errno);
  }
  if (g_hf_py_trace && g_py_trace_left > 0) {
    g_py_trace_left--;
    hf_log_printf("[py] opendir(%s) -> %p\n", m, d);
  }
  return d;
}

void *hf_readdir(void *dirp) {
  if (!dirp) return NULL;
  struct dirent *e = readdir((DIR *)dirp);
  if (!e) return NULL;
  static struct hf_bionic_dirent out;
  memset(&out, 0, sizeof(out));
  out.d_ino = (uint64_t)e->d_ino;
  out.d_reclen = (uint16_t)sizeof(out);
  out.d_type = (uint8_t)e->d_type;
  snprintf(out.d_name, sizeof(out.d_name), "%s", e->d_name);
  return &out;
}

int hf_access(const char *p, int mode) {
  if (!p) { errno = EINVAL; return -1; }
  if (strcmp(p, "/__nx_ui_poll_plus__") == 0) {
    if (hf_ndk_consume_ui_evt(1)) return 0;
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_poll_minus__") == 0) {
    if (hf_ndk_consume_ui_evt(2)) return 0;
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_tap_shop__") == 0) {
    hf_ndk_trigger_ui_tap(1);
    return 0;
  }
  if (strcmp(p, "/__nx_ui_tap_setting__") == 0) {
    hf_ndk_trigger_ui_tap(2);
    return 0;
  }
  if (strcmp(p, "/__nx_ui_poll_x__") == 0) {
    if (hf_ndk_consume_ui_evt(3)) return 0;
    errno = ENOENT;
    return -1;
  }
  if (strcmp(p, "/__nx_ui_tap_x__") == 0) {
    hf_ndk_trigger_ui_tap(3);
    return 0;
  }
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  if ((mode == F_OK || mode == R_OK) && neg_stat_lookup(m)) {
    errno = ENOENT;
    return -1;
  }
  int r = access(m, mode);
  if (r != 0) {
    if (errno == ENOENT && (mode == F_OK || mode == R_OK)) neg_stat_insert(m);
    static int s_amiss = 0;
    if (s_amiss++ < 25) hf_log_printf("[io/MISS] access(%s)\n", m);
  }
  return r;
}

int hf_mkdir(const char *p, unsigned mode) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int r = mkdir(m, (mode_t)mode);
  if (r == 0) neg_stat_invalidate_all();
  return r;
}

int hf_mkdirat(int dirfd, const char *p, unsigned mode) {
  (void)dirfd;
  return hf_mkdir(p, mode);
}

int hf_remove(const char *p) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int r = remove(m);
  if (r == 0) neg_stat_invalidate_all();
  return r;
}

int hf_rename(const char *a, const char *b) {
  char ma[640], mb[640];
  hf_translate_path(a, ma, sizeof(ma));
  hf_translate_path(b, mb, sizeof(mb));
  if (rename(ma, mb) == 0) { neg_stat_invalidate_all(); return 0; }
  /* Horizon OS does not overwrite existing destinations; displace old file */
  struct stat st;
  if (stat(mb, &st) == 0) {
    char aside[700];
    snprintf(aside, sizeof(aside), "%s.rnold", mb);
    remove(aside);
    if (rename(mb, aside) == 0) {
      if (rename(ma, mb) == 0) {
        remove(aside);
        neg_stat_invalidate_all();
        return 0;
      }
      rename(aside, mb);
    }
  }
  return -1;
}

int hf_renameat(int da, const char *a, int db, const char *b) {
  (void)da; (void)db;
  return hf_rename(a, b);
}

int hf_unlink(const char *p) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int r = unlink(m);
  if (r == 0) neg_stat_invalidate_all();
  return r;
}

int hf_unlinkat(int dirfd, const char *p, int flags) {
  (void)dirfd; (void)flags;
  return hf_unlink(p);
}

int hf_rmdir(const char *p) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  int r = rmdir(m);
  if (r == 0) neg_stat_invalidate_all();
  return r;
}

char *hf_realpath(const char *p, char *res) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  if (res) {
    strncpy(res, m, 639);
    res[639] = '\0';
    return res;
  }
  return strdup(m);
}

int hf_chdir(const char *p) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  return chdir(m);
}

/* =========================================================================
 * Bionic Clock Translation
 * Linux/Android: REALTIME=0, MONOTONIC=1, PROCESS=2, THREAD=3,
 *                MONOTONIC_RAW=4, REALTIME_COARSE=5, MONOTONIC_COARSE=6, BOOTTIME=7
 * Newlib/libnx:  CLOCK_REALTIME=1, CLOCK_MONOTONIC=4
 * ========================================================================= */
static clockid_t map_bionic_clock(int bionic_clk) {
  switch (bionic_clk) {
    case 0:
    case 5:
      return CLOCK_REALTIME;
    default:
      return CLOCK_MONOTONIC;
  }
}

int hf_clock_gettime(int bionic_clk, struct timespec *ts) {
  return clock_gettime(map_bionic_clock(bionic_clk), ts);
}

int hf_clock_getres(int bionic_clk, struct timespec *ts) {
  return clock_getres(map_bionic_clock(bionic_clk), ts);
}

_Static_assert(sizeof(struct hf_bionic_tm) == 56, "Bionic AArch64 struct tm must be 56 bytes");

static void hf_fill_bionic_tm(struct hf_bionic_tm *dst, const struct tm *src) {
  dst->tm_sec    = src->tm_sec;
  dst->tm_min    = src->tm_min;
  dst->tm_hour   = src->tm_hour;
  dst->tm_mday   = src->tm_mday;
  dst->tm_mon    = src->tm_mon;
  dst->tm_year   = src->tm_year;
  dst->tm_wday   = src->tm_wday;
  dst->tm_yday   = src->tm_yday;
  dst->tm_isdst  = src->tm_isdst;
  dst->_pad      = 0;
  dst->tm_gmtoff = 0;
  dst->tm_zone   = "UTC";
}

struct hf_bionic_tm *hf_gmtime_r(const time_t *t, struct hf_bionic_tm *out) {
  struct tm tmp;
  if (!t || !out || !gmtime_r(t, &tmp)) return NULL;
  hf_fill_bionic_tm(out, &tmp);
  return out;
}

struct hf_bionic_tm *hf_gmtime(const time_t *t) {
  static _Thread_local struct hf_bionic_tm s_gm_tm;
  return hf_gmtime_r(t, &s_gm_tm);
}

struct hf_bionic_tm *hf_localtime_r(const time_t *t, struct hf_bionic_tm *out) {
  struct tm tmp;
  if (!t || !out || !localtime_r(t, &tmp)) return NULL;
  hf_fill_bionic_tm(out, &tmp);
  return out;
}

struct hf_bionic_tm *hf_localtime(const time_t *t) {
  static _Thread_local struct hf_bionic_tm s_loc_tm;
  return hf_localtime_r(t, &s_loc_tm);
}

/* =========================================================================
 * Bionic Locale (non-NULL fake C locale handle)
 * ========================================================================= */
void *hf_newlocale(int mask, const char *locale, void *base) {
  (void)mask; (void)locale; (void)base;
  return (void *)(uintptr_t)1;
}

void hf_freelocale(void *loc) { (void)loc; }

void *hf_uselocale(void *loc) {
  (void)loc;
  return (void *)(uintptr_t)1;
}

/* =========================================================================
 * Synthetic /proc and /sys files for Android UE4.25 (live Switch memory)
 * ========================================================================= */
static void hf_live_mem_bytes(uint64_t *total_out, uint64_t *used_out, uint64_t *avail_out) {
  u64 total = 0;
  if (R_FAILED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0)) || total == 0) {
    total = 3072ULL * 1024ULL * 1024ULL;
  }
  struct mallinfo mi = mallinfo();
  uint64_t used = (uint64_t)(uint32_t)mi.uordblks;
  /* Report 2.25 GB physical total (< 3 GB bucket) and 589 MB reserve so UE4.25
   * stays on its 2 GB Android memory tier and trims aggressively before 3.19 GB. */
  uint64_t rep_total = (total > (2304ULL << 20)) ? (2304ULL << 20) : total;
  const uint64_t reserve = 589ULL * 1024ULL * 1024ULL;
  uint64_t usable = (total > reserve) ? (total - reserve) : total;
  uint64_t avail = (usable > used) ? (usable - used) : (16ULL * 1024ULL * 1024ULL);
  if (total_out) *total_out = rep_total;
  if (used_out)  *used_out  = used;
  if (avail_out) *avail_out = avail;
}

static Mutex    g_proc_ring_lock;
static char     g_proc_ring[8][512];
static unsigned g_proc_ring_idx = 0;

static const char *hf_synthetic_proc(const char *path) {
  if (!path) return NULL;
  if (strstr(path, "/cmdline")) return "com.zuzong.thienkhai.offline.v3";
  if (strcmp(path, "/proc/self/status") == 0) {
    uint64_t total = 0, used = 0, avail = 0;
    hf_live_mem_bytes(&total, &used, &avail);
    uint64_t used_kb = used / 1024ULL;
    uint64_t tot_kb  = total / 1024ULL;
    mutexLock(&g_proc_ring_lock);
    char *slot = g_proc_ring[(g_proc_ring_idx++) & 7u];
    snprintf(slot, sizeof(g_proc_ring[0]),
             "Name:\tHyperFront\n"
             "State:\tR (running)\n"
             "Tgid:\t1000\n"
             "Pid:\t1000\n"
             "PPid:\t1\n"
             "TracerPid:\t0\n"
             "VmPeak:\t%8llu kB\n"
             "VmSize:\t%8llu kB\n"
             "VmRSS:\t%8llu kB\n"
             "VmData:\t%8llu kB\n"
             "Threads:\t4\n",
             (unsigned long long)tot_kb,
             (unsigned long long)tot_kb,
             (unsigned long long)used_kb,
             (unsigned long long)used_kb);
    mutexUnlock(&g_proc_ring_lock);
    return slot;
  }
  if (strcmp(path, "/proc/meminfo") == 0) {
    uint64_t total = 0, used = 0, avail = 0;
    hf_live_mem_bytes(&total, &used, &avail);
    uint64_t tot_kb   = total / 1024ULL;
    uint64_t avail_kb = avail / 1024ULL;
    mutexLock(&g_proc_ring_lock);
    char *slot = g_proc_ring[(g_proc_ring_idx++) & 7u];
    snprintf(slot, sizeof(g_proc_ring[0]),
             "MemTotal:       %8llu kB\n"
             "MemFree:        %8llu kB\n"
             "MemAvailable:   %8llu kB\n"
             "Buffers:               0 kB\n"
             "Cached:            65536 kB\n"
             "SwapTotal:             0 kB\n"
             "SwapFree:              0 kB\n",
             (unsigned long long)tot_kb,
             (unsigned long long)avail_kb,
             (unsigned long long)avail_kb);
    mutexUnlock(&g_proc_ring_lock);
    return slot;
  }
  if (strcmp(path, "/proc/cpuinfo") == 0) {
    return "processor\t: 0\nprocessor\t: 1\nprocessor\t: 2\n"
           "Features\t: fp asimd aes pmull sha1 sha2 crc32\n"
           "CPU implementer\t: 0x41\nCPU architecture: 8\nCPU variant\t: 0x1\n"
           "CPU part\t: 0xd07\nCPU revision\t: 1\n"
           "Hardware\t: Tegra210\n";
  }
  if (strcmp(path, "/proc/self/cmdline") == 0) {
    return "com.zuzong.thienkhai.offline.v3";
  }
  if (strcmp(path, "/proc/self/maps") == 0) {
    return "";
  }
  if (strstr(path, "cpu_capacity")) return "1024\n";
  if (strstr(path, "cpuinfo_max_freq") || strstr(path, "scaling_max_freq")) return "1785000\n";
  if (strstr(path, "cpuinfo_min_freq") || strstr(path, "scaling_min_freq")) return "1020000\n";
  if (strstr(path, "/cpu/possible") || strstr(path, "/cpu/present") || strstr(path, "/cpu/online"))
    return "0-2\n";
  if (strncmp(path, "/proc/", 6) == 0 || strncmp(path, "/sys/", 5) == 0)
    return "";
  return NULL;
}

/* =========================================================================
 * fake_sF-aware stdio wrappers
 * ========================================================================= */
FILE *hf_fopen(const char *p, const char *mode) {
  const char *synth = hf_synthetic_proc(p);
  if (synth) {
    size_t n = strlen(synth);
    if (n == 0) {
      return NULL;
    }
    return fmemopen((void *)synth, n, "r");
  }
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  if (g_hf_cfg.log_jni && p && strstr(p, "pyvenv.cfg")) g_hf_py_trace = 1;
  FILE *fp = fopen(m, mode);
  if (fp) {
    int ffd = fileno(fp);
    if (ffd >= 0) pcache_invalidate_fd_tagged(ffd, "fopen");
  }
  if (fp && mode && (strchr(mode, 'w') || strchr(mode, 'a'))) neg_stat_invalidate_all();
  if (!fp && (errno == EMFILE || errno == ENFILE || errno == ENOMEM)) {
    hf_log_printf("[io/ERR-LIMIT] fopen(%s) FAILED errno=%d\n", m, errno);
  }
  if (g_hf_py_trace && g_py_trace_left > 0) {
    g_py_trace_left--;
    hf_log_printf("[py] fopen(%s, %s) -> %p\n", m, mode ? mode : "?", (void *)fp);
  } else if (!fp) {
    static int s_fmiss = 0;
    if (s_fmiss++ < 40) hf_log_printf("[io/MISS] fopen(%s, %s) -> NULL\n", m, mode ? mode : "?");
  } else {
    static int s_fhit = 0;
    if (s_fhit++ < 25) hf_log_printf("[io/OK] fopen(%s, %s)\n", m, mode ? mode : "?");
  }
  return fp;
}

FILE *fopen_fake(const char *path, const char *mode) {
  return hf_fopen(path, mode);
}

FILE *hf_freopen(const char *p, const char *mode, FILE *fp) {
  char m[640];
  hf_translate_path(p, m, sizeof(m));
  if (is_fake_file(fp)) {
    FILE *r = fopen(m, mode);
    if (r) {
      int nfd = fileno(r);
      if (nfd >= 0) pcache_invalidate_fd_tagged(nfd, "freopen-fake");
    }
    return r;
  }
  if (fp) {
    int ofd = fileno(fp);
    if (ofd >= 0) pcache_invalidate_fd_tagged(ofd, "freopen-old");
  }
  FILE *r = freopen(m, mode, fp);
  if (r) {
    int nfd = fileno(r);
    if (nfd >= 0) pcache_invalidate_fd_tagged(nfd, "freopen-new");
  }
  return r;
}

size_t hf_fwrite(const void *ptr, size_t size, size_t n, FILE *f) {
  if (is_fake_file(f)) {
    char buf[512];
    size_t tot = size * n;
    if (tot >= sizeof(buf)) tot = sizeof(buf) - 1;
    memcpy(buf, ptr, tot);
    buf[tot] = '\0';
    hf_log_printf("[stdio] %s%s", buf, (tot > 0 && buf[tot - 1] == '\n') ? "" : "\n");
    return n;
  }
  return fwrite(ptr, size, n, f);
}

size_t hf_fread(void *ptr, size_t size, size_t n, FILE *f) {
  if (is_fake_file(f)) return 0;
  return fread(ptr, size, n, f);
}

int hf_fputc(int c, FILE *f) {
  if (is_fake_file(f)) return c;
  return fputc(c, f);
}

int hf_fputs(const char *s, FILE *f) {
  if (is_fake_file(f)) {
    if (s) hf_log_printf("[stdio] %s%s", s, (s[0] && s[strlen(s) - 1] == '\n') ? "" : "\n");
    return 0;
  }
  return fputs(s, f);
}

int hf_fflush(FILE *f) {
  if (!f || is_fake_file(f)) return 0;
  return fflush(f);
}

int hf_fclose(FILE *f) {
  if (!f || is_fake_file(f)) return 0;
  int ffd = fileno(f);
  if (ffd >= 0) pcache_invalidate_fd_tagged(ffd, "fclose");
  return fclose(f);
}

int fclose_fake(FILE *fp) {
  return hf_fclose(fp);
}

int hf_fprintf(FILE *f, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = hf_vfprintf(f, fmt, ap);
  va_end(ap);
  return r;
}

int hf_vfprintf(FILE *f, const char *fmt, va_list ap) {
  if (is_fake_file(f)) {
    char buf[512];
    int r = vsnprintf(buf, sizeof(buf), fmt ? fmt : "", ap);
    if (r > 0) {
      size_t n = (size_t)r < sizeof(buf) ? (size_t)r : sizeof(buf) - 1;
      hf_log_printf("[stdio] %s%s", buf, (n > 0 && buf[n - 1] == '\n') ? "" : "\n");
    }
    return r;
  }
  return vfprintf(f, fmt, ap);
}

int hf_getc(FILE *f) { return is_fake_file(f) ? EOF : getc(f); }
int hf_fgetc(FILE *f) { return is_fake_file(f) ? EOF : fgetc(f); }
char *hf_fgets(char *s, int n, FILE *f) { return is_fake_file(f) ? NULL : fgets(s, n, f); }
char *hf_fgets_chk(char *s, int n, FILE *f, size_t ss) { (void)ss; return hf_fgets(s, n, f); }
int hf_ungetc(int c, FILE *f) { return is_fake_file(f) ? EOF : ungetc(c, f); }
int hf_ferror(FILE *f) { return is_fake_file(f) ? 0 : ferror(f); }
int hf_feof(FILE *f) { return is_fake_file(f) ? 1 : feof(f); }
void hf_clearerr(FILE *f) { if (!is_fake_file(f)) clearerr(f); }
int hf_fileno(FILE *f) {
  if (is_fake_file(f))
    return (int)(((const uint8_t *)f - &hf_bionic_sF[0][0]) / 0x100);
  return fileno(f);
}
int hf_fseek(FILE *f, long off, int whence) { return is_fake_file(f) ? -1 : fseek(f, off, whence); }
int hf_fseeko(FILE *f, off_t off, int whence) { return is_fake_file(f) ? -1 : fseeko(f, off, whence); }
long hf_ftell(FILE *f) { return is_fake_file(f) ? -1L : ftell(f); }
off_t hf_ftello(FILE *f) { return is_fake_file(f) ? (off_t)-1 : ftello(f); }
void hf_setbuf(FILE *f, char *buf) { if (!is_fake_file(f)) setbuf(f, buf); }
int hf_setvbuf(FILE *f, char *buf, int mode, size_t size) {
  return is_fake_file(f) ? 0 : setvbuf(f, buf, mode, size);
}

/* =========================================================================
 * Bionic pthread_* & sem_* wrappers (thread-safe lazy init)
 * ========================================================================= */
static Mutex g_bionic_init_lock;

static inline void bionic_init_lock(void) { mutexLock(&g_bionic_init_lock); }
static inline void bionic_init_unlock(void) { mutexUnlock(&g_bionic_init_lock); }

/* Android Bionic AArch64 pthread_mutex_t (40B), pthread_cond_t (48B),
 * pthread_rwlock_t (56B), and sem_t (16B) only guarantee 4-byte alignment.
 * ARMv8 64-bit ldar/stlr ALWAYS trap (ESR=0x92000021) if not 8-byte aligned
 * on real Tegra X1 hardware. Round up to the first 8-byte-aligned slot inside
 * the struct (max span [7..14] <= 16 bytes for every alignment mod 8). */
static inline uintptr_t *hf_bionic_slot(void *p) {
  return (uintptr_t *)(((uintptr_t)p + 7u) & ~(uintptr_t)7u);
}

static inline uint32_t hf_bionic_init_word(const void *p) {
  uint32_t w = 0;
  memcpy(&w, p, sizeof(w));
  return w;
}

int hf_pthread_mutexattr_init(int *attr) { if (attr) *attr = 0; return 0; }
int hf_pthread_mutexattr_destroy(int *attr) { (void)attr; return 0; }
int hf_pthread_mutexattr_settype(int *attr, int type) { if (attr) *attr = type; return 0; }

int hf_pthread_mutex_init(pthread_mutex_t **uid, const int *attr) {
  if (!uid) return EINVAL;
  pthread_mutex_t *m = (pthread_mutex_t *)calloc(1, sizeof(pthread_mutex_t));
  if (!m) return ENOMEM;
  int recursive = (attr && *attr == 1); /* Bionic PTHREAD_MUTEX_RECURSIVE == 1 */
  int ret;
  if (recursive) {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    ret = pthread_mutex_init(m, &a);
    pthread_mutexattr_destroy(&a);
  } else {
    ret = pthread_mutex_init(m, NULL);
  }
  if (ret != 0) {
    free(m);
    return ret;
  }
  __atomic_store_n(hf_bionic_slot(uid), (uintptr_t)m, __ATOMIC_RELEASE);
  return 0;
}

int hf_pthread_mutex_destroy(pthread_mutex_t **uid) {
  if (!uid) return 0;
  uintptr_t *slot = hf_bionic_slot(uid);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) {
    pthread_mutex_destroy((pthread_mutex_t *)cur);
    free((void *)cur);
    __atomic_store_n(slot, 0, __ATOMIC_RELEASE);
  }
  uint32_t z = 0;
  memcpy(uid, &z, sizeof(z));
  return 0;
}

static pthread_mutex_t *ensure_mutex(pthread_mutex_t **uid) {
  if (!uid) return NULL;
  uintptr_t *slot = hf_bionic_slot(uid);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) return (pthread_mutex_t *)cur;
  bionic_init_lock();
  cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur < 0x10000u) {
    int recursive = (hf_bionic_init_word(uid) == 0x4000u);
    int attr = 1;
    if (hf_pthread_mutex_init(uid, recursive ? &attr : NULL) == 0)
      cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    else
      cur = 0;
  }
  bionic_init_unlock();
  return (cur >= 0x10000u) ? (pthread_mutex_t *)cur : NULL;
}

int hf_pthread_mutex_lock(pthread_mutex_t **uid) {
  pthread_mutex_t *m = ensure_mutex(uid);
  if (!m) return EINVAL;
  if (g_hf_py_trace) {
    int tr = pthread_mutex_trylock(m);
    if (tr == 0) return 0;
    if (tr == EBUSY) {
      void *ra = __builtin_return_address(0);
      HfThrWaitSlot *s = thr_wait_slot();
      thr_wait_enter(s, "mutex_lock", (void *)uid, ra);
      for (int i = 0; i < 500; i++) {
        svcSleepThread(1000000ULL);
        tr = pthread_mutex_trylock(m);
        if (tr == 0) {
          thr_wait_leave(s);
          return 0;
        }
        if (tr != EBUSY) break;
      }
      if (tr == EBUSY && __sync_fetch_and_add(&g_lock_stall_log_cnt, 1) < 20) {
        hf_log_printf("[LOCK-STALL] mutex_lock mtx=%p ra=%p (libUE4+0x%lx) tid=0x%lx\n",
                      (void *)uid, ra, (unsigned long)thr_ue4_off(ra),
                      (unsigned long)pthread_self());
      }
      int rc = pthread_mutex_lock(m);
      thr_wait_leave(s);
      return rc;
    }
    return tr;
  }
  return pthread_mutex_lock(m);
}

int hf_pthread_mutex_trylock(pthread_mutex_t **uid) {
  pthread_mutex_t *m = ensure_mutex(uid);
  if (!m) return EINVAL;
  return pthread_mutex_trylock(m);
}

int hf_pthread_mutex_unlock(pthread_mutex_t **uid) {
  pthread_mutex_t *m = ensure_mutex(uid);
  if (!m) return EINVAL;
  return pthread_mutex_unlock(m);
}

int hf_pthread_mutex_timedlock(pthread_mutex_t **uid, const struct timespec *abs) {
  (void)abs;
  pthread_mutex_t *m = ensure_mutex(uid);
  if (!m) return EINVAL;
  for (int i = 0; i < 1000; i++) {
    if (pthread_mutex_trylock(m) == 0) return 0;
    svcSleepThread(1000000ULL);
  }
  return BIONIC_ETIMEDOUT;
}

int hf_pthread_condattr_init(int *attr) { if (attr) *attr = 0; return 0; }
int hf_pthread_condattr_destroy(int *attr) { (void)attr; return 0; }

int hf_pthread_cond_init(pthread_cond_t **cnd, const int *attr) {
  (void)attr;
  if (!cnd) return EINVAL;
  pthread_cond_t *c = (pthread_cond_t *)calloc(1, sizeof(pthread_cond_t));
  if (!c) return ENOMEM;
  int ret = pthread_cond_init(c, NULL);
  if (ret != 0) {
    free(c);
    return ret;
  }
  __atomic_store_n(hf_bionic_slot(cnd), (uintptr_t)c, __ATOMIC_RELEASE);
  return 0;
}

int hf_pthread_cond_destroy(pthread_cond_t **cnd) {
  if (!cnd) return 0;
  uintptr_t *slot = hf_bionic_slot(cnd);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) {
    pthread_cond_destroy((pthread_cond_t *)cur);
    free((void *)cur);
    __atomic_store_n(slot, 0, __ATOMIC_RELEASE);
  }
  return 0;
}

static pthread_cond_t *ensure_cond(pthread_cond_t **cnd) {
  if (!cnd) return NULL;
  uintptr_t *slot = hf_bionic_slot(cnd);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) return (pthread_cond_t *)cur;
  bionic_init_lock();
  cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur < 0x10000u) {
    if (hf_pthread_cond_init(cnd, NULL) == 0)
      cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
    else
      cur = 0;
  }
  bionic_init_unlock();
  return (cur >= 0x10000u) ? (pthread_cond_t *)cur : NULL;
}

int hf_pthread_cond_broadcast(pthread_cond_t **cnd) {
  pthread_cond_t *c = ensure_cond(cnd);
  if (!c) return EINVAL;
  return pthread_cond_broadcast(c);
}

int hf_pthread_cond_signal(pthread_cond_t **cnd) {
  pthread_cond_t *c = ensure_cond(cnd);
  if (!c) return EINVAL;
  return pthread_cond_signal(c);
}

#define HF_COND_WAIT_CAP_MS      250
#define HF_COND_TIMEDWAIT_CAP_MS 100

int hf_pthread_cond_wait(pthread_cond_t **cnd, pthread_mutex_t **mtx) {
  pthread_cond_t *c = ensure_cond(cnd);
  if (!c) return EINVAL;
  pthread_mutex_t *m = ensure_mutex(mtx);
  if (!m) return EINVAL;
  struct timespec cap;
  clock_gettime(CLOCK_REALTIME, &cap);
  long add = HF_COND_WAIT_CAP_MS * 1000000L;
  cap.tv_sec += (cap.tv_nsec + add) / 1000000000L;
  cap.tv_nsec = (cap.tv_nsec + add) % 1000000000L;
  void *ra = __builtin_return_address(0);
  py_wait_probe("cond_w", ra, HF_COND_WAIT_CAP_MS);
  HfThrWaitSlot *s = g_hf_py_trace ? thr_wait_slot() : NULL;
  thr_wait_enter(s, "cond_w", (void *)cnd, ra);
  int r = pthread_cond_timedwait(c, m, &cap);
  thr_wait_leave(s);
  return (r == ETIMEDOUT) ? 0 : r;
}

int hf_pthread_cond_timedwait(pthread_cond_t **cnd, pthread_mutex_t **mtx,
                              const struct timespec *t) {
  pthread_cond_t *c = ensure_cond(cnd);
  if (!c) return EINVAL;
  pthread_mutex_t *m = ensure_mutex(mtx);
  if (!m) return EINVAL;
  struct timespec now_rt, now_mono;
  clock_gettime(CLOCK_REALTIME, &now_rt);
  clock_gettime(CLOCK_MONOTONIC, &now_mono);
  int64_t cap_ns = (int64_t)HF_COND_TIMEDWAIT_CAP_MS * 1000000LL;
  int64_t rem_ns = cap_ns;
  int capped = 0;
  if (t) {
    const struct timespec *ref = (t->tv_sec >= 1000000000L) ? &now_rt : &now_mono;
    rem_ns = (int64_t)(t->tv_sec - ref->tv_sec) * 1000000000LL +
             (int64_t)(t->tv_nsec - ref->tv_nsec);
    if (rem_ns < 0) rem_ns = 0;
    if (rem_ns > cap_ns) { rem_ns = cap_ns; capped = 1; }
  }
  void *ra = __builtin_return_address(0);
  py_wait_probe("cond_tw", ra, (long)(rem_ns / 1000000LL));
  struct timespec use = now_rt;
  int64_t tot_ns = (int64_t)use.tv_nsec + rem_ns;
  use.tv_sec += (time_t)(tot_ns / 1000000000LL);
  use.tv_nsec = (long)(tot_ns % 1000000000LL);
  HfThrWaitSlot *s = g_hf_py_trace ? thr_wait_slot() : NULL;
  thr_wait_enter(s, "cond_tw", (void *)cnd, ra);
  int r = pthread_cond_timedwait(c, m, &use);
  thr_wait_leave(s);
  if (r == ETIMEDOUT) return capped ? 0 : BIONIC_ETIMEDOUT;
  return r;
}

typedef struct { RwLock lock; } HfRwLock;

static HfRwLock *ensure_rwlock(void **storage) {
  if (!storage) return NULL;
  uintptr_t *slot = hf_bionic_slot(storage);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) return (HfRwLock *)cur;
  bionic_init_lock();
  cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur < 0x10000u) {
    HfRwLock *l = (HfRwLock *)calloc(1, sizeof(HfRwLock));
    if (l) rwlockInit(&l->lock);
    __atomic_store_n(slot, (uintptr_t)l, __ATOMIC_RELEASE);
    cur = (uintptr_t)l;
  }
  bionic_init_unlock();
  return (HfRwLock *)cur;
}

int hf_pthread_rwlock_init(void **rw, const void *attr) {
  (void)attr;
  if (!rw) return EINVAL;
  HfRwLock *l = (HfRwLock *)calloc(1, sizeof(HfRwLock));
  if (!l) return ENOMEM;
  rwlockInit(&l->lock);
  __atomic_store_n(hf_bionic_slot(rw), (uintptr_t)l, __ATOMIC_RELEASE);
  return 0;
}

int hf_pthread_rwlock_destroy(void **rw) {
  if (!rw) return 0;
  uintptr_t *slot = hf_bionic_slot(rw);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) {
    free((void *)cur);
    __atomic_store_n(slot, 0, __ATOMIC_RELEASE);
  }
  return 0;
}

int hf_pthread_rwlock_rdlock(void **rw) {
  HfRwLock *l = ensure_rwlock(rw);
  if (!l) return ENOMEM;
  if (g_hf_py_trace && !rwlockTryReadLock(&l->lock)) {
    void *ra = __builtin_return_address(0);
    HfThrWaitSlot *s = thr_wait_slot();
    thr_wait_enter(s, "rwlock_rd", (void *)rw, ra);
    int got = 0;
    for (int i = 0; i < 500; i++) {
      svcSleepThread(1000000ULL);
      if (rwlockTryReadLock(&l->lock)) { got = 1; break; }
    }
    if (!got) {
      if (__sync_fetch_and_add(&g_lock_stall_log_cnt, 1) < 20) {
        hf_log_printf("[LOCK-STALL] rwlock_rd rw=%p ra=%p (libUE4+0x%lx) tid=0x%lx\n",
                      (void *)rw, ra, (unsigned long)thr_ue4_off(ra),
                      (unsigned long)pthread_self());
      }
      rwlockReadLock(&l->lock);
    }
    thr_wait_leave(s);
    return 0;
  }
  if (!g_hf_py_trace) rwlockReadLock(&l->lock);
  return 0;
}

int hf_pthread_rwlock_tryrdlock(void **rw) {
  HfRwLock *l = ensure_rwlock(rw);
  if (!l) return ENOMEM;
  return rwlockTryReadLock(&l->lock) ? 0 : EBUSY;
}

int hf_pthread_rwlock_wrlock(void **rw) {
  HfRwLock *l = ensure_rwlock(rw);
  if (!l) return ENOMEM;
  if (g_hf_py_trace && !rwlockTryWriteLock(&l->lock)) {
    void *ra = __builtin_return_address(0);
    HfThrWaitSlot *s = thr_wait_slot();
    thr_wait_enter(s, "rwlock_wr", (void *)rw, ra);
    int got = 0;
    for (int i = 0; i < 500; i++) {
      svcSleepThread(1000000ULL);
      if (rwlockTryWriteLock(&l->lock)) { got = 1; break; }
    }
    if (!got) {
      if (__sync_fetch_and_add(&g_lock_stall_log_cnt, 1) < 20) {
        hf_log_printf("[LOCK-STALL] rwlock_wr rw=%p ra=%p (libUE4+0x%lx) tid=0x%lx\n",
                      (void *)rw, ra, (unsigned long)thr_ue4_off(ra),
                      (unsigned long)pthread_self());
      }
      rwlockWriteLock(&l->lock);
    }
    thr_wait_leave(s);
    return 0;
  }
  if (!g_hf_py_trace) rwlockWriteLock(&l->lock);
  return 0;
}

int hf_pthread_rwlock_unlock(void **rw) {
  HfRwLock *l = ensure_rwlock(rw);
  if (!l) return EINVAL;
  if (rwlockIsWriteLockHeldByCurrentThread(&l->lock))
    rwlockWriteUnlock(&l->lock);
  else
    rwlockReadUnlock(&l->lock);
  return 0;
}

int hf_pthread_once(volatile int *once, void (*init)(void)) {
  if (!once || !init) return EINVAL;
  int st = __atomic_load_n(once, __ATOMIC_ACQUIRE);
  if (st == 2) return 0;
  int expected = 0;
  if (__atomic_compare_exchange_n(once, &expected, 1, 0,
                                  __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
    (*init)();
    __atomic_store_n(once, 2, __ATOMIC_RELEASE);
    return 0;
  }
  while (__atomic_load_n(once, __ATOMIC_ACQUIRE) == 1)
    svcSleepThread(100000ULL);
  return 0;
}

#define HF_ATTR_MAGIC 0x41545452u /* 'ATTR' */
typedef struct {
  uint32_t magic;
  uint32_t detach;
  size_t   stacksize;
} HfBionicAttr;

int hf_pthread_attr_init(void *attr) {
  if (attr) {
    HfBionicAttr *o = (HfBionicAttr *)attr;
    o->magic = HF_ATTR_MAGIC;
    o->detach = 0;
    o->stacksize = 0;
  }
  return 0;
}

int hf_pthread_attr_destroy(void *attr) { (void)attr; return 0; }

int hf_pthread_attr_setdetachstate(void *attr, int state) {
  if (attr) {
    HfBionicAttr *o = (HfBionicAttr *)attr;
    if (o->magic == HF_ATTR_MAGIC) o->detach = (uint32_t)state;
  }
  return 0;
}

int hf_pthread_attr_setstacksize(void *attr, size_t stacksize) {
  if (attr) {
    HfBionicAttr *o = (HfBionicAttr *)attr;
    if (o->magic == HF_ATTR_MAGIC) o->stacksize = stacksize;
  }
  return 0;
}

int hf_pthread_attr_getstacksize(const void *attr, size_t *stacksize) {
  if (stacksize) {
    const HfBionicAttr *o = (const HfBionicAttr *)attr;
    *stacksize = (attr && o->magic == HF_ATTR_MAGIC && o->stacksize)
                     ? o->stacksize
                     : (512u * 1024u);
  }
  return 0;
}

int hf_pthread_attr_setschedparam(void *attr, const void *param) {
  (void)attr; (void)param;
  return 0;
}

typedef struct {
  void *(*entry)(void *);
  void *arg;
  uint8_t tls[HF_BIONIC_TLS_SIZE] __attribute__((aligned(16)));
} HfThreadStart;

static void *hf_thread_trampoline(void *p) {
  HfThreadStart *ts = (HfThreadStart *)p;
  hf_install_bionic_tls(ts->tls);
  void *ret = ts->entry(ts->arg);
  return ret;
}

int hf_pthread_create(pthread_t *thread, const void *bionic_attr,
                      void *(*entry)(void *), void *arg) {
  if (!thread || !entry) return EINVAL;
  HfThreadStart *ts = (HfThreadStart *)memalign(16, sizeof(HfThreadStart));
  if (!ts) return ENOMEM;
  memset(ts, 0, sizeof(*ts));
  ts->entry = entry;
  ts->arg = arg;

  size_t stack = 0;
  int detached = 0;
  if (bionic_attr) {
    const HfBionicAttr *o = (const HfBionicAttr *)bionic_attr;
    if (o->magic == HF_ATTR_MAGIC) {
      stack = o->stacksize;
      detached = (o->detach == 1);
    }
  }
  static int s_thread_seq = 0;
  int seq = s_thread_seq++;
  size_t min_stack = (seq == 0) ? (4096u << 10) : (1024u << 10);
  if (stack < min_stack) stack = min_stack;
  stack = (stack + 0xFFFu) & ~(size_t)0xFFFu;
  if (seq < 8) {
    hf_log_printf("[thr] pthread_create #%d stack=%zu KB\n", seq, stack >> 10);
  }
  if (g_hf_py_trace) {
    static int s_py_thr_cnt = 0;
    if (s_py_thr_cnt++ < 20) {
      hf_log_printf("[thr/py] pthread_create #%d entry=%p (libUE4+0x%lx) stack=%zu KB\n",
                    seq, (void *)entry, (unsigned long)thr_ue4_off((void *)entry), stack >> 10);
    }
  }

  pthread_attr_t na;
  pthread_attr_init(&na);
  pthread_attr_setstacksize(&na, stack);
  if (detached)
    pthread_attr_setdetachstate(&na, PTHREAD_CREATE_DETACHED);
  int rc = pthread_create(thread, &na, hf_thread_trampoline, ts);
  pthread_attr_destroy(&na);
  if (rc != 0) {
    free(ts);
    return rc;
  }
  return 0;
}

int hf_pthread_join(pthread_t thread, void **retval) {
  void *ra = __builtin_return_address(0);
  if (g_hf_py_trace) {
    py_wait_probe("pthread_join", ra, (long)(uintptr_t)thread);
    HfThrWaitSlot *s = thr_wait_slot();
    thr_wait_enter(s, "pthread_join", (void *)(uintptr_t)thread, ra);
    int r = pthread_join(thread, retval);
    thr_wait_leave(s);
    return r;
  }
  return pthread_join(thread, retval);
}

/* =========================================================================
 * Bionic pthread_key_* emulator (128 keys over 1 libnx master TLS key)
 * Horizon OS libnx only has 12 threadTlsAlloc slots; UE4.25 + CPython +
 * Wwise allocate many more. Pattern adapted from BanhMi93P/megabonk-nx.
 * ========================================================================= */
#define HF_FAKE_KEYS_MAX 128
static Mutex g_key_mtx;
static struct { int used; void (*dtor)(void *); } g_key_table[HF_FAKE_KEYS_MAX];
static pthread_key_t g_master_key;
static int g_master_key_ready = 0;
typedef struct { void *values[HF_FAKE_KEYS_MAX]; } HfKeyValues;

static void hf_master_key_dtor(void *p) {
  HfKeyValues *kv = (HfKeyValues *)p;
  for (int iter = 0; iter < 4; iter++) {
    int again = 0;
    for (int i = 0; i < HF_FAKE_KEYS_MAX; i++) {
      void *v = kv->values[i];
      if (g_key_table[i].used && g_key_table[i].dtor && v) {
        kv->values[i] = NULL;
        g_key_table[i].dtor(v);
        again = 1;
      }
    }
    if (!again) break;
  }
  free(kv);
}

int hf_pthread_key_create(unsigned *key, void (*dtor)(void *)) {
  if (!key) return EINVAL;
  mutexLock(&g_key_mtx);
  if (!g_master_key_ready) {
    if (pthread_key_create(&g_master_key, hf_master_key_dtor) != 0) {
      mutexUnlock(&g_key_mtx);
      hf_log_printf("[tls/ERR] hf_pthread_key_create: master key alloc failed!\n");
      return EAGAIN;
    }
    g_master_key_ready = 1;
  }
  for (unsigned i = 0; i < HF_FAKE_KEYS_MAX; i++) {
    if (!g_key_table[i].used) {
      g_key_table[i].used = 1;
      g_key_table[i].dtor = dtor;
      *key = i + 1; /* 1-based so 0 means unset */
      mutexUnlock(&g_key_mtx);
      return 0;
    }
  }
  mutexUnlock(&g_key_mtx);
  hf_log_printf("[tls/ERR] hf_pthread_key_create: out of %d keys!\n", HF_FAKE_KEYS_MAX);
  return EAGAIN;
}

int hf_pthread_key_delete(unsigned key) {
  if (key == 0 || key > HF_FAKE_KEYS_MAX) return EINVAL;
  mutexLock(&g_key_mtx);
  g_key_table[key - 1].used = 0;
  g_key_table[key - 1].dtor = NULL;
  mutexUnlock(&g_key_mtx);
  return 0;
}

void *hf_pthread_getspecific(unsigned key) {
  if (key == 0 || key > HF_FAKE_KEYS_MAX || !g_master_key_ready) return NULL;
  HfKeyValues *kv = (HfKeyValues *)pthread_getspecific(g_master_key);
  return kv ? kv->values[key - 1] : NULL;
}

int hf_pthread_setspecific(unsigned key, const void *value) {
  if (key == 0 || key > HF_FAKE_KEYS_MAX || !g_master_key_ready) return EINVAL;
  HfKeyValues *kv = (HfKeyValues *)pthread_getspecific(g_master_key);
  if (!kv) {
    kv = (HfKeyValues *)calloc(1, sizeof(HfKeyValues));
    if (!kv) return ENOMEM;
    pthread_setspecific(g_master_key, kv);
  }
  kv->values[key - 1] = (void *)value;
  return 0;
}

typedef struct { Semaphore sem; } HfSem;

static inline HfSem *get_sem(void **s) {
  if (!s) return NULL;
  uintptr_t cur = __atomic_load_n(hf_bionic_slot(s), __ATOMIC_ACQUIRE);
  return (cur >= 0x10000u) ? (HfSem *)cur : NULL;
}

int hf_sem_init(void **s, int pshared, unsigned int value) {
  (void)pshared;
  if (!s) return -1;
  HfSem *fs = (HfSem *)calloc(1, sizeof(HfSem));
  if (!fs) { errno = ENOMEM; return -1; }
  semaphoreInit(&fs->sem, value);
  __atomic_store_n(hf_bionic_slot(s), (uintptr_t)fs, __ATOMIC_RELEASE);
  return 0;
}

int hf_sem_destroy(void **s) {
  if (!s) return 0;
  uintptr_t *slot = hf_bionic_slot(s);
  uintptr_t cur = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
  if (cur >= 0x10000u) {
    free((void *)cur);
    __atomic_store_n(slot, 0, __ATOMIC_RELEASE);
  }
  return 0;
}

int hf_sem_post(void **s) {
  HfSem *fs = get_sem(s);
  if (fs) semaphoreSignal(&fs->sem);
  return 0;
}

int hf_sem_wait(void **s) {
  HfSem *fs = get_sem(s);
  if (fs) {
    if (g_hf_py_trace && !semaphoreTryWait(&fs->sem)) {
      void *ra = __builtin_return_address(0);
      HfThrWaitSlot *sl = thr_wait_slot();
      thr_wait_enter(sl, "sem_wait", (void *)s, ra);
      int got = 0;
      for (int i = 0; i < 500; i++) {
        svcSleepThread(1000000ULL);
        if (semaphoreTryWait(&fs->sem)) { got = 1; break; }
      }
      if (!got) {
        if (__sync_fetch_and_add(&g_lock_stall_log_cnt, 1) < 20) {
          hf_log_printf("[LOCK-STALL] sem_wait sem=%p ra=%p (libUE4+0x%lx) tid=0x%lx\n",
                        (void *)s, ra, (unsigned long)thr_ue4_off(ra),
                        (unsigned long)pthread_self());
        }
        semaphoreWait(&fs->sem);
      }
      thr_wait_leave(sl);
      return 0;
    }
    if (!g_hf_py_trace) semaphoreWait(&fs->sem);
  }
  return 0;
}

int hf_sem_trywait(void **s) {
  HfSem *fs = get_sem(s);
  if (fs && semaphoreTryWait(&fs->sem))
    return 0;
  errno = EAGAIN;
  return -1;
}

int hf_sem_timedwait(void **s, const struct timespec *abs) {
  void *ra = __builtin_return_address(0);
  py_wait_probe("sem_tw", ra, 0);
  HfThrWaitSlot *sl = g_hf_py_trace ? thr_wait_slot() : NULL;
  thr_wait_enter(sl, "sem_tw", (void *)s, ra);
  int rem_ms = 100;
  if (abs) {
    struct timespec now_rt, now_mono;
    clock_gettime(CLOCK_REALTIME, &now_rt);
    clock_gettime(CLOCK_MONOTONIC, &now_mono);
    const struct timespec *ref = (abs->tv_sec >= 1000000000L) ? &now_rt : &now_mono;
    int64_t rem_ns = (int64_t)(abs->tv_sec - ref->tv_sec) * 1000000000LL +
                     (int64_t)(abs->tv_nsec - ref->tv_nsec);
    rem_ms = (int)(rem_ns / 1000000LL);
    if (rem_ms < 0) rem_ms = 0;
    if (rem_ms > 1000) rem_ms = 1000;
  }
  if (hf_sem_trywait(s) == 0) { thr_wait_leave(sl); return 0; }
  for (int i = 0; i < rem_ms; i++) {
    svcSleepThread(1000000ULL);
    if (hf_sem_trywait(s) == 0) { thr_wait_leave(sl); return 0; }
  }
  thr_wait_leave(sl);
  errno = BIONIC_ETIMEDOUT;
  return -1;
}

int hf_sem_getvalue(void **s, int *val) {
  HfSem *fs = get_sem(s);
  if (val) *val = fs ? (int)fs->sem.count : 0;
  return 0;
}

/* =========================================================================
 * Bionic mmap / munmap / mprotect / madvise (page-granular tracking)
 * Supports sub-range munmap trimming without freeing live tails.
 * ========================================================================= */
#define BIONIC_PROT_NONE     0x0
#define BIONIC_MAP_FIXED     0x10
#define BIONIC_MAP_ANONYMOUS 0x20
#define HF_MMAP_MAX_REGIONS  65536
#define HF_MMAP_HT_SIZE      65536u
#define HF_MMAP_HT_MASK      (HF_MMAP_HT_SIZE - 1u)
#define HF_MMAP_PAGE         4096u
#define HF_MMAP_4M_SLAB      (4u * 1024u * 1024u)
#define HF_MMAP_4M_CACHE_MAX 2

typedef struct {
  uintptr_t base;
  size_t    len;
  size_t    live_bytes;
  int32_t   next;
  int       in_use;
  int       is_4m_anon;
  int       is_file;
} HfMmapRegion;

static HfMmapRegion g_mmap_regions[HF_MMAP_MAX_REGIONS];
static int32_t      g_mmap_ht[HF_MMAP_HT_SIZE];
static int32_t      g_mmap_free_head = -1;
static int          g_mmap_ht_inited = 0;

static inline uint32_t mmap_hash(uintptr_t base) {
  return (uint32_t)(((base >> 12) * 2654435761u) & HF_MMAP_HT_MASK);
}

static void mmap_ht_init_locked(void) {
  if (g_mmap_ht_inited) return;
  for (uint32_t i = 0; i < HF_MMAP_HT_SIZE; i++) g_mmap_ht[i] = -1;
  for (int i = 0; i < HF_MMAP_MAX_REGIONS - 1; i++) g_mmap_regions[i].next = i + 1;
  g_mmap_regions[HF_MMAP_MAX_REGIONS - 1].next = -1;
  g_mmap_free_head = 0;
  g_mmap_ht_inited = 1;
}
static uint64_t     g_stat_mmap_anon_bytes = 0;
static uint64_t     g_stat_mmap_file_bytes = 0;
static uint64_t     g_stat_madvise_bytes   = 0;

void hf_mmap_get_stats(uint64_t *anon_mb, uint64_t *file_mb, uint64_t *madv_mb) {
  if (anon_mb) *anon_mb = __atomic_load_n(&g_stat_mmap_anon_bytes, __ATOMIC_RELAXED) >> 20;
  if (file_mb) *file_mb = __atomic_load_n(&g_stat_mmap_file_bytes, __ATOMIC_RELAXED) >> 20;
  if (madv_mb) *madv_mb = __atomic_load_n(&g_stat_madvise_bytes, __ATOMIC_RELAXED) >> 20;
}
static void        *g_mmap_4m_cache[HF_MMAP_4M_CACHE_MAX];
static int          g_mmap_4m_cache_cnt = 0;
static Mutex        g_mmap_lock;

void hf_mmap_drain_cache(void) {
  void *ptrs[HF_MMAP_4M_CACHE_MAX];
  int n = 0;
  mutexLock(&g_mmap_lock);
  while (g_mmap_4m_cache_cnt > 0 && n < HF_MMAP_4M_CACHE_MAX) {
    ptrs[n++] = g_mmap_4m_cache[--g_mmap_4m_cache_cnt];
  }
  mutexUnlock(&g_mmap_lock);
  for (int i = 0; i < n; i++) free(ptrs[i]);
}

static size_t align_page_up(size_t n) {
  return (n + HF_MMAP_PAGE - 1) & ~(size_t)(HF_MMAP_PAGE - 1);
}

void *hf_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off) {
  if (len == 0) { errno = EINVAL; return (void *)-1; }
  size_t plen = align_page_up(len);

  if ((flags & BIONIC_MAP_FIXED) && addr != NULL) {
    if (flags & BIONIC_MAP_ANONYMOUS) {
      if (prot != BIONIC_PROT_NONE) memset(addr, 0, len);
      return addr;
    }
    if (fd >= 0) {
      mutexLock(&g_pread_lock);
      off_t cur = lseek(fd, 0, SEEK_CUR);
      off_t sk = lseek(fd, off, SEEK_SET);
      ssize_t got = (sk == (off_t)-1) ? -1 : read_full_locked(fd, addr, len);
      if (cur != (off_t)-1) lseek(fd, cur, SEEK_SET);
      mutexUnlock(&g_pread_lock);
      if (got < 0) got = 0;
      if ((size_t)got < len) memset((uint8_t *)addr + got, 0, len - (size_t)got);
      return addr;
    }
  }

  int is_anon_nonfixed = ((flags & BIONIC_MAP_ANONYMOUS) && !(flags & BIONIC_MAP_FIXED)) ? 1 : 0;
  int is_4m = (is_anon_nonfixed && plen == HF_MMAP_4M_SLAB) ? 1 : 0;
  /* Guarantee 64 KB alignment for all anonymous non-fixed mappings (required by
   * patch_ue4_binned_alloc_no_4mb_slab so BinnedAllocFromOS(64 KB) needs no slack). */
  size_t alloc_align = is_anon_nonfixed ? 0x10000u : HF_MMAP_PAGE;

  void *p = NULL;
  if (is_4m) {
    mutexLock(&g_mmap_lock);
    if (g_mmap_4m_cache_cnt > 0) {
      p = g_mmap_4m_cache[--g_mmap_4m_cache_cnt];
    }
    mutexUnlock(&g_mmap_lock);
  }
  if (!p) {
    p = memalign(alloc_align, plen);
  }
  if (!p) {
    hf_mmap_drain_cache();
    p = memalign(alloc_align, plen);
  }
  if (!p) {
    extern void dkgles_emergency_reclaim(void) __attribute__((weak));
    if (dkgles_emergency_reclaim) {
      dkgles_emergency_reclaim();
      hf_mmap_drain_cache();
      p = memalign(alloc_align, plen);
      if (p) {
        hf_log_printf("[mmap] reclaimed GPU pools -> memalign(%.2f MB) SUCCEEDED\n",
                      (double)plen / (1024.0 * 1024.0));
      }
    }
  }
  if (!p) {
    hf_log_printf("[mmap/ERR] memalign(%.2f MB, prot=0x%x, flags=0x%x, fd=%d) failed!\n",
                  (double)plen / (1024.0 * 1024.0), prot, flags, fd);
    errno = ENOMEM;
    return (void *)-1;
  }
  if (g_hf_py_trace && g_py_trace_left > 0 && plen >= 65536u) {
    g_py_trace_left--;
    hf_log_printf("[py] mmap(len=%.2f MB prot=0x%x flags=0x%x fd=%d) -> %p\n",
                  (double)plen / (1024.0 * 1024.0), prot, flags, fd, p);
  }

  if (!(flags & BIONIC_MAP_ANONYMOUS) && fd >= 0) {
    mutexLock(&g_pread_lock);
    off_t cur = lseek(fd, 0, SEEK_CUR);
    off_t sk = lseek(fd, off, SEEK_SET);
    ssize_t got = (sk == (off_t)-1) ? -1 : read_full_locked(fd, p, len);
    if (cur != (off_t)-1) lseek(fd, cur, SEEK_SET);
    mutexUnlock(&g_pread_lock);
    if (got < 0) got = 0;
    if ((size_t)got < plen) memset((uint8_t *)p + got, 0, plen - (size_t)got);
  } else {
    memset(p, 0, plen);
  }

  int is_file = (!(flags & BIONIC_MAP_ANONYMOUS) && fd >= 0) ? 1 : 0;
  mutexLock(&g_mmap_lock);
  mmap_ht_init_locked();
  int recorded = 0;
  if (g_mmap_free_head >= 0) {
    int32_t slot = g_mmap_free_head;
    HfMmapRegion *r = &g_mmap_regions[slot];
    g_mmap_free_head = r->next;
    r->base = (uintptr_t)p;
    r->len = plen;
    r->live_bytes = plen;
    r->in_use = 1;
    r->is_4m_anon = is_4m;
    r->is_file = is_file;
    uint32_t h = mmap_hash((uintptr_t)p);
    r->next = g_mmap_ht[h];
    g_mmap_ht[h] = slot;
    if (is_file) __atomic_add_fetch(&g_stat_mmap_file_bytes, (uint64_t)plen, __ATOMIC_RELAXED);
    else         __atomic_add_fetch(&g_stat_mmap_anon_bytes, (uint64_t)plen, __ATOMIC_RELAXED);
    recorded = 1;
  }
  mutexUnlock(&g_mmap_lock);
  if (!recorded) {
    static int s_mmap_full_warn = 0;
    if (s_mmap_full_warn < 8) {
      s_mmap_full_warn++;
      hf_log_printf("[mmap/WARN] region table full (%d)\n", HF_MMAP_MAX_REGIONS);
    }
  }
  return p;
}

int hf_munmap(void *addr, size_t len) {
  if (!addr || len == 0) return 0;
  uintptr_t u_lo = (uintptr_t)addr;
  uintptr_t u_hi = u_lo + align_page_up(len);

  /* O(1) exact-base fast path (99.99% of calls, incl. standalone 64 KB pools). */
  mutexLock(&g_mmap_lock);
  mmap_ht_init_locked();
  uint32_t h = mmap_hash(u_lo);
  int32_t prev = -1;
  int32_t cur = g_mmap_ht[h];
  while (cur >= 0) {
    HfMmapRegion *r = &g_mmap_regions[cur];
    uintptr_t r_lo = r->base;
    uintptr_t r_hi = r_lo + r->len;
    if (r_lo == u_lo && u_hi <= r_hi) {
      size_t ov = (size_t)(u_hi - u_lo);
      if (ov >= r->live_bytes) {
        int cache_4m = r->is_4m_anon;
        int was_file = r->is_file;
        size_t rlen = r->len;
        void *ptr = (void *)r_lo;
        if (prev >= 0) g_mmap_regions[prev].next = r->next;
        else           g_mmap_ht[h] = r->next;
        r->in_use = 0;
        r->live_bytes = 0;
        r->is_4m_anon = 0;
        r->is_file = 0;
        r->next = g_mmap_free_head;
        g_mmap_free_head = cur;
        if (was_file) __atomic_sub_fetch(&g_stat_mmap_file_bytes, (uint64_t)rlen, __ATOMIC_RELAXED);
        else          __atomic_sub_fetch(&g_stat_mmap_anon_bytes, (uint64_t)rlen, __ATOMIC_RELAXED);
        if (cache_4m && g_mmap_4m_cache_cnt < HF_MMAP_4M_CACHE_MAX) {
          g_mmap_4m_cache[g_mmap_4m_cache_cnt++] = ptr;
          ptr = NULL;
        }
        mutexUnlock(&g_mmap_lock);
        if (ptr) free(ptr);
        return 0;
      }
      r->live_bytes -= ov;
      mutexUnlock(&g_mmap_lock);
      return 0;
    }
    prev = cur;
    cur = r->next;
  }
  mutexUnlock(&g_mmap_lock);

  /* Slow path fallback for interior or multi-region unmaps. */
  void *to_free[64];
  int hit_cap = 0;
  do {
    int nfree = 0;
    hit_cap = 0;
    mutexLock(&g_mmap_lock);
    for (uint32_t bi = 0; bi < HF_MMAP_HT_SIZE; bi++) {
      int32_t bp = -1;
      int32_t bc = g_mmap_ht[bi];
      while (bc >= 0) {
        HfMmapRegion *r = &g_mmap_regions[bc];
        int32_t bn = r->next;
        uintptr_t r_lo = r->base;
        uintptr_t r_hi = r_lo + r->len;
        if (u_lo < r_hi && u_hi > r_lo) {
          uintptr_t ov_lo = (u_lo > r_lo) ? u_lo : r_lo;
          uintptr_t ov_hi = (u_hi < r_hi) ? u_hi : r_hi;
          size_t ov = (size_t)(ov_hi - ov_lo);
          if (ov >= r->live_bytes) {
            int cache_4m = r->is_4m_anon;
            int was_file = r->is_file;
            size_t rlen = r->len;
            void *ptr = (void *)r_lo;
            if (bp >= 0) g_mmap_regions[bp].next = bn;
            else         g_mmap_ht[bi] = bn;
            r->in_use = 0;
            r->live_bytes = 0;
            r->is_4m_anon = 0;
            r->is_file = 0;
            r->next = g_mmap_free_head;
            g_mmap_free_head = bc;
            if (was_file) __atomic_sub_fetch(&g_stat_mmap_file_bytes, (uint64_t)rlen, __ATOMIC_RELAXED);
            else          __atomic_sub_fetch(&g_stat_mmap_anon_bytes, (uint64_t)rlen, __ATOMIC_RELAXED);
            if (cache_4m && g_mmap_4m_cache_cnt < HF_MMAP_4M_CACHE_MAX) {
              g_mmap_4m_cache[g_mmap_4m_cache_cnt++] = ptr;
            } else {
              to_free[nfree++] = ptr;
              if (nfree == 64) { hit_cap = 1; break; }
            }
            bc = bn;
            continue;
          }
          r->live_bytes -= ov;
        }
        bp = bc;
        bc = bn;
      }
      if (hit_cap) break;
    }
    mutexUnlock(&g_mmap_lock);

    for (int k = 0; k < nfree; k++) free(to_free[k]);
  } while (hit_cap);
  return 0;
}

int hf_mprotect(void *addr, size_t len, int prot) {
  if (g_hf_py_trace && g_py_trace_left > 0) {
    g_py_trace_left--;
    hf_log_printf("[py] mprotect(%p, %zu, prot=0x%x) ra=%p\n",
                  addr, len, prot, __builtin_return_address(0));
  }
  return 0;
}

int hf_madvise(void *addr, size_t len, int advice) {
  (void)addr;
  if (advice == 4 /* MADV_DONTNEED */ && len > 0) {
    __atomic_add_fetch(&g_stat_madvise_bytes, (uint64_t)len, __ATOMIC_RELAXED);
  }
  return 0;
}

/* =========================================================================
 * Fake fd pipes (for UE4 android_native_app_glue msgpipe / ALooper)
 * Pattern adapted from BanhMi93P/megabonk-nx/source/fakefd.c
 * ========================================================================= */
#define HF_FAKE_FD_BASE 0x40000000
#define HF_MAX_FAKE_FDS 32
#define HF_PIPE_CAP     4096

enum { HF_FD_NONE = 0, HF_FD_PIPE_R, HF_FD_PIPE_W, HF_FD_URANDOM, HF_FD_DEVNULL };

typedef struct { uint8_t buf[HF_PIPE_CAP]; size_t head, len; int refs; } HfPipe;
typedef struct { int kind; HfPipe *pipe; } HfFakeFd;

static HfFakeFd g_fake_fds[HF_MAX_FAKE_FDS];
static Mutex    g_fakefd_lock;
static CondVar  g_fakefd_cond;
static int      g_fakefd_inited = 0;

typedef struct {
  int used;
  int domain;
  int type;
  int proto;
  int nonblock;
  uint16_t bound_port;
} HfFakeSock;
static HfFakeSock g_fake_socks[HF_MAX_SOCK_FDS];

typedef struct {
  int used;
  uint64_t val;
} HfEventFd;
static HfEventFd g_fake_efds[HF_MAX_EFD_FDS];

typedef struct {
  int fd;
  uint32_t events;
  uint64_t data;
} HfEpollEntry;

typedef struct {
  int used;
  HfEpollEntry entries[32];
  int count;
} HfEpoll;
static HfEpoll g_fake_epolls[HF_MAX_EPOLL_FDS];

static void fakefd_once(void) {
  if (!g_fakefd_inited) {
    mutexInit(&g_fakefd_lock);
    condvarInit(&g_fakefd_cond);
    g_fakefd_inited = 1;
  }
}

static int fakefd_alloc_slot(void) {
  for (int i = 0; i < HF_MAX_FAKE_FDS; i++)
    if (g_fake_fds[i].kind == HF_FD_NONE) return i;
  return -1;
}

static int fakefd_open_special(const char *p) {
  if (!p) return -1;
  int kind = HF_FD_NONE;
  if (strcmp(p, "/dev/urandom") == 0 || strcmp(p, "/dev/random") == 0)
    kind = HF_FD_URANDOM;
  else if (strcmp(p, "/dev/null") == 0)
    kind = HF_FD_DEVNULL;
  else
    return -1;
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int slot = fakefd_alloc_slot();
  if (slot < 0) {
    mutexUnlock(&g_fakefd_lock);
    errno = EMFILE;
    return -1;
  }
  g_fake_fds[slot].kind = kind;
  g_fake_fds[slot].pipe = NULL;
  mutexUnlock(&g_fakefd_lock);
  return HF_FAKE_FD_BASE + slot;
}

static int fakefd_fstat_special(int fd, struct hf_bionic_stat *st) {
  fakefd_once();
  int slot = fd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  int kind = g_fake_fds[slot].kind;
  mutexUnlock(&g_fakefd_lock);
  if (kind == HF_FD_NONE) { errno = EBADF; return -1; }
  memset(st, 0, sizeof(*st));
  st->st_mode = (kind == HF_FD_URANDOM || kind == HF_FD_DEVNULL)
                    ? (S_IFCHR | 0666)
                    : (S_IFIFO | 0666);
  st->st_nlink = 1;
  st->st_blksize = 4096;
  st->st_rdev = (kind == HF_FD_URANDOM) ? 0x0109 : 0;
  return 0;
}

int hf_fakefd_is_fake(int fd) {
  return fd >= HF_FAKE_FD_BASE && fd < HF_FAKE_FD_BASE + HF_MAX_FAKE_FDS;
}

size_t hf_fakefd_available(int fd) {
  if (!hf_fakefd_is_fake(fd)) return 0;
  fakefd_once();
  int slot = fd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  size_t avail = (g_fake_fds[slot].kind == HF_FD_PIPE_R && g_fake_fds[slot].pipe)
                     ? g_fake_fds[slot].pipe->len : 0;
  mutexUnlock(&g_fakefd_lock);
  return avail;
}

int hf_pipe(int fds[2]) {
  if (!fds) { errno = EINVAL; return -1; }
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int r = fakefd_alloc_slot();
  if (r < 0) { mutexUnlock(&g_fakefd_lock); errno = EMFILE; return -1; }
  g_fake_fds[r].kind = HF_FD_PIPE_R;
  int w = fakefd_alloc_slot();
  if (w < 0) { g_fake_fds[r].kind = HF_FD_NONE; mutexUnlock(&g_fakefd_lock); errno = EMFILE; return -1; }
  g_fake_fds[w].kind = HF_FD_PIPE_W;
  HfPipe *p = (HfPipe *)calloc(1, sizeof(HfPipe));
  if (!p) { g_fake_fds[r].kind = g_fake_fds[w].kind = HF_FD_NONE; mutexUnlock(&g_fakefd_lock); errno = ENOMEM; return -1; }
  p->refs = 2;
  g_fake_fds[r].pipe = g_fake_fds[w].pipe = p;
  mutexUnlock(&g_fakefd_lock);
  fds[0] = HF_FAKE_FD_BASE + r;
  fds[1] = HF_FAKE_FD_BASE + w;
  return 0;
}

ssize_t hf_write(int fd, const void *buf, size_t count) {
  if (fd == 1 || fd == 2) {
    static int s_stdio_logs = 0;
    if (buf && count > 0 && s_stdio_logs++ < 400) {
      char tmp[512];
      size_t n = count < 511 ? count : 511;
      memcpy(tmp, buf, n);
      while (n > 0 && (tmp[n - 1] == '\n' || tmp[n - 1] == '\r')) n--;
      tmp[n] = '\0';
      if (n > 0) hf_log_printf("[py/stdio fd=%d] %s\n", fd, tmp);
    }
    return (ssize_t)count;
  }
  if (hf_is_eventfd(fd)) {
    if (!buf || count < 8) { errno = EINVAL; return -1; }
    uint64_t add = 0;
    memcpy(&add, buf, 8);
    fakefd_once();
    int slot = fd - HF_EFD_FD_BASE;
    mutexLock(&g_fakefd_lock);
    if (!g_fake_efds[slot].used) {
      mutexUnlock(&g_fakefd_lock);
      errno = EBADF;
      return -1;
    }
    g_fake_efds[slot].val += add;
    condvarWakeAll(&g_fakefd_cond);
    mutexUnlock(&g_fakefd_lock);
    return 8;
  }
  if (hf_is_sockfd(fd)) {
    fakefd_once();
    int slot = fd - HF_SOCK_FD_BASE;
    mutexLock(&g_fakefd_lock);
    if (!g_fake_socks[slot].used) {
      mutexUnlock(&g_fakefd_lock);
      errno = EBADF;
      return -1;
    }
    int is_udp = (g_fake_socks[slot].type == 2);
    mutexUnlock(&g_fakefd_lock);
    if (is_udp) return (ssize_t)count;
    errno = 32; /* Bionic EPIPE */
    return -1;
  }
  if (!hf_fakefd_is_fake(fd)) {
    mutexLock(&g_pread_lock);
    pcache_invalidate_fd_locked(fd);
    errno = 0;
    ssize_t r = write(fd, buf, count);
    int saved_err = errno;
    mutexUnlock(&g_pread_lock);
    errno = saved_err;
    if (r > 0 && fd > 2 && fd == g_zuzong_log_fd && buf) {
      char tmp[512];
      size_t n = (size_t)r < 511 ? (size_t)r : 511;
      memcpy(tmp, buf, n);
      while (n > 0 && (tmp[n - 1] == '\n' || tmp[n - 1] == '\r')) n--;
      tmp[n] = '\0';
      if (strstr(tmp, "local start screen shown")) nx_clocks_set_boot_boost(0);
      else if (strstr(tmp, "start native local match")) nx_clocks_set_boot_boost(1);
      else if (strstr(tmp, "V6 match graphics restored") || strstr(tmp, "training_ready")) nx_clocks_set_boot_boost(0);
      hf_log_printf("[zuzong] %s\n", tmp);
    } else if (r > 0 && fd > 2 && fd == g_mf_log_fd && buf) {
      static int s_mf_lines = 0;
      if (s_mf_lines++ < 120) {
        char tmp[512];
        size_t n = (size_t)r < 511 ? (size_t)r : 511;
        memcpy(tmp, buf, n);
        while (n > 0 && (tmp[n - 1] == '\n' || tmp[n - 1] == '\r')) n--;
        tmp[n] = '\0';
        if (n > 0) hf_log_printf("[MF] %s\n", tmp);
      }
    } else if (r < 0) {
      static int s_werr = 0;
      if (s_werr++ < 25) {
        hf_log_printf("[io/WERR] write(fd=%d, count=%zu) -> -1 (errno=%d)\n", fd, count, errno);
      }
    }
    return r;
  }
  fakefd_once();
  int slot = fd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  if (g_fake_fds[slot].kind == HF_FD_DEVNULL) {
    mutexUnlock(&g_fakefd_lock);
    return (ssize_t)count;
  }
  HfPipe *p = g_fake_fds[slot].pipe;
  if (g_fake_fds[slot].kind != HF_FD_PIPE_W || !p) {
    mutexUnlock(&g_fakefd_lock);
    errno = EBADF;
    return -1;
  }
  size_t wrote = 0;
  const uint8_t *src = (const uint8_t *)buf;
  while (wrote < count && p->len < HF_PIPE_CAP) {
    size_t tail = (p->head + p->len) % HF_PIPE_CAP;
    p->buf[tail] = src[wrote++];
    p->len++;
  }
  condvarWakeAll(&g_fakefd_cond);
  mutexUnlock(&g_fakefd_lock);
  return (ssize_t)wrote;
}

ssize_t hf_read(int fd, void *buf, size_t count) {
  if (hf_is_eventfd(fd)) {
    if (!buf || count < 8) { errno = EINVAL; return -1; }
    fakefd_once();
    int slot = fd - HF_EFD_FD_BASE;
    mutexLock(&g_fakefd_lock);
    if (!g_fake_efds[slot].used) {
      mutexUnlock(&g_fakefd_lock);
      errno = EBADF;
      return -1;
    }
    if (g_fake_efds[slot].val > 0) {
      uint64_t v = g_fake_efds[slot].val;
      g_fake_efds[slot].val = 0;
      mutexUnlock(&g_fakefd_lock);
      memcpy(buf, &v, 8);
      return 8;
    }
    mutexUnlock(&g_fakefd_lock);
    errno = 11; /* Bionic EAGAIN */
    return -1;
  }
  if (hf_is_sockfd(fd)) {
    errno = 11; /* Bionic EAGAIN */
    return -1;
  }
  if (!hf_fakefd_is_fake(fd)) {
    mutexLock(&g_pread_lock);
    errno = 0;
    ssize_t r = read_full_locked(fd, buf, count);
    int saved_err = errno;
    mutexUnlock(&g_pread_lock);
    errno = saved_err;
    if (r < 0) {
      static int s_rderr = 0;
      if (s_rderr++ < 25) hf_log_printf("[io/ERR] read(fd=%d, n=%zu) -> %zd (errno=%d)\n", fd, count, r, saved_err);
    }
    return r;
  }
  fakefd_once();
  int slot = fd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  if (g_fake_fds[slot].kind == HF_FD_URANDOM) {
    mutexUnlock(&g_fakefd_lock);
    if (buf && count) randomGet(buf, count);
    return (ssize_t)count;
  }
  if (g_fake_fds[slot].kind == HF_FD_DEVNULL) {
    mutexUnlock(&g_fakefd_lock);
    return 0;
  }
  HfPipe *p = g_fake_fds[slot].pipe;
  if (g_fake_fds[slot].kind != HF_FD_PIPE_R || !p) {
    mutexUnlock(&g_fakefd_lock);
    errno = EBADF;
    return -1;
  }
  while (p->len == 0 && p->refs > 1)
    condvarWait(&g_fakefd_cond, &g_fakefd_lock);
  size_t got = 0;
  uint8_t *dst = (uint8_t *)buf;
  while (got < count && p->len > 0) {
    dst[got++] = p->buf[p->head];
    p->head = (p->head + 1) % HF_PIPE_CAP;
    p->len--;
  }
  mutexUnlock(&g_fakefd_lock);
  return (ssize_t)got;
}

int hf_isatty(int fd) {
  (void)fd;
  return 0;
}

int hf_dup(int oldfd) {
  if (!hf_fakefd_is_fake(oldfd)) {
    int nfd = dup(oldfd);
    if (nfd >= 0) pcache_invalidate_fd_tagged(nfd, "dup");
    return nfd;
  }
  fakefd_once();
  int src = oldfd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  int kind = g_fake_fds[src].kind;
  HfPipe *pipe = g_fake_fds[src].pipe;
  if (kind == HF_FD_NONE) {
    mutexUnlock(&g_fakefd_lock);
    errno = EBADF;
    return -1;
  }
  int dst = fakefd_alloc_slot();
  if (dst < 0) {
    mutexUnlock(&g_fakefd_lock);
    errno = EMFILE;
    return -1;
  }
  g_fake_fds[dst].kind = kind;
  g_fake_fds[dst].pipe = pipe;
  if (pipe) pipe->refs++;
  mutexUnlock(&g_fakefd_lock);
  return HF_FAKE_FD_BASE + dst;
}

int hf_dup2(int oldfd, int newfd) {
  if (oldfd == newfd) return newfd;
  if (!hf_fakefd_is_fake(oldfd) && !hf_fakefd_is_fake(newfd)) {
    pcache_invalidate_fd_tagged(newfd, "dup2");
    int nfd = dup2(oldfd, newfd);
    if (nfd >= 0) pcache_invalidate_fd_tagged(nfd, "dup2-post");
    return nfd;
  }
  return hf_dup(oldfd);
}

int hf_fcntl(int fd, int cmd, ...) {
  if (cmd == 0 /* F_DUPFD */ || cmd == 1030 /* F_DUPFD_CLOEXEC */) {
    return hf_dup(fd);
  }
  if (cmd == 1 /* F_GETFD */ || cmd == 2 /* F_SETFD */) {
    return 0;
  }
  if (cmd == 3 /* F_GETFL */ || cmd == 4 /* F_SETFL */) {
    if (hf_is_sockfd(fd)) {
      fakefd_once();
      int slot = fd - HF_SOCK_FD_BASE;
      mutexLock(&g_fakefd_lock);
      if (cmd == 3) {
        int fl = g_fake_socks[slot].nonblock ? 0x800 : 0;
        mutexUnlock(&g_fakefd_lock);
        return fl;
      }
      va_list ap;
      va_start(ap, cmd);
      long arg = va_arg(ap, long);
      va_end(ap);
      g_fake_socks[slot].nonblock = (arg & 0x800) != 0;
      mutexUnlock(&g_fakefd_lock);
      return 0;
    }
    if (hf_fakefd_is_fake(fd) || fd <= 2) return 0;
    return 0;
  }
  if (hf_is_sockfd(fd) || hf_is_epollfd(fd) || hf_is_eventfd(fd)) return 0;
  if (hf_fakefd_is_fake(fd) || fd <= 2) {
    errno = EINVAL;
    return -1;
  }
  va_list ap;
  va_start(ap, cmd);
  long arg = va_arg(ap, long);
  va_end(ap);
  return fcntl(fd, cmd, arg);
}

int hf_ioctl(int fd, unsigned long req, ...) {
  if (req == 0x5451ul /* FIOCLEX */ || req == 0x5450ul /* FIONCLEX */) {
    return 0;
  }
  if (req == 0x5421ul /* FIONBIO */ && (hf_is_sockfd(fd) || hf_is_epollfd(fd) || hf_is_eventfd(fd))) {
    va_list ap;
    va_start(ap, req);
    int *p = va_arg(ap, int *);
    va_end(ap);
    if (hf_is_sockfd(fd)) {
      fakefd_once();
      int slot = fd - HF_SOCK_FD_BASE;
      mutexLock(&g_fakefd_lock);
      if (p) g_fake_socks[slot].nonblock = (*p != 0);
      mutexUnlock(&g_fakefd_lock);
    }
    return 0;
  }
  if (req == 0x541Bul /* FIONREAD */) {
    va_list ap;
    va_start(ap, req);
    int *out = va_arg(ap, int *);
    va_end(ap);
    if (out) *out = hf_fakefd_is_fake(fd) ? (int)hf_fakefd_available(fd) : 0;
    return 0;
  }
  errno = 25; /* Bionic ENOTTY */
  return -1;
}

int hf_close(int fd) {
  if (hf_is_epollfd(fd)) {
    fakefd_once();
    int slot = fd - HF_EPOLL_FD_BASE;
    mutexLock(&g_fakefd_lock);
    memset(&g_fake_epolls[slot], 0, sizeof(g_fake_epolls[slot]));
    condvarWakeAll(&g_fakefd_cond);
    mutexUnlock(&g_fakefd_lock);
    return 0;
  }
  if (hf_is_eventfd(fd)) {
    fakefd_once();
    int slot = fd - HF_EFD_FD_BASE;
    mutexLock(&g_fakefd_lock);
    memset(&g_fake_efds[slot], 0, sizeof(g_fake_efds[slot]));
    condvarWakeAll(&g_fakefd_cond);
    mutexUnlock(&g_fakefd_lock);
    return 0;
  }
  if (hf_is_sockfd(fd)) {
    fakefd_once();
    int slot = fd - HF_SOCK_FD_BASE;
    mutexLock(&g_fakefd_lock);
    memset(&g_fake_socks[slot], 0, sizeof(g_fake_socks[slot]));
    mutexUnlock(&g_fakefd_lock);
    return 0;
  }
  if (!hf_fakefd_is_fake(fd)) {
    if (fd >= 0 && fd == g_zuzong_log_fd) g_zuzong_log_fd = -1;
    if (fd >= 0 && fd == g_mf_log_fd) g_mf_log_fd = -1;
    mutexLock(&g_pread_lock);
    pcache_invalidate_fd_locked(fd);
    errno = 0;
    int rc = close(fd);
    int saved_err = errno;
    mutexUnlock(&g_pread_lock);
    errno = saved_err;
    return rc;
  }
  fakefd_once();
  int slot = fd - HF_FAKE_FD_BASE;
  mutexLock(&g_fakefd_lock);
  HfFakeFd *f = &g_fake_fds[slot];
  if (f->pipe && --f->pipe->refs <= 0) free(f->pipe);
  memset(f, 0, sizeof(*f));
  condvarWakeAll(&g_fakefd_cond);
  mutexUnlock(&g_fakefd_lock);
  return 0;
}

/* =========================================================================
 * Offline BSD socket shim (fd 512..639 < FD_SETSIZE=1024 for Python select)
 * ========================================================================= */
static int sock_alloc_locked(int domain, int type, int proto) {
  for (int i = 0; i < HF_MAX_SOCK_FDS; i++) {
    if (!g_fake_socks[i].used) {
      g_fake_socks[i].used = 1;
      g_fake_socks[i].domain = domain;
      g_fake_socks[i].type = type & 0xFF;
      g_fake_socks[i].proto = proto;
      g_fake_socks[i].nonblock = (type & 0x800) != 0;
      g_fake_socks[i].bound_port = 0;
      return i;
    }
  }
  return -1;
}

int hf_socket(int domain, int type, int proto) {
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int slot = sock_alloc_locked(domain, type, proto);
  mutexUnlock(&g_fakefd_lock);
  if (slot < 0) { errno = EMFILE; return -1; }
  int fd = HF_SOCK_FD_BASE + slot;
  static int s_sock_logs = 0;
  if (s_sock_logs++ < 10) {
    hf_log_printf("[sock] socket(dom=%d, type=0x%x, proto=%d) -> fd=%d\n", domain, type, proto, fd);
  }
  return fd;
}

int hf_socketpair(int domain, int type, int proto, int sv[2]) {
  if (!sv) { errno = EINVAL; return -1; }
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int a = sock_alloc_locked(domain, type, proto);
  if (a < 0) { mutexUnlock(&g_fakefd_lock); errno = EMFILE; return -1; }
  int b = sock_alloc_locked(domain, type, proto);
  if (b < 0) { g_fake_socks[a].used = 0; mutexUnlock(&g_fakefd_lock); errno = EMFILE; return -1; }
  mutexUnlock(&g_fakefd_lock);
  sv[0] = HF_SOCK_FD_BASE + a;
  sv[1] = HF_SOCK_FD_BASE + b;
  return 0;
}

int hf_setsockopt(int fd, int level, int optname, const void *optval, unsigned optlen) {
  (void)level; (void)optname; (void)optval; (void)optlen;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  return 0;
}

int hf_getsockopt(int fd, int level, int optname, void *optval, unsigned *optlen) {
  (void)level;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  if (optval && optlen && *optlen >= 4) {
    fakefd_once();
    int slot = fd - HF_SOCK_FD_BASE;
    mutexLock(&g_fakefd_lock);
    int stype = g_fake_socks[slot].type;
    mutexUnlock(&g_fakefd_lock);
    int v = 0;
    if (optname == 3 /* SO_TYPE */) v = stype;
    else if (optname == 7 /* SO_SNDBUF */ || optname == 8 /* SO_RCVBUF */) v = 65536;
    *(int *)optval = v;
    *optlen = 4;
  }
  return 0;
}

int hf_bind(int fd, const void *addr, unsigned addrlen) {
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  fakefd_once();
  int slot = fd - HF_SOCK_FD_BASE;
  uint16_t port = (uint16_t)(40000 + slot);
  if (addr && addrlen >= 4) {
    const uint8_t *b = (const uint8_t *)addr;
    uint16_t p = (uint16_t)(((uint16_t)b[2] << 8) | b[3]);
    if (p != 0) port = p;
  }
  mutexLock(&g_fakefd_lock);
  g_fake_socks[slot].bound_port = port;
  mutexUnlock(&g_fakefd_lock);
  return 0;
}

int hf_listen(int fd, int backlog) {
  (void)backlog;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  return 0;
}

int hf_accept(int fd, void *addr, unsigned *addrlen) {
  (void)addr; (void)addrlen;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  errno = 11; /* Bionic EAGAIN */
  return -1;
}

int hf_connect(int fd, const void *addr, unsigned addrlen) {
  (void)addr; (void)addrlen;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  errno = 101; /* Bionic ENETUNREACH */
  return -1;
}

ssize_t hf_send(int fd, const void *buf, size_t len, int flags) {
  (void)buf; (void)flags;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int is_udp = (g_fake_socks[fd - HF_SOCK_FD_BASE].type == 2);
  mutexUnlock(&g_fakefd_lock);
  if (is_udp) return (ssize_t)len;
  errno = 107; /* Bionic ENOTCONN */
  return -1;
}

ssize_t hf_sendto(int fd, const void *buf, size_t len, int flags, const void *dest, unsigned addrlen) {
  (void)dest; (void)addrlen;
  return hf_send(fd, buf, len, flags);
}

ssize_t hf_sendmsg(int fd, const void *msg, int flags) {
  (void)msg; (void)flags;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int is_udp = (g_fake_socks[fd - HF_SOCK_FD_BASE].type == 2);
  mutexUnlock(&g_fakefd_lock);
  if (is_udp) return 0;
  errno = 107; /* Bionic ENOTCONN */
  return -1;
}

ssize_t hf_recv(int fd, void *buf, size_t len, int flags) {
  (void)buf; (void)len; (void)flags;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  errno = 11; /* Bionic EAGAIN */
  return -1;
}

ssize_t hf_recvfrom(int fd, void *buf, size_t len, int flags, void *src, unsigned *addrlen) {
  (void)src; (void)addrlen;
  return hf_recv(fd, buf, len, flags);
}

ssize_t hf_recvmsg(int fd, void *msg, int flags) {
  (void)msg; (void)flags;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  errno = 11; /* Bionic EAGAIN */
  return -1;
}

int hf_shutdown(int fd, int how) {
  (void)how;
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  return 0;
}

static int sock_fill_loopback(int fd, void *addr, unsigned *addrlen) {
  if (!hf_is_sockfd(fd)) { errno = EBADF; return -1; }
  if (addr && addrlen && *addrlen >= 16) {
    fakefd_once();
    int slot = fd - HF_SOCK_FD_BASE;
    mutexLock(&g_fakefd_lock);
    uint16_t port = g_fake_socks[slot].bound_port;
    mutexUnlock(&g_fakefd_lock);
    if (port == 0) port = (uint16_t)(40000 + slot);
    uint8_t *b = (uint8_t *)addr;
    memset(b, 0, 16);
    b[0] = 2; b[1] = 0; /* AF_INET */
    b[2] = (uint8_t)(port >> 8);
    b[3] = (uint8_t)(port & 0xFF);
    b[4] = 127; b[5] = 0; b[6] = 0; b[7] = 1;
    *addrlen = 16;
  }
  return 0;
}

int hf_getsockname(int fd, void *addr, unsigned *addrlen) {
  return sock_fill_loopback(fd, addr, addrlen);
}

int hf_getpeername(int fd, void *addr, unsigned *addrlen) {
  return sock_fill_loopback(fd, addr, addrlen);
}

int hf_poll(void *fds_ptr, unsigned long nfds, int timeout_ms) {
  struct HfPollFd { int fd; short events; short revents; };
  if (fds_ptr && nfds > 0) {
    struct HfPollFd *pf = (struct HfPollFd *)fds_ptr;
    for (unsigned long i = 0; i < nfds; i++) pf[i].revents = 0;
  }
  if (timeout_ms > 0) {
    int ms = timeout_ms > 20 ? 20 : timeout_ms;
    svcSleepThread((uint64_t)ms * 1000000ULL);
  }
  return 0;
}

int hf_select(int nfds, void *rfds, void *wfds, void *efds, void *tv_ptr) {
  if (nfds > 0) {
    size_t bytes = (size_t)((nfds + 63) / 64) * 8u;
    if (bytes > 128u) bytes = 128u;
    if (rfds) memset(rfds, 0, bytes);
    if (wfds) memset(wfds, 0, bytes);
    if (efds) memset(efds, 0, bytes);
  }
  if (tv_ptr) {
    struct HfTimeval { int64_t tv_sec; int64_t tv_usec; };
    const struct HfTimeval *tv = (const struct HfTimeval *)tv_ptr;
    int64_t us = tv->tv_sec * 1000000LL + tv->tv_usec;
    if (us > 0) {
      if (us > 20000LL) us = 20000LL;
      svcSleepThread((uint64_t)us * 1000ULL);
    }
  }
  return 0;
}

/* =========================================================================
 * Offline epoll + eventfd shim (AArch64 struct epoll_event = 16 bytes)
 * ========================================================================= */
typedef struct {
  uint32_t events;
  uint32_t _pad;
  uint64_t data;
} HfEpollEvent;

int hf_eventfd(unsigned int initval, int flags) {
  (void)flags;
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int slot = -1;
  for (int i = 0; i < HF_MAX_EFD_FDS; i++) {
    if (!g_fake_efds[i].used) {
      g_fake_efds[i].used = 1;
      g_fake_efds[i].val = (uint64_t)initval;
      slot = i;
      break;
    }
  }
  mutexUnlock(&g_fakefd_lock);
  if (slot < 0) { errno = EMFILE; return -1; }
  return HF_EFD_FD_BASE + slot;
}

static int epoll_alloc_fd(void) {
  fakefd_once();
  mutexLock(&g_fakefd_lock);
  int slot = -1;
  for (int i = 0; i < HF_MAX_EPOLL_FDS; i++) {
    if (!g_fake_epolls[i].used) {
      memset(&g_fake_epolls[i], 0, sizeof(g_fake_epolls[i]));
      g_fake_epolls[i].used = 1;
      slot = i;
      break;
    }
  }
  mutexUnlock(&g_fakefd_lock);
  if (slot < 0) { errno = EMFILE; return -1; }
  int fd = HF_EPOLL_FD_BASE + slot;
  static int s_ep_logs = 0;
  if (s_ep_logs++ < 8) {
    hf_log_printf("[epoll] epoll_create -> fd=%d\n", fd);
  }
  return fd;
}

int hf_epoll_create(int size) {
  (void)size;
  return epoll_alloc_fd();
}

int hf_epoll_create1(int flags) {
  (void)flags;
  return epoll_alloc_fd();
}

int hf_epoll_ctl(int epfd, int op, int fd, void *ev_ptr) {
  if (!hf_is_epollfd(epfd)) { errno = EBADF; return -1; }
  fakefd_once();
  int slot = epfd - HF_EPOLL_FD_BASE;
  const HfEpollEvent *ev = (const HfEpollEvent *)ev_ptr;
  mutexLock(&g_fakefd_lock);
  HfEpoll *ep = &g_fake_epolls[slot];
  if (!ep->used) {
    mutexUnlock(&g_fakefd_lock);
    errno = EBADF;
    return -1;
  }
  if (op == 1 /* EPOLL_CTL_ADD */ || op == 3 /* EPOLL_CTL_MOD */) {
    if (!ev) { mutexUnlock(&g_fakefd_lock); errno = EINVAL; return -1; }
    for (int i = 0; i < ep->count; i++) {
      if (ep->entries[i].fd == fd) {
        ep->entries[i].events = ev->events;
        ep->entries[i].data = ev->data;
        mutexUnlock(&g_fakefd_lock);
        return 0;
      }
    }
    if (op == 1 && ep->count < 32) {
      ep->entries[ep->count].fd = fd;
      ep->entries[ep->count].events = ev->events;
      ep->entries[ep->count].data = ev->data;
      ep->count++;
    }
  } else if (op == 2 /* EPOLL_CTL_DEL */) {
    for (int i = 0; i < ep->count; i++) {
      if (ep->entries[i].fd == fd) {
        ep->entries[i] = ep->entries[--ep->count];
        break;
      }
    }
  }
  mutexUnlock(&g_fakefd_lock);
  return 0;
}

static int epoll_scan_locked(const HfEpoll *ep, HfEpollEvent *out, int maxevents) {
  int n = 0;
  for (int i = 0; i < ep->count && n < maxevents; i++) {
    const HfEpollEntry *e = &ep->entries[i];
    if (hf_is_eventfd(e->fd) && (e->events & 1u /* EPOLLIN */)) {
      int eslot = e->fd - HF_EFD_FD_BASE;
      if (g_fake_efds[eslot].used && g_fake_efds[eslot].val > 0) {
        out[n].events = 1u;
        out[n]._pad = 0;
        out[n].data = e->data;
        n++;
      }
    }
  }
  return n;
}

int hf_epoll_wait(int epfd, void *ev_ptr, int maxevents, int timeout_ms) {
  if (!hf_is_epollfd(epfd)) { errno = EBADF; return -1; }
  if (!ev_ptr || maxevents <= 0) return 0;
  fakefd_once();
  int slot = epfd - HF_EPOLL_FD_BASE;
  HfEpollEvent *out = (HfEpollEvent *)ev_ptr;
  mutexLock(&g_fakefd_lock);
  HfEpoll *ep = &g_fake_epolls[slot];
  if (!ep->used) {
    mutexUnlock(&g_fakefd_lock);
    errno = EBADF;
    return -1;
  }
  int n = epoll_scan_locked(ep, out, maxevents);
  if (n == 0 && timeout_ms != 0) {
    int wait_ms = (timeout_ms < 0 || timeout_ms > 20) ? 20 : timeout_ms;
    condvarWaitTimeout(&g_fakefd_cond, &g_fakefd_lock, (uint64_t)wait_ms * 1000000ULL);
    if (ep->used) {
      n = epoll_scan_locked(ep, out, maxevents);
    }
  }
  mutexUnlock(&g_fakefd_lock);
  return n;
}

static char g_io_ring[16][160];
static unsigned g_io_ring_idx = 0;

void hf_io_dump_ring(void) {
  unsigned start = (g_io_ring_idx > 16) ? (g_io_ring_idx - 16) : 0;
  for (unsigned i = start; i < g_io_ring_idx; i++) {
    hf_log_printf("[io/HIST] %s\n", g_io_ring[i & 15]);
  }
}

static void io_ring_push(const char *fmt, ...) {
  if (!g_hf_py_trace) return;
  va_list ap;
  va_start(ap, fmt);
  unsigned slot = g_io_ring_idx++ & 15;
  vsnprintf(g_io_ring[slot], sizeof(g_io_ring[slot]), fmt, ap);
  va_end(ap);
}

/* Thread-safe pread/pwrite/lseek64 with 16x64KB LRU cache for small reads */
ssize_t hf_pread(int fd, void *buf, size_t n, off_t off) {
  if (fd < 0 || hf_fakefd_is_fake(fd)) { errno = EBADF; return -1; }
  if (n > 0 && n <= 32768u && off >= 0) {
    int64_t blk = (int64_t)off & ~((int64_t)HF_PCACHE_BLKSZ - 1LL);
    size_t rel = (size_t)((int64_t)off - blk);
    if (rel + n <= HF_PCACHE_BLKSZ) {
      mutexLock(&g_pread_lock);
      for (int i = 0; i < HF_PCACHE_SLOTS; i++) {
        if (g_pcache[i].valid_len > 0 && g_pcache[i].fd == fd && g_pcache[i].block_off == blk) {
          g_pcache[i].stamp = g_pcache_stamp++;
          ssize_t avail = g_pcache[i].valid_len - (ssize_t)rel;
          if (avail <= 0) {
            mutexUnlock(&g_pread_lock);
            return 0;
          }
          size_t cpy = (n < (size_t)avail) ? n : (size_t)avail;
          memcpy(buf, g_pcache[i].data + rel, cpy);
          mutexUnlock(&g_pread_lock);
          return (ssize_t)cpy;
        }
      }
      int victim = 0;
      for (int i = 1; i < HF_PCACHE_SLOTS; i++) {
        if (g_pcache[i].valid_len <= 0) { victim = i; break; }
        if (g_pcache[i].stamp < g_pcache[victim].stamp) victim = i;
      }
      errno = 0;
      off_t cur = lseek(fd, 0, SEEK_CUR);
      off_t sk  = lseek(fd, (off_t)blk, SEEK_SET);
      ssize_t got = (sk == (off_t)-1) ? -1 : read_full_locked(fd, g_pcache[victim].data, HF_PCACHE_BLKSZ);
      int saved_err = errno;
      if (cur != (off_t)-1) lseek(fd, cur, SEEK_SET);
      if (got > 0) {
        g_pcache[victim].fd = fd;
        g_pcache[victim].block_off = blk;
        g_pcache[victim].valid_len = got;
        g_pcache[victim].stamp = g_pcache_stamp++;
        ssize_t avail = got - (ssize_t)rel;
        if (avail <= 0) {
          mutexUnlock(&g_pread_lock);
          errno = 0;
          return 0;
        }
        size_t cpy = (n < (size_t)avail) ? n : (size_t)avail;
        memcpy(buf, g_pcache[victim].data + rel, cpy);
        mutexUnlock(&g_pread_lock);
        errno = 0;
        return (ssize_t)cpy;
      }
      g_pcache[victim].valid_len = 0;
      mutexUnlock(&g_pread_lock);
      errno = saved_err;
      if (got <= 0) {
        static int s_prpc_err = 0;
        if (s_prpc_err++ < 16) {
          hf_log_printf("[io/SHORT-PC] pread(fd=%d, n=%zu, off=%lld, blk=%lld) -> %zd (sk=%lld errno=%d)\n",
                        fd, n, (long long)off, (long long)blk, got, (long long)sk, saved_err);
        }
      }
      if (g_hf_py_trace)
        io_ring_push("pread(fd=%d off=%lld n=%zu) -> %zd err=%d", fd, (long long)off, n, got, saved_err);
      return got;
    }
  }
  mutexLock(&g_pread_lock);
  errno = 0;
  off_t cur = lseek(fd, 0, SEEK_CUR);
  off_t sk  = lseek(fd, off, SEEK_SET);
  ssize_t r = (sk == (off_t)-1) ? -1 : read_full_locked(fd, buf, n);
  int saved_err = errno;
  if (cur != (off_t)-1) lseek(fd, cur, SEEK_SET);
  mutexUnlock(&g_pread_lock);
  errno = saved_err;
  if (g_hf_py_trace)
    io_ring_push("pread(fd=%d off=%lld n=%zu) -> %zd err=%d", fd, (long long)off, n, r, saved_err);
  static int s_prerr = 0;
  if (r != (ssize_t)n && s_prerr++ < 25) {
    hf_log_printf("[io/SHORT] pread(fd=%d, n=%zu, off=%lld) -> %zd (sk=%lld errno=%d)\n",
                  fd, n, (long long)off, r, (long long)sk, saved_err);
  }
  return r;
}

ssize_t hf_pread64(int fd, void *buf, size_t n, int64_t off) {
  return hf_pread(fd, buf, n, (off_t)off);
}

ssize_t hf_pwrite(int fd, const void *buf, size_t n, off_t off) {
  if (fd < 0 || hf_fakefd_is_fake(fd)) { errno = EBADF; return -1; }
  mutexLock(&g_pread_lock);
  pcache_invalidate_fd_locked(fd);
  off_t cur = lseek(fd, 0, SEEK_CUR);
  off_t sk  = lseek(fd, off, SEEK_SET);
  ssize_t r = (sk == (off_t)-1) ? -1 : write(fd, buf, n);
  int saved_err = errno;
  if (cur != (off_t)-1) lseek(fd, cur, SEEK_SET);
  mutexUnlock(&g_pread_lock);
  errno = saved_err;
  return r;
}

ssize_t hf_pwrite64(int fd, const void *buf, size_t n, int64_t off) {
  return hf_pwrite(fd, buf, n, (off_t)off);
}

int64_t hf_lseek64(int fd, int64_t off, int wh) {
  mutexLock(&g_pread_lock);
  errno = 0;
  off_t r = lseek(fd, (off_t)off, wh);
  int saved_err = errno;
  mutexUnlock(&g_pread_lock);
  errno = saved_err;
  static int s_lscnt = 0;
  if (r == (off_t)-1 || s_lscnt < 10) {
    s_lscnt++;
    hf_log_printf("[io] lseek64(fd=%d, off=%lld, wh=%d) -> %lld\n",
                  fd, (long long)off, wh, (long long)r);
  }
  return (int64_t)r;
}

off_t hf_lseek(int fd, off_t off, int wh) {
  mutexLock(&g_pread_lock);
  errno = 0;
  off_t r = lseek(fd, off, wh);
  int saved_err = errno;
  mutexUnlock(&g_pread_lock);
  errno = saved_err;
  return r;
}

/* =========================================================================
 * Bionic sysconf() & sysinfo()
 * Android Bionic ARM64 _SC_* numbers differ completely from newlib!
 * (_SC_PAGESIZE is 39 on Bionic, 8 on newlib!)
 * ========================================================================= */
#define HF_BIONIC_SC_CLK_TCK           6
#define HF_BIONIC_SC_PAGESIZE          39
#define HF_BIONIC_SC_PAGE_SIZE         40
#define HF_BIONIC_SC_OPEN_MAX          71
#define HF_BIONIC_SC_NPROCESSORS_CONF  96
#define HF_BIONIC_SC_NPROCESSORS_ONLN  97
#define HF_BIONIC_SC_PHYS_PAGES        98
#define HF_BIONIC_SC_AVPHYS_PAGES      99

long hf_sysconf(int name) {
  switch (name) {
    case HF_BIONIC_SC_CLK_TCK:
      return 100;
    case HF_BIONIC_SC_PAGESIZE:
    case HF_BIONIC_SC_PAGE_SIZE:
    case 8: /* newlib _SC_PAGESIZE fallback */
      return 4096;
    case HF_BIONIC_SC_OPEN_MAX:
      return 1024;
    case HF_BIONIC_SC_NPROCESSORS_CONF:
    case HF_BIONIC_SC_NPROCESSORS_ONLN:
      return 3;
    case HF_BIONIC_SC_PHYS_PAGES: {
      uint64_t total = 0;
      hf_live_mem_bytes(&total, NULL, NULL);
      return (long)(total / 4096ULL);
    }
    case HF_BIONIC_SC_AVPHYS_PAGES: {
      uint64_t avail = 0;
      hf_live_mem_bytes(NULL, NULL, &avail);
      return (long)(avail / 4096ULL);
    }
    default:
      return -1;
  }
}

struct hf_linux_sysinfo {
  int64_t  uptime;
  uint64_t loads[3];
  uint64_t totalram;
  uint64_t freeram;
  uint64_t sharedram;
  uint64_t bufferram;
  uint64_t totalswap;
  uint64_t freeswap;
  uint16_t procs;
  uint16_t pad;
  uint32_t _pad_align;
  uint64_t totalhigh;
  uint64_t freehigh;
  uint32_t mem_unit;
  uint32_t _f_tail;
};

int hf_sysinfo(void *si) {
  if (!si) return -1;
  uint64_t total = 0, avail = 0;
  hf_live_mem_bytes(&total, NULL, &avail);
  struct hf_linux_sysinfo *info = (struct hf_linux_sysinfo *)si;
  memset(info, 0, sizeof(*info));
  info->uptime   = 60;
  info->totalram = total;
  info->freeram  = avail;
  info->procs    = 4;
  info->mem_unit = 1;
  return 0;
}

/* =========================================================================
 * zlib wrappers (pass ZLIB_VERSION cleanly + log errors)
 * ========================================================================= */
int hf_inflateInit_(z_streamp strm, const char *version, int stream_size) {
  int r = inflateInit_(strm, ZLIB_VERSION, stream_size);
  static int s_z1 = 0;
  if (r != Z_OK || s_z1++ < 10) {
    hf_log_printf("[zlib] inflateInit_(ver=%s sz=%d) -> %d\n",
                  version ? version : "?", stream_size, r);
  }
  return r;
}

int hf_inflateInit2_(z_streamp strm, int windowBits, const char *version, int stream_size) {
  int r = inflateInit2_(strm, windowBits, ZLIB_VERSION, stream_size);
  static int s_z2 = 0;
  if (r != Z_OK || s_z2++ < 10) {
    hf_log_printf("[zlib] inflateInit2_(wb=%d ver=%s sz=%d) -> %d\n",
                  windowBits, version ? version : "?", stream_size, r);
  }
  return r;
}

int hf_inflate(z_streamp strm, int flush) {
  uInt in_before = strm ? strm->avail_in : 0;
  uInt out_before = strm ? strm->avail_out : 0;
  int r = inflate(strm, flush);
  static int s_zi = 0;
  if ((r < 0 && r != Z_BUF_ERROR) || s_zi++ < 5) {
    hf_log_printf("[zlib] inflate(in=%u->%u out=%u->%u flush=%d) -> %d msg=%s\n",
                  in_before, strm ? strm->avail_in : 0,
                  out_before, strm ? strm->avail_out : 0,
                  flush, r, (strm && strm->msg) ? strm->msg : "ok");
  }
  return r;
}

int hf_inflateEnd(z_streamp strm) {
  return inflateEnd(strm);
}

/* Legacy fallback resolver (unused when hf_imports.c table is active) */
void *libc_shim_resolve(const char *name) {
  if (!name) return NULL;
  if (strcmp(name, "fopen") == 0) return (void *)hf_fopen;
  if (strcmp(name, "fclose") == 0) return (void *)hf_fclose;
  return NULL;
}
