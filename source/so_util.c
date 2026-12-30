/* so_util.c -- Dual-path Horizon OS ARM64 ELF64 loader (svcMapProcessCodeMemory
 * on Atmosphère Switch, svcCreateCodeMemory fallback on Ryujinx).
 * Parses PT_DYNAMIC directly (handles stripped libUE4.so), skips apkguard's
 * 255 MB VA gap LOAD[4], decrypts [0x02079580 .. 0x02c4c9be) in-place, and
 * patches the 3 remaining raw Linux `svc #0` wrappers.
 * Kernel mapping pattern adapted from BanhMi93P/megabonk-nx/source/so_util.c. */
#include "so_util.h"
#include "error.h"
#include "hf_crash_handler.h"
#include "hf_log.h"

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DT_RELR
#define DT_RELR    36
#define DT_RELRSZ  35
#endif
#define DT_ANDROID_RELR   0x6fffe000
#define DT_ANDROID_RELRSZ 0x6fffe001

#define ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((a) - 1))

/* Known apkguard / Linux svc #0 offsets inside Hyper Front V3.13 Hotfix 4 libUE4.so */
#define UE4_APKGUARD_INIT_STUB 0x1a961010u
#define UE4_ORIG_FIRST_CTOR    0x03d8f28cu
#define UE4_SVC_OPENAT_VA      0x08977864u
#define UE4_SVC_PREAD64_VA     0x08977918u
#define UE4_SVC_CLOSE_VA       0x08977998u

static HfSoModule *g_so_list = NULL;

static inline Handle hf_proc_handle(void) {
  Handle h = envGetOwnProcessHandle();
  return (h != INVALID_HANDLE) ? h : CUR_PROCESS_HANDLE;
}

static int is_libue4(const char *name) {
  return name && strstr(name, "libUE4") != NULL;
}

/* Overrides weak stub in hf_crash_handler.c */
int crash_resolve_module(uintptr_t addr, char *name_out, size_t name_cap,
                         uintptr_t *base_out) {
  for (HfSoModule *m = g_so_list; m; m = m->next) {
    uintptr_t b = m->finalized ? m->load_virtbase : m->load_base;
    if (addr >= b && addr < b + m->load_size) {
      snprintf(name_out, name_cap, "%s", m->name);
      if (base_out) *base_out = b;
      return 1;
    }
  }
  return 0;
}

void hf_apkguard_decrypt_rodata(uint8_t *base, uint32_t offset, uint32_t size) {
  uint8_t *p = base + offset;
  for (uint32_t i = 0; i < size; i++) {
    uint8_t b = p[i];
    uint8_t r = (uint8_t)((b >> 5) | (b << 3));
    p[i] = (uint8_t)(r ^ 0x37u);
  }
}

static void patch_ue4_svc_sites(HfSoModule *mod) {
  static const struct { uintptr_t va; const char *label; } kSvcs[] = {
      { UE4_SVC_OPENAT_VA,  "openat"  },
      { UE4_SVC_PREAD64_VA, "pread64" },
      { UE4_SVC_CLOSE_VA,   "close"   },
  };
  for (size_t i = 0; i < sizeof(kSvcs) / sizeof(kSvcs[0]); i++) {
    uintptr_t va = kSvcs[i].va;
    if (va + 4 <= mod->load_size) {
      uint32_t *ins = (uint32_t *)(mod->load_base + va);
      if (*ins == 0xD4000001u) {
        /* movn x0, #37 -> x0 = -38 (-ENOSYS), prevents Horizon OS SVC panic */
        *ins = 0x928004A0u;
        hf_log_printf("[so] Patched svc #0 (%s) @ %s+0x%lx -> -ENOSYS\n",
                      kSvcs[i].label, mod->name, (unsigned long)va);
      } else {
        hf_log_printf("[so/WARN] Expected svc #0 @ +0x%lx, found 0x%08x\n",
                      (unsigned long)va, *ins);
      }
    }
  }
}

static void patch_ue4_media_select_player(HfSoModule *mod) {
  const uintptr_t va = 0x79195ecul;
  if (va + 4 <= mod->load_size) {
    uint32_t *ins = (uint32_t *)(mod->load_base + va);
    if (*ins == 0x37f80128u) {
      /* FMediaPlayerFacade::SelectPlayer checks r.ForceDesiredMediaPlayer >= 0
       * and redirects to ElectraPlayer (not compiled into libUE4.so).
       * Rewrite tbnz w8, #31, 0x7919610 -> b 0x7919610 so DesiredPlayerName
       * (AndroidMedia) is always respected. */
      *ins = 0x14000009u;
      armDCacheFlush(ins, 4);
      armICacheInvalidate(ins, 4);
      hf_log_printf("[ue4] Patched SelectPlayer ElectraPlayer override @ 0x%lx\n",
                    (unsigned long)va);
    } else {
      hf_log_printf("[ue4/WARN] Expected 0x37f80128 @ SelectPlayer+0x%lx, found 0x%08x\n",
                    (unsigned long)va, *ins);
    }
  }
}

static inline uint32_t encode_arm64_b(uintptr_t pc, uintptr_t target) {
  int64_t diff = (int64_t)target - (int64_t)pc;
  return 0x14000000u | ((uint32_t)(diff >> 2) & 0x03FFFFFFu);
}

