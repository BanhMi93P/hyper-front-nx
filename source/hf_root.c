#include "hf_root.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static char g_hf_root[512] = HF_ROOT_DEFAULT;

static void mkdir_if_missing(const char *path) {
  struct stat st;
  if (stat(path, &st) == 0)
    return;
  mkdir(path, 0777);
}

void hf_root_init(int argc, char **argv) {
  if (argc > 0 && argv && argv[0] && argv[0][0]) {
    const char *slash = strrchr(argv[0], '/');
    if (slash && slash > argv[0]) {
      size_t n = (size_t)(slash - argv[0]);
      if (n < sizeof(g_hf_root) - 1) {
        memcpy(g_hf_root, argv[0], n);
        g_hf_root[n] = '\0';
      }
    }
  }

  /* Normalize missing sdmc: prefix on bare /switch/... paths */
  if (g_hf_root[0] == '/') {
    char tmp[512];
    int n = snprintf(tmp, sizeof(tmp), "sdmc:%s", g_hf_root);
    if (n > 0 && (size_t)n < sizeof(g_hf_root))
      memcpy(g_hf_root, tmp, (size_t)n + 1);
  }

  /* Ensure core directories exist */
  mkdir_if_missing("sdmc:/switch");
  mkdir_if_missing(g_hf_root);

  static const char *const kSubdirs[] = {
      "logs",
      "logs/dumped_shaders",
      "shader_cache",
      "files",
      "files/InstalledContent",
      "cache",
      "obb",
  };
  char sub[640];
  for (size_t i = 0; i < sizeof(kSubdirs) / sizeof(kSubdirs[0]); i++) {
    if (hf_root_path(sub, sizeof(sub), kSubdirs[i]) == 0)
      mkdir_if_missing(sub);
  }
}

const char *hf_root_dir(void) {
  return g_hf_root;
}

int hf_root_path(char *out, size_t cap, const char *rel) {
  if (!out || cap == 0 || !rel)
    return -1;
  while (*rel == '/')
    rel++;
  int n = snprintf(out, cap, "%s/%s", g_hf_root, rel);
  if (n < 0 || (size_t)n >= cap) {
    out[cap - 1] = '\0';
    return -1;
  }
  return 0;
}
