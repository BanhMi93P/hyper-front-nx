/* hf_opensles.c -- Native Nintendo Switch audren-backed OpenSL ES 1.0.1 shim
 * for Hyper-Front-nx (Wwise AK::SoundEngine). Zero SDL2 dependency.
 * Object/vtable layouts adapted from BanhMi93P/megabonk-nx/source/opensles.c. */
#include "hf_opensles.h"
#include "hf_log.h"
#include "libc_shim.h"

#include <malloc.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

/* ---- OpenSL ES constants ---- */
#define SL_RESULT_SUCCESS              0u
#define SL_RESULT_MEMORY_FAILURE       4u
#define SL_RESULT_PARAMETER_INVALID    0x0Du
#define SL_RESULT_FEATURE_UNSUPPORTED  0x0Cu

#define SL_BOOLEAN_FALSE               0u
#define SL_BOOLEAN_TRUE                1u

#define SL_PLAYSTATE_STOPPED           1u
#define SL_PLAYSTATE_PAUSED            2u
#define SL_PLAYSTATE_PLAYING           3u

#define SL_OBJECT_STATE_REALIZED       2u

#define SL_DATAFORMAT_PCM              2u
#define SL_ANDROID_DATAFORMAT_PCM_EX   4u
#define SL_ANDROID_PCM_REPRESENTATION_SIGNED_INT 1u
#define SL_ANDROID_PCM_REPRESENTATION_FLOAT      3u

#define HF_SL_RATE                     48000
#define HF_SL_MAX_PLAYERS              16
#define HF_SL_BQ_SLOTS                 64
#define HF_SL_FRAMES_PER_BUF           256
#define HF_SL_NUM_WAVEBUFS             4
#define HF_SL_BUF_BYTES                (HF_SL_FRAMES_PER_BUF * 2 * sizeof(int16_t)) /* 1024 B */
#define HF_SL_POOL_SIZE                0x4000u /* 16 KB, page-aligned */

typedef uint32_t SLuint32;
typedef int32_t  SLint32;
typedef uint16_t SLuint16;
typedef int16_t  SLint16;
typedef uint8_t  SLuint8;
typedef uint32_t SLresult;
typedef uint32_t SLboolean;
typedef int32_t  SLmillibel;

typedef struct {
  SLuint32 formatType;
  SLuint32 numChannels;
  SLuint32 samplesPerSec;
  SLuint32 bitsPerSample;
  SLuint32 containerSize;
  SLuint32 channelMask;
  SLuint32 endianness;
  SLuint32 representation; /* present on SL_ANDROID_DATAFORMAT_PCM_EX */
} HfSLDataFormatPCM;

typedef struct {
  void *pLocator;
  void *pFormat;
} HfSLDataSource;

typedef struct {
  void *pLocator;
  void *pFormat;
} HfSLDataSink;

typedef struct {
  SLuint32 count;
  SLuint32 index;
} HfSLBufferQueueState;

typedef void *SLObjectItf;
typedef void *SLInterfaceID;
typedef void (*slBufferQueueCallback)(void *caller, void *context);

/* ---- Self-addressed interface ID sentinels ---- */
void *SL_IID_ANDROIDCONFIGURATION     = &SL_IID_ANDROIDCONFIGURATION;
void *SL_IID_ANDROIDSIMPLEBUFFERQUEUE = &SL_IID_ANDROIDSIMPLEBUFFERQUEUE;
void *SL_IID_BUFFERQUEUE              = &SL_IID_BUFFERQUEUE;
void *SL_IID_ENGINE                   = &SL_IID_ENGINE;
void *SL_IID_OBJECT                   = &SL_IID_OBJECT;
void *SL_IID_OUTPUTMIX                = &SL_IID_OUTPUTMIX;
void *SL_IID_PLAY                     = &SL_IID_PLAY;
void *SL_IID_RECORD                   = &SL_IID_RECORD;
void *SL_IID_VOLUME                   = &SL_IID_VOLUME;

/* ---- OpenSL ES 1.0.1 vtable layouts ---- */
typedef struct {
  SLresult (*Realize)(void *self, SLboolean async);
  SLresult (*Resume)(void *self, SLboolean async);
  SLresult (*GetState)(void *self, SLuint32 *pState);
  SLresult (*GetInterface)(void *self, const SLInterfaceID iid, void *pInterface);
  SLresult (*RegisterCallback)(void *self, void *cb, void *ctx);
  SLresult (*AbortAsyncOperation)(void *self);
  void     (*Destroy)(void *self);
  SLresult (*SetPriority)(void *self, SLint32 priority, SLboolean preemptable);
  SLresult (*GetPriority)(void *self, SLint32 *pPriority);
  SLresult (*SetLossOfControlInterfaces)(void *self, SLint32 n, SLInterfaceID *ids, SLboolean enabled);
} SLObjectItf_;