/* Guards 6 unguarded TArray<AActor*> element loads in the Minimap Region Manager
 * (0x5959938, 0x595987c, 0x5959c58, 0x59bdf28). When *_Global sublevel is unloaded
 * and reloaded during nav recovery, UE4 GC nulls deleted region-volume entries
 * without shrinking the arrays, causing a NULL+0x148 read crash on GameThread.
 * Trampolines live in verified-zero RX tail padding of PT_LOAD[2] [0x96ceaf0, 0x96cf000). */
static void patch_ue4_minimap_region_null_guards(HfSoModule *mod) {
  static const struct {
    uintptr_t patch_va;
    uint32_t  orig_insn;
    uint32_t  reg;
    uintptr_t skip_va;
    uintptr_t resume_va;
    uintptr_t cave_va;
    const char *label;
  } kGuards[] = {
      { 0x59599d8u, 0xf8408736u, 22u, 0x5959a74u, 0x59599dcu, 0x96ceb00u, "FindContainingZone"  },
      { 0x59598d8u, 0xf940010au, 10u, 0x59598e4u, 0x59598dcu, 0x96ceb10u, "FindZoneActor0"      },
      { 0x59598f0u, 0xf940010au, 10u, 0x59598e4u, 0x59598f4u, 0x96ceb20u, "FindZoneActorN"      },
      { 0x5959c90u, 0xf94002d5u, 21u, 0x5959ca0u, 0x5959c94u, 0x96ceb30u, "FindZoneXY0"         },
      { 0x5959cacu, 0xf94002d5u, 21u, 0x5959ca0u, 0x5959cb0u, 0x96ceb40u, "FindZoneXYN"         },
      { 0x59be034u, 0xf940012bu, 11u, 0x59be028u, 0x59be038u, 0x96ceb50u, "UpdateMinimapRegion" },
  };
  int patched = 0;
  for (size_t i = 0; i < sizeof(kGuards) / sizeof(kGuards[0]); i++) {
    uintptr_t pva = kGuards[i].patch_va;
    uintptr_t cva = kGuards[i].cave_va;
    if (pva + 4u > mod->load_size || cva + 16u > mod->load_size) {
      hf_log_printf("[ue4/WARN] MinimapRegion guard %s out of bounds\n", kGuards[i].label);
      continue;
    }
    uint32_t *ins  = (uint32_t *)(mod->load_base + pva);
    uint32_t *cave = (uint32_t *)(mod->load_base + cva);
    if (*ins != kGuards[i].orig_insn) {
      hf_log_printf("[ue4/WARN] MinimapRegion guard %s @ +0x%lx: expected 0x%08x, found 0x%08x\n",
                    kGuards[i].label, (unsigned long)pva, kGuards[i].orig_insn, *ins);
      continue;
    }
    if (cave[0] != 0u || cave[1] != 0u || cave[2] != 0u || cave[3] != 0u) {
      hf_log_printf("[ue4/WARN] MinimapRegion guard %s cave @ +0x%lx not zeroed\n",
                    kGuards[i].label, (unsigned long)cva);
      continue;
    }
    cave[0] = kGuards[i].orig_insn;
    cave[1] = 0xB5000040u | (kGuards[i].reg & 31u); /* cbnz X<reg>, +8 (preserves NZCV) */
    cave[2] = encode_arm64_b(cva + 8u,  kGuards[i].skip_va);
    cave[3] = encode_arm64_b(cva + 12u, kGuards[i].resume_va);
    *ins    = encode_arm64_b(pva, cva);
    armDCacheFlush(cave, 16);
    armICacheInvalidate(cave, 16);
    armDCacheFlush(ins, 4);
    armICacheInvalidate(ins, 4);
    patched++;
  }
  hf_log_printf("[ue4] Patched %d/6 MinimapRegion NULL-element guards (cave=0x96ceb00)\n", patched);
}

/* Disable UE4 BinnedAllocFromOS 4 MB (0x400000) slab floor and +64 KB alignment
 * slack (+0x5e1d9ac, +0x5e1d9b8). On Switch (no kernel partial munmap), carving
 * 64x64 KB pools from one 4 MB memalign() traps ~2.3 GB of zombie RAM whenever
 * even 1 pool survives. Because hf_mmap() always returns 64 KB-aligned pointers
 * for anonymous mappings, allocating exact AlignUp(Size, 4 KB) lets every
 * BinnedFreeToOS(p, 64 KB) immediately free() its physical Switch RAM. */
static void patch_ue4_binned_alloc_no_4mb_slab(HfSoModule *mod) {
  const uintptr_t va_slack = 0x5e1d9acu;
  const uintptr_t va_csel  = 0x5e1d9b8u;
  if (va_csel + 4u > mod->load_size) {
    hf_log_printf("[ue4/WARN] BinnedAllocFromOS patch out of bounds\n");
    return;
  }
  uint32_t *p_slack = (uint32_t *)(mod->load_base + va_slack);
  uint32_t *p_csel  = (uint32_t *)(mod->load_base + va_csel);
  if (*p_slack != 0x8b090108u || *p_csel != 0x9a898115u) {
    hf_log_printf("[ue4/WARN] BinnedAllocFromOS mismatch: +0x%lx=0x%08x +0x%lx=0x%08x\n",
                  (unsigned long)va_slack, *p_slack, (unsigned long)va_csel, *p_csel);
    return;
  }
  *p_slack = 0xd503201fu; /* nop */
  *p_csel  = 0xaa0803f5u; /* mov x21, x8 */
  armDCacheFlush(p_slack, 16);
  armICacheInvalidate(p_slack, 16);
  hf_log_printf("[ue4] Patched BinnedAllocFromOS (disabled 4MB zombie slab @ +0x5e1d9ac/+0x5e1d9b8)\n");
}

