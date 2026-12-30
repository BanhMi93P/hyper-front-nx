/* hf_media_player.c -- Native Switch MP4 decoder (switch-ffmpeg) for UE4 MediaPlayer14.
 * Supports direct files, uncompressed MP4 slices inside main.obb.png, and UE4 archive streams. */
#include "hf_media_player.h"
#include "hf_log.h"
#include "hf_root.h"
#include "libc_shim.h"
#include "dkgles3/dk_api.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <unistd.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/mem.h>
#include <libswscale/swscale.h>

#define HF_MP_IO_BUF_SIZE (64 * 1024)
#define HF_MP_MAX_W       960
#define HF_MP_MAX_H       540

struct HfMediaPlayer {
  uint32_t magic; /* HF_MP_MAGIC */
  int      swizzle_bgra;
  int      use_external;
  int      looping;
  int      video_enabled;
  int      audio_enabled;
  float    audio_volume;

  /* Data source */
  int      src_kind; /* 0=none, 1=file/slice, 2=archive */
  char     path[640];
  int64_t  slice_off;
  int64_t  slice_len;
  int64_t  cur_pos;
  FILE    *fp;
  void    *jni_env;
  void    *jni_obj;

  /* FFmpeg state */
  AVIOContext     *avio;
  AVFormatContext *fmt_ctx;
  AVCodecContext  *dec_ctx;
  struct SwsContext *sws_ctx;
  int              vid_stream_idx;
  AVRational       time_base;

  /* Metadata */
  int32_t width;
  int32_t height;
  int32_t duration_ms;
  float   fps;
  int     prepared;
  int     playing;
  int     paused;
  int     completed;
  int     res_changed;
  int     seek_pending;
  int32_t seek_target_ms;
  int32_t current_pos_ms;
  int     first_frame_logged;

  /* GL external texture (created lazily on render thread) */
  uint32_t ext_tex_id;
  int32_t  tex_w;
  int32_t  tex_h;
  int      tex_alloced;

  /* Triple-buffered RGBA8 frame storage */
  pthread_mutex_t lock;
  uint8_t *front_buf;
  uint8_t *back_buf;
  uint8_t *upload_buf;
  size_t   frame_bytes;
  int      frame_dirty;
  int      has_frame;

  /* Decoder thread */
  pthread_t thr;
  int       thr_running;
  int       thr_stop;
};

static HfMpNativeReadAtFn g_native_read_at = NULL;

void hf_mp_set_native_read_at(HfMpNativeReadAtFn fn) {
  g_native_read_at = fn;
}

static void mp_translate_path(const char *in, char *out, size_t cap) {
  if (!in || !in[0]) { out[0] = '\0'; return; }
  const char *p = in;
  if (strncmp(p, "file://", 7) == 0) p += 7;
  while (strncmp(p, "./", 2) == 0) p += 2;
  while (strncmp(p, "../", 3) == 0) p += 3;
  if (strncmp(p, "sdmc:/", 6) == 0) {
    snprintf(out, cap, "%s", p);
  } else if (strncmp(p, "/switch/", 8) == 0) {
    snprintf(out, cap, "sdmc:%s", p);
  } else if (p[0] == '/') {
    snprintf(out, cap, "%s", p);
  } else {
    snprintf(out, cap, "%s/%s", hf_root_dir(), p);
  }
}

static int mp_avio_read_file(void *opaque, uint8_t *buf, int buf_size) {
  HfMediaPlayer *mp = (HfMediaPlayer *)opaque;
  if (!mp || !mp->fp || buf_size <= 0) return AVERROR_EOF;
  int64_t avail = buf_size;
  if (mp->slice_len > 0) {
    int64_t rem = mp->slice_len - mp->cur_pos;
    if (rem <= 0) return AVERROR_EOF;
    if (avail > rem) avail = rem;
  }
  size_t n = fread(buf, 1, (size_t)avail, mp->fp);
  if (n == 0) return AVERROR_EOF;
  mp->cur_pos += (int64_t)n;
  return (int)n;
}

