/* nx_clocks.c -- Safe clkrst clock manager (CPU 1224 MHz / HH GPU 460.8 MHz / Stock RAM).
 * Adapted from BanhMi93P/megabonk-nx/source/nx_clocks.c. */
#include "nx_clocks.h"
#include "hf_config.h"
#include "hf_log.h"

#include <switch.h>

#define NX_SAFE_CPU_HZ 1224000000u
#define NX_SAFE_GPU_HZ  460800000u
#define NX_BOOT_CPU_HZ 1785000000u
#define NX_HIGH_CPU_HZ 1581000000u
#define NX_HIGH_GPU_HZ  768000000u

static int           g_clocks_ready = 0;
static int           g_game_active  = 0;
static int           g_boot_boost   = 0;
static int           g_logged_apply = 0;
static ClkrstSession g_cpu_sess;
static ClkrstSession g_gpu_sess;
static int           g_has_cpu      = 0;
static int           g_has_gpu      = 0;
static u32           g_orig_cpu_hz  = 0;
static u32           g_orig_gpu_hz  = 0;

void nx_clocks_get_live(unsigned *cpu_mhz, unsigned *gpu_mhz, unsigned *emc_mhz) {
  if (cpu_mhz) *cpu_mhz = 0;
  if (gpu_mhz) *gpu_mhz = 0;
  if (emc_mhz) *emc_mhz = 0;
  if (!hosversionAtLeast(8, 0, 0))
    return;

  u32 cpu_hz = 0, gpu_hz = 0, emc_hz = 0;
  int opened_tmp = 0;
  ClkrstSession tmp = {0};

  if (!g_clocks_ready) {
    if (R_FAILED(clkrstInitialize())) return;
    opened_tmp = 1;
    if (R_SUCCEEDED(clkrstOpenSession(&tmp, PcvModuleId_CpuBus, 3))) {
      clkrstGetClockRate(&tmp, &cpu_hz);
      clkrstCloseSession(&tmp);
    }
    if (R_SUCCEEDED(clkrstOpenSession(&tmp, PcvModuleId_GPU, 3))) {
      clkrstGetClockRate(&tmp, &gpu_hz);
      clkrstCloseSession(&tmp);
    }
  } else {
    if (g_has_cpu) clkrstGetClockRate(&g_cpu_sess, &cpu_hz);
    if (g_has_gpu) clkrstGetClockRate(&g_gpu_sess, &gpu_hz);
  }

  if (R_SUCCEEDED(clkrstOpenSession(&tmp, PcvModuleId_EMC, 3))) {
    clkrstGetClockRate(&tmp, &emc_hz);
    clkrstCloseSession(&tmp);
  }

  if (opened_tmp) clkrstExit();

  if (cpu_mhz) *cpu_mhz = (unsigned)(cpu_hz / 1000000u);
  if (gpu_mhz) *gpu_mhz = (unsigned)(gpu_hz / 1000000u);
  if (emc_mhz) *emc_mhz = (unsigned)(emc_hz / 1000000u);
}

void nx_clocks_log_live(void) {
  unsigned c = 0, g = 0, e = 0;
  nx_clocks_get_live(&c, &g, &e);
  hf_log_printf("[clocks] live hw: CPU=%u MHz GPU=%u MHz EMC=%u MHz (oc_mode=%d)\n",
                c, g, e, g_hf_cfg.oc_mode);
}

void nx_clocks_init(void) {
  if (g_clocks_ready) return;
  if (g_hf_cfg.oc_mode == HF_OC_STOCK) {
    hf_log_printf("[clocks] oc_mode=stock\n");
    nx_clocks_log_live();
    return;
  }
  if (!hosversionAtLeast(8, 0, 0)) {
    hf_log_printf("[clocks] clkrst requires HOS 8.0.0+\n");
    return;
  }
  Result rc = clkrstInitialize();
  if (R_FAILED(rc)) {
    hf_log_printf("[clocks] WARN: clkrstInitialize failed (0x%x)\n", rc);
    return;
  }
  if (R_SUCCEEDED(clkrstOpenSession(&g_cpu_sess, PcvModuleId_CpuBus, 3))) {
    g_has_cpu = 1;
    if (R_FAILED(clkrstGetClockRate(&g_cpu_sess, &g_orig_cpu_hz)))
      g_orig_cpu_hz = 1020000000u;
  }
  if (R_SUCCEEDED(clkrstOpenSession(&g_gpu_sess, PcvModuleId_GPU, 3))) {
    g_has_gpu = 1;
    if (R_FAILED(clkrstGetClockRate(&g_gpu_sess, &g_orig_gpu_hz)))
      g_orig_gpu_hz = 384000000u;
  }
  g_clocks_ready = 1;
  hf_log_printf("[clocks] init ok (orig CPU=%u MHz GPU=%u MHz, oc_mode=%d, RAM stock)\n",
                (unsigned)(g_orig_cpu_hz / 1000000u),
                (unsigned)(g_orig_gpu_hz / 1000000u),
                g_hf_cfg.oc_mode);
}