/* Disable UBFPlayerCtrlCompFPSMonito automatic graphics downgrade & dialog
 * ("Cấu hình hiện tại quá nặng. Game đã tự điều chỉnh chất lượng hình ảnh.").
 *   +0x496b5dc CheckSettingValid(): str x21, [sp, #-48]! / stp x20, x19, [sp, #16]
 *     -> mov w0, #-1 (0x12800000) ; ret (0xd65f03c0)
 *     OnFlowStateChanged (+0x496b184: tbnz w0, #31) immediately skips AutoSwitch & dialog.
 *   +0x496b534 RecordFPS(): stp x20, x19, [sp, #-32]!
 *     -> ret (0xd65f03c0) (skips unused per-tick FPS sample TArray appends). */
static void patch_ue4_disable_auto_quality_downgrade(HfSoModule *mod) {
  const uintptr_t va_check = 0x496b5dcul;
  const uintptr_t va_rec   = 0x496b534ul;
  int ok = 0;
  if (va_check + 8 <= mod->load_size) {
    uint32_t *ins = (uint32_t *)(mod->load_base + va_check);
    if (ins[0] == 0xf81d0ff5u && ins[1] == 0xa9014ff4u) {
      ins[0] = 0x12800000u; /* mov w0, #-1 */
      ins[1] = 0xd65f03c0u; /* ret */
      armDCacheFlush(ins, 8);
      armICacheInvalidate(ins, 8);
      ok++;
    } else {
      hf_log_printf("[ue4/WARN] AutoQuality CheckSettingValid mismatch @ +0x%lx: 0x%08x 0x%08x\n",
                    (unsigned long)va_check, ins[0], ins[1]);
    }
  }
  if (va_rec + 4 <= mod->load_size) {
    uint32_t *ins = (uint32_t *)(mod->load_base + va_rec);
    if (ins[0] == 0xa9be4ff4u) {
      ins[0] = 0xd65f03c0u; /* ret */
      armDCacheFlush(ins, 4);
      armICacheInvalidate(ins, 4);
      ok++;
    } else {
      hf_log_printf("[ue4/WARN] AutoQuality RecordFPS mismatch @ +0x%lx: 0x%08x\n",
                    (unsigned long)va_rec, ins[0]);
    }
  }
  if (ok == 2) {
    hf_log_printf("[ue4] Patched UBFPlayerCtrlCompFPSMonito auto-quality downgrade (CheckSettingValid->-1, RecordFPS->ret)\n");
  }
}

static void patch_cntvct_to_cntpct(HfSoModule *mod) {
  int patched = 0;
  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type != PT_LOAD || !(p->p_flags & PF_X) || p->p_filesz < 4) continue;
    uintptr_t start = (uintptr_t)p->p_vaddr;
    uintptr_t end   = start + (uintptr_t)p->p_filesz;
    if (end > mod->load_size) end = mod->load_size;
    uint32_t *ins = (uint32_t *)(mod->load_base + start);
    size_t count = (end - start) / 4;
    for (size_t j = 0; j < count; j++) {
      if ((ins[j] & 0xFFFFFFE0u) == 0xD53BE040u) {
        /* Horizon OS disables EL0VCTEN (cntvct_el0 traps ESR=0x6234f801);
         * rewrite to cntpct_el0 (EL0PCTEN=1, same 19.2 MHz counter). */
        ins[j] = 0xD53BE020u | (ins[j] & 0x1Fu);
        patched++;
        if (patched <= 8) {
          hf_log_printf("[so] Patched mrs cntvct_el0 -> cntpct_el0 @ %s+0x%lx\n",
                        mod->name, (unsigned long)(start + j * 4));
        }
      }
    }
  }
  if (patched > 0)
    hf_log_printf("[so] Total cntvct_el0 -> cntpct_el0 patches in %s: %d\n", mod->name, patched);
}

/* Note: Bionic TLS (hf_install_bionic_tls) installs a valid zeroed 4 KB TLS
 * block into tpidr_el0 (with [tpidr_el0 + 0x28] == 0) on the main thread and
 * every pthread_create worker thread, so stack-canary checks pass natively
 * without binary instruction patching. (The old lookahead patcher had false
 * positives that NOPped real b.ne branches, e.g. TJsonReader at +0x3db3c78.) */

static void process_relr(HfSoModule *mod, const Elf64_Xword *relr, size_t relrsz) {
  uintptr_t where = 0;
  size_t count = relrsz / sizeof(Elf64_Xword);
  for (size_t i = 0; i < count; i++) {
    Elf64_Xword entry = relr[i];
    if ((entry & 1) == 0) {
      where = (uintptr_t)entry;
      if (where + 8 <= mod->load_size)
        *(uint64_t *)(mod->load_base + where) += (uint64_t)mod->load_virtbase;
      where += 8;
    } else {
      for (int bit = 1; bit < 64; bit++) {
        if (entry & (1ull << bit)) {
          uintptr_t slot = where + (uintptr_t)(bit - 1) * 8;
          if (slot + 8 <= mod->load_size)
            *(uint64_t *)(mod->load_base + slot) += (uint64_t)mod->load_virtbase;
        }
      }
      where += 63 * 8;
    }
  }
}