typedef struct {
  void *CreateLEDDevice;
  void *CreateVibraDevice;
  SLresult (*CreateAudioPlayer)(void *self, SLObjectItf *pPlayer, HfSLDataSource *src, HfSLDataSink *snk,
                                SLuint32 numIfaces, const SLInterfaceID *ids, const SLboolean *req);
  SLresult (*CreateAudioRecorder)(void *self, SLObjectItf *pRec, HfSLDataSource *src, HfSLDataSink *snk,
                                  SLuint32 numIfaces, const SLInterfaceID *ids, const SLboolean *req);
  void *CreateMidiPlayer;
  void *CreateListener;
  void *Create3DGroup;
  SLresult (*CreateOutputMix)(void *self, SLObjectItf *pMix, SLuint32 numIfaces, const SLInterfaceID *ids, const SLboolean *req);
  void *CreateMetadataExtractor;
  void *CreateExtensionObject;
  void *QueryNumSupportedInterfaces;
  void *QuerySupportedInterfaces;
  void *QueryNumSupportedExtensions;
  void *QuerySupportedExtension;
  void *IsExtensionSupported;
} SLEngineItf_;

typedef struct {
  SLresult (*SetPlayState)(void *self, SLuint32 state);
  SLresult (*GetPlayState)(void *self, SLuint32 *pState);
  SLresult (*GetDuration)(void *self, SLuint32 *pMsec);
  SLresult (*GetPosition)(void *self, SLuint32 *pMsec);
  SLresult (*RegisterCallback)(void *self, void *cb, void *ctx);
  SLresult (*SetCallbackEventsMask)(void *self, SLuint32 mask);
  SLresult (*GetCallbackEventsMask)(void *self, SLuint32 *pMask);
  SLresult (*SetMarkerPosition)(void *self, SLuint32 m);
  SLresult (*ClearMarkerPosition)(void *self);
  SLresult (*GetMarkerPosition)(void *self, SLuint32 *p);
  SLresult (*SetPositionUpdatePeriod)(void *self, SLuint32 m);
  SLresult (*GetPositionUpdatePeriod)(void *self, SLuint32 *p);
} SLPlayItf_;

typedef struct {
  SLresult (*Enqueue)(void *self, const void *pBuffer, SLuint32 size);
  SLresult (*Clear)(void *self);
  SLresult (*GetState)(void *self, HfSLBufferQueueState *pState);
  SLresult (*RegisterCallback)(void *self, slBufferQueueCallback cb, void *ctx);
} SLBufferQueueItf_;

typedef struct {
  SLresult (*SetVolumeLevel)(void *self, SLmillibel level);
  SLresult (*GetVolumeLevel)(void *self, SLmillibel *p);
  SLresult (*GetMaxVolumeLevel)(void *self, SLmillibel *p);
  SLresult (*SetMute)(void *self, SLboolean mute);
  SLresult (*GetMute)(void *self, SLboolean *p);
  SLresult (*EnableStereoPosition)(void *self, SLboolean enable);
  SLresult (*IsEnabledStereoPosition)(void *self, SLboolean *p);
  SLresult (*SetStereoPosition)(void *self, SLint32 perMille);
  SLresult (*GetStereoPosition)(void *self, SLint32 *p);
} SLVolumeItf_;

typedef struct {
  SLresult (*SetConfiguration)(void *self, const void *key, const void *value, SLuint32 valueSize);
  SLresult (*GetConfiguration)(void *self, const void *key, SLuint32 *pValueSize, void *value);
  SLresult (*AcquireJavaProxy)(void *self, SLuint32 proxyType, void *pProxyObj);
  SLresult (*ReleaseJavaProxy)(void *self, SLuint32 proxyType);
} SLAndroidConfigurationItf_;

/* ---- Objects ---- */
typedef struct {
  uint8_t  *own;
  SLuint32  own_cap;
  SLuint32  size;
} HfBQSlot;

typedef struct {
  const SLObjectItf_               *obj_vt;
  const SLPlayItf_                 *play_vt;
  const SLBufferQueueItf_          *bq_vt;
  const SLVolumeItf_               *vol_vt;
  const SLAndroidConfigurationItf_ *cfg_vt;

  int      in_use;
  int      channels;
  int      rate;
  int      sbytes;
  int      is_float;
  SLuint32 play_state;
  SLmillibel vol_mb;
  SLboolean  muted;
  float    gain;

  slBufferQueueCallback cb;
  void                 *cb_ctx;
  uint32_t              play_index;

  HfBQSlot q[HF_SL_BQ_SLOTS];
  int      q_head;
  int      q_tail;
  int      q_count;

  const uint8_t *cur;
  SLuint32       cur_size;
  double         cur_fpos;

  Mutex lock;
} HfSLPlayer;

