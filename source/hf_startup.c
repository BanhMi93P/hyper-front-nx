/* hf_startup.c -- 4-second startup.png splash screen with libpng + zlib fallback.
 * Blit & fade approach adapted from BanhMi93P/wod-nx/source/wod_startup.c. */
#include "hf_startup.h"
#include "hf_log.h"
#include "hf_root.h"
#include "hf_startup_blob.h"

#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <zlib.h>

static void blit_rgb565_scaled(uint8_t *dst, u32 stride, const uint8_t *src, u32 scale) {
  const u32 w = HF_STARTUP_W;
  const u32 h = HF_STARTUP_H;
  const size_t row_bytes = (size_t)w * 2u;

  if (scale == 0u) {
    if (stride == row_bytes) {
      memset(dst, 0, row_bytes * (size_t)h);
    } else {
      for (u32 y = 0; y < h; y++)
        memset(dst + (size_t)y * stride, 0, row_bytes);
    }
    return;
  }

  if (scale >= 256u) {
    if (stride == row_bytes) {
      memcpy(dst, src, row_bytes * (size_t)h);
    } else {
      for (u32 y = 0; y < h; y++)
        memcpy(dst + (size_t)y * stride, src + (size_t)y * row_bytes, row_bytes);
    }
    return;
  }

  for (u32 y = 0; y < h; y++) {
    const uint16_t *srow = (const uint16_t *)(src + (size_t)y * row_bytes);
    uint16_t *drow = (uint16_t *)(dst + (size_t)y * stride);
    for (u32 x = 0; x < w; x++) {
      uint16_t px = srow[x];
      u32 r = (((u32)(px >> 11) & 0x1Fu) * scale) >> 8;
      u32 g = (((u32)(px >> 5)  & 0x3Fu) * scale) >> 8;
      u32 b = (((u32)px         & 0x1Fu) * scale) >> 8;
      drow[x] = (uint16_t)((r << 11) | (g << 5) | b);
    }
  }
}

static int load_sd_startup_png_rgb565(uint8_t *out_rgb565) {
  char path[640];
  if (hf_root_path(path, sizeof(path), "startup.png") != 0)
    return 0;

  FILE *fp = fopen(path, "rb");
  if (!fp)
    return 0;

  uint8_t sig[8];
  if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
    fclose(fp);
    hf_log_printf("[splash] WARN: %s is not a valid PNG, using embedded fallback\n", path);
    return 0;
  }

  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  if (!png) { fclose(fp); return 0; }
  png_infop info = png_create_info_struct(png);
  if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(fp); return 0; }
  if (setjmp(png_jmpbuf(png))) {
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return 0;
  }

  png_init_io(png, fp);
  png_set_sig_bytes(png, 8);
  png_read_info(png, info);

  png_uint_32 pw = png_get_image_width(png, info);
  png_uint_32 ph = png_get_image_height(png, info);
  png_byte color_type = png_get_color_type(png, info);
  png_byte bit_depth  = png_get_bit_depth(png, info);

  if (bit_depth == 16) png_set_strip_16(png);
  if (color_type == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
  if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
  if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
      color_type == PNG_COLOR_TYPE_PALETTE) {
    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
  }
  if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  png_read_update_info(png, info);

  size_t rowbytes = png_get_rowbytes(png, info);
  uint8_t *rgba = (uint8_t *)malloc(rowbytes * (size_t)ph);
  png_bytep *rows = (png_bytep *)malloc(sizeof(png_bytep) * (size_t)ph);
  if (!rgba || !rows) {
    free(rgba);
    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return 0;
  }
  for (png_uint_32 y = 0; y < ph; y++)
    rows[y] = rgba + (size_t)y * rowbytes;

  png_read_image(png, rows);
  png_destroy_read_struct(&png, &info, NULL);
  fclose(fp);
  free(rows);

  /* Nearest/area-friendly cover-fit into 1280x720 RGB565 */
  float sx = (float)pw / (float)HF_STARTUP_W;
  float sy = (float)ph / (float)HF_STARTUP_H;
  float scale = sx < sy ? sx : sy;
  float crop_w = (float)HF_STARTUP_W * scale;
  float crop_h = (float)HF_STARTUP_H * scale;
  float ox = ((float)pw - crop_w) * 0.5f;
  float oy = ((float)ph - crop_h) * 0.5f;

  uint16_t *dst = (uint16_t *)out_rgb565;
  for (u32 y = 0; y < HF_STARTUP_H; y++) {
    u32 sy_i = (u32)(oy + ((float)y + 0.5f) * scale);
    if (sy_i >= ph) sy_i = ph - 1;
    const uint8_t *srow = rgba + (size_t)sy_i * rowbytes;
    for (u32 x = 0; x < HF_STARTUP_W; x++) {
      u32 sx_i = (u32)(ox + ((float)x + 0.5f) * scale);
      if (sx_i >= pw) sx_i = pw - 1;
      const uint8_t *p = srow + (size_t)sx_i * 4u;
      uint16_t r5 = (uint16_t)((p[0] >> 3) & 0x1Fu);
      uint16_t g6 = (uint16_t)((p[1] >> 2) & 0x3Fu);
      uint16_t b5 = (uint16_t)((p[2] >> 3) & 0x1Fu);
      dst[(size_t)y * HF_STARTUP_W + x] = (uint16_t)((r5 << 11) | (g6 << 5) | b5);
    }
  }

  free(rgba);
  hf_log_printf("[splash] Loaded external startup.png (%ux%u) from %s\n", (unsigned)pw, (unsigned)ph, path);
  return 1;
}