/* Estimate dynsym count safely using DT_GNU_HASH / DT_HASH / strtab gap */
static size_t estimate_num_syms(const HfSoModule *mod) {
  if (mod->strtab_va > mod->symtab_va) {
    return (mod->strtab_va - mod->symtab_va) / sizeof(Elf64_Sym);
  }
  return 0;
}

static void *resolve_sym_global(const char *name) {
  if (!name || !name[0])
    return NULL;
  void *imp = hf_import_resolve(name);
  if (imp)
    return imp;
  return hf_so_resolve_external(name);
}

static uintptr_t lookup_export_in_mod(const HfSoModule *mod, const char *name) {
  if (!mod || !name || !mod->symtab_va || !mod->strtab_va || !mod->num_syms)
    return 0;
  uintptr_t base = mod->finalized ? mod->load_virtbase : mod->load_base;
  const Elf64_Sym *syms = (const Elf64_Sym *)(base + mod->symtab_va);
  const char *strtab = (const char *)(base + mod->strtab_va);
  for (size_t i = 1; i < mod->num_syms; i++) {
    if (syms[i].st_shndx == SHN_UNDEF) continue;
    if (ELF64_ST_BIND(syms[i].st_info) == STB_LOCAL) continue;
    if (syms[i].st_name >= mod->strsz) continue;
    const char *sname = strtab + syms[i].st_name;
    if (sname[0] == name[0] && strcmp(sname, name) == 0)
      return mod->load_virtbase + syms[i].st_value;
  }
  return 0;
}

void *hf_so_symbol(const HfSoModule *mod, const char *sym_name) {
  return (void *)lookup_export_in_mod(mod, sym_name);
}

void *hf_so_resolve_external(const char *sym_name) {
  if (!sym_name) return NULL;
  for (HfSoModule *m = g_so_list; m; m = m->next) {
    uintptr_t a = lookup_export_in_mod(m, sym_name);
    if (a) return (void *)a;
  }
  return NULL;
}

HfSoModule *hf_so_find_by_addr(const void *addr) {
  uintptr_t a = (uintptr_t)addr;
  for (HfSoModule *m = g_so_list; m; m = m->next) {
    uintptr_t b = m->finalized ? m->load_virtbase : m->load_base;
    if (a >= b && a < b + m->load_size)
      return m;
  }
  return NULL;
}

