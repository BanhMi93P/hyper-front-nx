/* hf_media_player.h -- Native Switch MP4 decoder (switch-ffmpeg) for UE4 MediaPlayer14.
 * Uploads decoded RGBA8 frames directly into native deko3d GLES3 textures. */
#ifndef HF_MEDIA_PLAYER_H
#define HF_MEDIA_PLAYER_H

#include <stdint.h>

#define HF_MP_MAGIC 0x4D503134u /* 'MP14' */

typedef struct {
  int32_t current_pos_ms;
  uint8_t frame_ready;
  uint8_t region_changed;
  float   u_scale;
  float   u_offset;
  float   v_scale;
  float   v_offset;
} HfMpFrameUpdateInfo;

typedef struct HfMediaPlayer HfMediaPlayer;

typedef int32_t (*HfMpNativeReadAtFn)(void *env, void *thiz, int64_t pos, void *buf, int32_t off, int32_t size);

void hf_mp_set_native_read_at(HfMpNativeReadAtFn fn);

HfMediaPlayer *hf_mp_create(int swizzle_bgra, int is_vulkan, int use_external);
void hf_mp_destroy(HfMediaPlayer *mp);
void hf_mp_reset(HfMediaPlayer *mp);

int  hf_mp_set_data_source_file(HfMediaPlayer *mp, const char *path, int64_t offset, int64_t length);
int  hf_mp_set_data_source_url(HfMediaPlayer *mp, const char *url);
int  hf_mp_set_data_source_archive(HfMediaPlayer *mp, void *jni_env, void *jobj, int64_t offset, int64_t size);

int  hf_mp_prepare(HfMediaPlayer *mp);
void hf_mp_start(HfMediaPlayer *mp);
void hf_mp_pause(HfMediaPlayer *mp);
void hf_mp_stop(HfMediaPlayer *mp);
void hf_mp_seek_to(HfMediaPlayer *mp, int32_t pos_ms);
void hf_mp_set_looping(HfMediaPlayer *mp, int looping);
void hf_mp_set_video_enabled(HfMediaPlayer *mp, int enabled);
void hf_mp_set_audio_enabled(HfMediaPlayer *mp, int enabled);
void hf_mp_set_audio_volume(HfMediaPlayer *mp, float vol);

int32_t hf_mp_get_duration(HfMediaPlayer *mp);
int32_t hf_mp_get_current_position(HfMediaPlayer *mp);
int32_t hf_mp_get_video_width(HfMediaPlayer *mp);
int32_t hf_mp_get_video_height(HfMediaPlayer *mp);
float   hf_mp_get_frame_rate(HfMediaPlayer *mp);
int32_t hf_mp_get_external_tex_id(HfMediaPlayer *mp);

int hf_mp_is_looping(HfMediaPlayer *mp);
int hf_mp_is_playing(HfMediaPlayer *mp);
int hf_mp_is_prepared(HfMediaPlayer *mp);
int hf_mp_is_buffering(HfMediaPlayer *mp);
int hf_mp_did_complete(HfMediaPlayer *mp);
int hf_mp_did_resolution_change(HfMediaPlayer *mp);

int hf_mp_get_video_last_frame(HfMediaPlayer *mp, int32_t dest_tex);
int hf_mp_get_video_last_frame_data(HfMediaPlayer *mp, void **out_ptr, int64_t *out_cap);
int hf_mp_update_video_frame(HfMediaPlayer *mp, int32_t ext_tex, HfMpFrameUpdateInfo *out_info);

#endif /* HF_MEDIA_PLAYER_H */
