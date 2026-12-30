#include "hf_config.h"
#include "hf_root.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

HfConfig g_hf_cfg = {
    .debug            = 0,
    .force_debug_logs = 0,
    .log_gl           = 0,
    .log_jni          = 0,
    .dump_shaders     = 0,
    .perf_hud         = 0,
    .perf_csv         = 0,
    .res_handheld_w = 960,
    .res_handheld_h = 540,
    .res_docked_w   = 1280,
    .res_docked_h   = 720,
    .fps_cap        = 30,
    .safe_clocks    = 1,
    .oc_mode        = HF_OC_SAFE,
    .splash_seconds = 4,
    .splash_skip    = 0,
    .enable_audio   = 1,
    .enable_video   = 0,
    .language       = "",
};

static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  size_t len = strlen(s);
  while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
  return s;
}

static void parse_language_value(const char *val, char *out, size_t cap) {
  if (!out || cap == 0) return;
  out[0] = '\0';
  if (!val) return;
  char tmp[32];
  size_t i = 0;
  while (*val && isspace((unsigned char)*val)) val++;
  while (*val && !isspace((unsigned char)*val) && i + 1 < sizeof(tmp)) {
    tmp[i++] = (char)tolower((unsigned char)*val++);
  }
  tmp[i] = '\0';
  if (strcmp(tmp, "vi") == 0 || strcmp(tmp, "vn") == 0 || strcmp(tmp, "vietnamese") == 0) {
    snprintf(out, cap, "vi");
  } else if (strcmp(tmp, "en") == 0 || strcmp(tmp, "eng") == 0 || strcmp(tmp, "english") == 0) {
    snprintf(out, cap, "en");
  }
}

static void parse_res(const char *val, int *w_out, int *h_out) {
  int w = 0, h = 0;
  if (sscanf(val, "%dx%d", &w, &h) == 2 && w >= 320 && w <= 1920 && h >= 180 && h <= 1080) {
    *w_out = w;
    *h_out = h;
  }
}

void hf_config_save_default_if_missing(void) {
  char path[640];
  if (hf_root_path(path, sizeof(path), "config.txt") != 0)
    return;
  FILE *fp = fopen(path, "rb");
  if (fp) {
    fclose(fp);
    return;
  }
  fp = fopen(path, "wb");
  if (!fp)
    return;
  fprintf(fp,
      "# Hyper Front Offline - Nintendo Switch (deko3d) Config\n"
      "# Author: Banh Mi | Version: 1.0\n"
      "# Logs are written to: sdmc:/switch/Hyper-Front-nx/logs/\n\n"
      "debug=0\n"
      "force_debug_logs=0\n"
      "log_gl=0\n"
      "log_jni=0\n"
      "dump_shaders=0\n"
      "perf_hud=0\n"
      "perf_csv=0\n\n"
      "res_handheld=960x540\n"
      "res_docked=1280x720\n"
      "fps_cap=30\n\n"
      "# 0=stock, 1=safe (CPU 1224 / HH GPU 460.8 / RAM stock), 2=high\n"
      "safe_clocks=1\n"
      "oc_mode=1\n\n"
      "# Startup splash screen (startup.png) duration in seconds\n"
      "splash_seconds=4\n"
      "splash_skip=0\n\n"
      "enable_audio=1\n"
      "enable_video=0\n\n"
      "# Language: vi (Tieng Viet), en (English), leave empty to prompt on startup\n"
      "language=\n");
  fclose(fp);
}

void hf_config_load(void) {
  hf_config_save_default_if_missing();

  char path[640];
  if (hf_root_path(path, sizeof(path), "config.txt") != 0)
    return;
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return;

  char line[256];
  while (fgets(line, sizeof(line), fp)) {
    char *s = trim(line);
    if (!*s || *s == '#' || *s == ';')
      continue;
    char *eq = strchr(s, '=');
    if (!eq)
      continue;
    *eq = '\0';
    char *k = trim(s);
    char *v = trim(eq + 1);

    if (strcmp(k, "debug") == 0) g_hf_cfg.debug = atoi(v) != 0;
    else if (strcmp(k, "force_debug_logs") == 0) g_hf_cfg.force_debug_logs = atoi(v) != 0;
    else if (strcmp(k, "log_gl") == 0) g_hf_cfg.log_gl = atoi(v) != 0;
    else if (strcmp(k, "log_jni") == 0) g_hf_cfg.log_jni = atoi(v) != 0;
    else if (strcmp(k, "dump_shaders") == 0) g_hf_cfg.dump_shaders = atoi(v) != 0;
    else if (strcmp(k, "perf_hud") == 0) g_hf_cfg.perf_hud = atoi(v) != 0;
    else if (strcmp(k, "perf_csv") == 0) g_hf_cfg.perf_csv = atoi(v) != 0;
    else if (strcmp(k, "res_handheld") == 0) parse_res(v, &g_hf_cfg.res_handheld_w, &g_hf_cfg.res_handheld_h);
    else if (strcmp(k, "res_docked") == 0) parse_res(v, &g_hf_cfg.res_docked_w, &g_hf_cfg.res_docked_h);
    else if (strcmp(k, "fps_cap") == 0) g_hf_cfg.fps_cap = atoi(v);
    else if (strcmp(k, "safe_clocks") == 0) g_hf_cfg.safe_clocks = atoi(v) != 0;
    else if (strcmp(k, "oc_mode") == 0) g_hf_cfg.oc_mode = atoi(v);
    else if (strcmp(k, "splash_seconds") == 0) {
      int sec = atoi(v);
      if (sec < 0) sec = 0;
      if (sec > 15) sec = 15;
      g_hf_cfg.splash_seconds = sec;
    } else if (strcmp(k, "splash_skip") == 0) g_hf_cfg.splash_skip = atoi(v) != 0;
    else if (strcmp(k, "enable_audio") == 0) g_hf_cfg.enable_audio = atoi(v) != 0;
    else if (strcmp(k, "enable_video") == 0) g_hf_cfg.enable_video = atoi(v) != 0;
    else if (strcmp(k, "language") == 0) parse_language_value(v, g_hf_cfg.language, sizeof(g_hf_cfg.language));
  }

  fclose(fp);
  if (!g_hf_cfg.force_debug_logs) {
    g_hf_cfg.debug = 0;
    g_hf_cfg.perf_csv = 0;
    g_hf_cfg.log_gl = 0;
    g_hf_cfg.log_jni = 0;
    g_hf_cfg.dump_shaders = 0;
  }
  if (!g_hf_cfg.safe_clocks)
    g_hf_cfg.oc_mode = HF_OC_STOCK;
}

