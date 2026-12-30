/* hf_crash_handler.c -- User-mode ARM64 exception dumper for Hyper-Front-nx.
 * Adapted from BanhMi93P/megabonk-nx/source/nx_crash_handler.c. */
#include "hf_crash_handler.h"
#include "hf_log.h"
#include "dkgles3/dk_api.h"

extern char __start__[];
extern char __end__[];

#include <stdalign.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#ifndef CRASH_STACK_BYTES
#define CRASH_STACK_BYTES 0x200
#endif
#ifndef CRASH_BT_DEPTH
#define CRASH_BT_DEPTH 24
#endif

alignas(16) u8 __nx_exception_stack[0x8000];
u64 __nx_exception_stack_size = sizeof(__nx_exception_stack);

/* Overridden by so_util.c to symbolize libUE4.so and other loaded modules */
__attribute__((weak))
int crash_resolve_module(uintptr_t addr, char *name_out, size_t name_cap,
                         uintptr_t *base_out) {
  (void)addr;
  (void)name_out;
  (void)name_cap;
  (void)base_out;
  return 0;
}

static int mem_readable(uintptr_t addr, size_t len) {
  if (!addr || addr < 0x1000) return 0;
  uintptr_t a = addr, end = addr + len;
  if (end < a) return 0;
  while (a < end) {
    MemoryInfo mi;
    u32 pi;
    if (R_FAILED(svcQueryMemory(&mi, &pi, a))) return 0;
    if (mi.type == MemType_Unmapped) return 0;
    if ((mi.perm & Perm_R) == 0) return 0;
    uintptr_t block_end = (uintptr_t)mi.addr + mi.size;
    if (block_end <= a) return 0;
    a = block_end;
  }
  return 1;
}

static void hf_dump_wrap_crash(const char *tag, const char *detail, void *ra, uintptr_t fp);

static const char *sym(uintptr_t v, char *buf, size_t cap) {
  char mod[64];
  uintptr_t base = 0;
  if (crash_resolve_module(v, mod, sizeof(mod), &base)) {
    snprintf(buf, cap, "%s+0x%lx", mod, (unsigned long)(v - base));
    return buf;
  }
  static uintptr_t s_nro_base = 0;
  static uintptr_t s_nro_end  = 0;
  if (s_nro_base == 0) {
    MemoryInfo mi;
    u32 pi;
    if (R_SUCCEEDED(svcQueryMemory(&mi, &pi, (u64)(uintptr_t)&hf_dump_wrap_crash))) {
      s_nro_base = (uintptr_t)mi.addr;
      s_nro_end  = s_nro_base + (uintptr_t)mi.size;
    }
  }
  if (s_nro_base && v >= s_nro_base && v < s_nro_end) {
    snprintf(buf, cap, "NRO+0x%lx", (unsigned long)(v - s_nro_base));
    return buf;
  }
  snprintf(buf, cap, "0x%016lx", (unsigned long)v);
  return buf;
}

static volatile int g_in_crash_dump = 0;
static volatile int g_exc_entered = 0;

static char g_exc_buf[12288];

static void exc_append(int *off, const char *fmt, ...) {
  int rem = (int)sizeof(g_exc_buf) - *off - 1;
  if (rem <= 0) return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(g_exc_buf + *off, (size_t)rem + 1, fmt, ap);
  va_end(ap);
  if (n <= 0) return;
  if (n > rem) *off += rem;
  else *off += n;
}

