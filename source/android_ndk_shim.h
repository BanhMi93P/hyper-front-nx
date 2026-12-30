#ifndef HF_ANDROID_NDK_SHIM_H
#define HF_ANDROID_NDK_SHIM_H

#include <stdint.h>

/* Android NDK shim surface for UE4.25 libUE4.so */
void hf_ndk_init(void);
void *hf_ndk_resolve(const char *name);
void *hf_ndk_get_asset_manager(void);
void *hf_ndk_get_native_window(void);
void *hf_ndk_get_input_queue(void);
void hf_ndk_poll_input(const void *pad_state);
int  hf_ndk_consume_ui_evt(int kind);   /* 1=Plus/Shop, 2=Minus/Settings */
void hf_ndk_trigger_ui_tap(int kind);   /* 1=tap Shop (382,410), 2=tap Settings (229,36) */

#endif /* HF_ANDROID_NDK_SHIM_H */
