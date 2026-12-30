#ifndef HF_UE4_JNI_H
#define HF_UE4_JNI_H

#include "so_util.h"

void hf_ue4_jni_init(void);
void *hf_ue4_get_java_vm(void);
void *hf_ue4_get_jni_env(void);

/* Full UE4.25 Android boot sequence:
 *   1. JNI_OnLoad(vm, NULL)
 *   2. GameActivity nativeSetGlobalActivity / nativeSetObbFilePaths / nativeSetAndroidVersionInformation
 *   3. ANativeActivity_onCreate + lifecycle callbacks (Start/Resume/WindowCreated/InputQueueCreated/Focus) */
int hf_ue4_boot(HfSoModule *ue4_mod);
void hf_ue4_notify_low_memory(void);

#endif /* HF_UE4_JNI_H */