static int load_embedded_rgb565(uint8_t *out_rgb565) {
  uLongf dst_len = HF_STARTUP_RAW_SIZE;
  int rc = uncompress(out_rgb565, &dst_len, g_hf_startup_z, HF_STARTUP_Z_SIZE);
  if (rc != Z_OK || dst_len != HF_STARTUP_RAW_SIZE) {
    hf_log_printf("[splash] ERR: embedded uncompress failed (rc=%d len=%lu)\n", rc, (unsigned long)dst_len);
    return 0;
  }
  hf_log_printf("[splash] Using embedded startup.png fallback (%ux%u)\n", HF_STARTUP_W, HF_STARTUP_H);
  return 1;
}

void hf_startup_show(int duration_sec, int allow_skip) {
  if (duration_sec <= 0)
    return;

  uint8_t *raw = (uint8_t *)malloc(HF_STARTUP_RAW_SIZE);
  if (!raw) {
    hf_log_printf("[splash] WARN: malloc(%u) failed\n", (unsigned)HF_STARTUP_RAW_SIZE);
    return;
  }

  if (!load_sd_startup_png_rgb565(raw) && !load_embedded_rgb565(raw)) {
    free(raw);
    return;
  }

  NWindow *win = nwindowGetDefault();
  if (!win) {
    hf_log_printf("[splash] WARN: nwindowGetDefault() is NULL\n");
    free(raw);
    return;
  }

  Framebuffer fb;
  Result rc = framebufferCreate(&fb, win, HF_STARTUP_W, HF_STARTUP_H, PIXEL_FORMAT_RGB_565, 2);
  if (R_FAILED(rc)) {
    hf_log_printf("[splash] WARN: framebufferCreate failed (0x%x)\n", rc);
    free(raw);
    return;
  }
  framebufferMakeLinear(&fb);

  PadState pad;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pad);

  const double total_s   = (double)duration_sec;
  const double fade_in_s = total_s >= 1.2 ? 0.40 : total_s * 0.25;
  const double fade_out_s = total_s >= 1.2 ? 0.40 : total_s * 0.25;
  const u64 t0 = armGetSystemTick();

  hf_log_printf("[splash] Showing startup splash for %.1fs (allow_skip=%d)\n", total_s, allow_skip);

  while (appletMainLoop()) {
    double t = (double)armTicksToNs(armGetSystemTick() - t0) / 1000000000.0;
    if (t >= total_s)
      break;

    if (allow_skip) {
      padUpdate(&pad);
      if (padGetButtonsDown(&pad) & (HidNpadButton_A | HidNpadButton_Plus))
        break;
    }

    u32 scale = 256u;
    if (t < fade_in_s) {
      scale = (u32)((t / fade_in_s) * 256.0);
    } else if (t > total_s - fade_out_s) {
      double rem = total_s - t;
      scale = rem > 0.0 ? (u32)((rem / fade_out_s) * 256.0) : 0u;
    }
    if (scale > 256u) scale = 256u;

    u32 stride = 0;
    uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
    if (dst) {
      blit_rgb565_scaled(dst, stride, raw, scale);
      framebufferEnd(&fb);
    }
  }

  /* Clear to black on final frame before handing NWindow to deko3d */
  u32 stride = 0;
  uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
  if (dst) {
    blit_rgb565_scaled(dst, stride, raw, 0u);
    framebufferEnd(&fb);
  }

  framebufferClose(&fb);
  free(raw);
  hf_log_printf("[splash] Splash finished, NWindow handed over to deko3d.\n");
}