static void mkdir_if_missing_cfg(const char *rel) {
  char path[640];
  if (hf_root_path(path, sizeof(path), rel) != 0)
    return;
  struct stat st;
  if (stat(path, &st) == 0)
    return;
  mkdir(path, 0777);
}

void hf_config_sync_ue4_locale(void) {
  if (g_hf_cfg.language[0] == '\0')
    return;

  static const char *const kDirs[] = {
      "files",
      "files/UE4Game",
      "files/UE4Game/MF",
      "files/UE4Game/MF/MF",
      "files/UE4Game/MF/MF/Documents",
      "files/UE4Game/MF/MF/Documents/MF",
      "files/UE4Game/MF/MF/Documents/MF/Saved",
      "files/UE4Game/MF/MF/Documents/MF/Saved/Config",
      "files/UE4Game/MF/MF/Documents/MF/Saved/Config/Android",
  };
  for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); i++)
    mkdir_if_missing_cfg(kDirs[i]);

  char ini_path[640];
  if (hf_root_path(ini_path, sizeof(ini_path),
                   "files/UE4Game/MF/MF/Documents/MF/Saved/Config/Android/UserLocalization.ini") != 0)
    return;

  const char *culture = (strcmp(g_hf_cfg.language, "en") == 0) ? "en" : "zh-Hans";
  FILE *fp = fopen(ini_path, "wb");
  if (!fp)
    return;
  fprintf(fp, "[Internationalization]\nculture=%s\n", culture);
  fflush(fp);
  fclose(fp);
}

void hf_config_set_language(const char *lang) {
  char norm[16];
  parse_language_value(lang, norm, sizeof(norm));
  if (norm[0] == '\0')
    snprintf(norm, sizeof(norm), "vi");
  snprintf(g_hf_cfg.language, sizeof(g_hf_cfg.language), "%s", norm);

  hf_config_save_default_if_missing();

  char path[640];
  if (hf_root_path(path, sizeof(path), "config.txt") != 0)
    return;

  char *orig = NULL;
  size_t orig_len = 0;
  FILE *fp = fopen(path, "rb");
  if (fp) {
    if (fseek(fp, 0, SEEK_END) == 0) {
      long sz = ftell(fp);
      if (sz > 0 && sz <= 65536 && fseek(fp, 0, SEEK_SET) == 0) {
        orig = (char *)malloc((size_t)sz + 1u);
        if (orig) {
          orig_len = fread(orig, 1, (size_t)sz, fp);
          orig[orig_len] = '\0';
        }
      }
    }
    fclose(fp);
  }

  fp = fopen(path, "wb");
  if (!fp) {
    free(orig);
    return;
  }

  int replaced = 0;
  int ended_with_nl = 1;
  if (orig && orig_len > 0) {
    const char *p = orig;
    while (*p) {
      const char *nl = strchr(p, '\n');
      size_t line_len = nl ? (size_t)(nl - p + 1) : strlen(p);
      size_t copy_len = nl ? (size_t)(nl - p) : strlen(p);
      if (copy_len > 0 && p[copy_len - 1] == '\r')
        copy_len--;

      char check[256];
      int is_lang_line = 0;
      if (copy_len < sizeof(check)) {
        memcpy(check, p, copy_len);
        check[copy_len] = '\0';
        char *s = trim(check);
        if (*s && *s != '#' && *s != ';') {
          char *eq = strchr(s, '=');
          if (eq) {
            *eq = '\0';
            if (strcmp(trim(s), "language") == 0)
              is_lang_line = 1;
          }
        }
      }

      if (is_lang_line) {
        fprintf(fp, "language=%s\n", norm);
        replaced = 1;
        ended_with_nl = 1;
      } else {
        fwrite(p, 1, line_len, fp);
        ended_with_nl = (line_len > 0 && p[line_len - 1] == '\n');
      }
      p += line_len;
    }
  }
  free(orig);

  if (!replaced) {
    if (!ended_with_nl)
      fputc('\n', fp);
    fprintf(fp, "\n# Language: vi (Tieng Viet), en (English), leave empty to prompt on startup\n");
    fprintf(fp, "language=%s\n", norm);
  }
  fflush(fp);
  fclose(fp);

  hf_config_sync_ue4_locale();
}