static void so_finalize_mapping(HfSoModule *mod) {
  const size_t num_pages = mod->load_size / 0x1000;
  uint8_t *is_x_page = (uint8_t *)calloc(num_pages, 1);
  if (!is_x_page) fatal_error("OOM in so_finalize_mapping(%s)", mod->name);

  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type != PT_LOAD || !(p->p_flags & PF_X))
      continue;
    size_t first = p->p_vaddr / 0x1000;
    size_t last = (ALIGN_UP(p->p_vaddr + p->p_memsz, 0x1000) / 0x1000);
    for (size_t pg = first; pg < last && pg < num_pages; pg++)
      is_x_page[pg] = 1;
  }

  armDCacheFlush((void *)mod->load_base, mod->load_size);

  if (envGetOwnProcessHandle() == INVALID_HANDLE) {
    /* Ryujinx / no-KProcess-handle fallback: CodeMemory SVCs */
    mod->used_codemem = 1;
    mod->num_cm_runs = 0;
    size_t pg = 0;
    while (pg < num_pages) {
      int want_x = is_x_page[pg];
      size_t run_end = pg;
      while (run_end < num_pages && is_x_page[run_end] == want_x)
        run_end++;
      if (mod->num_cm_runs >= HF_MAX_CM_RUNS) {
        free(is_x_page);
        fatal_error("Too many CodeMemory runs in %s", mod->name);
      }
      void *src = (uint8_t *)mod->load_base + pg * 0x1000;
      void *dst = (uint8_t *)mod->load_virtbase + pg * 0x1000;
      u64 sz = (u64)(run_end - pg) * 0x1000;
      void *saved = malloc((size_t)sz);
      if (saved) memcpy(saved, src, (size_t)sz);

      Handle h = INVALID_HANDLE;
      Result rc = svcCreateCodeMemory(&h, src, sz);
      if (R_FAILED(rc)) {
        free(saved); free(is_x_page);
        fatal_error("svcCreateCodeMemory failed (%s): 0x%08x", mod->name, rc);
      }
      if (want_x) {
        if (saved) {
          virtmemLock();
          void *rw_alias = virtmemFindAslr((size_t)sz, 0x1000);
          VirtmemReservation *rrv = rw_alias ? virtmemAddReservation(rw_alias, (size_t)sz) : NULL;
          virtmemUnlock();
          if (rw_alias && R_SUCCEEDED(svcControlCodeMemory(h, CodeMapOperation_MapOwner, rw_alias, sz, Perm_Rw))) {
            memcpy(rw_alias, saved, (size_t)sz);
            armDCacheFlush(rw_alias, (size_t)sz);
            svcControlCodeMemory(h, CodeMapOperation_UnmapOwner, rw_alias, sz, 0);
          }
          virtmemLock(); if (rrv) virtmemRemoveReservation(rrv); virtmemUnlock();
        }
        rc = svcControlCodeMemory(h, CodeMapOperation_MapSlave, dst, sz, Perm_Rx);
      } else {
        rc = svcControlCodeMemory(h, CodeMapOperation_MapOwner, dst, sz, Perm_Rw);
        if (R_SUCCEEDED(rc) && saved) {
          memcpy(dst, saved, (size_t)sz);
          armDCacheFlush(dst, (size_t)sz);
        }
      }
      free(saved);
      if (R_FAILED(rc)) {
        svcCloseHandle(h);
        free(is_x_page);
        fatal_error("svcControlCodeMemory failed (%s x=%d): 0x%08x", mod->name, want_x, rc);
      }
      mod->cm_runs[mod->num_cm_runs].handle = (uint32_t)h;
      mod->cm_runs[mod->num_cm_runs].vaddr  = (uintptr_t)dst;
      mod->cm_runs[mod->num_cm_runs].size   = (size_t)sz;
      mod->cm_runs[mod->num_cm_runs].is_rx  = want_x;
      mod->num_cm_runs++;
      pg = run_end;
    }
    hf_log_printf("[so] %s mapped RX/RW via CodeMemory (%d runs, Ryujinx path)\n",
                  mod->name, mod->num_cm_runs);
  } else {
    /* Real Atmosphère Switch path */
    Handle proc = envGetOwnProcessHandle();
    Result rc = svcMapProcessCodeMemory(proc, (u64)mod->load_virtbase, (u64)mod->load_base, mod->load_size);
    if (R_FAILED(rc)) {
      free(is_x_page);
      fatal_error("svcMapProcessCodeMemory failed (%s): 0x%08x", mod->name, rc);
    }
    for (int want_x = 1; want_x >= 0; want_x--) {
      size_t pg = 0;
      while (pg < num_pages) {
        if (is_x_page[pg] != want_x) { pg++; continue; }
        size_t run_end = pg;
        while (run_end < num_pages && is_x_page[run_end] == want_x)
          run_end++;
        u64 addr = (u64)mod->load_virtbase + pg * 0x1000;
        u64 sz   = (u64)(run_end - pg) * 0x1000;
        rc = svcSetProcessMemoryPermission(proc, addr, sz, want_x ? Perm_Rx : Perm_Rw);
        if (R_FAILED(rc)) {
          free(is_x_page);
          fatal_error("svcSetProcessMemoryPermission(%s %s 0x%llx) failed: 0x%08x",
                      mod->name, want_x ? "RX" : "RW", (unsigned long long)sz, rc);
        }
        pg = run_end;
      }
    }
    hf_log_printf("[so] %s mapped RX/RW via ProcessCodeMemory (Switch HW path)\n", mod->name);
  }

  free(is_x_page);
  armICacheInvalidate((void *)mod->load_virtbase, mod->load_size);
  mod->finalized = 1;
  {
    uintptr_t p0 = mod->load_virtbase + (is_libue4(mod->name) ? 0x03d8f28cu : 0x487b0u);
    uintptr_t p1 = mod->load_virtbase + (is_libue4(mod->name) ? 0x03d8f2ccu : 0x62a80u);
    MemoryInfo mi0 = {0}, mi1 = {0}; u32 pi = 0;
    svcQueryMemory(&mi0, &pi, (u64)p0);
    svcQueryMemory(&mi1, &pi, (u64)p1);
    hf_log_printf("[so-chk] %s p0=0x%lx(w=%08x type=%u perm=%u) p1=0x%lx(w=%08x type=%u perm=%u)\n",
                  mod->name, (unsigned long)p0, *(volatile uint32_t *)p0, (unsigned)mi0.type, (unsigned)mi0.perm,
                  (unsigned long)p1, *(volatile uint32_t *)p1, (unsigned)mi1.type, (unsigned)mi1.perm);
  }
}