void nx_clocks_set_game_active(int active) {
  g_game_active = active ? 1 : 0;
}

void nx_clocks_set_boot_boost(int enable) {
  int v = enable ? 1 : 0;
  if (g_boot_boost == v) return;
  g_boot_boost = v;
  nx_clocks_apply_game();
}

void nx_clocks_apply_game(void) {
  if (!g_clocks_ready || !g_game_active || g_hf_cfg.oc_mode == HF_OC_STOCK)
    return;

  u32 target_cpu = g_boot_boost
      ? NX_BOOT_CPU_HZ
      : ((g_hf_cfg.oc_mode == HF_OC_HIGH) ? NX_HIGH_CPU_HZ : NX_SAFE_CPU_HZ);
  u32 target_gpu = (g_hf_cfg.oc_mode == HF_OC_HIGH) ? NX_HIGH_GPU_HZ : NX_SAFE_GPU_HZ;

  Result rc_cpu = 0, rc_gpu = 0;
  if (g_has_cpu) rc_cpu = clkrstSetClockRate(&g_cpu_sess, target_cpu);
  if (g_has_gpu) {
    u32 cur_gpu = 0;
    clkrstGetClockRate(&g_gpu_sess, &cur_gpu);
    if (appletGetOperationMode() == AppletOperationMode_Handheld || cur_gpu < target_gpu)
      rc_gpu = clkrstSetClockRate(&g_gpu_sess, target_gpu);
  }
  if (R_FAILED(rc_cpu) || R_FAILED(rc_gpu)) {
    static int s_err_logged = 0;
    if (!s_err_logged) {
      s_err_logged = 1;
      hf_log_printf("[clocks/WARN] clkrstSetClockRate failed cpu=0x%x gpu=0x%x\n", rc_cpu, rc_gpu);
    }
    if (R_FAILED(rc_cpu) && g_has_cpu) {
      clkrstCloseSession(&g_cpu_sess);
      g_has_cpu = R_SUCCEEDED(clkrstOpenSession(&g_cpu_sess, PcvModuleId_CpuBus, 3)) ? 1 : 0;
    }
    if (R_FAILED(rc_gpu) && g_has_gpu) {
      clkrstCloseSession(&g_gpu_sess);
      g_has_gpu = R_SUCCEEDED(clkrstOpenSession(&g_gpu_sess, PcvModuleId_GPU, 3)) ? 1 : 0;
    }
  }
  if (!g_logged_apply) {
    g_logged_apply = 1;
    nx_clocks_log_live();
  }
}

void nx_clocks_maintain(unsigned live_cpu_mhz, unsigned live_gpu_mhz) {
  if (!g_clocks_ready || !g_game_active || g_hf_cfg.oc_mode == HF_OC_STOCK)
    return;
  unsigned target_cpu_mhz = (g_boot_boost
      ? NX_BOOT_CPU_HZ
      : ((g_hf_cfg.oc_mode == HF_OC_HIGH) ? NX_HIGH_CPU_HZ : NX_SAFE_CPU_HZ)) / 1000000u;
  unsigned target_gpu_mhz = ((g_hf_cfg.oc_mode == HF_OC_HIGH) ? NX_HIGH_GPU_HZ : NX_SAFE_GPU_HZ) / 1000000u;
  int need_cpu = (live_cpu_mhz + 50u < target_cpu_mhz);
  int need_gpu = (appletGetOperationMode() == AppletOperationMode_Handheld &&
                  live_gpu_mhz + 30u < target_gpu_mhz);
  if (need_cpu || need_gpu) {
    static int s_rev_logged = 0;
    if (!s_rev_logged) {
      s_rev_logged = 1;
      hf_log_printf("[clocks/WARN] HOS/sys-clk reverted clocks (live=%u/%u -> reapplying %u/%u)\n",
                    live_cpu_mhz, live_gpu_mhz, target_cpu_mhz, target_gpu_mhz);
    }
    nx_clocks_apply_game();
  }
}

void nx_clocks_shutdown(void) {
  if (!g_clocks_ready) return;
  g_game_active = 0;
  if (g_has_cpu) {
    if (g_orig_cpu_hz) clkrstSetClockRate(&g_cpu_sess, g_orig_cpu_hz);
    clkrstCloseSession(&g_cpu_sess);
    g_has_cpu = 0;
  }
  if (g_has_gpu) {
    if (g_orig_gpu_hz) clkrstSetClockRate(&g_gpu_sess, g_orig_gpu_hz);
    clkrstCloseSession(&g_gpu_sess);
    g_has_gpu = 0;
  }
  clkrstExit();
  g_clocks_ready = 0;
  hf_log_printf("[clocks] restored stock clocks\n");
}
