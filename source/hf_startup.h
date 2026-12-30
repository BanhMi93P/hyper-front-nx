#ifndef HF_STARTUP_HEADER_H
#define HF_STARTUP_HEADER_H

/* Displays startup.png (from sdmc:/switch/Hyper-Front-nx/startup.png or
 * embedded hf_startup_blob.h fallback) for duration_sec seconds (default 4.0s)
 * with smooth fade-in and fade-out, then frees all splash memory and closes
 * the framebuffer before deko3d claims the NWindow. */
void hf_startup_show(int duration_sec, int allow_skip);

/* First-launch language selector shown after startup.png when config.txt has
 * no language set. Returns 0 for Tieng Viet ("vi"), 1 for English ("en"), or
 * -1 if aborted via HOME (!appletMainLoop()). */
int hf_startup_select_language(void);

#endif /* HF_STARTUP_HEADER_H */
