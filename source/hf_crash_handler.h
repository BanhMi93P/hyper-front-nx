#ifndef HF_CRASH_HANDLER_H
#define HF_CRASH_HANDLER_H

#include <stddef.h>
#include <stdint.h>

/* Resolves an address to module+offset inside loaded .so images or NRO text */
int crash_resolve_module(uintptr_t addr, char *name_out, size_t name_cap,
                         uintptr_t *base_out);

#endif /* HF_CRASH_HANDLER_H */