int hf_so_load_and_map(HfSoModule *mod, const char *path, const char *name) {
  memset(mod, 0, sizeof(*mod));
  snprintf(mod->name, sizeof(mod->name), "%s", name ? name : "module.so");

  FILE *fp = fopen(path, "rb");
  if (!fp) {
    hf_log_printf("[so] ERR: cannot open %s\n", path);
    return -1;
  }

  Elf64_Ehdr eh;
  if (fread(&eh, 1, sizeof(eh), fp) != sizeof(eh) ||
      memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 ||
      eh.e_machine != EM_AARCH64 ||
      eh.e_phnum > 16) {
    hf_log_printf("[so] ERR: invalid ARM64 ELF64 header in %s\n", path);
    fclose(fp);
    return -2;
  }

  Elf64_Phdr raw_ph[16];
  fseek(fp, (long)eh.e_phoff, SEEK_SET);
  if (fread(raw_ph, sizeof(Elf64_Phdr), eh.e_phnum, fp) != eh.e_phnum) {
    fclose(fp);
    return -3;
  }

  /* Filter out apkguard's 255 MB gap PT_LOAD[4] (>= 0x10000000) for libUE4.so */
  size_t max_end = 0;
  mod->phnum = 0;
  for (int i = 0; i < eh.e_phnum; i++) {
    if (raw_ph[i].p_type == PT_LOAD && is_libue4(name) && raw_ph[i].p_vaddr >= 0x10000000u) {
      hf_log_printf("[so] Skipping apkguard stub PT_LOAD[%d] @ 0x%lx (saves ~255 MB RAM!)\n",
                    i, (unsigned long)raw_ph[i].p_vaddr);
      continue;
    }
    mod->phdr[mod->phnum++] = raw_ph[i];
    if (raw_ph[i].p_type == PT_LOAD) {
      size_t seg_end = (size_t)(raw_ph[i].p_vaddr + raw_ph[i].p_memsz);
      if (seg_end > max_end) max_end = seg_end;
    } else if (raw_ph[i].p_type == PT_DYNAMIC) {
      mod->dyn_va = (uintptr_t)raw_ph[i].p_vaddr;
    }
  }

  mod->load_size = ALIGN_UP(max_end, 0x1000);
  hf_log_printf("[so] Loading %s: span=%.2f MB (e_entry=0x%lx e_flags=0x%x)\n",
                mod->name, (double)mod->load_size / (1024.0 * 1024.0),
                (unsigned long)eh.e_entry, (unsigned)eh.e_flags);

  void *buf = memalign(0x1000, mod->load_size);
  if (!buf) {
    hf_log_printf("[so] ERR: OOM allocating %.2f MB for %s\n",
                  (double)mod->load_size / (1024.0 * 1024.0), mod->name);
    fclose(fp);
    return -4;
  }
  memset(buf, 0, mod->load_size);
  mod->load_base = (uintptr_t)buf;

  void *fbuf = malloc(2u << 20);
  if (fbuf) setvbuf(fp, fbuf, _IOFBF, 2u << 20);
  for (int i = 0; i < mod->phnum; i++) {
    const Elf64_Phdr *p = &mod->phdr[i];
    if (p->p_type != PT_LOAD || p->p_filesz == 0) continue;
    fseek(fp, (long)p->p_offset, SEEK_SET);
    size_t got = fread((uint8_t *)mod->load_base + p->p_vaddr, 1, (size_t)p->p_filesz, fp);
    if (got != (size_t)p->p_filesz) {
      hf_log_printf("[so] ERR: short read PT_LOAD[%d] (%zu/%zu)\n", i, got, (size_t)p->p_filesz);
      free(buf);
      fclose(fp);
      free(fbuf);
      return -5;
    }
  }
  fclose(fp);
  free(fbuf);

  /* Reserve ASLR code-memory VA range */
  virtmemLock();
  void *vbase = virtmemFindCodeMemory(mod->load_size, 0x1000);
  mod->load_memrv = vbase ? virtmemAddReservation(vbase, mod->load_size) : NULL;
  virtmemUnlock();
  if (!vbase) {
    hf_log_printf("[so] ERR: virtmemFindCodeMemory(%.2f MB) failed\n",
                  (double)mod->load_size / (1024.0 * 1024.0));
    free(buf);
    return -6;
  }
  mod->load_virtbase = (uintptr_t)vbase;

  /* Decrypt apkguard-protected .rodata and patch raw Linux svc #0 sites */
  if (is_libue4(name) && eh.e_entry > 0 && eh.e_flags > 0 &&
      (size_t)eh.e_flags + (size_t)eh.e_entry <= mod->load_size) {
    hf_apkguard_decrypt_rodata((uint8_t *)mod->load_base, (uint32_t)eh.e_flags, (uint32_t)eh.e_entry);
    hf_log_printf("[so] apkguard decrypted [0x%x .. 0x%x) (%.2f MB)\n",
                  (unsigned)eh.e_flags, (unsigned)(eh.e_flags + eh.e_entry),
                  (double)eh.e_entry / (1024.0 * 1024.0));
    patch_ue4_svc_sites(mod);
    patch_ue4_media_select_player(mod);
    patch_ue4_minimap_region_null_guards(mod);
    patch_ue4_binned_alloc_no_4mb_slab(mod);
    patch_ue4_disable_auto_quality_downgrade(mod);
  }
  patch_cntvct_to_cntpct(mod);

  /* Parse PT_DYNAMIC directly (works on stripped ELFs like libUE4.so) */
  if (mod->dyn_va && mod->dyn_va < mod->load_size) {
    const Elf64_Dyn *dyn = (const Elf64_Dyn *)(mod->load_base + mod->dyn_va);
    for (; dyn->d_tag != DT_NULL; dyn++) {
      switch (dyn->d_tag) {
        case DT_STRTAB:       mod->strtab_va   = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_STRSZ:        mod->strsz       = (size_t)dyn->d_un.d_val; break;
        case DT_SYMTAB:       mod->symtab_va   = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_RELA:         mod->rela_va     = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_RELASZ:       mod->relasz      = (size_t)dyn->d_un.d_val; break;
        case DT_JMPREL:       mod->jmprel_va   = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_PLTRELSZ:     mod->pltrelsz    = (size_t)dyn->d_un.d_val; break;
        case DT_INIT_ARRAY:   mod->init_arr_va = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_INIT_ARRAYSZ: mod->init_arr_sz = (size_t)dyn->d_un.d_val; break;
        case DT_RELR:
        case DT_ANDROID_RELR: mod->relr_va     = (uintptr_t)dyn->d_un.d_ptr; break;
        case DT_RELRSZ:
        case DT_ANDROID_RELRSZ: mod->relrsz    = (size_t)dyn->d_un.d_val; break;
        default: break;
      }
    }
  }
  mod->num_syms = estimate_num_syms(mod);

  /* Register in module list before resolving cross-module symbols */
  mod->next = NULL;
  if (!g_so_list) g_so_list = mod;
  else {
    HfSoModule *t = g_so_list;
    while (t->next) t = t->next;
    t->next = mod;
  }

  /* Apply relocations against load_virtbase */
  int unresolved = 0;
  const Elf64_Sym *syms = (const Elf64_Sym *)(mod->load_base + mod->symtab_va);
  const char *strtab = (const char *)(mod->load_base + mod->strtab_va);

  if (mod->rela_va && mod->relasz) {
    const Elf64_Rela *rela = (const Elf64_Rela *)(mod->load_base + mod->rela_va);
    size_t n = mod->relasz / sizeof(Elf64_Rela);
    for (size_t i = 0; i < n; i++) {
      if (rela[i].r_offset + 8 > mod->load_size) continue;
      uint64_t *slot = (uint64_t *)(mod->load_base + rela[i].r_offset);
      uint32_t type = ELF64_R_TYPE(rela[i].r_info);
      uint32_t sidx = ELF64_R_SYM(rela[i].r_info);

      if (type == R_AARCH64_RELATIVE) {
        uintptr_t add = (uintptr_t)rela[i].r_addend;
        if (is_libue4(name) && add == UE4_APKGUARD_INIT_STUB) {
          add = UE4_ORIG_FIRST_CTOR;
          hf_log_printf("[so] Replaced INIT_ARRAY[0] apkguard stub 0x%x -> 0x%x\n",
                        UE4_APKGUARD_INIT_STUB, UE4_ORIG_FIRST_CTOR);
        }
        *slot = (uint64_t)(mod->load_virtbase + add);
      } else if (type == R_AARCH64_GLOB_DAT || type == R_AARCH64_ABS64) {
        if (syms[sidx].st_shndx != SHN_UNDEF) {
          *slot = (uint64_t)(mod->load_virtbase + syms[sidx].st_value + rela[i].r_addend);
        } else {
          const char *sname = strtab + syms[sidx].st_name;
          void *addr = resolve_sym_global(sname);
          if (addr) *slot = (uint64_t)addr + (uint64_t)rela[i].r_addend;
          else {
            if (unresolved < 32) hf_log_printf("[so/UNRES] %s (GLOB/ABS): %s\n", mod->name, sname);
            unresolved++;
          }
        }
      }
    }
  }

  if (mod->jmprel_va && mod->pltrelsz) {
    const Elf64_Rela *plt = (const Elf64_Rela *)(mod->load_base + mod->jmprel_va);
    size_t n = mod->pltrelsz / sizeof(Elf64_Rela);
    for (size_t i = 0; i < n; i++) {
      if (plt[i].r_offset + 8 > mod->load_size) continue;
      uint64_t *slot = (uint64_t *)(mod->load_base + plt[i].r_offset);
      uint32_t sidx = ELF64_R_SYM(plt[i].r_info);
      if (syms[sidx].st_shndx != SHN_UNDEF) {
        *slot = (uint64_t)(mod->load_virtbase + syms[sidx].st_value + plt[i].r_addend);
      } else {
        const char *sname = strtab + syms[sidx].st_name;
        void *addr = resolve_sym_global(sname);
        if (addr) *slot = (uint64_t)addr;
        else {
          if (unresolved < 32) hf_log_printf("[so/UNRES] %s (PLT): %s\n", mod->name, sname);
          unresolved++;
        }
      }
    }
  }

  if (mod->relr_va && mod->relrsz) {
    process_relr(mod, (const Elf64_Xword *)(mod->load_base + mod->relr_va), mod->relrsz);
  }

  /* Bionic TLS handles stack canaries cleanly without binary patching. */
  hf_log_printf("[so] %s: keeping original stack-canary code (handled via Bionic TLS)\n", mod->name);

  /* Finalize RX/RW memory permissions on Horizon OS */
  so_finalize_mapping(mod);

  hf_log_printf("[so] READY %s @ 0x%lx (span=%.2f MB, init_array=%zu, unresolved=%d)\n",
                mod->name, (unsigned long)mod->load_virtbase,
                (double)mod->load_size / (1024.0 * 1024.0),
                mod->init_arr_sz / sizeof(void *), unresolved);
  return 0;
}

