#ifndef HF_CONFIG_H
#define HF_CONFIG_H

typedef enum {
  HF_OC_STOCK = 0,
  HF_OC_SAFE  = 1,
  HF_OC_HIGH  = 2,
} HfOcMode;

typedef struct {
  int debug;
  int force_debug_logs;
  int log_gl;
  int log_jni;
  int dump_shaders;
  int perf_hud;
  int perf_csv;
  int res_handheld_w;
  int res_handheld_h;
  int res_docked_w;
  int res_docked_h;
  int fps_cap;
  int safe_clocks;
  int oc_mode;
  int splash_seconds;
  int splash_skip;
  int enable_audio;
  int enable_video;
  char language[16];
} HfConfig;

extern HfConfig g_hf_cfg;

void hf_config_load(void);
void hf_config_save_default_if_missing(void);
void hf_config_set_language(const char *lang);
void hf_config_sync_ue4_locale(void);

#endif /* HF_CONFIG_H */
