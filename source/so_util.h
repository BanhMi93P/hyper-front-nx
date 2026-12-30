#ifndef HF_SO_UTIL_H
#define HF_SO_UTIL_H

#include <elf.h>
#include <stddef.h>
#include <stdint.h>
#include <switch.h>

#define HF_MAX_MODULES 16
#define HF_MAX_LOADS   8
#define HF_MAX_CM_RUNS 16

typedef struct {
  uint32_t  handle;
  uintptr_t vaddr;
  size_t    size;
  int       is_rx;
} HfCodeMemRun;

typedef struct HfSoModule {
  char       name[64];
  uintptr_t  load_base;      /* Writable staging buffer during load (freed after finalize) */
  uintptr_t  load_virtbase;  /* Final mapped RX/RW base (ASLR virtmem) */
  size_t     load_size;      /* Page-aligned mapped span (gap-free for libUE4.so) */
  VirtmemReservation *load_memrv;

  int           used_codemem;
  int           num_cm_runs;
  HfCodeMemRun  cm_runs[HF_MAX_CM_RUNS];

  Elf64_Phdr phdr[16];
  int        phnum;

  uintptr_t dyn_va;
  uintptr_t strtab_va;
  size_t    strsz;
  uintptr_t symtab_va;
  size_t    num_syms;
  uintptr_t rela_va;
  size_t    relasz;
  uintptr_t jmprel_va;
  size_t    pltrelsz;
  uintptr_t init_arr_va;
  size_t    init_arr_sz;
  uintptr_t relr_va;
  size_t    relrsz;

  int finalized;
  struct HfSoModule *next;
} HfSoModule;

int   hf_so_load_and_map(HfSoModule *mod, const char *path, const char *name);
void *hf_so_symbol(const HfSoModule *mod, const char *sym_name);
void *hf_so_resolve_external(const char *sym_name);
HfSoModule *hf_so_find_by_addr(const void *addr);
int   hf_so_dl_iterate_phdr(int (*cb)(void *info, size_t size, void *data), void *data);
int   hf_so_dladdr(const void *addr, void *info);
int   hf_so_run_init_array(HfSoModule *mod);
int   hf_so_patch_code(void *dst, const void *src, size_t len);
void  hf_so_hook_arm64(uintptr_t addr, uintptr_t dst);
void  hf_so_unload_all(void);

/* apkguard 1.0.74 helper: ROL3 ^ 0x37 over [offset .. offset + size) */
void hf_apkguard_decrypt_rodata(uint8_t *base, uint32_t offset, uint32_t size);

/* External resolver callback implemented by imports.c / libc_shim.c */
void *hf_import_resolve(const char *name);

#endif /* HF_SO_UTIL_H */
