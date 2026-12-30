#ifndef HF_HUD_H
#define HF_HUD_H

/* No-background top-left FPS / CPU / GPU / RAM / Clock overlay (deko3d).
 * Toggle with Plus (+) and Minus (-) pressed together. */
void hf_hud_init(int visible);
void hf_hud_toggle(void);
int  hf_hud_is_visible(void);
void hf_hud_draw(int fb_w, int fb_h);

#endif /* HF_HUD_H */