static int64_t mp_avio_seek_file(void *opaque, int64_t offset, int whence) {
  HfMediaPlayer *mp = (HfMediaPlayer *)opaque;
  if (!mp || !mp->fp) return -1;
  if (whence == AVSEEK_SIZE) {
    if (mp->slice_len > 0) return mp->slice_len;
    long cur = ftell(mp->fp);
    fseek(mp->fp, 0, SEEK_END);
    long end = ftell(mp->fp);
    fseek(mp->fp, cur, SEEK_SET);
    return end;
  }
  int64_t target = 0;
  if (whence == SEEK_SET) target = offset;
  else if (whence == SEEK_CUR) target = mp->cur_pos + offset;
  else if (whence == SEEK_END) {
    if (mp->slice_len > 0) target = mp->slice_len + offset;
    else {
      fseek(mp->fp, 0, SEEK_END);
      target = ftell(mp->fp) + offset;
    }
  } else {
    return -1;
  }
  if (target < 0) target = 0;
  if (mp->slice_len > 0 && target > mp->slice_len) target = mp->slice_len;
  if (fseek(mp->fp, (long)(mp->slice_off + target), SEEK_SET) != 0) return -1;
  mp->cur_pos = target;
  return target;
}

static int mp_avio_read_archive(void *opaque, uint8_t *buf, int buf_size) {
  HfMediaPlayer *mp = (HfMediaPlayer *)opaque;
  if (!mp || !g_native_read_at || buf_size <= 0) return AVERROR_EOF;
  if (mp->slice_len > 0 && mp->cur_pos >= mp->slice_len) return AVERROR_EOF;
  int32_t want = buf_size;
  if (mp->slice_len > 0 && mp->cur_pos + want > mp->slice_len)
    want = (int32_t)(mp->slice_len - mp->cur_pos);
  int32_t n = g_native_read_at(mp->jni_env, mp->jni_obj, mp->cur_pos, buf, 0, want);
  if (n <= 0) return AVERROR_EOF;
  mp->cur_pos += n;
  return n;
}

static int64_t mp_avio_seek_archive(void *opaque, int64_t offset, int whence) {
  HfMediaPlayer *mp = (HfMediaPlayer *)opaque;
  if (!mp) return -1;
  if (whence == AVSEEK_SIZE) return mp->slice_len;
  int64_t target = 0;
  if (whence == SEEK_SET) target = offset;
  else if (whence == SEEK_CUR) target = mp->cur_pos + offset;
  else if (whence == SEEK_END) target = mp->slice_len + offset;
  else return -1;
  if (target < 0) target = 0;
  if (mp->slice_len > 0 && target > mp->slice_len) target = mp->slice_len;
  mp->cur_pos = target;
  return target;
}

static void mp_stop_thread(HfMediaPlayer *mp) {
  if (!mp) return;
  if (mp->thr_running) {
    mp->thr_stop = 1;
    pthread_join(mp->thr, NULL);
    mp->thr_running = 0;
  }
  mp->thr_stop = 0;
}

static void mp_close_ffmpeg(HfMediaPlayer *mp) {
  if (!mp) return;
  mp_stop_thread(mp);
  if (mp->sws_ctx) { sws_freeContext(mp->sws_ctx); mp->sws_ctx = NULL; }
  if (mp->dec_ctx) { avcodec_free_context(&mp->dec_ctx); mp->dec_ctx = NULL; }
  if (mp->fmt_ctx) { avformat_close_input(&mp->fmt_ctx); mp->fmt_ctx = NULL; }
  if (mp->avio) {
    av_freep(&mp->avio->buffer);
    avio_context_free(&mp->avio);
    mp->avio = NULL;
  }
  if (mp->fp) { fclose_fake(mp->fp); mp->fp = NULL; }
  mp->prepared = 0;
  mp->playing = 0;
  mp->paused = 0;
  mp->vid_stream_idx = -1;
}

HfMediaPlayer *hf_mp_create(int swizzle_bgra, int is_vulkan, int use_external) {
  (void)is_vulkan;
  HfMediaPlayer *mp = (HfMediaPlayer *)calloc(1, sizeof(HfMediaPlayer));
  if (!mp) return NULL;
  mp->magic = HF_MP_MAGIC;
  mp->swizzle_bgra = swizzle_bgra;
  mp->use_external = use_external;
  mp->video_enabled = 1;
  mp->audio_enabled = 1;
  mp->audio_volume = 1.0f;
  mp->vid_stream_idx = -1;
  pthread_mutex_init(&mp->lock, NULL);
  hf_log_printf("[media] Created MediaPlayer14 (swizzle=%d ext=%d)\n", swizzle_bgra, use_external);
  return mp;
}

void hf_mp_reset(HfMediaPlayer *mp) {
  if (!mp) return;
  mp_close_ffmpeg(mp);
  pthread_mutex_lock(&mp->lock);
  mp->src_kind = 0;
  mp->path[0] = '\0';
  mp->slice_off = 0;
  mp->slice_len = 0;
  mp->cur_pos = 0;
  mp->completed = 0;
  mp->res_changed = 0;
  mp->current_pos_ms = 0;
  mp->frame_dirty = 0;
  mp->has_frame = 0;
  mp->first_frame_logged = 0;
  pthread_mutex_unlock(&mp->lock);
}