static void hf_dump_wrap_crash(const char *tag, const char *detail, void *ra, uintptr_t fp) {
  if (__sync_lock_test_and_set(&g_in_crash_dump, 1)) return;
  static const char kMark[] = "\n[crash] === HYPER-FRONT-NX ABORT/BREAK ===\n";
  hf_crash_write_raw(kMark, sizeof(kMark) - 1);

  char b1[96], dsum[192];
  dkgles_get_diag_summary(dsum, sizeof(dsum));
  int off = 0;
  /* Stage 1: flush core abort info immediately */
  exc_append(&off, "[crash] source=%s detail=%s\n", tag ? tag : "?", detail ? detail : "");
  exc_append(&off, "[crash] ra=%s\n", sym((uintptr_t)ra, b1, sizeof(b1)));
  exc_append(&off, "[crash] dk_op=%s\n", dkgles_get_last_op());
  exc_append(&off, "[crash] dk_err=%s\n", dkgles_get_last_err());
  exc_append(&off, "[crash] dk_state=%s\n", dsum);
  hf_crash_write_raw(g_exc_buf, (size_t)off);

  /* Stage 2: backtrace + recent log tail */
  off = 0;
  exc_append(&off, "[crash] backtrace:\n");
  for (int d = 0; d < CRASH_BT_DEPTH && fp && ((fp & 7u) == 0); d++) {
    if (!mem_readable(fp, 16)) break;
    uintptr_t next = ((uintptr_t *)fp)[0];
    uintptr_t ret  = ((uintptr_t *)fp)[1];
    if (!ret) break;
    exc_append(&off, "[crash]   #%02d %s\n", d, sym(ret, b1, sizeof(b1)));
    if (next <= fp) break;
    fp = next;
  }
  hf_crash_write_raw(g_exc_buf, (size_t)off);

  off = 0;
  if (off < (int)sizeof(g_exc_buf) - 1) {
    off += (int)hf_log_copy_recent(g_exc_buf + off, sizeof(g_exc_buf) - (size_t)off);
  }
  exc_append(&off, "[crash] ============== END ABORT/BREAK DUMP ==============\n");
  hf_crash_write_raw(g_exc_buf, (size_t)off);
}

void __real_diagAbortWithResult(Result res) __attribute__((noreturn));
void __wrap_diagAbortWithResult(Result res) {
  char det[128];
  snprintf(det, sizeof(det), "res=0x%08x (mod=%u desc=%u)",
           (unsigned)res, (unsigned)R_MODULE(res), (unsigned)R_DESCRIPTION(res));
  hf_dump_wrap_crash("diagAbortWithResult", det,
                     __builtin_return_address(0), (uintptr_t)__builtin_frame_address(0));
  __real_diagAbortWithResult(res);
}

void __real_svcBreak(u32 breakReason, uintptr_t inval1, u64 inval2);
void __wrap_svcBreak(u32 breakReason, uintptr_t inval1, u64 inval2) {
  if (!g_in_crash_dump) {
    char det[128];
    snprintf(det, sizeof(det), "reason=0x%x inval1=0x%lx inval2=0x%llx",
             (unsigned)breakReason, (unsigned long)inval1, (unsigned long long)inval2);
    hf_dump_wrap_crash("svcBreak", det,
                       __builtin_return_address(0), (uintptr_t)__builtin_frame_address(0));
  }
  __real_svcBreak(breakReason, inval1, inval2);
}

void __real_abort(void) __attribute__((noreturn));
void __wrap_abort(void) {
  hf_dump_wrap_crash("newlib_abort", "abort() called",
                     __builtin_return_address(0), (uintptr_t)__builtin_frame_address(0));
  __real_abort();
}

void __real___assert_func(const char *file, int line, const char *func, const char *expr) __attribute__((noreturn));
void __wrap___assert_func(const char *file, int line, const char *func, const char *expr) {
  char det[256];
  snprintf(det, sizeof(det), "%s:%d (%s): %s",
           file ? file : "?", line, func ? func : "?", expr ? expr : "?");
  hf_dump_wrap_crash("newlib_assert", det,
                     __builtin_return_address(0), (uintptr_t)__builtin_frame_address(0));
  __real___assert_func(file, line, func, expr);
}

void __real__exit(int status) __attribute__((noreturn));
void __wrap__exit(int status) {
  if (status != 0) {
    char det[64];
    snprintf(det, sizeof(det), "status=%d", status);
    hf_dump_wrap_crash("newlib__exit", det,
                       __builtin_return_address(0), (uintptr_t)__builtin_frame_address(0));
  }
  __real__exit(status);
}

