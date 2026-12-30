#ifndef HF_PERF_H
#define HF_PERF_H

#include <stdint.h>

typedef struct {
  double   fps;
  double   frame_ms;
  double   gpu_ms;
  double   cpu_pct;
  double   gpu_pct;
  uint32_t draw_calls;
  uint32_t shader_hits;
  uint32_t shader_misses;
  uint64_t heap_used_mb;
  uint64_t heap_total_mb;
  uint32_t vram_used_mb;
  uint32_t vram_total_mb;
  unsigned cpu_mhz;
  unsigned gpu_mhz;
  unsigned emc_mhz;
} HfPerfStats;

void hf_perf_init(void);
void hf_perf_shutdown(void);
void hf_perf_begin_frame(void);
void hf_perf_record_gpu_ns(uint64_t ns);
void hf_perf_end_frame(uint32_t draws, uint32_t sh_hits, uint32_t sh_misses,
                       uint32_t vram_used_mb, uint32_t vram_total_mb);
const HfPerfStats *hf_perf_latest(void);

#endif /* HF_PERF_H */