void hf_mp_destroy(HfMediaPlayer *mp) {
  if (!mp) return;
  mp_close_ffmpeg(mp);
  free(mp->front_buf);
  free(mp->back_buf);
  free(mp->upload_buf);
  pthread_mutex_destroy(&mp->lock);
  hf_log_printf("[media] Released MediaPlayer14\n");
  free(mp);
}

int hf_mp_set_data_source_file(HfMediaPlayer *mp, const char *path, int64_t offset, int64_t length) {
  if (!mp || !path || !path[0]) return 0;
  hf_mp_reset(mp);
  mp_translate_path(path, mp->path, sizeof(mp->path));
  mp->slice_off = (offset > 0) ? offset : 0;
  mp->slice_len = (length > 0) ? length : 0;
  mp->src_kind = 1;
  hf_log_printf("[media] setDataSource file='%s' off=%lld len=%lld\n",
                mp->path, (long long)mp->slice_off, (long long)mp->slice_len);
  return 1;
}

int hf_mp_set_data_source_url(HfMediaPlayer *mp, const char *url) {
  if (!mp || !url || !url[0]) return 0;
  if (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0) {
    hf_log_printf("[media/WARN] Offline port ignoring remote URL: %s\n", url);
    return 0;
  }
  return hf_mp_set_data_source_file(mp, url, 0, 0);
}

int hf_mp_set_data_source_archive(HfMediaPlayer *mp, void *jni_env, void *jobj, int64_t offset, int64_t size) {
  if (!mp || !g_native_read_at) {
    hf_log_printf("[media/WARN] setDataSourceArchive called without nativeReadAt\n");
    return 0;
  }
  hf_mp_reset(mp);
  mp->src_kind = 2;
  mp->jni_env = jni_env;
  mp->jni_obj = jobj;
  mp->slice_off = (offset > 0) ? offset : 0;
  mp->slice_len = (size > 0) ? size : 0;
  hf_log_printf("[media] setDataSourceArchive off=%lld len=%lld\n",
                (long long)mp->slice_off, (long long)mp->slice_len);
  return 1;
}

static int ends_with_ci(const char *hay, size_t hlen, const char *needle, size_t nlen) {
  if (nlen == 0 || hlen < nlen) return 0;
  const char *p = hay + (hlen - nlen);
  for (size_t i = 0; i < nlen; i++) {
    unsigned char a = (unsigned char)p[i];
    unsigned char b = (unsigned char)needle[i];
    if (a >= 'A' && a <= 'Z') a += 32;
    if (b >= 'A' && b <= 'Z') b += 32;
    if (a == '\\') a = '/';
    if (b == '\\') b = '/';
    if (a != b) return 0;
  }
  return 1;
}

