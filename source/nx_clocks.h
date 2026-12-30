#ifndef NX_CLOCKS_H
#define NX_CLOCKS_H

void nx_clocks_init(void);
void nx_clocks_set_game_active(int active);
void nx_clocks_set_boot_boost(int enable);
void nx_clocks_apply_game(void);
void nx_clocks_maintain(unsigned live_cpu_mhz, unsigned live_gpu_mhz);
void nx_clocks_shutdown(void);
void nx_clocks_get_live(unsigned *cpu_mhz, unsigned *gpu_mhz, unsigned *emc_mhz);
void nx_clocks_log_live(void);

#endif /* NX_CLOCKS_H */