typedef struct {
  const SLObjectItf_ *obj_vt;
} HfSLOutputMix;

typedef struct {
  const SLObjectItf_ *obj_vt;
  const SLEngineItf_ *eng_vt;
} HfSLEngine;

#define CONTAINER(ptr, type, member) \
  ((type *)((char *)(ptr) - offsetof(type, member)))

/* ---- Global state ---- */
static Mutex         g_reg_lock;
static int           g_reg_lock_init = 0;
static HfSLPlayer   *g_players[HF_SL_MAX_PLAYERS];
static HfSLEngine    g_engine;
static HfSLOutputMix g_output_mix;

static volatile int  g_audio_running = 0;
static int           g_audio_started = 0;
static int           g_audren_ok = 0;
static Thread        g_audio_thread;
static uint8_t       g_audio_bionic_tls[HF_BIONIC_TLS_SIZE] __attribute__((aligned(16)));

static AudioDriver         g_drv;
static AudioDriverWaveBuf  g_wavebufs[HF_SL_NUM_WAVEBUFS];
static int16_t            *g_pool_mem = NULL;
static int                 g_mpool_id = -1;

static float mb_to_linear(SLmillibel mb) {
  if (mb <= -9600) return 0.0f;
  return powf(10.0f, (float)mb / 2000.0f);
}

static inline int32_t read_sample_s16(const void *buf, long k, int sbytes, int is_float) {
  if (is_float) {
    float f = ((const float *)buf)[k];
    if (f > 1.0f) f = 1.0f;
    else if (f < -1.0f) f = -1.0f;
    return (int32_t)(f * 32767.0f);
  }
  if (sbytes == 4) return ((const int32_t *)buf)[k] >> 16;
  return (int32_t)((const int16_t *)buf)[k];
}

/* ---- Generic OpenSL stubs ---- */
static SLresult sl_ok(void) { return SL_RESULT_SUCCESS; }
static SLresult sl_unsupported(void) { return SL_RESULT_FEATURE_UNSUPPORTED; }
static void     sl_noop_destroy(void *self) { (void)self; }

static SLresult obj_realize(void *self, SLboolean async) {
  (void)self; (void)async;
  return SL_RESULT_SUCCESS;
}
static SLresult obj_resume(void *self, SLboolean async) {
  (void)self; (void)async;
  return SL_RESULT_SUCCESS;
}
static SLresult obj_get_state(void *self, SLuint32 *pState) {
  (void)self;
  if (pState) *pState = SL_OBJECT_STATE_REALIZED;
  return SL_RESULT_SUCCESS;
}

/* ---- AndroidConfiguration ---- */
static SLresult cfg_set(void *self, const void *k, const void *v, SLuint32 sz) {
  (void)self; (void)k; (void)v; (void)sz;
  return SL_RESULT_SUCCESS;
}
static SLresult cfg_get(void *self, const void *k, SLuint32 *psz, void *v) {
  (void)self; (void)k; (void)v;
  if (psz) *psz = 0;
  return SL_RESULT_SUCCESS;
}
static SLresult cfg_proxy(void *self, SLuint32 t, void *p) {
  (void)self; (void)t;
  if (p) *(void **)p = NULL;
  return SL_RESULT_SUCCESS;
}
static SLresult cfg_rel_proxy(void *self, SLuint32 t) {
  (void)self; (void)t;
  return SL_RESULT_SUCCESS;
}
static const SLAndroidConfigurationItf_ g_cfg_vt = {
  cfg_set, cfg_get, cfg_proxy, cfg_rel_proxy
};

/* ---- Player Play interface ---- */
static SLresult play_set_state(void *self, SLuint32 state) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, play_vt);
  static int s_ps_logged = 0;
  if (!s_ps_logged) {
    s_ps_logged = 1;
    hf_log_printf("[opensles] SetPlayState(%u)\n", state);
  }
  mutexLock(&p->lock);
  p->play_state = state;
  mutexUnlock(&p->lock);
  return SL_RESULT_SUCCESS;
}
static SLresult play_get_state(void *self, SLuint32 *pState) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, play_vt);
  if (pState) *pState = p->play_state;
  return SL_RESULT_SUCCESS;
}
static SLresult play_get_zero_u32(void *self, SLuint32 *pVal) {
  (void)self;
  if (pVal) *pVal = 0;
  return SL_RESULT_SUCCESS;
}
static const SLPlayItf_ g_play_vt = {
  play_set_state, play_get_state,
  play_get_zero_u32, play_get_zero_u32,
  (void *)sl_ok, (void *)sl_ok, play_get_zero_u32,
  (void *)sl_ok, (void *)sl_ok, play_get_zero_u32,
  (void *)sl_ok, play_get_zero_u32
};