static int mp_try_locate_in_obb(const char *orig_path, char *out_obb, size_t out_cap,
                                int64_t *out_off, int64_t *out_len) {
  if (!orig_path || !orig_path[0]) return 0;
  const char *suffix = strstr(orig_path, "Movies/");
  if (!suffix) suffix = strstr(orig_path, "movies/");
  if (!suffix) suffix = orig_path;
  size_t slen = strlen(suffix);
  if (slen == 0) return 0;

  snprintf(out_obb, out_cap, "%s/obb/main.obb.png", hf_root_dir());
  FILE *zf = fopen_fake(out_obb, "rb");
  if (!zf) return 0;

  fseek(zf, 0, SEEK_END);
  long fsz = ftell(zf);
  if (fsz < 22) { fclose_fake(zf); return 0; }
  size_t tail_sz = (fsz > 65536) ? 65536 : (size_t)fsz;
  uint8_t *tail = (uint8_t *)malloc(tail_sz);
  if (!tail) { fclose_fake(zf); return 0; }
  fseek(zf, fsz - (long)tail_sz, SEEK_SET);
  if (fread(tail, 1, tail_sz, zf) != tail_sz) { free(tail); fclose_fake(zf); return 0; }

  long eocd = -1;
  for (long i = (long)tail_sz - 22; i >= 0; i--) {
    if (tail[i] == 0x50 && tail[i+1] == 0x4B && tail[i+2] == 0x05 && tail[i+3] == 0x06) {
      eocd = i;
      break;
    }
  }
  if (eocd < 0) { free(tail); fclose_fake(zf); return 0; }

  uint32_t cd_sz = 0, cd_off = 0;
  memcpy(&cd_sz,  tail + eocd + 12, 4);
  memcpy(&cd_off, tail + eocd + 16, 4);
  free(tail);
  if (cd_sz == 0 || (long)cd_off + (long)cd_sz > fsz) { fclose_fake(zf); return 0; }

  uint8_t *cd = (uint8_t *)malloc(cd_sz);
  if (!cd) { fclose_fake(zf); return 0; }
  fseek(zf, (long)cd_off, SEEK_SET);
  if (fread(cd, 1, cd_sz, zf) != cd_sz) { free(cd); fclose_fake(zf); return 0; }

  int found = 0;
  size_t pos = 0;
  while (pos + 46 <= cd_sz) {
    if (cd[pos] != 0x50 || cd[pos+1] != 0x4B || cd[pos+2] != 0x01 || cd[pos+3] != 0x02) break;
    uint16_t comp = 0, flen = 0, elen = 0, clen = 0;
    uint32_t usz = 0, lhoff = 0;
    memcpy(&comp,  cd + pos + 10, 2);
    memcpy(&usz,   cd + pos + 24, 4);
    memcpy(&flen,  cd + pos + 28, 2);
    memcpy(&elen,  cd + pos + 30, 2);
    memcpy(&clen,  cd + pos + 32, 2);
    memcpy(&lhoff, cd + pos + 42, 4);
    if (pos + 46 + flen > cd_sz) break;
    const char *nm = (const char *)(cd + pos + 46);
    if (comp == 0 && ends_with_ci(nm, flen, suffix, slen)) {
      uint8_t lh[30];
      fseek(zf, (long)lhoff, SEEK_SET);
      if (fread(lh, 1, 30, zf) == 30) {
        uint16_t lfn = 0, lex = 0;
        memcpy(&lfn, lh + 26, 2);
        memcpy(&lex, lh + 28, 2);
        *out_off = (int64_t)lhoff + 30 + lfn + lex;
        *out_len = (int64_t)usz;
        found = 1;
        hf_log_printf("[media] OBB fallback matched '%.*s' -> off=%lld len=%lld\n",
                      (int)flen, nm, (long long)*out_off, (long long)*out_len);
      }
      break;
    }
    pos += 46 + flen + elen + clen;
  }
  free(cd);
  fclose_fake(zf);
  return found;
}

