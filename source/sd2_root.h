#ifndef HF_COMPAT_SD2_ROOT_H
#define HF_COMPAT_SD2_ROOT_H

#include "hf_root.h"

static inline const char *cp_game_root(void) {
  return hf_root_dir();
}

#endif /* HF_COMPAT_SD2_ROOT_H */