/* ---- Player Volume interface ---- */
static SLresult vol_set_level(void *self, SLmillibel level) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, vol_vt);
  p->vol_mb = level;
  p->gain = p->muted ? 0.0f : mb_to_linear(level);
  return SL_RESULT_SUCCESS;
}
static SLresult vol_get_level(void *self, SLmillibel *pVal) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, vol_vt);
  if (pVal) *pVal = p->vol_mb;
  return SL_RESULT_SUCCESS;
}
static SLresult vol_get_max(void *self, SLmillibel *pVal) {
  (void)self;
  if (pVal) *pVal = 0;
  return SL_RESULT_SUCCESS;
}
static SLresult vol_set_mute(void *self, SLboolean mute) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, vol_vt);
  p->muted = mute;
  p->gain = mute ? 0.0f : mb_to_linear(p->vol_mb);
  return SL_RESULT_SUCCESS;
}
static SLresult vol_get_mute(void *self, SLboolean *pVal) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, vol_vt);
  if (pVal) *pVal = p->muted;
  return SL_RESULT_SUCCESS;
}
static SLresult vol_get_false(void *self, SLboolean *pVal) {
  (void)self;
  if (pVal) *pVal = SL_BOOLEAN_FALSE;
  return SL_RESULT_SUCCESS;
}
static SLresult vol_get_zero_s32(void *self, SLint32 *pVal) {
  (void)self;
  if (pVal) *pVal = 0;
  return SL_RESULT_SUCCESS;
}
static const SLVolumeItf_ g_vol_vt = {
  vol_set_level, vol_get_level, vol_get_max,
  vol_set_mute, vol_get_mute,
  (void *)sl_ok, vol_get_false,
  (void *)sl_ok, vol_get_zero_s32
};

/* ---- Player BufferQueue interface ---- */
static SLresult bq_enqueue(void *self, const void *pBuffer, SLuint32 size) {
  if (!pBuffer || size == 0) return SL_RESULT_PARAMETER_INVALID;
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, bq_vt);
  mutexLock(&p->lock);
  if (p->q_count >= HF_SL_BQ_SLOTS) {
    mutexUnlock(&p->lock);
    return SL_RESULT_MEMORY_FAILURE;
  }
  HfBQSlot *slot = &p->q[p->q_tail];
  if (slot->own_cap < size) {
    uint8_t *nb = (uint8_t *)realloc(slot->own, size);
    if (!nb) {
      mutexUnlock(&p->lock);
      return SL_RESULT_MEMORY_FAILURE;
    }
    slot->own = nb;
    slot->own_cap = size;
  }
  memcpy(slot->own, pBuffer, size);
  slot->size = size;
  p->q_tail = (p->q_tail + 1) % HF_SL_BQ_SLOTS;
  p->q_count++;
  mutexUnlock(&p->lock);
  static int s_enq_logged = 0;
  if (!s_enq_logged) {
    s_enq_logged = 1;
    hf_log_printf("[opensles] First Enqueue(size=%u)\n", size);
  }
  return SL_RESULT_SUCCESS;
}
static SLresult bq_clear(void *self) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, bq_vt);
  mutexLock(&p->lock);
  p->q_head = 0;
  p->q_tail = 0;
  p->q_count = 0;
  p->cur = NULL;
  p->cur_size = 0;
  p->cur_fpos = 0.0;
  mutexUnlock(&p->lock);
  return SL_RESULT_SUCCESS;
}
static SLresult bq_get_state(void *self, HfSLBufferQueueState *pState) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, bq_vt);
  if (pState) {
    mutexLock(&p->lock);
    pState->count = (SLuint32)p->q_count;
    pState->index = p->play_index;
    mutexUnlock(&p->lock);
  }
  return SL_RESULT_SUCCESS;
}
static SLresult bq_register_cb(void *self, slBufferQueueCallback cb, void *ctx) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, bq_vt);
  static int s_rcb_logged = 0;
  if (!s_rcb_logged) {
    s_rcb_logged = 1;
    hf_log_printf("[opensles] RegisterCallback(cb=%p ctx=%p)\n", (void *)cb, ctx);
  }
  mutexLock(&p->lock);
  p->cb = cb;
  p->cb_ctx = ctx;
  mutexUnlock(&p->lock);
  return SL_RESULT_SUCCESS;
}
static const SLBufferQueueItf_ g_bq_vt = {
  bq_enqueue, bq_clear, bq_get_state, bq_register_cb
};