int hf_mp_prepare(HfMediaPlayer *mp) {
  if (!mp || mp->src_kind == 0) return 0;
  if (mp->prepared) return 1;

  uint8_t *io_buf = (uint8_t *)av_malloc(HF_MP_IO_BUF_SIZE);
  if (!io_buf) return 0;

  mp->cur_pos = 0;
  if (mp->src_kind == 1) {
    mp->fp = fopen_fake(mp->path, "rb");
    if (!mp->fp) {
      char obb_path[640];
      int64_t o_off = 0, o_len = 0;
      if (mp_try_locate_in_obb(mp->path, obb_path, sizeof(obb_path), &o_off, &o_len)) {
        snprintf(mp->path, sizeof(mp->path), "%s", obb_path);
        mp->slice_off = o_off;
        mp->slice_len = o_len;
        mp->fp = fopen_fake(mp->path, "rb");
      }
    }
    if (!mp->fp) {
      hf_log_printf("[media/ERR] Cannot open '%s'\n", mp->path);
      av_free(io_buf);
      return 0;
    }
    if (mp->slice_off > 0) fseek(mp->fp, (long)mp->slice_off, SEEK_SET);
    mp->avio = avio_alloc_context(io_buf, HF_MP_IO_BUF_SIZE, 0, mp,
                                  mp_avio_read_file, NULL, mp_avio_seek_file);
  } else {
    mp->avio = avio_alloc_context(io_buf, HF_MP_IO_BUF_SIZE, 0, mp,
                                  mp_avio_read_archive, NULL, mp_avio_seek_archive);
  }
  if (!mp->avio) {
    av_free(io_buf);
    mp_close_ffmpeg(mp);
    return 0;
  }

  mp->fmt_ctx = avformat_alloc_context();
  if (!mp->fmt_ctx) { mp_close_ffmpeg(mp); return 0; }
  mp->fmt_ctx->pb = mp->avio;
  mp->fmt_ctx->flags |= AVFMT_FLAG_CUSTOM_IO;

  if (avformat_open_input(&mp->fmt_ctx, NULL, NULL, NULL) < 0) {
    hf_log_printf("[media/ERR] avformat_open_input failed for '%s'\n", mp->path);
    mp_close_ffmpeg(mp);
    return 0;
  }
  if (avformat_find_stream_info(mp->fmt_ctx, NULL) < 0) {
    hf_log_printf("[media/ERR] avformat_find_stream_info failed\n");
    mp_close_ffmpeg(mp);
    return 0;
  }

  int vidx = -1;
  for (unsigned i = 0; i < mp->fmt_ctx->nb_streams; i++) {
    if (mp->fmt_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
      vidx = (int)i;
      break;
    }
  }
  if (vidx < 0) {
    hf_log_printf("[media/ERR] No video stream found\n");
    mp_close_ffmpeg(mp);
    return 0;
  }

  AVStream *st = mp->fmt_ctx->streams[vidx];
  const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
  if (!codec) {
    hf_log_printf("[media/ERR] No decoder for codec_id=%d\n", (int)st->codecpar->codec_id);
    mp_close_ffmpeg(mp);
    return 0;
  }
  mp->dec_ctx = avcodec_alloc_context3(codec);
  if (!mp->dec_ctx) { mp_close_ffmpeg(mp); return 0; }
  if (avcodec_parameters_to_context(mp->dec_ctx, st->codecpar) < 0) {
    mp_close_ffmpeg(mp);
    return 0;
  }
  mp->dec_ctx->thread_count = 2;
  mp->dec_ctx->skip_loop_filter = AVDISCARD_NONREF;
  if (avcodec_open2(mp->dec_ctx, codec, NULL) < 0) {
    hf_log_printf("[media/ERR] avcodec_open2 failed\n");
    mp_close_ffmpeg(mp);
    return 0;
  }

  int sw = mp->dec_ctx->width;
  int sh = mp->dec_ctx->height;
  int dw = sw, dh = sh;
  if (dw > HF_MP_MAX_W || dh > HF_MP_MAX_H) {
    float sx = (float)HF_MP_MAX_W / (float)dw;
    float sy = (float)HF_MP_MAX_H / (float)dh;
    float s = (sx < sy) ? sx : sy;
    dw = ((int)(dw * s)) & ~1;
    dh = ((int)(dh * s)) & ~1;
  }
  if (dw < 2) dw = 2;
  if (dh < 2) dh = 2;

  enum AVPixelFormat dst_pix = mp->swizzle_bgra ? AV_PIX_FMT_BGRA : AV_PIX_FMT_RGBA;
  mp->sws_ctx = sws_getContext(sw, sh, mp->dec_ctx->pix_fmt,
                               dw, dh, dst_pix,
                               SWS_FAST_BILINEAR, NULL, NULL, NULL);
  if (!mp->sws_ctx) {
    hf_log_printf("[media/ERR] sws_getContext failed (%dx%d -> %dx%d)\n", sw, sh, dw, dh);
    mp_close_ffmpeg(mp);
    return 0;
  }

  size_t need = (size_t)dw * (size_t)dh * 4u;
  if (need != mp->frame_bytes) {
    pthread_mutex_lock(&mp->lock);
    free(mp->front_buf);
    free(mp->back_buf);
    free(mp->upload_buf);
    mp->front_buf  = (uint8_t *)calloc(1, need);
    mp->back_buf   = (uint8_t *)calloc(1, need);
    mp->upload_buf = (uint8_t *)calloc(1, need);
    mp->frame_bytes = need;
    pthread_mutex_unlock(&mp->lock);
  }
  if (!mp->front_buf || !mp->back_buf || !mp->upload_buf) {
    hf_log_printf("[media/ERR] OOM allocating video buffers (%zu B x3)\n", need);
    mp_close_ffmpeg(mp);
    return 0;
  }

  mp->vid_stream_idx = vidx;
  mp->time_base = st->time_base;
  mp->width = dw;
  mp->height = dh;
  mp->duration_ms = (mp->fmt_ctx->duration > 0)
                      ? (int32_t)(mp->fmt_ctx->duration / (AV_TIME_BASE / 1000))
                      : 0;
  double fps = (st->avg_frame_rate.num > 0 && st->avg_frame_rate.den > 0)
                 ? av_q2d(st->avg_frame_rate)
                 : 30.0;
  if (fps < 1.0 || fps > 120.0) fps = 30.0;
  mp->fps = (float)fps;
  mp->prepared = 1;
  mp->res_changed = 1;
  mp->completed = 0;
  mp->current_pos_ms = 0;
  mp->first_frame_logged = 0;

  /* Pre-decode frame 0 synchronously so MediaTexture has valid pixels immediately */
  {
    AVPacket *pkt0 = av_packet_alloc();
    AVFrame  *frm0 = av_frame_alloc();
    int got0 = 0;
    if (pkt0 && frm0) {
      int tries = 0;
      while (!got0 && tries < 64 && av_read_frame(mp->fmt_ctx, pkt0) >= 0) {
        tries++;
        if (pkt0->stream_index == mp->vid_stream_idx) {
          if (avcodec_send_packet(mp->dec_ctx, pkt0) >= 0 &&
              avcodec_receive_frame(mp->dec_ctx, frm0) == 0) {
            uint8_t *dst_data[4] = { mp->front_buf, NULL, NULL, NULL };
            int      dst_line[4] = { mp->width * 4, 0, 0, 0 };
            sws_scale(mp->sws_ctx,
                      (const uint8_t *const *)frm0->data, frm0->linesize,
                      0, mp->dec_ctx->height,
                      dst_data, dst_line);
            mp->has_frame = 1;
            mp->frame_dirty = 1;
            got0 = 1;
          }
        }
        av_packet_unref(pkt0);
      }
      if (!got0 && mp->dec_ctx) {
        avcodec_send_packet(mp->dec_ctx, NULL);
        if (avcodec_receive_frame(mp->dec_ctx, frm0) == 0) {
          uint8_t *dst_data[4] = { mp->front_buf, NULL, NULL, NULL };
          int      dst_line[4] = { mp->width * 4, 0, 0, 0 };
          sws_scale(mp->sws_ctx,
                    (const uint8_t *const *)frm0->data, frm0->linesize,
                    0, mp->dec_ctx->height,
                    dst_data, dst_line);
          mp->has_frame = 1;
          mp->frame_dirty = 1;
          got0 = 1;
        }
      }
      if (got0) {
        hf_log_printf("[media] Pre-decoded frame 0 (%dx%d swizzle=%d)\n", dw, dh, mp->swizzle_bgra);
      }
      av_seek_frame(mp->fmt_ctx, mp->vid_stream_idx, 0, AVSEEK_FLAG_BACKWARD);
      avcodec_flush_buffers(mp->dec_ctx);
    }
    av_packet_free(&pkt0);
    av_frame_free(&frm0);
  }

  hf_log_printf("[media] Prepared %dx%d (src %dx%d) dur=%dms fps=%.2f codec=%s\n",
                dw, dh, sw, sh, mp->duration_ms, mp->fps, codec->name);
  return 1;
}