int hf_so_run_init_array(HfSoModule *mod) {
  if (!mod || !mod->init_arr_va || !mod->init_arr_sz || !mod->finalized)
    return 0;
  typedef void (*InitFn)(void);
  const InitFn *arr = (const InitFn *)(mod->load_virtbase + mod->init_arr_va);
  size_t n = mod->init_arr_sz / sizeof(InitFn);
  hf_log_printf("[so] Running %zu init_array ctors for %s...\n", n, mod->name);
  for (size_t i = 0; i < n; i++) {
    uintptr_t fn = (uintptr_t)arr[i];
    if (!fn || fn == (uintptr_t)-1) continue;
    if (n <= 16 || i < 5 || (i % 100 == 0) || i == n - 1) {
      hf_log_printf("[so]   ctor[%zu/%zu] -> %s+0x%lx\n",
                    i, n, mod->name, (unsigned long)(fn - mod->load_virtbase));
      hf_log_flush_all();
    }
    arr[i]();
  }
  hf_log_printf("[so] Finished all %zu init_array ctors for %s!\n", n, mod->name);
  return 0;
}

struct dl_phdr_info_bionic {
  Elf64_Addr dlpi_addr;
  const char *dlpi_name;
  const Elf64_Phdr *dlpi_phdr;
  Elf64_Half dlpi_phnum;
};

int hf_so_dl_iterate_phdr(int (*cb)(void *info, size_t size, void *data), void *data) {
  if (!cb) return 0;
  int ret = 0;
  for (HfSoModule *m = g_so_list; m; m = m->next) {
    struct dl_phdr_info_bionic info;
    info.dlpi_addr = (Elf64_Addr)m->load_virtbase;
    info.dlpi_name = m->name;
    info.dlpi_phdr = m->phdr;
    info.dlpi_phnum = (Elf64_Half)m->phnum;
    ret = cb(&info, sizeof(info), data);
    if (ret) break;
  }
  return ret;
}

