/* hf_opensles.h -- Native Nintendo Switch audren OpenSL ES 1.0.1 shim
 * for Hyper-Front-nx (Wwise AK::SoundEngine). */
#ifndef HF_OPENSLES_H
#define HF_OPENSLES_H

#include <stdint.h>

uint32_t slCreateEngine(void **pEngine, uint32_t numOptions, const void *pEngineOptions,
                        uint32_t numInterfaces, const void *pInterfaceIds,
                        const void *pInterfaceRequired);

void hf_opensles_shutdown(void);

extern void *SL_IID_ANDROIDCONFIGURATION;
extern void *SL_IID_ANDROIDSIMPLEBUFFERQUEUE;
extern void *SL_IID_BUFFERQUEUE;
extern void *SL_IID_ENGINE;
extern void *SL_IID_OBJECT;
extern void *SL_IID_OUTPUTMIX;
extern void *SL_IID_PLAY;
extern void *SL_IID_RECORD;
extern void *SL_IID_VOLUME;

#endif /* HF_OPENSLES_H */