static void *mp_decode_thread(void *arg) {
  HfMediaPlayer *mp = (HfMediaPlayer *)arg;
  AVPacket *pkt = av_packet_alloc();
  AVFrame  *frm = av_frame_alloc();
  if (!pkt || !frm) {
    av_packet_free(&pkt);
    av_frame_free(&frm);
    return NULL;
  }

  uint64_t wall_t0_ns = armTicksToNs(armGetSystemTick());
  int64_t  first_pts_ms = -1;
  int64_t  frame_interval_ms = (int64_t)(1000.0f / (mp->fps > 1.0f ? mp->fps : 30.0f));
  int64_t  synth_pts_ms = 0;

  while (!mp->thr_stop) {
    if (mp->paused || !mp->playing) {
      svcSleepThread(10000000ULL); /* 10 ms */
      wall_t0_ns = armTicksToNs(armGetSystemTick());
      first_pts_ms = -1;
      continue;
    }

    if (mp->seek_pending) {
      int32_t target = mp->seek_target_ms;
      mp->seek_pending = 0;
      int64_t ts = av_rescale_q((int64_t)target, (AVRational){1, 1000}, mp->time_base);
      av_seek_frame(mp->fmt_ctx, mp->vid_stream_idx, ts, AVSEEK_FLAG_BACKWARD);
      avcodec_flush_buffers(mp->dec_ctx);
      wall_t0_ns = armTicksToNs(armGetSystemTick());
      first_pts_ms = -1;
      synth_pts_ms = target;
      mp->completed = 0;
    }

    int rr = av_read_frame(mp->fmt_ctx, pkt);
    if (rr < 0) {
      if (rr == AVERROR_EOF) {
        if (mp->looping) {
          av_seek_frame(mp->fmt_ctx, mp->vid_stream_idx, 0, AVSEEK_FLAG_BACKWARD);
          avcodec_flush_buffers(mp->dec_ctx);
          wall_t0_ns = armTicksToNs(armGetSystemTick());
          first_pts_ms = -1;
          synth_pts_ms = 0;
          continue;
        } else {
          mp->completed = 1;
          mp->playing = 0;
          hf_log_printf("[media] Playback complete (%dms)\n", mp->current_pos_ms);
          continue;
        }
      }
      svcSleepThread(2000000ULL);
      continue;
    }

    if (pkt->stream_index != mp->vid_stream_idx) {
      av_packet_unref(pkt);
      continue;
    }

    int sr = avcodec_send_packet(mp->dec_ctx, pkt);
    av_packet_unref(pkt);
    if (sr < 0) continue;

    while (!mp->thr_stop && avcodec_receive_frame(mp->dec_ctx, frm) == 0) {
      int64_t pts_ms = synth_pts_ms;
      if (frm->best_effort_timestamp != AV_NOPTS_VALUE) {
        pts_ms = (int64_t)(av_q2d(mp->time_base) * (double)frm->best_effort_timestamp * 1000.0);
        synth_pts_ms = pts_ms + frame_interval_ms;
      } else {
        synth_pts_ms += frame_interval_ms;
      }

      if (first_pts_ms < 0) {
        first_pts_ms = pts_ms;
        wall_t0_ns = armTicksToNs(armGetSystemTick());
      } else {
        int64_t elapsed_ms = (int64_t)((armTicksToNs(armGetSystemTick()) - wall_t0_ns) / 1000000ULL);
        int64_t target_ms = pts_ms - first_pts_ms;
        int64_t wait_ms = target_ms - elapsed_ms;
        if (wait_ms > 2 && wait_ms < 250) {
          svcSleepThread((uint64_t)wait_ms * 1000000ULL);
        } else if (wait_ms < -250) {
          /* Re-sync clock if decoder fell far behind */
          first_pts_ms = pts_ms;
          wall_t0_ns = armTicksToNs(armGetSystemTick());
        } else if (wait_ms < -45 && mp->has_frame) {
          /* Drop late frame before sws_scale to keep motion smooth */
          mp->current_pos_ms = (int32_t)pts_ms;
          continue;
        }
      }

      uint8_t *dst_data[4] = { mp->back_buf, NULL, NULL, NULL };
      int      dst_line[4] = { mp->width * 4, 0, 0, 0 };
      sws_scale(mp->sws_ctx,
                (const uint8_t *const *)frm->data, frm->linesize,
                0, mp->dec_ctx->height,
                dst_data, dst_line);

      pthread_mutex_lock(&mp->lock);
      uint8_t *tmp = mp->front_buf;
      mp->front_buf = mp->back_buf;
      mp->back_buf = tmp;
      mp->has_frame = 1;
      mp->frame_dirty = 1;
      mp->current_pos_ms = (int32_t)pts_ms;
      pthread_mutex_unlock(&mp->lock);
    }
  }

  av_packet_free(&pkt);
  av_frame_free(&frm);
  return NULL;
}