void __libnx_exception_handler(ThreadExceptionDump *ctx) {
  if (__sync_lock_test_and_set(&g_exc_entered, 1)) {
    __real_svcBreak(BreakReason_Panic, 0, 0);
    for (;;) svcSleepThread(1000000000ULL);
  }
  g_in_crash_dump = 1;
  /* Immediately flush a 1-line marker via zero-malloc FsFile IPC first. */
  static const char kMark[] = "\n[crash] === HYPER-FRONT-NX EXCEPTION ===\n";
  hf_crash_write_raw(kMark, sizeof(kMark) - 1);

  char b1[96], b2[96];
  char dsum[192];
  int off = 0;

  /* Stage 1: flush faulting PC/LR/ESR/FAR & deko3d state immediately */
  exc_append(&off, "[crash] type=0x%x esr=0x%08x far=0x%016lx\n",
             ctx->error_desc, ctx->esr, (unsigned long)ctx->far.x);
  exc_append(&off, "[crash] pc=%s\n", sym(ctx->pc.x, b1, sizeof(b1)));
  exc_append(&off, "[crash] lr=%s\n", sym(ctx->lr.x, b2, sizeof(b2)));
  exc_append(&off, "[crash] sp=0x%016lx fp=0x%016lx\n",
             (unsigned long)ctx->sp.x, (unsigned long)ctx->fp.x);
  dkgles_get_diag_summary(dsum, sizeof(dsum));
  exc_append(&off, "[crash] dk_op=%s\n", dkgles_get_last_op());
  exc_append(&off, "[crash] dk_err=%s\n", dkgles_get_last_err());
  exc_append(&off, "[crash] dk_state=%s\n", dsum);
  hf_crash_write_raw(g_exc_buf, (size_t)off);

  /* Stage 2: GPRs, aligned FP backtrace, aligned SP stack dump */
  off = 0;
  for (int i = 0; i < 28; i += 4) {
    exc_append(&off, "[crash] x%-2d %016lx  x%-2d %016lx  x%-2d %016lx  x%-2d %016lx\n",
               i,   (unsigned long)ctx->cpu_gprs[i].x,
               i+1, (unsigned long)ctx->cpu_gprs[i+1].x,
               i+2, (unsigned long)ctx->cpu_gprs[i+2].x,
               i+3, (unsigned long)ctx->cpu_gprs[i+3].x);
  }
  exc_append(&off, "[crash] x28 %016lx\n", (unsigned long)ctx->cpu_gprs[28].x);

  exc_append(&off, "[crash] backtrace:\n");
  uintptr_t fp = (uintptr_t)ctx->fp.x;
  for (int d = 0; d < CRASH_BT_DEPTH && fp && ((fp & 7u) == 0); d++) {
    if (!mem_readable(fp, 16)) break;
    uintptr_t next = ((uintptr_t *)fp)[0];
    uintptr_t ret  = ((uintptr_t *)fp)[1];
    if (!ret) break;
    exc_append(&off, "[crash]   #%02d %s\n", d, sym(ret, b1, sizeof(b1)));
    if (next <= fp) break;
    fp = next;
  }

  uintptr_t sp = (uintptr_t)ctx->sp.x;
  if (((sp & 7u) == 0) && mem_readable(sp, CRASH_STACK_BYTES)) {
    exc_append(&off, "[crash] stack @ 0x%016lx:\n", (unsigned long)sp);
    for (size_t soff = 0; soff < CRASH_STACK_BYTES; soff += 0x20) {
      const u64 *q = (const u64 *)(sp + soff);
      exc_append(&off, "[crash]   +%03zx: %016lx %016lx %016lx %016lx\n",
                 soff, (unsigned long)q[0], (unsigned long)q[1],
                 (unsigned long)q[2], (unsigned long)q[3]);
    }
  } else {
    exc_append(&off, "[crash] stack @ 0x%016lx: UNREADABLE/UNALIGNED\n", (unsigned long)sp);
  }
  hf_crash_write_raw(g_exc_buf, (size_t)off);

  /* Stage 3: recent runtime log tail */
  off = 0;
  if (off < (int)sizeof(g_exc_buf) - 1) {
    off += (int)hf_log_copy_recent(g_exc_buf + off, sizeof(g_exc_buf) - (size_t)off);
  }
  exc_append(&off, "[crash] ============== END EXCEPTION DUMP ==============\n");
  hf_crash_write_raw(g_exc_buf, (size_t)off);

  __real_svcBreak(BreakReason_Panic, 0, 0);
  for (;;) svcSleepThread(1000000000ULL);
}
