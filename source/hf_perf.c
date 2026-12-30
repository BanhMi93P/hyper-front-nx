#include "hf_perf.h"
#include "hf_config.h"
#include "hf_log.h"
#include "hf_root.h"
#include "libc_shim.h"
#include "nx_clocks.h"
#include "ue4_jni.h"

#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

static FILE       *g_csv = NULL;
static u64         g_frame_start_tick = 0;
static u64         g_win_start_tick   = 0;
static u64         g_prev_idle_tick[4];
static u64         g_prev_idle_wall[4];
static int         g_have_idle_tick[4];
static uint64_t    g_win_gpu_ns       = 0;
static int         g_boot_boost_done  = 0;
static uint32_t    g_win_frames       = 0;
static uint64_t    g_frame_idx        = 0;
static HfPerfStats g_stats;

void hf_perf_record_gpu_ns(uint64_t ns) {
  g_win_gpu_ns += ns;
}

static void sample_mem(uint64_t *used_mb, uint64_t *total_mb) {
  u64 total = 0;
  struct mallinfo mi = mallinfo();
  uint64_t live = (uint64_t)(uint32_t)mi.uordblks;
  if (R_SUCCEEDED(svcGetInfo(&total, InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0))) {
    *total_mb = total / (1024u * 1024u);
  } else {
    *total_mb = 0;
  }
  *used_mb = live / (1024u * 1024u);
}

void hf_perf_init(void) {
  memset(&g_stats, 0, sizeof(g_stats));
  g_win_start_tick = armGetSystemTick();
  g_frame_idx = 0;
  g_win_frames = 0;

  if (g_hf_cfg.perf_csv) {
    char path[640];
    if (hf_root_path(path, sizeof(path), "logs/perf.csv") == 0) {
      g_csv = fopen(path, "wb");
      if (g_csv) {
        fprintf(g_csv, "frame,fps,frame_ms,draws,sh_hit,sh_miss,ram_used_mb,ram_total_mb,vram_used_mb,vram_total_mb,cpu_mhz,gpu_mhz,emc_mhz\n");
        fflush(g_csv);
      }
    }
  }
}

void hf_perf_shutdown(void) {
  if (g_csv) {
    fflush(g_csv);
    fclose(g_csv);
    g_csv = NULL;
  }
}

void hf_perf_begin_frame(void) {
  g_frame_start_tick = armGetSystemTick();
}

void hf_perf_end_frame(uint32_t draws, uint32_t sh_hits, uint32_t sh_misses,
                       uint32_t vram_used_mb, uint32_t vram_total_mb) {
  u64 now = armGetSystemTick();
  double frame_ms = g_frame_start_tick
      ? (double)armTicksToNs(now - g_frame_start_tick) / 1000000.0
      : 0.0;

  g_stats.frame_ms = frame_ms;
  g_stats.draw_calls = draws;
  g_stats.shader_hits = sh_hits;
  g_stats.shader_misses = sh_misses;
  g_stats.vram_used_mb = vram_used_mb;
  g_stats.vram_total_mb = vram_total_mb;
  g_frame_idx++;
  g_win_frames++;

  double win_ns = (double)armTicksToNs(now - g_win_start_tick);
  if (win_ns >= 1000000000.0) {
    uint32_t wframes = g_win_frames;
    double win_s = win_ns / 1000000000.0;
    g_stats.fps = (double)wframes / win_s;
    g_win_frames = 0;
    g_win_start_tick = now;

    u32 core = svcGetCurrentProcessorNumber() & 3u;
    u64 idle = 0;
    if (R_SUCCEEDED(svcGetInfo(&idle, InfoType_IdleTickCount, INVALID_HANDLE, (u64)-1))) {
      if (g_have_idle_tick[core] && now > g_prev_idle_wall[core] && idle >= g_prev_idle_tick[core]) {
        u64 dt_core = now - g_prev_idle_wall[core];
        double pct = 100.0 * (1.0 - (double)(idle - g_prev_idle_tick[core]) / (double)dt_core);
        if (pct < 0.0) pct = 0.0;
        if (pct > 100.0) pct = 100.0;
        g_stats.cpu_pct = pct;
      }
      g_prev_idle_tick[core] = idle;
      g_prev_idle_wall[core] = now;
      g_have_idle_tick[core] = 1;
    }

    double gpct = 100.0 * ((double)g_win_gpu_ns / win_ns);
    if (gpct < 0.0) gpct = 0.0;
    if (gpct > 100.0) gpct = 100.0;
    g_stats.gpu_pct = gpct;
    g_stats.gpu_ms = (wframes > 0) ? ((double)g_win_gpu_ns / 1000000.0 / (double)wframes) : 0.0;
    g_win_gpu_ns = 0;

    sample_mem(&g_stats.heap_used_mb, &g_stats.heap_total_mb);
    if (g_stats.heap_used_mb >= 2550u) {
      hf_ue4_notify_low_memory();
    }
    nx_clocks_get_live(&g_stats.cpu_mhz, &g_stats.gpu_mhz, &g_stats.emc_mhz);
    if (!g_boot_boost_done && g_frame_idx >= 540) {
      g_boot_boost_done = 1;
      nx_clocks_set_boot_boost(0);
    } else {
      nx_clocks_maintain(g_stats.cpu_mhz, g_stats.gpu_mhz);
    }

    if (g_csv) {
      fprintf(g_csv, "%llu,%.2f,%.2f,%u,%u,%u,%llu,%llu,%u,%u,%u,%u,%u\n",
              (unsigned long long)g_frame_idx,
              g_stats.fps, g_stats.frame_ms,
              g_stats.draw_calls, g_stats.shader_hits, g_stats.shader_misses,
              (unsigned long long)g_stats.heap_used_mb,
              (unsigned long long)g_stats.heap_total_mb,
              g_stats.vram_used_mb, g_stats.vram_total_mb,
              g_stats.cpu_mhz, g_stats.gpu_mhz, g_stats.emc_mhz);
      fflush(g_csv);
    }

    uint64_t mm_anon = 0, mm_file = 0, mv_mb = 0;
    hf_mmap_get_stats(&mm_anon, &mm_file, &mv_mb);
    hf_log_printf("[perf] fps=%.1f (%.1f ms) draws=%u sh=%u/%u RAM=%llu/%lluMB VRAM=%u/%uMB mm=%llu/%lluM mv=%lluM clk=%u/%u/%uMHz\n",
                  g_stats.fps, g_stats.frame_ms,
                  g_stats.draw_calls, g_stats.shader_hits, g_stats.shader_misses,
                  (unsigned long long)g_stats.heap_used_mb,
                  (unsigned long long)g_stats.heap_total_mb,
                  g_stats.vram_used_mb, g_stats.vram_total_mb,
                  (unsigned long long)mm_anon,
                  (unsigned long long)mm_file,
                  (unsigned long long)mv_mb,
                  g_stats.cpu_mhz, g_stats.gpu_mhz, g_stats.emc_mhz);
  }
}

const HfPerfStats *hf_perf_latest(void) {
  return &g_stats;
}