typedef struct {
  const char *dli_fname;
  void       *dli_fbase;
  const char *dli_sname;
  void       *dli_saddr;
} HfDlInfo;

int hf_so_dladdr(const void *addr, void *info) {
  HfDlInfo *di = (HfDlInfo *)info;
  if (di) memset(di, 0, sizeof(*di));
  if (!addr || !di) return 0;
  uintptr_t p = (uintptr_t)addr;
  for (HfSoModule *m = g_so_list; m; m = m->next) {
    if (p >= m->load_virtbase && p < m->load_virtbase + m->load_size) {
      di->dli_fname = m->name;
      di->dli_fbase = (void *)m->load_virtbase;
      di->dli_sname = NULL;
      di->dli_saddr = NULL;
      return 1;
    }
  }
  return 0;
}

int hf_so_patch_code(void *dst, const void *src, size_t len) {
  if (envGetOwnProcessHandle() == INVALID_HANDLE) {
    uintptr_t daddr = (uintptr_t)dst;
    for (HfSoModule *m = g_so_list; m; m = m->next) {
      if (!m->used_codemem) continue;
      for (int i = 0; i < m->num_cm_runs; i++) {
        HfCodeMemRun *r = &m->cm_runs[i];
        if (daddr >= r->vaddr && daddr + len <= r->vaddr + r->size) {
          if (!r->is_rx) {
            memcpy(dst, src, len);
            armDCacheFlush(dst, len);
            return 0;
          }
          virtmemLock();
          void *alias = virtmemFindAslr(r->size, 0x1000);
          VirtmemReservation *rv = alias ? virtmemAddReservation(alias, r->size) : NULL;
          virtmemUnlock();
          if (!alias) return -1;
          Result rc = svcControlCodeMemory((Handle)r->handle, CodeMapOperation_MapOwner, alias, (u64)r->size, Perm_Rw);
          if (R_FAILED(rc)) {
            virtmemLock(); if (rv) virtmemRemoveReservation(rv); virtmemUnlock();
            return -2;
          }
          uint8_t *wptr = (uint8_t *)alias + (daddr - r->vaddr);
          memcpy(wptr, src, len);
          armDCacheFlush(wptr, len);
          svcControlCodeMemory((Handle)r->handle, CodeMapOperation_UnmapOwner, alias, (u64)r->size, 0);
          virtmemLock(); if (rv) virtmemRemoveReservation(rv); virtmemUnlock();
          armDCacheFlush(dst, len);
          armICacheInvalidate(dst, len);
          return 0;
        }
      }
    }
    return -3;
  }
  uintptr_t start = (uintptr_t)dst & ~0xFFFull;
  size_t maplen = ALIGN_UP(((uintptr_t)dst + len) - start, 0x1000);
  size_t off = (uintptr_t)dst - start;
  virtmemLock();
  void *alias = virtmemFindAslr(maplen, 0);
  VirtmemReservation *rv = alias ? virtmemAddReservation(alias, maplen) : NULL;
  virtmemUnlock();
  if (!alias) return -1;
  Result rc = svcMapProcessMemory(alias, envGetOwnProcessHandle(), (u64)start, maplen);
  if (R_FAILED(rc)) {
    virtmemLock(); if (rv) virtmemRemoveReservation(rv); virtmemUnlock();
    return -2;
  }
  memcpy((uint8_t *)alias + off, src, len);
  svcUnmapProcessMemory(alias, envGetOwnProcessHandle(), (u64)start, maplen);
  virtmemLock(); if (rv) virtmemRemoveReservation(rv); virtmemUnlock();
  armDCacheFlush(dst, len);
  armICacheInvalidate(dst, len);
  return 0;
}

void hf_so_hook_arm64(uintptr_t addr, uintptr_t dst) {
  if (!addr) return;
  uint32_t stub[4];
  stub[0] = 0x58000051u; /* ldr x17, #8 */
  stub[1] = 0xD61F0220u; /* br x17 */
  memcpy(&stub[2], &dst, sizeof(dst));
  hf_so_patch_code((void *)addr, stub, sizeof(stub));
}

void hf_so_unload_all(void) {
  HfSoModule *m = g_so_list;
  while (m) {
    HfSoModule *next = m->next;
    if (m->finalized) {
      if (m->used_codemem) {
        for (int i = 0; i < m->num_cm_runs; i++) {
          HfCodeMemRun *r = &m->cm_runs[i];
          svcControlCodeMemory((Handle)r->handle,
                               r->is_rx ? CodeMapOperation_UnmapSlave : CodeMapOperation_UnmapOwner,
                               (void *)r->vaddr, (u64)r->size, 0);
          svcCloseHandle((Handle)r->handle);
        }
      } else {
        svcUnmapProcessCodeMemory(hf_proc_handle(), (u64)m->load_virtbase, (u64)m->load_base, m->load_size);
      }
    }
    if (m->load_memrv) {
      virtmemLock();
      virtmemRemoveReservation(m->load_memrv);
      virtmemUnlock();
      m->load_memrv = NULL;
    }
    if (m->load_base) {
      free((void *)m->load_base);
      m->load_base = 0;
    }
    m->finalized = 0;
    m = next;
  }
  g_so_list = NULL;
}