/* ---- Player Object interface ---- */
static SLresult player_get_interface(void *self, const SLInterfaceID iid, void *pInterface) {
  if (!pInterface) return SL_RESULT_PARAMETER_INVALID;
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, obj_vt);
  if (iid == SL_IID_OBJECT)                   { *(void **)pInterface = &p->obj_vt; return SL_RESULT_SUCCESS; }
  if (iid == SL_IID_PLAY)                     { *(void **)pInterface = &p->play_vt; return SL_RESULT_SUCCESS; }
  if (iid == SL_IID_BUFFERQUEUE ||
      iid == SL_IID_ANDROIDSIMPLEBUFFERQUEUE) { *(void **)pInterface = &p->bq_vt; return SL_RESULT_SUCCESS; }
  if (iid == SL_IID_VOLUME)                   { *(void **)pInterface = &p->vol_vt; return SL_RESULT_SUCCESS; }
  if (iid == SL_IID_ANDROIDCONFIGURATION)     { *(void **)pInterface = &p->cfg_vt; return SL_RESULT_SUCCESS; }
  *(void **)pInterface = NULL;
  return SL_RESULT_FEATURE_UNSUPPORTED;
}
static void player_destroy(void *self) {
  HfSLPlayer *p = CONTAINER(self, HfSLPlayer, obj_vt);
  mutexLock(&g_reg_lock);
  for (int i = 0; i < HF_SL_MAX_PLAYERS; i++) {
    if (g_players[i] == p) g_players[i] = NULL;
  }
  mutexUnlock(&g_reg_lock);

  mutexLock(&p->lock);
  p->play_state = SL_PLAYSTATE_STOPPED;
  p->in_use = 0;
  p->cb = NULL;
  p->cb_ctx = NULL;
  p->cur = NULL;
  for (int i = 0; i < HF_SL_BQ_SLOTS; i++) {
    free(p->q[i].own);
    p->q[i].own = NULL;
    p->q[i].own_cap = 0;
  }
  mutexUnlock(&p->lock);
  free(p);
}
static const SLObjectItf_ g_player_obj_vt = {
  obj_realize, obj_resume, obj_get_state, player_get_interface,
  (void *)sl_ok, (void *)sl_ok, player_destroy,
  (void *)sl_ok, (void *)sl_ok, (void *)sl_ok
};

/* ---- OutputMix Object interface ---- */
static SLresult mix_get_interface(void *self, const SLInterfaceID iid, void *pInterface) {
  if (!pInterface) return SL_RESULT_PARAMETER_INVALID;
  if (iid == SL_IID_OBJECT) { *(void **)pInterface = self; return SL_RESULT_SUCCESS; }
  *(void **)pInterface = NULL;
  return SL_RESULT_FEATURE_UNSUPPORTED;
}
static const SLObjectItf_ g_mix_obj_vt = {
  obj_realize, obj_resume, obj_get_state, mix_get_interface,
  (void *)sl_ok, (void *)sl_ok, sl_noop_destroy,
  (void *)sl_ok, (void *)sl_ok, (void *)sl_ok
};

/* ---- Engine interface ---- */
static SLresult eng_create_output_mix(void *self, SLObjectItf *pMix, SLuint32 n,
                                      const SLInterfaceID *ids, const SLboolean *req) {
  (void)self; (void)n; (void)ids; (void)req;
  if (!pMix) return SL_RESULT_PARAMETER_INVALID;
  g_output_mix.obj_vt = &g_mix_obj_vt;
  *pMix = &g_output_mix.obj_vt;
  return SL_RESULT_SUCCESS;
}

