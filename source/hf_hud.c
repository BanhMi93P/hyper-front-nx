#include "hf_hud.h"
#include "dkgles3/dk_api.h"
#include "hf_log.h"
#include "hf_perf.h"

#include <stdint.h>
#include <stdio.h>

static volatile int g_hud_visible = 0;

void hf_hud_init(int visible) {
  (void)visible;
  g_hud_visible = 0;
}

void hf_hud_toggle(void) {
  g_hud_visible = 0;
}

int hf_hud_is_visible(void) {
  return g_hud_visible;
}

/* Compact 5x7 bitmap font (5 bits wide, MSB=left, 7 rows). */
static const uint8_t *glyph_5x7(char c) {
  if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
  static const uint8_t kSpace[7] = {0,0,0,0,0,0,0};
  static const uint8_t kDot[7]   = {0,0,0,0,0,12,12};
  static const uint8_t kColon[7] = {0,12,12,0,12,12,0};
  static const uint8_t kSlash[7] = {1,2,2,4,8,8,16};
  static const uint8_t kPct[7]   = {25,25,2,4,8,19,19};
  static const uint8_t kLPar[7]  = {2,4,8,8,8,4,2};
  static const uint8_t kRPar[7]  = {8,4,2,2,2,4,8};
  static const uint8_t kDash[7]  = {0,0,0,31,0,0,0};
  static const uint8_t kPlus[7]  = {0,4,4,31,4,4,0};
  static const uint8_t kDigits[10][7] = {
    {14,17,19,21,25,17,14}, /* 0 */
    {4,12,4,4,4,4,14},      /* 1 */
    {14,17,1,6,8,16,31},    /* 2 */
    {31,2,4,2,1,17,14},     /* 3 */
    {2,6,10,18,31,2,2},     /* 4 */
    {31,16,30,1,1,17,14},   /* 5 */
    {6,8,16,30,17,17,14},   /* 6 */
    {31,1,2,4,8,8,8},       /* 7 */
    {14,17,17,14,17,17,14}, /* 8 */
    {14,17,17,15,1,2,12},   /* 9 */
  };
  static const uint8_t kAlpha[26][7] = {
    {14,17,17,31,17,17,17}, /* A */
    {30,17,17,30,17,17,30}, /* B */
    {14,17,16,16,16,17,14}, /* C */
    {30,17,17,17,17,17,30}, /* D */
    {31,16,16,30,16,16,31}, /* E */
    {31,16,16,30,16,16,16}, /* F */
    {14,17,16,23,17,17,15}, /* G */
    {17,17,17,31,17,17,17}, /* H */
    {14,4,4,4,4,4,14},      /* I */
    {7,2,2,2,2,18,12},      /* J */
    {17,18,20,24,20,18,17}, /* K */
    {16,16,16,16,16,16,31}, /* L */
    {17,27,21,21,17,17,17}, /* M */
    {17,25,21,19,17,17,17}, /* N */
    {14,17,17,17,17,17,14}, /* O */
    {30,17,17,30,16,16,16}, /* P */
    {14,17,17,17,21,18,13}, /* Q */
    {30,17,17,30,20,18,17}, /* R */
    {15,16,16,14,1,1,30},   /* S */
    {31,4,4,4,4,4,4},       /* T */
    {17,17,17,17,17,17,14}, /* U */
    {17,17,17,17,17,10,4},  /* V */
    {17,17,17,21,21,27,17}, /* W */
    {17,17,10,4,10,17,17},  /* X */
    {17,17,10,4,4,4,4},     /* Y */
    {31,1,2,4,8,16,31},     /* Z */
  };
  if (c >= '0' && c <= '9') return kDigits[c - '0'];
  if (c >= 'A' && c <= 'Z') return kAlpha[c - 'A'];
  switch (c) {
    case '.': return kDot;
    case ':': return kColon;
    case '/': return kSlash;
    case '%': return kPct;
    case '(': return kLPar;
    case ')': return kRPar;
    case '-': return kDash;
    case '+': return kPlus;
    default:  return kSpace;
  }
}

static void draw_text_runs(int fb_w, int fb_h, int x0, int y0, int scale,
                           const char *s, float r, float g, float b) {
  int cx = x0;
  for (const char *p = s; *p; p++) {
    if (*p != ' ') {
      const uint8_t *rows = glyph_5x7(*p);
      for (int row = 0; row < 7; row++) {
        uint8_t bits = rows[row];
        if (!bits) continue;
        int col = 0;
        while (col < 5) {
          while (col < 5 && !(bits & (1u << (4 - col)))) col++;
          if (col >= 5) break;
          int start = col;
          while (col < 5 && (bits & (1u << (4 - col)))) col++;
          int rw = (col - start) * scale;
          dkgles_draw_overlay_rect(fb_w, fb_h,
                                   cx + start * scale, y0 + row * scale,
                                   rw, scale, r, g, b);
        }
      }
    }
    cx += 6 * scale;
  }
}

/* Transparent / no-background text with 1px black drop shadow */
static void draw_line_shadow(int fb_w, int fb_h, int x, int y, int scale,
                             const char *s, float r, float g, float b) {
  draw_text_runs(fb_w, fb_h, x + 1, y + 1, scale, s, 0.0f, 0.0f, 0.0f);
  draw_text_runs(fb_w, fb_h, x, y, scale, s, r, g, b);
}

void hf_hud_draw(int fb_w, int fb_h) {
  if (!g_hud_visible || fb_w <= 0 || fb_h <= 0) return;

  const HfPerfStats *st = hf_perf_latest();
  if (!st) return;

  char l1[64], l2[80], l3[80];
  snprintf(l1, sizeof(l1), "FPS %.1f (%.1fMS)", st->fps, st->frame_ms);
  snprintf(l2, sizeof(l2), "CPU %.0f%% GPU %.0f%% RAM %llu/%lluM",
           st->cpu_pct, st->gpu_pct,
           (unsigned long long)st->heap_used_mb,
           (unsigned long long)st->heap_total_mb);
  snprintf(l3, sizeof(l3), "CLK C:%u G:%u M:%uM VRAM:%uM",
           st->cpu_mhz, st->gpu_mhz, st->emc_mhz, st->vram_used_mb);

  float fr = 0.25f, fg = 1.0f, fb = 0.35f; /* green >= 30 */
  if (st->fps < 20.0)      { fr = 1.0f; fg = 0.28f; fb = 0.28f; }
  else if (st->fps < 30.0) { fr = 1.0f; fg = 0.85f; fb = 0.22f; }

  const int scale = 2;
  const int step  = 18;
  dkgles_draw_overlay_begin(fb_w, fb_h);
  draw_line_shadow(fb_w, fb_h, 8, 8,            scale, l1, fr, fg, fb);
  draw_line_shadow(fb_w, fb_h, 8, 8 + step,     scale, l2, 0.88f, 0.96f, 1.0f);
  draw_line_shadow(fb_w, fb_h, 8, 8 + step * 2, scale, l3, 1.0f, 0.88f, 0.45f);
  dkgles_draw_overlay_end();
}
