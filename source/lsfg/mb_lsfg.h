#ifndef HF_COMPAT_MB_LSFG_H
#define HF_COMPAT_MB_LSFG_H

#include <deko3d.h>
#include <stdint.h>

static inline void mb_lsfg_configure(DkDevice dev, int w, int h,
                                     DkImage *sc_images, DkImageView *sc_views,
                                     int count) {
  (void)dev; (void)w; (void)h; (void)sc_images; (void)sc_views; (void)count;
}

static inline void *mb_lsfg_begin_frame(DkQueue q, DkSwapchain sc, uint32_t interval) {
  (void)q; (void)sc; (void)interval;
  return NULL;
}

static inline void mb_lsfg_submit_and_present(DkQueue q, DkFence *fence) {
  (void)q; (void)fence;
}

static inline void mb_lsfg_shutdown(void) {}

#endif /* HF_COMPAT_MB_LSFG_H */