static SLresult eng_create_audio_player(void *self, SLObjectItf *pPlayer,
                                        HfSLDataSource *src, HfSLDataSink *snk,
                                        SLuint32 n, const SLInterfaceID *ids, const SLboolean *req) {
  (void)self; (void)snk; (void)n; (void)ids; (void)req;
  if (!pPlayer) return SL_RESULT_PARAMETER_INVALID;

  int ch = 2, rate = HF_SL_RATE, sbytes = 2, is_float = 0, bits = 16;
  if (src && src->pFormat) {
    const HfSLDataFormatPCM *fmt = (const HfSLDataFormatPCM *)src->pFormat;
    if (fmt->formatType == SL_DATAFORMAT_PCM || fmt->formatType == SL_ANDROID_DATAFORMAT_PCM_EX) {
      if (fmt->numChannels == 1 || fmt->numChannels == 2) ch = (int)fmt->numChannels;
      if (fmt->samplesPerSec > 0) {
        rate = (fmt->samplesPerSec >= 1000000u)
                   ? (int)(fmt->samplesPerSec / 1000u)
                   : (int)fmt->samplesPerSec;
      }
      if (fmt->bitsPerSample == 32u) {
        sbytes = 4;
        bits = 32;
        if (fmt->formatType == SL_ANDROID_DATAFORMAT_PCM_EX &&
            fmt->representation == SL_ANDROID_PCM_REPRESENTATION_FLOAT) {
          is_float = 1;
        }
      }
    }
  }

  HfSLPlayer *p = (HfSLPlayer *)calloc(1, sizeof(HfSLPlayer));
  if (!p) return SL_RESULT_MEMORY_FAILURE;
  p->obj_vt  = &g_player_obj_vt;
  p->play_vt = &g_play_vt;
  p->bq_vt   = &g_bq_vt;
  p->vol_vt  = &g_vol_vt;
  p->cfg_vt  = &g_cfg_vt;
  p->in_use  = 1;
  p->channels = ch;
  p->rate     = rate > 0 ? rate : HF_SL_RATE;
  p->sbytes   = sbytes;
  p->is_float = is_float;
  p->play_state = SL_PLAYSTATE_STOPPED;
  p->vol_mb   = 0;
  p->muted    = SL_BOOLEAN_FALSE;
  p->gain     = 1.0f;
  mutexInit(&p->lock);

  mutexLock(&g_reg_lock);
  int slot = -1;
  for (int i = 0; i < HF_SL_MAX_PLAYERS; i++) {
    if (!g_players[i]) { g_players[i] = p; slot = i; break; }
  }
  mutexUnlock(&g_reg_lock);
  if (slot < 0) {
    free(p);
    return SL_RESULT_MEMORY_FAILURE;
  }

  static int s_logged = 0;
  if (s_logged++ < 8) {
    hf_log_printf("[opensles] CreateAudioPlayer ch=%d rate=%d bits=%d float=%d\n",
                  p->channels, p->rate, bits, p->is_float);
  }
  *pPlayer = &p->obj_vt;
  return SL_RESULT_SUCCESS;
}

static SLresult eng_create_recorder(void *self, SLObjectItf *pRec, HfSLDataSource *src,
                                    HfSLDataSink *snk, SLuint32 n,
                                    const SLInterfaceID *ids, const SLboolean *req) {
  (void)self; (void)src; (void)snk; (void)n; (void)ids; (void)req;
  if (pRec) *pRec = NULL;
  return SL_RESULT_FEATURE_UNSUPPORTED;
}

static const SLEngineItf_ g_eng_vt = {
  (void *)sl_unsupported, (void *)sl_unsupported,
  eng_create_audio_player, eng_create_recorder,
  (void *)sl_unsupported, (void *)sl_unsupported, (void *)sl_unsupported,
  eng_create_output_mix,
  (void *)sl_unsupported, (void *)sl_unsupported,
  (void *)sl_ok, (void *)sl_ok, (void *)sl_ok, (void *)sl_ok, (void *)sl_ok
};

static SLresult eng_get_interface(void *self, const SLInterfaceID iid, void *pInterface) {
  if (!pInterface) return SL_RESULT_PARAMETER_INVALID;
  HfSLEngine *e = CONTAINER(self, HfSLEngine, obj_vt);
  if (iid == SL_IID_OBJECT) { *(void **)pInterface = &e->obj_vt; return SL_RESULT_SUCCESS; }
  if (iid == SL_IID_ENGINE) { *(void **)pInterface = &e->eng_vt; return SL_RESULT_SUCCESS; }
  *(void **)pInterface = NULL;
  return SL_RESULT_FEATURE_UNSUPPORTED;
}
static const SLObjectItf_ g_eng_obj_vt = {
  obj_realize, obj_resume, obj_get_state, eng_get_interface,
  (void *)sl_ok, (void *)sl_ok, sl_noop_destroy,
  (void *)sl_ok, (void *)sl_ok, (void *)sl_ok
};