void hf_mp_start(HfMediaPlayer *mp) {
  if (!mp) return;
  if (!mp->prepared && !hf_mp_prepare(mp)) return;
  mp->completed = 0;
  mp->paused = 0;
  mp->playing = 1;
  if (!mp->thr_running) {
    mp->thr_stop = 0;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    if (pthread_create(&mp->thr, &attr, mp_decode_thread, mp) == 0) {
      mp->thr_running = 1;
      hf_log_printf("[media] Started playback (%dx%d loop=%d)\n", mp->width, mp->height, mp->looping);
    } else {
      hf_log_printf("[media/ERR] Failed to spawn decode thread\n");
    }
    pthread_attr_destroy(&attr);
  }
}

void hf_mp_pause(HfMediaPlayer *mp) {
  if (!mp) return;
  mp->paused = 1;
}

void hf_mp_stop(HfMediaPlayer *mp) {
  if (!mp) return;
  mp->playing = 0;
  mp->paused = 0;
  mp_stop_thread(mp);
}

void hf_mp_seek_to(HfMediaPlayer *mp, int32_t pos_ms) {
  if (!mp) return;
  if (pos_ms < 0) pos_ms = 0;
  mp->seek_target_ms = pos_ms;
  mp->seek_pending = 1;
  mp->current_pos_ms = pos_ms;
}

void hf_mp_set_looping(HfMediaPlayer *mp, int looping) {
  if (mp) mp->looping = looping ? 1 : 0;
}
void hf_mp_set_video_enabled(HfMediaPlayer *mp, int enabled) {
  if (mp) mp->video_enabled = enabled ? 1 : 0;
}
void hf_mp_set_audio_enabled(HfMediaPlayer *mp, int enabled) {
  if (mp) mp->audio_enabled = enabled ? 1 : 0;
}
void hf_mp_set_audio_volume(HfMediaPlayer *mp, float vol) {
  if (mp) mp->audio_volume = vol;
}