/* =========================================================================
 * First-Launch Language Selector (Tieng Viet / English) on RGB565 FB
 * ========================================================================= */
static inline uint16_t rgb565(u32 r, u32 g, u32 b) {
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline uint16_t scale_rgb565(uint16_t px, u32 scale) {
  if (scale >= 256u) return px;
  if (scale == 0u) return 0u;
  u32 r = (((u32)(px >> 11) & 0x1Fu) * scale) >> 8;
  u32 g = (((u32)(px >> 5)  & 0x3Fu) * scale) >> 8;
  u32 b = (((u32)px         & 0x1Fu) * scale) >> 8;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

static void fb_fill_rect(uint16_t *buf, int x0, int y0, int w, int h, uint16_t col) {
  if (x0 < 0) { w += x0; x0 = 0; }
  if (y0 < 0) { h += y0; y0 = 0; }
  if (x0 + w > (int)HF_STARTUP_W) w = (int)HF_STARTUP_W - x0;
  if (y0 + h > (int)HF_STARTUP_H) h = (int)HF_STARTUP_H - y0;
  if (w <= 0 || h <= 0) return;
  for (int y = y0; y < y0 + h; y++) {
    uint16_t *row = buf + (size_t)y * HF_STARTUP_W + x0;
    for (int x = 0; x < w; x++) row[x] = col;
  }
}

static void fb_stroke_rect(uint16_t *buf, int x0, int y0, int w, int h, int t, uint16_t col) {
  fb_fill_rect(buf, x0, y0, w, t, col);
  fb_fill_rect(buf, x0, y0 + h - t, w, t, col);
  fb_fill_rect(buf, x0, y0, t, h, col);
  fb_fill_rect(buf, x0 + w - t, y0, t, h, col);
}

static const uint8_t *ls_glyph_5x7(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  static const uint8_t kSpace[7] = {0,0,0,0,0,0,0};
  static const uint8_t kDot[7]   = {0,0,0,0,0,12,12};
  static const uint8_t kColon[7] = {0,12,12,0,12,12,0};
  static const uint8_t kSlash[7] = {1,2,2,4,8,8,16};
  static const uint8_t kLPar[7]  = {2,4,8,8,8,4,2};
  static const uint8_t kRPar[7]  = {8,4,2,2,2,4,8};
  static const uint8_t kLBrk[7]  = {14,8,8,8,8,8,14};
  static const uint8_t kRBrk[7]  = {14,2,2,2,2,2,14};
  static const uint8_t kDash[7]  = {0,0,0,31,0,0,0};
  static const uint8_t kEq[7]    = {0,0,31,0,31,0,0};
  static const uint8_t kUnder[7] = {0,0,0,0,0,0,31};
  static const uint8_t kPipe[7]  = {4,4,4,4,4,4,4};
  static const uint8_t kDigits[10][7] = {
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},   {14,17,1,6,8,16,31},
    {31,2,4,2,1,17,14},     {2,6,10,18,31,2,2},  {31,16,30,1,1,17,14},
    {6,8,16,30,17,17,14},   {31,1,2,4,8,8,8},    {14,17,17,14,17,17,14},
    {14,17,17,15,1,2,12},
  };
  static const uint8_t kAlpha[26][7] = {
    {14,17,17,31,17,17,17}, /* A */ {30,17,17,30,17,17,30}, /* B */
    {14,17,16,16,16,17,14}, /* C */ {30,17,17,17,17,17,30}, /* D */
    {31,16,16,30,16,16,31}, /* E */ {31,16,16,30,16,16,16}, /* F */
    {14,17,16,23,17,17,15}, /* G */ {17,17,17,31,17,17,17}, /* H */
    {14,4,4,4,4,4,14},      /* I */ {7,2,2,2,2,18,12},      /* J */
    {17,18,20,24,20,18,17}, /* K */ {16,16,16,16,16,16,31}, /* L */
    {17,27,21,21,17,17,17}, /* M */ {17,25,21,19,17,17,17}, /* N */
    {14,17,17,17,17,17,14}, /* O */ {30,17,17,30,16,16,16}, /* P */
    {14,17,17,17,21,18,13}, /* Q */ {30,17,17,30,20,18,17}, /* R */
    {15,16,16,14,1,1,30},   /* S */ {31,4,4,4,4,4,4},       /* T */
    {17,17,17,17,17,17,14}, /* U */ {17,17,17,17,17,10,4},  /* V */
    {17,17,17,21,21,27,17}, /* W */ {17,17,10,4,10,17,17},  /* X */
    {17,17,10,4,4,4,4},     /* Y */ {31,1,2,4,8,16,31},     /* Z */
  };
  if (c >= '0' && c <= '9') return kDigits[c - '0'];
  if (c >= 'A' && c <= 'Z') return kAlpha[c - 'A'];
  switch (c) {
    case '.': return kDot;
    case ':': return kColon;
    case '/': return kSlash;
    case '(': return kLPar;
    case ')': return kRPar;
    case '[': return kLBrk;
    case ']': return kRBrk;
    case '-': return kDash;
    case '=': return kEq;
    case '_': return kUnder;
    case '|': return kPipe;
    default:  return kSpace;
  }
}

/* Accent bit flags for compact Vietnamese uppercase bitmap rendering */
enum {
  ACC_NONE  = 0,
  ACC_ACUTE = 1 << 0,
  ACC_GRAVE = 1 << 1,
  ACC_HOOK  = 1 << 2,
  ACC_TILDE = 1 << 3,
  ACC_DOT   = 1 << 4,
  ACC_CIRC  = 1 << 5,
  ACC_BREVE = 1 << 6,
  ACC_HORN  = 1 << 7,
  ACC_BAR   = 1 << 8,
};

static uint32_t utf8_next(const char **p) {
  const unsigned char *s = (const unsigned char *)*p;
  if (!*s) return 0;
  if (*s < 0x80u) { (*p)++; return *s; }
  if ((*s & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
    uint32_t cp = ((uint32_t)(s[0] & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
    *p += 2;
    return cp;
  }
  if ((*s & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
    uint32_t cp = ((uint32_t)(s[0] & 0x0Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) | (uint32_t)(s[2] & 0x3Fu);
    *p += 3;
    return cp;
  }
  (*p)++;
  return '?';
}

static char decode_vi_glyph(uint32_t cp, int *acc_out) {
  *acc_out = ACC_NONE;
  if (cp < 0x80u) return (char)cp;
  switch (cp) {
    case 0x00C0: case 0x00E0: *acc_out = ACC_GRAVE; return 'A';
    case 0x00C1: case 0x00E1: *acc_out = ACC_ACUTE; return 'A';
    case 0x00C2: case 0x00E2: *acc_out = ACC_CIRC;  return 'A';
    case 0x00C3: case 0x00E3: *acc_out = ACC_TILDE; return 'A';
    case 0x0102: case 0x0103: *acc_out = ACC_BREVE; return 'A';
    case 0x1EA0: case 0x1EA1: *acc_out = ACC_DOT;   return 'A';
    case 0x1EA2: case 0x1EA3: *acc_out = ACC_HOOK;  return 'A';
    case 0x1EA4: case 0x1EA5: *acc_out = ACC_CIRC | ACC_ACUTE; return 'A';
    case 0x1EA6: case 0x1EA7: *acc_out = ACC_CIRC | ACC_GRAVE; return 'A';
    case 0x1EA8: case 0x1EA9: *acc_out = ACC_CIRC | ACC_HOOK;  return 'A';
    case 0x1EAA: case 0x1EAB: *acc_out = ACC_CIRC | ACC_TILDE; return 'A';
    case 0x1EAC: case 0x1EAD: *acc_out = ACC_CIRC | ACC_DOT;   return 'A';
    case 0x1EAE: case 0x1EAF: *acc_out = ACC_BREVE | ACC_ACUTE; return 'A';
    case 0x1EB0: case 0x1EB1: *acc_out = ACC_BREVE | ACC_GRAVE; return 'A';
    case 0x1EB2: case 0x1EB3: *acc_out = ACC_BREVE | ACC_HOOK;  return 'A';
    case 0x1EB4: case 0x1EB5: *acc_out = ACC_BREVE | ACC_TILDE; return 'A';
    case 0x1EB6: case 0x1EB7: *acc_out = ACC_BREVE | ACC_DOT;   return 'A';
    case 0x0110: case 0x0111: *acc_out = ACC_BAR;   return 'D';
    case 0x00C8: case 0x00E8: *acc_out = ACC_GRAVE; return 'E';
    case 0x00C9: case 0x00E9: *acc_out = ACC_ACUTE; return 'E';
    case 0x00CA: case 0x00EA: *acc_out = ACC_CIRC;  return 'E';
    case 0x1EBC: case 0x1EBD: *acc_out = ACC_TILDE; return 'E';
    case 0x1EB8: case 0x1EB9: *acc_out = ACC_DOT;   return 'E';
    case 0x1EBA: case 0x1EBB: *acc_out = ACC_HOOK;  return 'E';
    case 0x1EBE: case 0x1EBF: *acc_out = ACC_CIRC | ACC_ACUTE; return 'E';
    case 0x1EC0: case 0x1EC1: *acc_out = ACC_CIRC | ACC_GRAVE; return 'E';
    case 0x1EC2: case 0x1EC3: *acc_out = ACC_CIRC | ACC_HOOK;  return 'E';
    case 0x1EC4: case 0x1EC5: *acc_out = ACC_CIRC | ACC_TILDE; return 'E';
    case 0x1EC6: case 0x1EC7: *acc_out = ACC_CIRC | ACC_DOT;   return 'E';
    case 0x00CC: case 0x00EC: *acc_out = ACC_GRAVE; return 'I';
    case 0x00CD: case 0x00ED: *acc_out = ACC_ACUTE; return 'I';
    case 0x0128: case 0x0129: *acc_out = ACC_TILDE; return 'I';
    case 0x1EC8: case 0x1EC9: *acc_out = ACC_HOOK;  return 'I';
    case 0x1ECA: case 0x1ECB: *acc_out = ACC_DOT;   return 'I';
    case 0x00D2: case 0x00F2: *acc_out = ACC_GRAVE; return 'O';
    case 0x00D3: case 0x00F3: *acc_out = ACC_ACUTE; return 'O';
    case 0x00D4: case 0x00F4: *acc_out = ACC_CIRC;  return 'O';
    case 0x00D5: case 0x00F5: *acc_out = ACC_TILDE; return 'O';
    case 0x01A0: case 0x01A1: *acc_out = ACC_HORN;  return 'O';
    case 0x1ECC: case 0x1ECD: *acc_out = ACC_DOT;   return 'O';
    case 0x1ECE: case 0x1ECF: *acc_out = ACC_HOOK;  return 'O';
    case 0x1ED0: case 0x1ED1: *acc_out = ACC_CIRC | ACC_ACUTE; return 'O';
    case 0x1ED2: case 0x1ED3: *acc_out = ACC_CIRC | ACC_GRAVE; return 'O';
    case 0x1ED4: case 0x1ED5: *acc_out = ACC_CIRC | ACC_HOOK;  return 'O';
    case 0x1ED6: case 0x1ED7: *acc_out = ACC_CIRC | ACC_TILDE; return 'O';
    case 0x1ED8: case 0x1ED9: *acc_out = ACC_CIRC | ACC_DOT;   return 'O';
    case 0x1EDA: case 0x1EDB: *acc_out = ACC_HORN | ACC_ACUTE; return 'O';
    case 0x1EDC: case 0x1EDD: *acc_out = ACC_HORN | ACC_GRAVE; return 'O';
    case 0x1EDE: case 0x1EDF: *acc_out = ACC_HORN | ACC_HOOK;  return 'O';
    case 0x1EE0: case 0x1EE1: *acc_out = ACC_HORN | ACC_TILDE; return 'O';
    case 0x1EE2: case 0x1EE3: *acc_out = ACC_HORN | ACC_DOT;   return 'O';
    case 0x00D9: case 0x00F9: *acc_out = ACC_GRAVE; return 'U';
    case 0x00DA: case 0x00FA: *acc_out = ACC_ACUTE; return 'U';
    case 0x0168: case 0x0169: *acc_out = ACC_TILDE; return 'U';
    case 0x01AF: case 0x01B0: *acc_out = ACC_HORN;  return 'U';
    case 0x1EE4: case 0x1EE5: *acc_out = ACC_DOT;   return 'U';
    case 0x1EE6: case 0x1EE7: *acc_out = ACC_HOOK;  return 'U';
    case 0x1EE8: case 0x1EE9: *acc_out = ACC_HORN | ACC_ACUTE; return 'U';
    case 0x1EEA: case 0x1EEB: *acc_out = ACC_HORN | ACC_GRAVE; return 'U';
    case 0x1EEC: case 0x1EED: *acc_out = ACC_HORN | ACC_HOOK;  return 'U';
    case 0x1EEE: case 0x1EEF: *acc_out = ACC_HORN | ACC_TILDE; return 'U';
    case 0x1EF0: case 0x1EF1: *acc_out = ACC_HORN | ACC_DOT;   return 'U';
    case 0x1EF2: case 0x1EF3: *acc_out = ACC_GRAVE; return 'Y';
    case 0x00DD: case 0x00FD: *acc_out = ACC_ACUTE; return 'Y';
    case 0x1EF6: case 0x1EF7: *acc_out = ACC_HOOK;  return 'Y';
    case 0x1EF8: case 0x1EF9: *acc_out = ACC_TILDE; return 'Y';
    case 0x1EF4: case 0x1EF5: *acc_out = ACC_DOT;   return 'Y';
    default: return '?';
  }
}

static int ls_utf8_len(const char *s) {
  int n = 0;
  const char *p = s;
  while (utf8_next(&p)) n++;
  return n;
}

static void fb_draw_text_raw(uint16_t *buf, int x0, int y0, int scale,
                             const char *s, uint16_t col) {
  int cx = x0;
  const char *p = s;
  uint32_t cp;
  while ((cp = utf8_next(&p)) != 0) {
    int acc = ACC_NONE;
    char ch = decode_vi_glyph(cp, &acc);
    if (ch != ' ') {
      const uint8_t *rows = ls_glyph_5x7(ch);
      for (int row = 0; row < 7; row++) {
        uint8_t bits = rows[row];
        if (!bits) continue;
        for (int c = 0; c < 5; c++) {
          if (bits & (1u << (4 - c))) {
            fb_fill_rect(buf, cx + c * scale, y0 + row * scale, scale, scale, col);
          }
        }
      }
    }
    if (acc & ACC_BAR) {
      fb_fill_rect(buf, cx - scale, y0 + 3 * scale, 4 * scale, scale, col);
    }
    if (acc & ACC_HORN) {
      fb_fill_rect(buf, cx + 4 * scale, y0 - scale, 2 * scale, scale, col);
      fb_fill_rect(buf, cx + 5 * scale, y0, scale, 2 * scale, col);
    }
    if (acc & ACC_DOT) {
      fb_fill_rect(buf, cx + 2 * scale, y0 + 8 * scale, scale, scale, col);
    }
    int ay = y0 - 2 * scale;
    int has_base_top = (acc & (ACC_CIRC | ACC_BREVE)) != 0;
    if (acc & ACC_CIRC) {
      fb_fill_rect(buf, cx + 2 * scale, ay - scale, scale, scale, col);
      fb_fill_rect(buf, cx + 1 * scale, ay, scale, scale, col);
      fb_fill_rect(buf, cx + 3 * scale, ay, scale, scale, col);
      ay -= 3 * scale;
    } else if (acc & ACC_BREVE) {
      fb_fill_rect(buf, cx + 1 * scale, ay - scale, scale, scale, col);
      fb_fill_rect(buf, cx + 3 * scale, ay - scale, scale, scale, col);
      fb_fill_rect(buf, cx + 2 * scale, ay, scale, scale, col);
      ay -= 3 * scale;
    }
    int tx = has_base_top ? cx + 3 * scale : cx + 2 * scale;
    if (acc & ACC_ACUTE) {
      fb_fill_rect(buf, tx + scale, ay - scale, scale, scale, col);
      fb_fill_rect(buf, tx, ay, scale, scale, col);
    } else if (acc & ACC_GRAVE) {
      int gx = has_base_top ? cx + scale : cx + scale;
      fb_fill_rect(buf, gx, ay - scale, scale, scale, col);
      fb_fill_rect(buf, gx + scale, ay, scale, scale, col);
    } else if (acc & ACC_HOOK) {
      fb_fill_rect(buf, tx, ay - scale, 2 * scale, scale, col);
      fb_fill_rect(buf, tx + scale, ay, scale, scale, col);
    } else if (acc & ACC_TILDE) {
      fb_fill_rect(buf, cx + scale, ay, scale, scale, col);
      fb_fill_rect(buf, cx + 2 * scale, ay - scale, scale, scale, col);
      fb_fill_rect(buf, cx + 3 * scale, ay, scale, scale, col);
      fb_fill_rect(buf, cx + 4 * scale, ay - scale, scale, scale, col);
    }
    cx += 6 * scale;
  }
}

static void fb_draw_text_centered(uint16_t *buf, int cx, int y0, int scale,
                                  const char *s, uint16_t col) {
  int n = ls_utf8_len(s);
  int w = (n > 0) ? (n * 6 - 1) * scale : 0;
  int x0 = cx - w / 2;
  fb_draw_text_raw(buf, x0 + scale / 2 + 1, y0 + scale / 2 + 1, scale, s, rgb565(4, 8, 14));
  fb_draw_text_raw(buf, x0, y0, scale, s, col);
}

static void render_lang_screen(uint16_t *buf, int sel) {
  /* Vertical dark tactical gradient (#0A101B -> #121E32) */
  for (u32 y = 0; y < HF_STARTUP_H; y++) {
    u32 r = 10u + (8u * y) / HF_STARTUP_H;
    u32 g = 16u + (14u * y) / HF_STARTUP_H;
    u32 b = 27u + (23u * y) / HF_STARTUP_H;
    uint16_t col = rgb565(r, g, b);
    uint16_t *row = buf + (size_t)y * HF_STARTUP_W;
    for (u32 x = 0; x < HF_STARTUP_W; x++) row[x] = col;
  }

  uint16_t c_cyan      = rgb565(38, 220, 255);
  uint16_t c_soft_cyan = rgb565(139, 232, 255);
  uint16_t c_white     = rgb565(242, 247, 255);
  uint16_t c_muted     = rgb565(125, 147, 174);
  uint16_t c_hint      = rgb565(213, 228, 245);
  uint16_t c_dim_bdr   = rgb565(59, 80, 107);
  uint16_t c_card_on   = rgb565(23, 50, 82);
  uint16_t c_card_off  = rgb565(16, 26, 42);
  uint16_t c_pill_bg   = rgb565(26, 152, 186);

  /* Top & bottom cyan accent strips */
  fb_fill_rect(buf, 0, 0, HF_STARTUP_W, 4, c_cyan);
  fb_fill_rect(buf, 0, HF_STARTUP_H - 4, HF_STARTUP_W, 4, c_cyan);

  /* Title & subtitle */
  fb_draw_text_centered(buf, 640, 82, 5, "HYPER FRONT OFFLINE", c_white);
  fb_draw_text_centered(buf, 640, 158, 3, "CHỌN NGÔN NGỮ / SELECT LANGUAGE", c_soft_cyan);

  /* Language selection cards */
  static const struct {
    int x0, y0, w, h;
    const char *badge;
    const char *title;
    const char *sub;
    const char *pill;
  } kCards[2] = {
    { 180, 245, 430, 230, "VI", "TIẾNG VIỆT", "VIETNAMESE", "[A] XÁC NHẬN" },
    { 670, 245, 430, 230, "EN", "ENGLISH",    "TIẾNG ANH",  "[A] CONFIRM"  },
  };

  for (int i = 0; i < 2; i++) {
    int active = (sel == i);
    int x0 = kCards[i].x0, y0 = kCards[i].y0, w = kCards[i].w, h = kCards[i].h;
    int cx = x0 + w / 2;

    fb_fill_rect(buf, x0, y0, w, h, active ? c_card_on : c_card_off);
    fb_stroke_rect(buf, x0, y0, w, h, active ? 4 : 2, active ? c_cyan : c_dim_bdr);
    if (active) {
      fb_fill_rect(buf, x0 + 4, y0 + 4, w - 8, 6, c_cyan);
    }

    /* Badge box */
    fb_fill_rect(buf, x0 + 22, y0 + 22, 58, 36, active ? c_cyan : rgb565(34, 48, 68));
    fb_draw_text_centered(buf, x0 + 51, y0 + 30, 3, kCards[i].badge,
                          active ? rgb565(8, 22, 36) : c_muted);

    /* Main language title & subtitle */
    fb_draw_text_centered(buf, cx, y0 + 92, 5, kCards[i].title, active ? c_white : c_hint);
    fb_draw_text_centered(buf, cx, y0 + 148, 2, kCards[i].sub, active ? c_soft_cyan : c_muted);

    /* Action pill when selected */
    if (active) {
      fb_fill_rect(buf, cx - 122, y0 + 180, 244, 34, c_pill_bg);
      fb_stroke_rect(buf, cx - 122, y0 + 180, 244, 34, 1, c_cyan);
      fb_draw_text_centered(buf, cx, y0 + 190, 2, kCards[i].pill, c_white);
    }
  }

  /* Footer controls & config hint */
  fb_draw_text_centered(buf, 640, 545, 2, "D-PAD / STICK / TOUCH: CHỌN   |   (A): XÁC NHẬN", c_hint);
  fb_draw_text_centered(buf, 640, 585, 2, "CONFIG: switch/Hyper-Front-nx/config.txt (language=vi / en)", c_muted);
}

static int card_hit_test(int tx, int ty) {
  if (ty >= 245 && ty <= 475) {
    if (tx >= 180 && tx <= 610) return 0;
    if (tx >= 670 && tx <= 1100) return 1;
  }
  return -1;
}

int hf_startup_select_language(void) {
  uint16_t *canvas = (uint16_t *)malloc(HF_STARTUP_RAW_SIZE);
  if (!canvas) {
    hf_log_printf("[splash] WARN: language selector malloc failed, defaulting to vi\n");
    return 0;
  }

  NWindow *win = nwindowGetDefault();
  if (!win) {
    free(canvas);
    return 0;
  }

  Framebuffer fb;
  Result rc = framebufferCreate(&fb, win, HF_STARTUP_W, HF_STARTUP_H, PIXEL_FORMAT_RGB_565, 2);
  if (R_FAILED(rc)) {
    hf_log_printf("[splash] WARN: language selector framebufferCreate failed (0x%x)\n", rc);
    free(canvas);
    return 0;
  }
  framebufferMakeLinear(&fb);

  PadState pad;
  padConfigureInput(1, HidNpadStyleSet_NpadStandard);
  padInitializeDefault(&pad);
  padUpdate(&pad); /* drain any stale press from splash skip */
  hidInitializeTouchScreen();

  int sel = 0; /* 0 = Tieng Viet (vi), 1 = English (en) */
  int dirty = 1;
  int stick_dir = 0;
  int touch_card = -1;
  int touch_last_card = -1;
  int confirmed = 0;
  const u64 t0 = armGetSystemTick();

  hf_log_printf("[splash] Showing first-launch language selector (vi/en)...\n");

  while (appletMainLoop()) {
    double elapsed = (double)armTicksToNs(armGetSystemTick() - t0) / 1000000000.0;
    padUpdate(&pad);
    u64 kdown = padGetButtonsDown(&pad);
    HidAnalogStickState ls = padGetStickPos(&pad, 0);

    if (kdown & (HidNpadButton_Left | HidNpadButton_L | HidNpadButton_ZL)) {
      if (sel != 0) { sel = 0; dirty = 1; }
    } else if (kdown & (HidNpadButton_Right | HidNpadButton_R | HidNpadButton_ZR)) {
      if (sel != 1) { sel = 1; dirty = 1; }
    } else if (kdown & (HidNpadButton_Up | HidNpadButton_Down)) {
      sel ^= 1;
      dirty = 1;
    }

    if (ls.x < -14000) {
      if (stick_dir != -1) { stick_dir = -1; if (sel != 0) { sel = 0; dirty = 1; } }
    } else if (ls.x > 14000) {
      if (stick_dir != 1) { stick_dir = 1; if (sel != 1) { sel = 1; dirty = 1; } }
    } else if (ls.x > -7000 && ls.x < 7000) {
      stick_dir = 0;
    }

    if (elapsed >= 0.18) {
      if (kdown & (HidNpadButton_A | HidNpadButton_Plus)) {
        confirmed = 1;
        break;
      }

      HidTouchScreenState ts;
      int tcnt = (hidGetTouchScreenStates(&ts, 1) > 0) ? (int)ts.count : 0;
      if (tcnt > 0) {
        int tx = (int)ts.touches[0].x;
        int ty = (int)ts.touches[0].y;
        int hit = card_hit_test(tx, ty);
        if (touch_card < 0) {
          if (hit >= 0) {
            touch_card = hit;
            touch_last_card = hit;
            if (sel != hit) { sel = hit; dirty = 1; }
          }
        } else {
          touch_last_card = hit;
        }
      } else if (touch_card >= 0) {
        if (touch_last_card == touch_card) {
          sel = touch_card;
          confirmed = 1;
          break;
        }
        touch_card = -1;
        touch_last_card = -1;
      }
    }

    if (dirty) {
      render_lang_screen(canvas, sel);
      dirty = 0;
    }

    u32 stride = 0;
    uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
    if (dst) {
      blit_rgb565_scaled(dst, stride, (const uint8_t *)canvas, 256u);
      framebufferEnd(&fb);
    }
  }

  if (confirmed) {
    render_lang_screen(canvas, sel);
    const u64 tf = armGetSystemTick();
    while (appletMainLoop()) {
      double ft = (double)armTicksToNs(armGetSystemTick() - tf) / 1000000000.0;
      if (ft >= 0.18) break;
      u32 sc = (u32)((1.0 - ft / 0.18) * 256.0);
      u32 stride = 0;
      uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
      if (dst) {
        blit_rgb565_scaled(dst, stride, (const uint8_t *)canvas, sc);
        framebufferEnd(&fb);
      }
    }
  }

  /* Clear final frame to black before handing NWindow to deko3d */
  u32 stride = 0;
  uint8_t *dst = (uint8_t *)framebufferBegin(&fb, &stride);
  if (dst) {
    blit_rgb565_scaled(dst, stride, (const uint8_t *)canvas, 0u);
    framebufferEnd(&fb);
  }

  framebufferClose(&fb);
  free(canvas);
  if (!confirmed) {
    hf_log_printf("[splash] Language selector aborted by user exit.\n");
    return -1;
  }
  hf_log_printf("[splash] Language selected: %s\n", sel ? "en" : "vi");
  return sel;
}