/* ---- Mixing & audren thread ---- */
static void mix_one_player(HfSLPlayer *p, int32_t *acc, int frames) {
  if (!p || !p->in_use || p->play_state != SL_PLAYSTATE_PLAYING) return;

  const int stereo = (p->channels >= 2);
  const int sbytes = (p->sbytes > 0) ? p->sbytes : 2;
  const int is_float = p->is_float;
  const int bps = stereo ? sbytes * 2 : sbytes;
  const float g = p->gain;
  const double ratio = (double)p->rate / (double)HF_SL_RATE;

  for (int i = 0; i < frames; i++) {
    for (;;) {
      if (!p->cur) {
        mutexLock(&p->lock);
        if (p->q_count <= 0) {
          mutexUnlock(&p->lock);
          return;
        }
        HfBQSlot *s = &p->q[p->q_head];
        p->cur = s->own;
        p->cur_size = s->size;
        p->q_head = (p->q_head + 1) % HF_SL_BQ_SLOTS;
        p->q_count--;
        mutexUnlock(&p->lock);
      }
      long n = (long)(p->cur_size / (SLuint32)bps);
      if (n > 0 && (long)p->cur_fpos < n) break;

      p->cur_fpos -= (double)n;
      if (p->cur_fpos < 0.0) p->cur_fpos = 0.0;
      p->cur = NULL;
      p->cur_size = 0;
      p->play_index++;

      slBufferQueueCallback cb = p->cb;
      void *ctx = p->cb_ctx;
      if (cb) {
        static int s_cb_once = 0;
        if (!s_cb_once) {
          s_cb_once = 1;
          hf_log_printf("[opensles] First Wwise PCM callback fired!\n");
        }
        /* NEVER hold p->lock or g_reg_lock across callback! */
        cb(&p->bq_vt, ctx);
      }
    }

    long n = (long)(p->cur_size / (SLuint32)bps);
    long idx = (long)p->cur_fpos;
    double frac = p->cur_fpos - (double)idx;
    const void *s = p->cur;
    int32_t l, r;
    if (stereo) {
      long j0 = idx * 2;
      long j1 = (idx + 1 < n ? idx + 1 : idx) * 2;
      int32_t l0 = read_sample_s16(s, j0,     sbytes, is_float);
      int32_t l1 = read_sample_s16(s, j1,     sbytes, is_float);
      int32_t r0 = read_sample_s16(s, j0 + 1, sbytes, is_float);
      int32_t r1 = read_sample_s16(s, j1 + 1, sbytes, is_float);
      l = (int32_t)(l0 * (1.0 - frac) + l1 * frac);
      r = (int32_t)(r0 * (1.0 - frac) + r1 * frac);
    } else {
      int32_t a = read_sample_s16(s, idx, sbytes, is_float);
      int32_t b = (idx + 1 < n) ? read_sample_s16(s, idx + 1, sbytes, is_float) : a;
      l = r = (int32_t)(a * (1.0 - frac) + b * frac);
    }
    acc[i * 2 + 0] += (int32_t)(l * g);
    acc[i * 2 + 1] += (int32_t)(r * g);
    p->cur_fpos += ratio;
  }
}

static void mix_all_players(int16_t *dst, int frames) {
  int32_t acc[HF_SL_FRAMES_PER_BUF * 2];
  memset(acc, 0, sizeof(acc));

  HfSLPlayer *snap[HF_SL_MAX_PLAYERS];
  int count = 0;
  mutexLock(&g_reg_lock);
  for (int i = 0; i < HF_SL_MAX_PLAYERS; i++) {
    if (g_players[i] && g_players[i]->in_use &&
        g_players[i]->play_state == SL_PLAYSTATE_PLAYING) {
      snap[count++] = g_players[i];
    }
  }
  mutexUnlock(&g_reg_lock);

  for (int i = 0; i < count; i++) {
    mix_one_player(snap[i], acc, frames);
  }

  for (int i = 0; i < frames * 2; i++) {
    int32_t v = acc[i];
    if (v > 32767) v = 32767;
    else if (v < -32768) v = -32768;
    dst[i] = (int16_t)v;
  }
}

static void audio_thread_main(void *arg) {
  (void)arg;
  hf_install_bionic_tls(g_audio_bionic_tls);

  int16_t scratch[HF_SL_FRAMES_PER_BUF * 2];
  while (g_audio_running) {
    if (g_audren_ok) {
      audrvUpdate(&g_drv);
      int queued = 0;
      for (int i = 0; i < HF_SL_NUM_WAVEBUFS; i++) {
        if (g_wavebufs[i].state == AudioDriverWaveBufState_Free ||
            g_wavebufs[i].state == AudioDriverWaveBufState_Done) {
          int16_t *dst = g_pool_mem + (i * HF_SL_FRAMES_PER_BUF * 2);
          mix_all_players(dst, HF_SL_FRAMES_PER_BUF);
          armDCacheFlush(dst, HF_SL_BUF_BYTES);
          g_wavebufs[i].data_pcm16 = dst;
          g_wavebufs[i].size = HF_SL_BUF_BYTES;
          g_wavebufs[i].start_sample_offset = 0;
          g_wavebufs[i].end_sample_offset = HF_SL_FRAMES_PER_BUF;
          g_wavebufs[i].is_looping = false;
          audrvVoiceAddWaveBuf(&g_drv, 0, &g_wavebufs[i]);
          queued = 1;
        }
      }
      if (queued) {
        if (!audrvVoiceIsPlaying(&g_drv, 0)) audrvVoiceStart(&g_drv, 0);
        audrvUpdate(&g_drv);
      }
      audrenWaitFrame();
    } else {
      mix_all_players(scratch, HF_SL_FRAMES_PER_BUF);
      svcSleepThread(5333333ULL);
    }
  }
}

