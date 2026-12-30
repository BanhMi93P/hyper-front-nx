#ifndef HF_ROOT_H
#define HF_ROOT_H

#include <stddef.h>

#define HF_ROOT_DEFAULT "sdmc:/switch/Hyper-Front-nx"

/* Resolves active SD root directory (defaults to sdmc:/switch/Hyper-Front-nx)
 * and creates logs/, shader_cache/, files/, cache/ subdirectories. */
void hf_root_init(int argc, char **argv);
const char *hf_root_dir(void);

/* Builds "<root>/<rel>" safely into out. Returns 0 on success, -1 on truncation. */
int hf_root_path(char *out, size_t cap, const char *rel);

#endif /* HF_ROOT_H */