int32_t hf_mp_get_duration(HfMediaPlayer *mp) { return mp ? mp->duration_ms : 0; }
int32_t hf_mp_get_current_position(HfMediaPlayer *mp) { return mp ? mp->current_pos_ms : 0; }
int32_t hf_mp_get_video_width(HfMediaPlayer *mp) { return mp ? mp->width : 0; }
int32_t hf_mp_get_video_height(HfMediaPlayer *mp) { return mp ? mp->height : 0; }
float   hf_mp_get_frame_rate(HfMediaPlayer *mp) { return mp ? mp->fps : 30.0f; }

int32_t hf_mp_get_external_tex_id(HfMediaPlayer *mp) {
  if (!mp) return 0;
  if (mp->ext_tex_id == 0) {
    GLuint id = 0;
    dk_glGenTextures(1, &id);
    if (id > 0) {
      mp->ext_tex_id = id;
      hf_log_printf("[media] Allocated external GL texture id=%u\n", id);
    }
  }
  return (int32_t)mp->ext_tex_id;
}

int hf_mp_is_looping(HfMediaPlayer *mp) { return mp ? mp->looping : 0; }
int hf_mp_is_playing(HfMediaPlayer *mp) { return mp ? (mp->playing && !mp->paused) : 0; }
int hf_mp_is_prepared(HfMediaPlayer *mp) { return mp ? mp->prepared : 0; }
int hf_mp_is_buffering(HfMediaPlayer *mp) { (void)mp; return 0; }
int hf_mp_did_complete(HfMediaPlayer *mp) { return mp ? mp->completed : 0; }
int hf_mp_did_resolution_change(HfMediaPlayer *mp) {
  if (!mp) return 0;
  int r = mp->res_changed;
  mp->res_changed = 0;
  return r;
}

int hf_mp_get_video_last_frame(HfMediaPlayer *mp, int32_t dest_tex) {
  if (!mp || dest_tex <= 0 || !mp->video_enabled) return 0;
  pthread_mutex_lock(&mp->lock);
  if (!mp->has_frame || !mp->front_buf || !mp->upload_buf || mp->width <= 0 || mp->height <= 0) {
    pthread_mutex_unlock(&mp->lock);
    return 0;
  }
  uint8_t *up = mp->front_buf;
  mp->front_buf = mp->upload_buf;
  mp->upload_buf = up;
  int w = mp->width, h = mp->height;
  mp->tex_alloced = 1;
  mp->tex_w = w;
  mp->tex_h = h;
  mp->frame_dirty = 0;
  int log_first = 0;
  if (!mp->first_frame_logged) {
    mp->first_frame_logged = 1;
    log_first = 1;
  }
  pthread_mutex_unlock(&mp->lock);

  dk_glUploadTexture2DDirect((GLuint)dest_tex, w, h, up);
  if (log_first) {
    hf_log_printf("[media] First frame uploaded to tex=%u (%dx%d)\n", (GLuint)dest_tex, w, h);
  }
  return 1;
}

int hf_mp_get_video_last_frame_data(HfMediaPlayer *mp, void **out_ptr, int64_t *out_cap) {
  if (!mp || !out_ptr || !out_cap) return 0;
  pthread_mutex_lock(&mp->lock);
  if (!mp->has_frame || !mp->front_buf) {
    pthread_mutex_unlock(&mp->lock);
    return 0;
  }
  *out_ptr = mp->front_buf;
  *out_cap = (int64_t)mp->frame_bytes;
  mp->frame_dirty = 0;
  pthread_mutex_unlock(&mp->lock);
  return 1;
}

int hf_mp_update_video_frame(HfMediaPlayer *mp, int32_t ext_tex, HfMpFrameUpdateInfo *out_info) {
  if (!mp || !out_info) return 0;
  memset(out_info, 0, sizeof(*out_info));
  out_info->u_scale = 1.0f;
  out_info->u_offset = 0.0f;
  out_info->v_scale = 1.0f;
  out_info->v_offset = 0.0f;
  int32_t target = (ext_tex > 0) ? ext_tex : (int32_t)mp->ext_tex_id;
  int dirty = 0;
  int need_first = 0;
  pthread_mutex_lock(&mp->lock);
  dirty = mp->frame_dirty;
  need_first = (!mp->first_frame_logged || !mp->tex_alloced) ? 1 : 0;
  out_info->current_pos_ms = mp->current_pos_ms;
  out_info->region_changed = (uint8_t)((mp->res_changed || need_first) ? 1 : 0);
  mp->res_changed = 0;
  pthread_mutex_unlock(&mp->lock);
  if (mp->has_frame) {
    out_info->frame_ready = (uint8_t)((dirty || need_first) ? 1 : 0);
    if (target > 0 && (dirty || need_first)) hf_mp_get_video_last_frame(mp, target);
  }
  return 1;
}