static void start_audio_backend(void) {
  if (g_audio_started) return;
  g_audio_started = 1;

  static const AudioRendererConfig cfg = {
    .output_rate     = AudioRendererOutputRate_48kHz,
    .num_voices      = 4,
    .num_effects     = 0,
    .num_sinks       = 1,
    .num_mix_objs    = 1,
    .num_mix_buffers = 2,
  };

  Result rc = audrenInitialize(&cfg);
  if (R_SUCCEEDED(rc)) {
    rc = audrvCreate(&g_drv, &cfg, 2);
  }
  if (R_SUCCEEDED(rc)) {
    g_pool_mem = (int16_t *)memalign(0x1000, HF_SL_POOL_SIZE);
    if (g_pool_mem) {
      memset(g_pool_mem, 0, HF_SL_POOL_SIZE);
      armDCacheFlush(g_pool_mem, HF_SL_POOL_SIZE);
      g_mpool_id = audrvMemPoolAdd(&g_drv, g_pool_mem, HF_SL_POOL_SIZE);
      if (g_mpool_id >= 0) {
        audrvMemPoolAttach(&g_drv, g_mpool_id);
        static const u8 sink_channels[2] = { 0, 1 };
        audrvDeviceSinkAdd(&g_drv, AUDREN_DEFAULT_DEVICE_NAME, 2, sink_channels);
        audrvVoiceInit(&g_drv, 0, 2, PcmFormat_Int16, HF_SL_RATE);
        audrvVoiceSetDestinationMix(&g_drv, 0, AUDREN_FINAL_MIX_ID);
        audrvVoiceSetMixFactor(&g_drv, 0, 1.0f, 0, 0);
        audrvVoiceSetMixFactor(&g_drv, 0, 1.0f, 1, 1);
        audrvVoiceStart(&g_drv, 0);
        memset(g_wavebufs, 0, sizeof(g_wavebufs));
        for (int i = 0; i < HF_SL_NUM_WAVEBUFS; i++) {
          g_wavebufs[i].data_pcm16 = g_pool_mem + (i * HF_SL_FRAMES_PER_BUF * 2);
          g_wavebufs[i].size = HF_SL_BUF_BYTES;
          g_wavebufs[i].start_sample_offset = 0;
          g_wavebufs[i].end_sample_offset = HF_SL_FRAMES_PER_BUF;
          g_wavebufs[i].is_looping = false;
          g_wavebufs[i].state = AudioDriverWaveBufState_Free;
        }
        audrvUpdate(&g_drv);
        rc = audrenStartAudioRenderer();
        if (R_SUCCEEDED(rc)) {
          g_audren_ok = 1;
        }
      }
    } else {
      rc = MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
    }
  }

  g_audio_running = 1;
  Result trc = threadCreate(&g_audio_thread, audio_thread_main, NULL, NULL, 0x40000, 0x2C, -2);
  if (R_SUCCEEDED(trc)) {
    threadStart(&g_audio_thread);
  } else {
    g_audio_running = 0;
  }

  hf_log_printf("[opensles] slCreateEngine -> audren=%d (rc=0x%x, 48000Hz stereo)\n",
                g_audren_ok, (unsigned)rc);
}

uint32_t slCreateEngine(void **pEngine, uint32_t numOptions, const void *pEngineOptions,
                        uint32_t numInterfaces, const void *pInterfaceIds,
                        const void *pInterfaceRequired) {
  (void)numOptions; (void)pEngineOptions; (void)numInterfaces;
  (void)pInterfaceIds; (void)pInterfaceRequired;
  if (!pEngine) return SL_RESULT_PARAMETER_INVALID;
  if (!g_reg_lock_init) {
    mutexInit(&g_reg_lock);
    g_reg_lock_init = 1;
  }
  g_engine.obj_vt = &g_eng_obj_vt;
  g_engine.eng_vt = &g_eng_vt;
  start_audio_backend();
  *pEngine = &g_engine.obj_vt;
  return SL_RESULT_SUCCESS;
}

void hf_opensles_shutdown(void) {
  if (!g_audio_started) return;
  g_audio_running = 0;
  threadWaitForExit(&g_audio_thread);
  threadClose(&g_audio_thread);
  if (g_audren_ok) {
    audrvClose(&g_drv);
    audrenExit();
    g_audren_ok = 0;
  }
  if (g_pool_mem) {
    free(g_pool_mem);
    g_pool_mem = NULL;
  }
  g_audio_started = 0;
}
