/* dk_resources.c -- Native Deko3D buffers, VAOs, textures, samplers, FBOs & RBOs. */
#include "dk_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../util.h"

extern int mb_etc2_decode_gl(unsigned gl_fmt, unsigned width, unsigned height,
                             const uint8_t *src, size_t src_size, uint8_t *dst_rgba);

static int is_small_etc2_gl_fmt(GLenum fmt, int w, int h, DkImageFormat *out_dk_fmt) {
  if (w >= 64 && h >= 64) return 0;
  switch (fmt) {
    case 0x8D64 /* GL_ETC1_RGB8_OES */:
    case GL_COMPRESSED_RGB8_ETC2:
    case GL_COMPRESSED_RGBA8_ETC2_EAC:
      *out_dk_fmt = DkImageFormat_RGBA8_Unorm;
      return 1;
    case GL_COMPRESSED_SRGB8_ETC2:
    case GL_COMPRESSED_SRGB8_ALPHA8_ETC2_EAC:
      *out_dk_fmt = DkImageFormat_RGBA8_Unorm_sRGB;
      return 1;
    default:
      return 0;
  }
}

static inline uint32_t align_up32(uint32_t v, uint32_t a) {
  return (v + a - 1u) & ~(a - 1u);
}

/* ---- Format & sampler mappers ------------------------------------------ */
DkImageFormat dkgles_map_format(GLenum internal_fmt, GLenum fmt, GLenum type,
                                DkImageSwizzle swz[4], int *is_comp, int *is_depth,
                                int *need_rgb_expand) {
  swz[0] = DkImageSwizzle_Red;
  swz[1] = DkImageSwizzle_Green;
  swz[2] = DkImageSwizzle_Blue;
  swz[3] = DkImageSwizzle_Alpha;
  *is_comp = 0;
  *is_depth = 0;
  *need_rgb_expand = 0;

  GLenum key = internal_fmt ? internal_fmt : fmt;
  switch (key) {
    /* Compressed formats (Maxwell hardware native!) */
    case GL_COMPRESSED_RGB_S3TC_DXT1_EXT:        *is_comp = 1; return DkImageFormat_RGB_BC1;
    case GL_COMPRESSED_RGBA_S3TC_DXT1_EXT:       *is_comp = 1; return DkImageFormat_RGBA_BC1;
    case GL_COMPRESSED_RGBA_S3TC_DXT3_EXT:       *is_comp = 1; return DkImageFormat_RGBA_BC2;
    case GL_COMPRESSED_RGBA_S3TC_DXT5_EXT:       *is_comp = 1; return DkImageFormat_RGBA_BC3;
    case GL_COMPRESSED_SRGB_S3TC_DXT1_EXT:       *is_comp = 1; return DkImageFormat_RGB_BC1_sRGB;
    case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT1_EXT: *is_comp = 1; return DkImageFormat_RGBA_BC1_sRGB;
    case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT3_EXT: *is_comp = 1; return DkImageFormat_RGBA_BC2_sRGB;
    case GL_COMPRESSED_SRGB_ALPHA_S3TC_DXT5_EXT: *is_comp = 1; return DkImageFormat_RGBA_BC3_sRGB;
    case GL_COMPRESSED_RGBA_BPTC_UNORM_EXT:      *is_comp = 1; return DkImageFormat_RGBA_BC7_Unorm;
    case GL_COMPRESSED_SRGB_ALPHA_BPTC_UNORM_EXT:*is_comp = 1; return DkImageFormat_RGBA_BC7_Unorm_sRGB;
    case 0x8E8E /* GL_COMPRESSED_RGB_BPTC_SIGNED_FLOAT_EXT */:
      *is_comp = 1; return DkImageFormat_RGBA_BC6H_SF16_Float;
    case 0x8E8F /* GL_COMPRESSED_RGB_BPTC_UNSIGNED_FLOAT_EXT */:
      *is_comp = 1; return DkImageFormat_RGBA_BC6H_UF16_Float;
    case 0x8DBB /* GL_COMPRESSED_RED_RGTC1 */:             *is_comp = 1; return DkImageFormat_R_BC4_Unorm;
    case 0x8DBC /* GL_COMPRESSED_SIGNED_RED_RGTC1 */:      *is_comp = 1; return DkImageFormat_R_BC4_Snorm;
    case 0x8DBD /* GL_COMPRESSED_RG_RGTC2 */:              *is_comp = 1; return DkImageFormat_RG_BC5_Unorm;
    case 0x8DBE /* GL_COMPRESSED_SIGNED_RG_RGTC2 */:       *is_comp = 1; return DkImageFormat_RG_BC5_Snorm;
    case 0x8D64 /* GL_ETC1_RGB8_OES */:                    *is_comp = 1; return DkImageFormat_RGB_ETC2;
    case GL_COMPRESSED_RGB8_ETC2:                          *is_comp = 1; return DkImageFormat_RGB_ETC2;
    case GL_COMPRESSED_SRGB8_ETC2:                         *is_comp = 1; return DkImageFormat_RGB_ETC2_sRGB;
    case 0x9276 /* GL_COMPRESSED_RGB8_PUNCHTHROUGH_ALPHA1_ETC2 */:
      *is_comp = 1; return DkImageFormat_RGB_PTA_ETC2;
    case 0x9277 /* GL_COMPRESSED_SRGB8_PUNCHTHROUGH_ALPHA1_ETC2 */:
      *is_comp = 1; return DkImageFormat_RGB_PTA_ETC2_sRGB;
    case GL_COMPRESSED_RGBA8_ETC2_EAC:                     *is_comp = 1; return DkImageFormat_RGBA_ETC2;
    case GL_COMPRESSED_SRGB8_ALPHA8_ETC2_EAC:              *is_comp = 1; return DkImageFormat_RGBA_ETC2_sRGB;
    case 0x9270 /* GL_COMPRESSED_R11_EAC */:               *is_comp = 1; return DkImageFormat_R_ETC2_Unorm;
    case 0x9271 /* GL_COMPRESSED_SIGNED_R11_EAC */:        *is_comp = 1; return DkImageFormat_R_ETC2_Snorm;
    case 0x9272 /* GL_COMPRESSED_RG11_EAC */:              *is_comp = 1; return DkImageFormat_RG_ETC2_Unorm;
    case 0x9273 /* GL_COMPRESSED_SIGNED_RG11_EAC */:       *is_comp = 1; return DkImageFormat_RG_ETC2_Snorm;
    case 0x93B0 /* ASTC 4x4 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_4x4;
    case 0x93B1 /* ASTC 5x4 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_5x4;
    case 0x93B2 /* ASTC 5x5 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_5x5;
    case 0x93B3 /* ASTC 6x5 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_6x5;
    case 0x93B4 /* ASTC 6x6 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_6x6;
    case 0x93B5 /* ASTC 8x5 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x5;
    case 0x93B6 /* ASTC 8x6 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x6;
    case 0x93B7 /* ASTC 8x8 */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x8;
    case 0x93B8 /* ASTC 10x5 */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x5;
    case 0x93B9 /* ASTC 10x6 */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x6;
    case 0x93BA /* ASTC 10x8 */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x8;
    case 0x93BB /* ASTC 10x10 */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x10;
    case 0x93BC /* ASTC 12x10 */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_12x10;
    case 0x93BD /* ASTC 12x12 */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_12x12;
    case 0x93D0 /* ASTC 4x4 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_4x4_sRGB;
    case 0x93D1 /* ASTC 5x4 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_5x4_sRGB;
    case 0x93D2 /* ASTC 5x5 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_5x5_sRGB;
    case 0x93D3 /* ASTC 6x5 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_6x5_sRGB;
    case 0x93D4 /* ASTC 6x6 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_6x6_sRGB;
    case 0x93D5 /* ASTC 8x5 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x5_sRGB;
    case 0x93D6 /* ASTC 8x6 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x6_sRGB;
    case 0x93D7 /* ASTC 8x8 sRGB */:   *is_comp = 1; return DkImageFormat_RGBA_ASTC_8x8_sRGB;
    case 0x93D8 /* ASTC 10x5 sRGB */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x5_sRGB;
    case 0x93D9 /* ASTC 10x6 sRGB */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x6_sRGB;
    case 0x93DA /* ASTC 10x8 sRGB */:  *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x8_sRGB;
    case 0x93DB /* ASTC 10x10 sRGB */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_10x10_sRGB;
    case 0x93DC /* ASTC 12x10 sRGB */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_12x10_sRGB;
    case 0x93DD /* ASTC 12x12 sRGB */: *is_comp = 1; return DkImageFormat_RGBA_ASTC_12x12_sRGB;

    /* Alpha / Luminance legacy GLES2/Unity font atlas formats */
    case GL_ALPHA:
    case 0x803C /* GL_ALPHA8_EXT */:
      swz[0] = DkImageSwizzle_Zero;
      swz[1] = DkImageSwizzle_Zero;
      swz[2] = DkImageSwizzle_Zero;
      swz[3] = DkImageSwizzle_Red;
      return DkImageFormat_R8_Unorm;
    case GL_LUMINANCE:
    case 0x8040 /* GL_LUMINANCE8_EXT */:
      swz[0] = DkImageSwizzle_Red;
      swz[1] = DkImageSwizzle_Red;
      swz[2] = DkImageSwizzle_Red;
      swz[3] = DkImageSwizzle_One;
      return DkImageFormat_R8_Unorm;
    case GL_LUMINANCE_ALPHA:
    case 0x8045 /* GL_LUMINANCE8_ALPHA8_EXT */:
      swz[0] = DkImageSwizzle_Red;
      swz[1] = DkImageSwizzle_Red;
      swz[2] = DkImageSwizzle_Red;
      swz[3] = DkImageSwizzle_Green;
      return DkImageFormat_RG8_Unorm;

    case GL_RED:
    case GL_R8:        return DkImageFormat_R8_Unorm;
    case GL_RG:
    case GL_RG8:       return DkImageFormat_RG8_Unorm;
    case GL_R16F:      return DkImageFormat_R16_Float;
    case GL_R32F:      return DkImageFormat_R32_Float;
    case GL_RG16F:     return DkImageFormat_RG16_Float;
    case GL_RG32F:     return DkImageFormat_RG32_Float;

    case 0x80E1 /* GL_BGRA_EXT */:
      swz[0] = DkImageSwizzle_Blue;
      swz[1] = DkImageSwizzle_Green;
      swz[2] = DkImageSwizzle_Red;
      swz[3] = DkImageSwizzle_Alpha;
      return DkImageFormat_RGBA8_Unorm;
    case GL_RGB:
    case GL_RGB8:
      if (type == GL_UNSIGNED_SHORT_5_6_5) return DkImageFormat_BGR565_Unorm;
      *need_rgb_expand = 1;
      return DkImageFormat_RGBA8_Unorm;
    case 0x8C40 /* GL_SRGB */:
      *need_rgb_expand = 1;
      return DkImageFormat_RGBA8_Unorm_sRGB;
    case 0x8C42 /* GL_SRGB_ALPHA */:
      return DkImageFormat_RGBA8_Unorm_sRGB;
    case GL_SRGB8:
      *need_rgb_expand = 1;
      return DkImageFormat_RGBA8_Unorm_sRGB;
    case GL_RGB565:    return DkImageFormat_BGR565_Unorm;
    case GL_RGBA4:
    case GL_RGB5_A1:
      *need_rgb_expand = 1;
      return DkImageFormat_RGBA8_Unorm;
    case GL_RGB10_A2:  return DkImageFormat_RGB10A2_Unorm;
    case GL_R11F_G11F_B10F:
      return DkImageFormat_RG11B10_Float;
    case 0x8C3D /* GL_RGB9_E5 */:
      swz[3] = DkImageSwizzle_One;
      return DkImageFormat_E5BGR9_Float;
    case GL_SRGB8_ALPHA8: return DkImageFormat_RGBA8_Unorm_sRGB;
    case GL_RGB16F:
      swz[3] = DkImageSwizzle_One;
      return DkImageFormat_RGBA16_Float;
    case GL_RGBA16F:   return DkImageFormat_RGBA16_Float;
    case GL_RGB32F:
      swz[3] = DkImageSwizzle_One;
      return DkImageFormat_RGBA32_Float;
    case GL_RGBA32F:   return DkImageFormat_RGBA32_Float;

    case 0x8232 /* GL_R8UI */:     return DkImageFormat_R8_Uint;
    case 0x8234 /* GL_R16UI */:    return DkImageFormat_R16_Uint;
    case 0x8236 /* GL_R32UI */:    return DkImageFormat_R32_Uint;
    case 0x8238 /* GL_RG8UI */:    return DkImageFormat_RG8_Uint;
    case 0x823A /* GL_RG16UI */:   return DkImageFormat_RG16_Uint;
    case 0x823C /* GL_RG32UI */:   return DkImageFormat_RG32_Uint;
    case 0x8D7C /* GL_RGBA8UI */:  return DkImageFormat_RGBA8_Uint;
    case 0x8D76 /* GL_RGBA16UI */: return DkImageFormat_RGBA16_Uint;
    case 0x8D70 /* GL_RGBA32UI */: return DkImageFormat_RGBA32_Uint;

    case GL_DEPTH_COMPONENT:
    case GL_DEPTH_COMPONENT16:
      *is_depth = 1;
      return DkImageFormat_Z16;
    case GL_DEPTH_COMPONENT24:
      *is_depth = 1;
      return DkImageFormat_Z24X8;
    case GL_DEPTH_COMPONENT32F:
      *is_depth = 1;
      return DkImageFormat_ZF32;
    case GL_DEPTH_STENCIL:
    case GL_DEPTH24_STENCIL8:
    case GL_DEPTH32F_STENCIL8:
      *is_depth = 1;
      return DkImageFormat_Z24S8;

    case GL_RGBA:
    case GL_RGBA8:
    default:
      if (key != GL_RGBA && key != GL_RGBA8 && key != 0) {
        static int n_ufmt;
        if (n_ufmt < 16) {
          n_ufmt++;
          debugPrintf("[dkgles3/WARN] unmapped GL format 0x%x (fmt=0x%x type=0x%x)\n", key, fmt, type);
        }
      }
      if (type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_UNSIGNED_SHORT_5_5_5_1) {
        *need_rgb_expand = 1;
        return DkImageFormat_RGBA8_Unorm;
      }
      if (type == GL_HALF_FLOAT || type == 0x8D61 /* GL_HALF_FLOAT_OES */) return DkImageFormat_RGBA16_Float;
      if (type == GL_FLOAT)                  return DkImageFormat_RGBA32_Float;
      return DkImageFormat_RGBA8_Unorm;
  }
}

void dkgles_get_fmt_metrics(DkImageFormat fmt, uint32_t *out_bw, uint32_t *out_bh, uint32_t *out_bpb) {
  uint32_t bw = 1, bh = 1, bpb = 4;
  switch (fmt) {
    case DkImageFormat_R8_Unorm:
    case DkImageFormat_R8_Snorm:
    case DkImageFormat_R8_Uint:
    case DkImageFormat_R8_Sint:
    case DkImageFormat_S8:
      bpb = 1; break;
    case DkImageFormat_RG8_Unorm:
    case DkImageFormat_RG8_Snorm:
    case DkImageFormat_RG8_Uint:
    case DkImageFormat_RG8_Sint:
    case DkImageFormat_R16_Float:
    case DkImageFormat_R16_Unorm:
    case DkImageFormat_R16_Uint:
    case DkImageFormat_BGR565_Unorm:
    case DkImageFormat_RGB565_Unorm:
    case DkImageFormat_Z16:
      bpb = 2; break;
    case DkImageFormat_RGBA16_Float:
    case DkImageFormat_RGBA16_Uint:
    case DkImageFormat_RG32_Float:
    case DkImageFormat_RG32_Uint:
      bpb = 8; break;
    case DkImageFormat_RGBA32_Float:
    case DkImageFormat_RGBA32_Uint:
      bpb = 16; break;
    case DkImageFormat_RG11B10_Float:
    case DkImageFormat_E5BGR9_Float:
      bpb = 4; break;
    case DkImageFormat_RGB_BC1:
    case DkImageFormat_RGBA_BC1:
    case DkImageFormat_RGB_BC1_sRGB:
    case DkImageFormat_RGBA_BC1_sRGB:
    case DkImageFormat_R_BC4_Unorm:
    case DkImageFormat_R_BC4_Snorm:
    case DkImageFormat_RGB_ETC2:
    case DkImageFormat_RGB_ETC2_sRGB:
    case DkImageFormat_RGB_PTA_ETC2:
    case DkImageFormat_RGB_PTA_ETC2_sRGB:
    case DkImageFormat_R_ETC2_Unorm:
    case DkImageFormat_R_ETC2_Snorm:
      bw = 4; bh = 4; bpb = 8; break;
    case DkImageFormat_RGBA_BC2:
    case DkImageFormat_RGBA_BC3:
    case DkImageFormat_RGBA_BC2_sRGB:
    case DkImageFormat_RGBA_BC3_sRGB:
    case DkImageFormat_RG_BC5_Unorm:
    case DkImageFormat_RG_BC5_Snorm:
    case DkImageFormat_RGBA_BC6H_SF16_Float:
    case DkImageFormat_RGBA_BC6H_UF16_Float:
    case DkImageFormat_RGBA_BC7_Unorm:
    case DkImageFormat_RGBA_BC7_Unorm_sRGB:
    case DkImageFormat_RGBA_ETC2:
    case DkImageFormat_RGBA_ETC2_sRGB:
    case DkImageFormat_RG_ETC2_Unorm:
    case DkImageFormat_RG_ETC2_Snorm:
      bw = 4; bh = 4; bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_4x4:   case DkImageFormat_RGBA_ASTC_4x4_sRGB:   bw = 4;  bh = 4;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_5x4:   case DkImageFormat_RGBA_ASTC_5x4_sRGB:   bw = 5;  bh = 4;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_5x5:   case DkImageFormat_RGBA_ASTC_5x5_sRGB:   bw = 5;  bh = 5;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_6x5:   case DkImageFormat_RGBA_ASTC_6x5_sRGB:   bw = 6;  bh = 5;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_6x6:   case DkImageFormat_RGBA_ASTC_6x6_sRGB:   bw = 6;  bh = 6;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_8x5:   case DkImageFormat_RGBA_ASTC_8x5_sRGB:   bw = 8;  bh = 5;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_8x6:   case DkImageFormat_RGBA_ASTC_8x6_sRGB:   bw = 8;  bh = 6;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_8x8:   case DkImageFormat_RGBA_ASTC_8x8_sRGB:   bw = 8;  bh = 8;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_10x5:  case DkImageFormat_RGBA_ASTC_10x5_sRGB:  bw = 10; bh = 5;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_10x6:  case DkImageFormat_RGBA_ASTC_10x6_sRGB:  bw = 10; bh = 6;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_10x8:  case DkImageFormat_RGBA_ASTC_10x8_sRGB:  bw = 10; bh = 8;  bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_10x10: case DkImageFormat_RGBA_ASTC_10x10_sRGB: bw = 10; bh = 10; bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_12x10: case DkImageFormat_RGBA_ASTC_12x10_sRGB: bw = 12; bh = 10; bpb = 16; break;
    case DkImageFormat_RGBA_ASTC_12x12: case DkImageFormat_RGBA_ASTC_12x12_sRGB: bw = 12; bh = 12; bpb = 16; break;
    default:
      bw = 1; bh = 1; bpb = 4; break;
  }
  if (out_bw) *out_bw = bw;
  if (out_bh) *out_bh = bh;
  if (out_bpb) *out_bpb = bpb;
}

static int fmt_bpp(GLenum fmt, GLenum type) {
  int comps = 4;
  switch (fmt) {
    case GL_ALPHA:
    case GL_LUMINANCE:
    case 0x1901 /* GL_STENCIL_INDEX */:
    case GL_DEPTH_COMPONENT:
    case GL_RED:
    case 0x8D94 /* GL_RED_INTEGER */:
      comps = 1; break;
    case GL_LUMINANCE_ALPHA:
    case GL_DEPTH_STENCIL:
    case GL_RG:
    case 0x8228 /* GL_RG_INTEGER */:
      comps = 2; break;
    case GL_RGB:
    case 0x8D98 /* GL_RGB_INTEGER */:
      comps = 3; break;
    case GL_RGBA:
    case 0x8D99 /* GL_RGBA_INTEGER */:
    case 0x80E1 /* GL_BGRA_EXT */:
    default:
      comps = 4; break;
  }
  switch (type) {
    case GL_UNSIGNED_SHORT_4_4_4_4:
    case GL_UNSIGNED_SHORT_5_5_5_1:
    case GL_UNSIGNED_SHORT_5_6_5: return 2;
    case 0x84FA /* GL_UNSIGNED_INT_24_8 */:
    case 0x8C3Bu /* GL_UNSIGNED_INT_10F_11F_11F_REV */:
    case GL_UNSIGNED_INT_2_10_10_10_REV:
    case GL_INT_2_10_10_10_REV:
    case 0x8C3Eu /* GL_UNSIGNED_INT_5_9_9_9_REV */: return 4;
    case 0x8DAD /* GL_FLOAT_32_UNSIGNED_INT_24_8_REV */: return 8;
    case GL_HALF_FLOAT:
    case 0x8D61 /* GL_HALF_FLOAT_OES */:
    case GL_UNSIGNED_SHORT:
    case GL_SHORT:                return comps * 2;
    case GL_FLOAT:
    case GL_UNSIGNED_INT:
    case GL_INT:                  return comps * 4;
    case GL_UNSIGNED_BYTE:
    case GL_BYTE:
    default:                      return comps;
  }
}

DkCompareOp dkgles_map_cmp(GLenum e) {
  switch (e) {
    case GL_NEVER:    return DkCompareOp_Never;
    case GL_LESS:     return DkCompareOp_Less;
    case GL_EQUAL:    return DkCompareOp_Equal;
    case GL_LEQUAL:   return DkCompareOp_Lequal;
    case GL_GREATER:  return DkCompareOp_Greater;
    case GL_NOTEQUAL: return DkCompareOp_NotEqual;
    case GL_GEQUAL:   return DkCompareOp_Gequal;
    case GL_ALWAYS:
    default:          return DkCompareOp_Always;
  }
}

static DkWrapMode map_wrap(GLenum e) {
  switch (e) {
    case GL_REPEAT:          return DkWrapMode_Repeat;
    case GL_MIRRORED_REPEAT: return DkWrapMode_MirroredRepeat;
    case GL_CLAMP_TO_BORDER: return DkWrapMode_ClampToBorder;
    case GL_CLAMP_TO_EDGE:
    default:                 return DkWrapMode_ClampToEdge;
  }
}

void dkgles_fill_sampler(DkSampler *out, GLenum minf, GLenum magf, GLenum ws, GLenum wt, GLenum wr,
                         GLenum cmode, GLenum cfunc, float aniso,
                         float min_lod, float max_lod, float lod_bias,
                         const float border[4]) {
  dkSamplerDefaults(out);
  out->magFilter = (magf == GL_NEAREST) ? DkFilter_Nearest : DkFilter_Linear;
  switch (minf) {
    case GL_NEAREST:                out->minFilter = DkFilter_Nearest; out->mipFilter = DkMipFilter_None; break;
    case GL_LINEAR:                 out->minFilter = DkFilter_Linear;  out->mipFilter = DkMipFilter_None; break;
    case GL_NEAREST_MIPMAP_NEAREST: out->minFilter = DkFilter_Nearest; out->mipFilter = DkMipFilter_Nearest; break;
    case GL_LINEAR_MIPMAP_NEAREST:  out->minFilter = DkFilter_Linear;  out->mipFilter = DkMipFilter_Nearest; break;
    case GL_NEAREST_MIPMAP_LINEAR:  out->minFilter = DkFilter_Nearest; out->mipFilter = DkMipFilter_Linear; break;
    case GL_LINEAR_MIPMAP_LINEAR:
    default:                        out->minFilter = DkFilter_Linear;  out->mipFilter = DkMipFilter_Linear; break;
  }
  out->wrapMode[0] = map_wrap(ws);
  out->wrapMode[1] = map_wrap(wt);
  out->wrapMode[2] = map_wrap(wr);
  out->lodClampMin = (min_lod > 0.0f) ? min_lod : 0.0f;
  out->lodClampMax = (max_lod >= out->lodClampMin) ? max_lod : out->lodClampMin;
  out->lodBias = lod_bias;
  if (border) {
    for (int i = 0; i < 4; i++) out->borderColor[i].value_f = border[i];
  }
  if (cmode == GL_COMPARE_REF_TO_TEXTURE) {
    out->compareEnable = true;
    out->compareOp = dkgles_map_cmp(cfunc);
  }
  if (aniso >= 1.0f) out->maxAnisotropy = (aniso > 16.0f) ? 16.0f : aniso;
}

/* ---- Buffers ----------------------------------------------------------- */
static DkGlesBuffer *get_buf_for_target(GLenum target) {
  DkGlContext *ctx = dkgles_cur_ctx();
  GLuint id = 0;
  if (target == GL_ARRAY_BUFFER) id = ctx->cur_vbo;
  else if (target == GL_ELEMENT_ARRAY_BUFFER) {
    DkGlesVao *vao = (ctx->cur_vao > 0 && ctx->cur_vao < DK_MAX_VAOS)
                       ? &g_dk.vaos[ctx->cur_vao] : &ctx->default_vao;
    id = vao->ibo;
  } else if (target == GL_UNIFORM_BUFFER) id = ctx->cur_ubo;
  else if (target == 0x88EB /* GL_PIXEL_PACK_BUFFER */) id = ctx->cur_pack_buf;
  else if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */) id = ctx->cur_unpack_buf;
  else if (target == 0x8F36 /* GL_COPY_READ_BUFFER */) id = ctx->cur_copy_read_buf;
  else if (target == 0x8F37 /* GL_COPY_WRITE_BUFFER */) id = ctx->cur_copy_write_buf;
  else if (target == 0x8C8E /* GL_TRANSFORM_FEEDBACK_BUFFER */) id = ctx->cur_tfb_buf;
  else if (target == 0x90D2 /* GL_SHADER_STORAGE_BUFFER */) id = ctx->cur_ssbo_buf;
  else if (target == 0x92C0 /* GL_ATOMIC_COUNTER_BUFFER */) id = ctx->cur_atomic_buf;
  else if (target == 0x8F3F /* GL_DRAW_INDIRECT_BUFFER */ ||
           target == 0x90EE /* GL_DISPATCH_INDIRECT_BUFFER */) id = ctx->cur_indirect_buf;
  else if (target == 0x8C2A /* GL_TEXTURE_BUFFER */) id = ctx->cur_tex_buf;
  if (id == 0 || id >= DK_MAX_BUFFERS || !g_dk.buffers[id].used) return NULL;
  return &g_dk.buffers[id];
}

static void buf_release_shadow(GLuint id, DkGlesBuffer *b) {
  if (!b) return;
  if (b->is_pbo_scratch) {
    if (g_dk.pbo_scratch_owner == id) g_dk.pbo_scratch_owner = 0;
    b->is_pbo_scratch = 0;
    b->cpu_shadow = NULL;
  } else {
    free(b->cpu_shadow);
    b->cpu_shadow = NULL;
  }
}

static int buf_try_claim_pbo_scratch(GLuint bid, DkGlesBuffer *b, uint32_t sz, const void *data, GLenum target) {
  if (!g_dk.pbo_scratch || sz == 0 || sz > DK_PBO_SCRATCH_SIZE) return 0;
  if (g_dk.pbo_scratch_owner != 0 && g_dk.pbo_scratch_owner != bid) {
    GLuint oid = g_dk.pbo_scratch_owner;
    if (oid < DK_MAX_BUFFERS) {
      DkGlesBuffer *owner = &g_dk.buffers[oid];
      if (owner->used && owner->mapped) return 0;
      owner->cpu_shadow = NULL;
      owner->is_pbo_scratch = 0;
      owner->size = 0;
    }
    g_dk.pbo_scratch_owner = 0;
  }
  if (!b->is_pbo_scratch && b->cpu_shadow) {
    free(b->cpu_shadow);
    b->cpu_shadow = NULL;
  }
  b->cpu_shadow = g_dk.pbo_scratch;
  b->is_pbo_scratch = 1;
  b->size = sz;
  g_dk.pbo_scratch_owner = bid;
  if (data) memcpy(b->cpu_shadow, data, sz);
  else if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */) memset(b->cpu_shadow, 0, sz);
  b->dirty = 1;
  b->update_count++;
  b->stage_gpu = 0;
  return 1;
}

static void buf_ensure_cpu_shadow(DkGlesBuffer *b) {
  if (!b || !b->used || b->cpu_shadow || b->size == 0) return;
  if (b->gpu_off == UINT32_MAX || b->gpu_pool >= DK_MAX_DATA_POOLS || !g_dk.data_pools[b->gpu_pool].cpu_base) return;
  uint8_t *nb = (uint8_t *)malloc(b->size);
  if (!nb) return;
  if (b->gpu_copy_frame != 0) {
    if (b->gpu_copy_frame == g_dk.frame_count) {
      dkgles_flush_midframe();
    } else if (g_dk.frame_count <= b->gpu_copy_frame + DK_FB_COUNT && g_dk.queue) {
      dkQueueWaitIdle(g_dk.queue);
    }
    b->gpu_copy_frame = 0;
  }
  memcpy(nb, (const uint8_t *)g_dk.data_pools[b->gpu_pool].cpu_base + b->gpu_off, b->size);
  b->cpu_shadow = nb;
}

void dkgles_buf_ensure_cpu_shadow(DkGlesBuffer *b) {
  buf_ensure_cpu_shadow(b);
}

DkGpuAddr dkgles_get_buffer_gpu(DkGlesBuffer *b) {
  if (!b || !b->used || b->size == 0) return 0;
  if (!b->cpu_shadow) {
    if (!b->dirty && b->gpu_off != UINT32_MAX && b->gpu_cap >= b->size &&
        b->gpu_pool < DK_MAX_DATA_POOLS && g_dk.data_pools[b->gpu_pool].mem) {
      return g_dk.data_pools[b->gpu_pool].gpu_base + b->gpu_off;
    }
    return 0;
  }
  /* Dynamic buffer fast path: stream directly into staging ring (zero barrier!) */
  if (b->update_count >= 2 && b->size <= 512u * 1024u) {
    if (!b->dirty && b->stage_gpu &&
        b->stage_frame == g_dk.frame_count &&
        b->stage_gen == g_dk.flush_gen) {
      return b->stage_gpu;
    }
    uint64_t bt0 = armGetSystemTick();
    DkStageAlloc st = dkgles_staging_alloc(b->size, 256);
    if (st.cpu) {
      memcpy(st.cpu, b->cpu_shadow, b->size);
      b->stage_gpu = st.gpu;
      b->stage_frame = g_dk.frame_count;
      b->stage_gen = g_dk.flush_gen;
      b->dirty = 0;
      g_dk.perf_dyn_bytes += b->size;
      g_dk.perf_buf_ticks += armGetSystemTick() - bt0;
      return st.gpu;
    }
    g_dk.perf_buf_ticks += armGetSystemTick() - bt0;
  }
  /* Static / large buffer path */
  if (b->dirty || b->gpu_off == UINT32_MAX || b->gpu_cap < b->size) {
    uint64_t bt0 = armGetSystemTick();
    int newly_alloced = 0;
    if (b->gpu_off == UINT32_MAX || b->gpu_cap < b->size) {
      if (b->gpu_off != UINT32_MAX) dkgles_defer_data_free(b->gpu_pool, b->gpu_off);
      uint32_t cap = align_up32(b->size, 256);
      b->gpu_pool = 0;
      b->gpu_off = dkgles_data_alloc(cap, 256, &b->gpu_pool);
      b->gpu_cap = (b->gpu_off != UINT32_MAX) ? cap : 0;
      newly_alloced = 1;
    }
    if (b->gpu_off == UINT32_MAX) { g_dk.perf_buf_ticks += armGetSystemTick() - bt0; return 0; }
    if (newly_alloced && b->update_count == 1) {
      /* Freshly allocated static buffer: write directly to CPU-mapped pool (zero staging copy/wait). */
      memcpy((uint8_t *)g_dk.data_pools[b->gpu_pool].cpu_base + b->gpu_off,
             b->cpu_shadow, b->size);
      b->gpu_copy_frame = 0;
      g_dk.xfer_dirty |= DK_XFER_BUF;
    } else {
      DkStageAlloc st = dkgles_staging_alloc(b->size, 256);
      if (st.cpu) {
        memcpy(st.cpu, b->cpu_shadow, b->size);
        if (g_dk.draws_since_barrier) {
          dkgles_barrier(DkBarrier_Fragments, 0);
          g_dk.draws_since_barrier = 0;
        }
        dkCmdBufCopyBuffer(g_dk.cmdbuf, st.gpu,
                           g_dk.data_pools[b->gpu_pool].gpu_base + b->gpu_off, b->size);
        b->gpu_copy_frame = g_dk.frame_count;
        g_dk.xfer_dirty |= DK_XFER_BUF;
      } else {
        memcpy((uint8_t *)g_dk.data_pools[b->gpu_pool].cpu_base + b->gpu_off,
               b->cpu_shadow, b->size);
        b->gpu_copy_frame = 0;
        g_dk.xfer_dirty |= DK_XFER_BUF;
      }
    }
    memset(g_dk.bound_vs_ubos, 0, sizeof(g_dk.bound_vs_ubos));
    memset(g_dk.bound_vs_ubo_sz, 0, sizeof(g_dk.bound_vs_ubo_sz));
    memset(g_dk.bound_fs_ubos, 0, sizeof(g_dk.bound_fs_ubos));
    memset(g_dk.bound_fs_ubo_sz, 0, sizeof(g_dk.bound_fs_ubo_sz));
    b->dirty = 0;
    if (b->update_count == 1 && !b->mapped && !b->is_pbo_scratch && b->size >= 4096u && b->gpu_copy_frame == 0) {
      free(b->cpu_shadow);
      b->cpu_shadow = NULL;
    }
    g_dk.perf_buf_ticks += armGetSystemTick() - bt0;
  }
  return g_dk.data_pools[b->gpu_pool].gpu_base + b->gpu_off;
}

void dkgles_sync_buffer_gpu(DkGlesBuffer *b) {
  (void)dkgles_get_buffer_gpu(b);
}

void dk_glGenBuffers(GLsizei n, GLuint *buffers) {
  if (!buffers) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (GLuint k = 1; k < DK_MAX_BUFFERS; k++) {
      if (!g_dk.buffers[k].used) {
        memset(&g_dk.buffers[k], 0, sizeof(g_dk.buffers[k]));
        g_dk.buffers[k].used = 1;
        g_dk.buffers[k].gpu_off = UINT32_MAX;
        id = k;
        break;
      }
    }
    buffers[i] = id;
    if (id == 0) {
      static int n_bf;
      if (!n_bf) { n_bf = 1; debugPrintf("[dkgles3] WARN: buffer table FULL (DK_MAX_BUFFERS=%d)\n", DK_MAX_BUFFERS); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteBuffers(GLsizei n, const GLuint *buffers) {
  if (!buffers) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = buffers[i];
    if (id == 0 || id >= DK_MAX_BUFFERS) continue;
    DkGlesBuffer *b = &g_dk.buffers[id];
    if (b->gpu_off != UINT32_MAX) dkgles_defer_data_free(b->gpu_pool, b->gpu_off);
    buf_release_shadow(id, b);
    memset(b, 0, sizeof(*b));
    b->gpu_off = UINT32_MAX;
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      DkGlContext *ctx = &g_dk.contexts[ci];
      if (!ctx->used) continue;
      if (ctx->cur_vbo == id) ctx->cur_vbo = 0;
      if (ctx->cur_ubo == id) ctx->cur_ubo = 0;
      if (ctx->cur_pack_buf == id) ctx->cur_pack_buf = 0;
      if (ctx->cur_unpack_buf == id) ctx->cur_unpack_buf = 0;
      if (ctx->cur_copy_read_buf == id) ctx->cur_copy_read_buf = 0;
      if (ctx->cur_copy_write_buf == id) ctx->cur_copy_write_buf = 0;
      if (ctx->cur_tfb_buf == id) ctx->cur_tfb_buf = 0;
      if (ctx->cur_ssbo_buf == id) ctx->cur_ssbo_buf = 0;
      if (ctx->cur_atomic_buf == id) ctx->cur_atomic_buf = 0;
      if (ctx->cur_indirect_buf == id) ctx->cur_indirect_buf = 0;
      if (ctx->cur_tex_buf == id) ctx->cur_tex_buf = 0;
      for (int u = 0; u < DK_MAX_UBO_BINDINGS; u++) {
        if (ctx->ubo_bindings[u].buf == id) {
          ctx->ubo_bindings[u].buf = 0;
          ctx->ubo_bindings[u].offset = 0;
          ctx->ubo_bindings[u].size = 0;
        }
      }
    }
  }
  DK_UNLOCK();
}

void dk_glBindBuffer(GLenum target, GLuint buffer) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (target == GL_ARRAY_BUFFER) ctx->cur_vbo = buffer;
  else if (target == GL_ELEMENT_ARRAY_BUFFER) {
    DK_LOCK();
    DkGlesVao *vao = (ctx->cur_vao > 0 && ctx->cur_vao < DK_MAX_VAOS)
                       ? &g_dk.vaos[ctx->cur_vao] : &ctx->default_vao;
    vao->ibo = buffer;
    DK_UNLOCK();
  } else if (target == GL_UNIFORM_BUFFER) ctx->cur_ubo = buffer;
  else if (target == 0x88EB /* GL_PIXEL_PACK_BUFFER */) ctx->cur_pack_buf = buffer;
  else if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */) ctx->cur_unpack_buf = buffer;
  else if (target == 0x8F36 /* GL_COPY_READ_BUFFER */) ctx->cur_copy_read_buf = buffer;
  else if (target == 0x8F37 /* GL_COPY_WRITE_BUFFER */) ctx->cur_copy_write_buf = buffer;
  else if (target == 0x8C8E /* GL_TRANSFORM_FEEDBACK_BUFFER */) ctx->cur_tfb_buf = buffer;
  else if (target == 0x90D2 /* GL_SHADER_STORAGE_BUFFER */) ctx->cur_ssbo_buf = buffer;
  else if (target == 0x92C0 /* GL_ATOMIC_COUNTER_BUFFER */) ctx->cur_atomic_buf = buffer;
  else if (target == 0x8F3F /* GL_DRAW_INDIRECT_BUFFER */ ||
           target == 0x90EE /* GL_DISPATCH_INDIRECT_BUFFER */) ctx->cur_indirect_buf = buffer;
  else if (target == 0x8C2A /* GL_TEXTURE_BUFFER */) ctx->cur_tex_buf = buffer;
  else {
    static int n_unk;
    if (n_unk < 5) { n_unk++; debugPrintf("[dkgles3] WARN: unknown BindBuffer target=0x%x\n", target); }
  }
}

void dk_glBindBufferBase(GLenum target, GLuint index, GLuint buffer) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (target == GL_UNIFORM_BUFFER && index < DK_MAX_UBO_BINDINGS) {
    ctx->ubo_bindings[index].buf = buffer;
    ctx->ubo_bindings[index].offset = 0;
    ctx->ubo_bindings[index].size = 0;
  }
  dk_glBindBuffer(target, buffer);
}

void dk_glBindBufferRange(GLenum target, GLuint index, GLuint buffer, GLintptr offset, GLsizeiptr size) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (target == GL_UNIFORM_BUFFER && index < DK_MAX_UBO_BINDINGS) {
    ctx->ubo_bindings[index].buf = buffer;
    ctx->ubo_bindings[index].offset = (offset > 0) ? (uint32_t)offset : 0u;
    ctx->ubo_bindings[index].size = (size > 0) ? (uint32_t)size : 0u;
  }
  dk_glBindBuffer(target, buffer);
}

void dk_glBufferData(GLenum target, GLsizeiptr size, const void *data, GLenum usage) {
  (void)usage;
  DK_LOCK();
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  DkGlesBuffer *b = get_buf_for_target(target);
  if (b && size >= 0) {
    GLuint bid = (GLuint)(b - g_dk.buffers);
    uint32_t sz = (uint32_t)size;
    if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */ || target == 0x88EB /* GL_PIXEL_PACK_BUFFER */) {
      b->is_pbo = 1;
    }
    if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */ && sz >= (512u << 10) && sz <= DK_PBO_SCRATCH_SIZE) {
      if (buf_try_claim_pbo_scratch(bid, b, sz, data, target)) {
        DK_UNLOCK();
        return;
      }
    }
    if (sz != b->size || !b->cpu_shadow) {
      if (b->is_pbo_scratch) {
        buf_release_shadow(bid, b);
      }
      uint8_t *nb = (uint8_t *)realloc(b->cpu_shadow, sz ? sz : 1);
      if (!nb) {
        extern void hf_mmap_drain_cache(void) __attribute__((weak));
        extern void dkgles_emergency_reclaim(void) __attribute__((weak));
        if (hf_mmap_drain_cache) hf_mmap_drain_cache();
        if (dkgles_emergency_reclaim) dkgles_emergency_reclaim();
        nb = (uint8_t *)realloc(b->cpu_shadow, sz ? sz : 1);
      }
      if (nb) {
        b->cpu_shadow = nb;
        b->size = sz;
        if (data && sz > 0) memcpy(b->cpu_shadow, data, sz);
        else if (!data && sz > 0 && target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */) {
          memset(b->cpu_shadow, 0, sz);
        }
        b->dirty = 1;
        b->update_count++;
        b->stage_gpu = 0;
      } else if (target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */ &&
                 buf_try_claim_pbo_scratch(bid, b, sz, data, target)) {
        /* Fallback to dedicated 4 MB scratch so glMapBufferRange never returns NULL. */
      } else {
        static int s_bdo_oom = 0;
        if (s_bdo_oom < 8) {
          s_bdo_oom++;
          debugPrintf("[dkgles3/ERR] BufferData OOM tgt=0x%x sz=%u\n", target, sz);
        }
      }
    } else {
      if (data && sz > 0) memcpy(b->cpu_shadow, data, sz);
      else if (!data && sz > 0 && target == 0x88EC /* GL_PIXEL_UNPACK_BUFFER */) {
        memset(b->cpu_shadow, 0, sz);
      }
      b->dirty = 1;
      b->update_count++;
      b->stage_gpu = 0;
    }
  }
  DK_UNLOCK();
}

void dk_glBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, const void *data) {
  DK_LOCK();
  DkGlesBuffer *b = get_buf_for_target(target);
  if (b) {
    buf_ensure_cpu_shadow(b);
    if (b->cpu_shadow && data && offset >= 0 && size > 0 && (uint32_t)(offset + size) <= b->size) {
      memcpy(b->cpu_shadow + offset, data, (size_t)size);
      b->dirty = 1;
      b->update_count++;
      b->stage_gpu = 0;
    }
  }
  DK_UNLOCK();
}

void *dk_glMapBufferRange(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access) {
  DK_LOCK();
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  void *ret = NULL;
  DkGlesBuffer *b = get_buf_for_target(target);
  if (b) {
    buf_ensure_cpu_shadow(b);
    if (b->cpu_shadow && offset >= 0 && length > 0 && (uint32_t)(offset + length) <= b->size) {
      b->mapped = 1;
      b->map_off = (uint32_t)offset;
      b->map_len = (uint32_t)length;
      b->map_access = access;
      ret = b->cpu_shadow + offset;
    } else {
      g_dk.perf_gl_drops++;
      static int s_mbr_drop = 0;
      if (s_mbr_drop < 16) {
        s_mbr_drop++;
        debugPrintf("[dkgles3/DROP] MapBufferRange NULL tgt=0x%x off=%ld len=%ld sz=%u shadow=%d\n",
                    target, (long)offset, (long)length, b->size, b->cpu_shadow != NULL);
      }
    }
  }
  DK_UNLOCK();
  return ret;
}

void *dk_glMapBufferOES(GLenum target, GLenum access) {
  DK_LOCK();
  DkGlesBuffer *b = get_buf_for_target(target);
  uint32_t sz = b ? b->size : 0;
  DK_UNLOCK();
  if (sz == 0) return NULL;
  GLbitfield bits = 0x0003u /* GL_MAP_READ_BIT | GL_MAP_WRITE_BIT */;
  if (access == 0x88B8u /* GL_READ_ONLY */) bits = 0x0001u /* GL_MAP_READ_BIT */;
  else if (access == 0x88B9u /* GL_WRITE_ONLY */) bits = 0x0002u /* GL_MAP_WRITE_BIT */;
  return dk_glMapBufferRange(target, 0, (GLsizeiptr)sz, bits);
}

void dk_glFlushMappedBufferRange(GLenum target, GLintptr offset, GLsizeiptr length) {
  (void)offset; (void)length;
  DK_LOCK();
  DkGlesBuffer *b = get_buf_for_target(target);
  if (b) { b->dirty = 1; b->update_count++; b->stage_gpu = 0; }
  DK_UNLOCK();
}

GLboolean dk_glUnmapBuffer(GLenum target) {
  DK_LOCK();
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  GLboolean ret = GL_FALSE;
  DkGlesBuffer *b = get_buf_for_target(target);
  if (b) {
    b->mapped = 0;
    b->dirty = 1;
    b->update_count++;
    b->stage_gpu = 0;
    ret = GL_TRUE;
  }
  DK_UNLOCK();
  return ret;
}

void dk_glCopyBufferSubData(GLenum rt, GLenum wt, GLintptr ro, GLintptr wo, GLsizeiptr sz) {
  DK_LOCK();
  DkGlesBuffer *src = get_buf_for_target(rt);
  DkGlesBuffer *dst = get_buf_for_target(wt);
  if (src && dst && sz > 0) {
    buf_ensure_cpu_shadow(src);
    buf_ensure_cpu_shadow(dst);
    if (src->cpu_shadow && dst->cpu_shadow &&
        (uint32_t)(ro + sz) <= src->size && (uint32_t)(wo + sz) <= dst->size) {
      memcpy(dst->cpu_shadow + wo, src->cpu_shadow + ro, (size_t)sz);
      dst->dirty = 1;
      dst->update_count++;
      dst->stage_gpu = 0;
    }
  }
  DK_UNLOCK();
}

/* ---- VAOs & Vertex Attribs --------------------------------------------- */
static DkGlesVao *cur_vao_ptr(void) {
  DkGlContext *ctx = dkgles_cur_ctx();
  return (ctx->cur_vao > 0 && ctx->cur_vao < DK_MAX_VAOS && g_dk.vaos[ctx->cur_vao].used)
           ? &g_dk.vaos[ctx->cur_vao] : &ctx->default_vao;
}

void dk_glGenVertexArrays(GLsizei n, GLuint *arrays) {
  if (!arrays) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (GLuint k = 1; k < DK_MAX_VAOS; k++) {
      if (!g_dk.vaos[k].used) {
        memset(&g_dk.vaos[k], 0, sizeof(g_dk.vaos[k]));
        g_dk.vaos[k].used = 1;
        id = k;
        break;
      }
    }
    arrays[i] = id;
    if (id == 0) {
      static int n_vf;
      if (!n_vf) { n_vf = 1; debugPrintf("[dkgles3] WARN: VAO table FULL (DK_MAX_VAOS=%d)\n", DK_MAX_VAOS); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteVertexArrays(GLsizei n, const GLuint *arrays) {
  if (!arrays) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = arrays[i];
    if (id == 0 || id >= DK_MAX_VAOS) continue;
    memset(&g_dk.vaos[id], 0, sizeof(g_dk.vaos[id]));
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      if (g_dk.contexts[ci].used && g_dk.contexts[ci].cur_vao == id)
        g_dk.contexts[ci].cur_vao = 0;
    }
  }
  DK_UNLOCK();
}

void dk_glBindVertexArray(GLuint array) {
  if (array < DK_MAX_VAOS) dkgles_cur_ctx()->cur_vao = array;
}

GLboolean dk_glIsVertexArray(GLuint array) {
  DK_LOCK();
  GLboolean r = (array > 0 && array < DK_MAX_VAOS && g_dk.vaos[array].used) ? GL_TRUE : GL_FALSE;
  DK_UNLOCK();
  return r;
}

void dk_glEnableVertexAttribArray(GLuint index) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  DkGlesVao *vao = cur_vao_ptr();
  vao->attribs[index].enabled = 1;
  vao->enabled_mask |= (uint16_t)(1u << index);
  DK_UNLOCK();
}

void dk_glDisableVertexAttribArray(GLuint index) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  DkGlesVao *vao = cur_vao_ptr();
  vao->attribs[index].enabled = 0;
  vao->enabled_mask &= (uint16_t)~(1u << index);
  DK_UNLOCK();
}

void dk_glVertexAttribPointer(GLuint index, GLint size, GLenum type, GLboolean normalized,
                              GLsizei stride, const void *pointer) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesVao *vao = cur_vao_ptr();
  DkVtxAttrib *a = &vao->attribs[index];
  a->size = size;
  a->type = type;
  a->normalized = normalized;
  a->stride = stride;
  a->pointer = pointer;
  a->vbo = ctx->cur_vbo;
  a->is_int = 0;
  a->use_binding = 0;
  if (ctx->cur_vbo != 0) vao->vbo_mask |= (uint16_t)(1u << index);
  else vao->vbo_mask &= (uint16_t)~(1u << index);
  DK_UNLOCK();
}

void dk_glVertexAttribIPointer(GLuint index, GLint size, GLenum type, GLsizei stride, const void *pointer) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesVao *vao = cur_vao_ptr();
  DkVtxAttrib *a = &vao->attribs[index];
  a->size = size;
  a->type = type;
  a->normalized = GL_FALSE;
  a->stride = stride;
  a->pointer = pointer;
  a->vbo = ctx->cur_vbo;
  a->is_int = 1;
  a->use_binding = 0;
  if (ctx->cur_vbo != 0) vao->vbo_mask |= (uint16_t)(1u << index);
  else vao->vbo_mask &= (uint16_t)~(1u << index);
  DK_UNLOCK();
}

void dk_glVertexAttribDivisor(GLuint index, GLuint divisor) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  cur_vao_ptr()->attribs[index].divisor = divisor;
  DK_UNLOCK();
}

void dk_glVertexAttrib4f(GLuint index, GLfloat x, GLfloat y, GLfloat z, GLfloat w) {
  if (index >= DK_MAX_ATTRIBS) return;
  DK_LOCK();
  g_dk.default_attribs[index][0] = x;
  g_dk.default_attribs[index][1] = y;
  g_dk.default_attribs[index][2] = z;
  g_dk.default_attribs[index][3] = w;
  g_dk.default_attr_gpu[index] = 0;
  DK_UNLOCK();
}

void dk_glVertexAttrib4fv(GLuint index, const GLfloat *v) {
  if (index >= DK_MAX_ATTRIBS || !v) return;
  DK_LOCK();
  memcpy(g_dk.default_attribs[index], v, 16);
  g_dk.default_attr_gpu[index] = 0;
  DK_UNLOCK();
}

void dk_glGetVertexAttribiv(GLuint index, GLenum pname, GLint *params) {
  if (!params || index >= DK_MAX_ATTRIBS) return;
  (void)pname;
  *params = 0;
}

/* ---- Textures & Samplers ----------------------------------------------- */
static int is_cube_target(GLenum target) {
  return target == GL_TEXTURE_CUBE_MAP ||
         (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X &&
          target < GL_TEXTURE_CUBE_MAP_POSITIVE_X + 6);
}

static uint16_t cube_face_layer(GLenum target) {
  if (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X &&
      target < GL_TEXTURE_CUBE_MAP_POSITIVE_X + 6)
    return (uint16_t)(target - GL_TEXTURE_CUBE_MAP_POSITIVE_X);
  return 0;
}

static DkGlesTexture *bound_tex_ptr(GLenum target) {
  DkGlContext *ctx = dkgles_cur_ctx();
  uint32_t u = (ctx->active_tex_unit < DK_MAX_TEX_UNITS) ? ctx->active_tex_unit : 0;
  GLuint id = 0;
  if (is_cube_target(target))
    id = ctx->bound_tex_cube[u];
  else if (target == GL_TEXTURE_2D_ARRAY)
    id = ctx->bound_tex_2d_array[u];
  else if (target == GL_TEXTURE_3D)
    id = ctx->bound_tex_3d[u];
  else if (target == 0x8C2Au /* GL_TEXTURE_BUFFER */)
    id = ctx->bound_tex_buffer[u];
  else if (target == GL_TEXTURE_2D || target == 0x8D65u /* GL_TEXTURE_EXTERNAL_OES */)
    id = ctx->bound_tex_2d[u];
  else
    return NULL;
  if (id == 0 || id >= DK_MAX_TEXTURES || !g_dk.textures[id].used) return NULL;
  return &g_dk.textures[id];
}

DkImageFormat dkgles_strip_srgb_fmt(DkImageFormat fmt) {
  switch (fmt) {
    case DkImageFormat_RGBX8_Unorm_sRGB:     return DkImageFormat_RGBX8_Unorm;
    case DkImageFormat_RGBA8_Unorm_sRGB:     return DkImageFormat_RGBA8_Unorm;
    case DkImageFormat_BGRX8_Unorm_sRGB:     return DkImageFormat_BGRX8_Unorm;
    case DkImageFormat_BGRA8_Unorm_sRGB:     return DkImageFormat_BGRA8_Unorm;
    case DkImageFormat_RGB_BC1_sRGB:         return DkImageFormat_RGB_BC1;
    case DkImageFormat_RGBA_BC1_sRGB:        return DkImageFormat_RGBA_BC1;
    case DkImageFormat_RGBA_BC2_sRGB:        return DkImageFormat_RGBA_BC2;
    case DkImageFormat_RGBA_BC3_sRGB:        return DkImageFormat_RGBA_BC3;
    case DkImageFormat_RGBA_BC7_Unorm_sRGB:  return DkImageFormat_RGBA_BC7_Unorm;
    case DkImageFormat_RGB_ETC2_sRGB:        return DkImageFormat_RGB_ETC2;
    case DkImageFormat_RGB_PTA_ETC2_sRGB:    return DkImageFormat_RGB_PTA_ETC2;
    case DkImageFormat_RGBA_ETC2_sRGB:       return DkImageFormat_RGBA_ETC2;
    case DkImageFormat_RGBA_ASTC_4x4_sRGB:   return DkImageFormat_RGBA_ASTC_4x4;
    case DkImageFormat_RGBA_ASTC_5x4_sRGB:   return DkImageFormat_RGBA_ASTC_5x4;
    case DkImageFormat_RGBA_ASTC_5x5_sRGB:   return DkImageFormat_RGBA_ASTC_5x5;
    case DkImageFormat_RGBA_ASTC_6x5_sRGB:   return DkImageFormat_RGBA_ASTC_6x5;
    case DkImageFormat_RGBA_ASTC_6x6_sRGB:   return DkImageFormat_RGBA_ASTC_6x6;
    case DkImageFormat_RGBA_ASTC_8x5_sRGB:   return DkImageFormat_RGBA_ASTC_8x5;
    case DkImageFormat_RGBA_ASTC_8x6_sRGB:   return DkImageFormat_RGBA_ASTC_8x6;
    case DkImageFormat_RGBA_ASTC_8x8_sRGB:   return DkImageFormat_RGBA_ASTC_8x8;
    case DkImageFormat_RGBA_ASTC_10x5_sRGB:  return DkImageFormat_RGBA_ASTC_10x5;
    case DkImageFormat_RGBA_ASTC_10x6_sRGB:  return DkImageFormat_RGBA_ASTC_10x6;
    case DkImageFormat_RGBA_ASTC_10x8_sRGB:  return DkImageFormat_RGBA_ASTC_10x8;
    case DkImageFormat_RGBA_ASTC_10x10_sRGB: return DkImageFormat_RGBA_ASTC_10x10;
    case DkImageFormat_RGBA_ASTC_12x10_sRGB: return DkImageFormat_RGBA_ASTC_12x10;
    case DkImageFormat_RGBA_ASTC_12x12_sRGB: return DkImageFormat_RGBA_ASTC_12x12;
    default:                                 return fmt;
  }
}

int dkgles_is_srgb_fmt(DkImageFormat fmt) {
  return dkgles_strip_srgb_fmt(fmt) != fmt;
}

void dkgles_flush_texture_desc(DkGlesTexture *t) {
  if (!t || !t->used || !t->has_storage) return;
  DkImageView sv = t->dk_view;
  if (t->desc_skip_srgb) {
    sv.format = dkgles_strip_srgb_fmt(t->dk_fmt);
  }
  dkgles_update_image_desc(t->desc_idx, &sv);
}

static inline int is_astc_dk_fmt(DkImageFormat fmt) {
  return (fmt >= DkImageFormat_RGBA_ASTC_4x4 &&
          fmt <= DkImageFormat_RGBA_ASTC_12x12_sRGB);
}

/* Tegra X1 GM20B workaround: avoid hardware trilinear mip blending & aniso on non-4x4 ASTC blocks. */
static GLenum clamp_non4x4_astc_minf(const DkGlesTexture *t, GLenum minf, float *io_aniso) {
  if (!t || !t->used || !t->is_compressed) return minf;
  uint32_t bw = 1, bh = 1, bpb = 4;
  dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &bpb);
  if (bw != 4 || bh != 4) {
    if (io_aniso) *io_aniso = 1.0f;
    if (minf == GL_LINEAR_MIPMAP_LINEAR) return GL_LINEAR_MIPMAP_NEAREST;
    if (minf == GL_NEAREST_MIPMAP_LINEAR) return GL_NEAREST_MIPMAP_NEAREST;
  }
  return minf;
}

uint32_t dkgles_sampler_slot_for(DkGlesTexture *t, DkGlesSamplerObj *so) {
  int mip_drop = (t && t->has_storage) ? (int)t->mip_drop : 0;
  int adj_base = (t && t->base_level > mip_drop) ? (t->base_level - mip_drop) : 0;
  int mip_shift = (t && t->has_storage && (int)t->dk_view.mipLevelOffset > adj_base)
                    ? ((int)t->dk_view.mipLevelOffset - adj_base) : 0;
  int total_shift = mip_shift + mip_drop;
  if (so && so->used) {
    float aniso = so->max_aniso;
    GLenum minf = clamp_non4x4_astc_minf(t, so->min_filter, &aniso);
    if (total_shift != 0 || minf != so->min_filter || aniso != so->max_aniso) {
      float adj_min_lod = (so->min_lod > -500.0f) ? (so->min_lod - (float)total_shift) : so->min_lod;
      if (so->min_lod > -500.0f && adj_min_lod < 0.0f) adj_min_lod = 0.0f;
      float adj_max_lod = (so->max_lod >= 500.0f) ? so->max_lod : (so->max_lod - (float)total_shift);
      if (adj_max_lod < 0.0f) adj_max_lod = 0.0f;
      return dkgles_intern_sampler(minf, so->mag_filter, so->wrap_s, so->wrap_t, so->wrap_r,
                                   so->compare_mode, so->compare_func, aniso,
                                   adj_min_lod, adj_max_lod, so->lod_bias, so->border_color);
    }
    if (so->dirty) {
      so->samp_idx = dkgles_intern_sampler(so->min_filter, so->mag_filter, so->wrap_s, so->wrap_t, so->wrap_r,
                                           so->compare_mode, so->compare_func, so->max_aniso,
                                           so->min_lod, so->max_lod, so->lod_bias, so->border_color);
      so->dirty = 0;
    }
    return so->samp_idx;
  }
  if (!t || !t->used) return 0;
  if (t->samp_dirty) {
    float aniso = t->max_aniso;
    GLenum minf = clamp_non4x4_astc_minf(t, t->min_filter, &aniso);
    float adj_min_lod = (t->min_lod > -500.0f) ? (t->min_lod - (float)total_shift) : t->min_lod;
    if (t->min_lod > -500.0f && adj_min_lod < 0.0f) adj_min_lod = 0.0f;
    float adj_max_lod = (t->max_lod >= 500.0f) ? t->max_lod : (t->max_lod - (float)total_shift);
    if (adj_max_lod < 0.0f) adj_max_lod = 0.0f;
    t->samp_idx = dkgles_intern_sampler(minf, t->mag_filter, t->wrap_s, t->wrap_t, t->wrap_r,
                                        t->compare_mode, t->compare_func, aniso,
                                        adj_min_lod, adj_max_lod, t->lod_bias, t->border_color);
    t->samp_dirty = 0;
  }
  return t->samp_idx;
}

int dkgles_tex_apply_mip_range(DkGlesTexture *t) {
  if (!t || !t->has_storage || t->levels < 1) return 0;
  int b = t->base_level - (int)t->mip_drop;
  if (b < 0) b = 0;
  if (b >= t->levels) b = t->levels - 1;
  int m = t->max_level - (int)t->mip_drop;
  if (m < b) m = b;
  if (m >= t->levels) m = t->levels - 1;
  if (t->is_compressed && !t->sw_etc2 && t->uploaded_mip_mask != 0) {
    int first_lo = -1, first_hi = -1;
    int r_start = b, r_end = m;
    int any_in_range = 0;
    for (int l = b; l <= m && l < 16; l++) {
      if (t->uploaded_mip_mask & (1u << l)) { any_in_range = 1; break; }
    }
    if (!any_in_range) {
      r_start = 0;
      r_end = (t->levels < 16) ? (t->levels - 1) : 15;
    }
    for (int l = r_start; l <= r_end && l < 16; l++) {
      if (!(t->uploaded_mip_mask & (1u << l))) continue;
      first_lo = l;
      first_hi = l;
      while (first_hi + 1 <= r_end && first_hi + 1 < 16 &&
             (t->uploaded_mip_mask & (1u << (first_hi + 1)))) {
        first_hi++;
      }
      break;
    }
    if (first_lo >= 0) {
      b = first_lo;
      m = first_hi;
    }
  }
  uint8_t new_off = (uint8_t)b;
  uint8_t new_cnt = (uint8_t)(m - b + 1);
  int changed = (t->dk_view.mipLevelOffset != new_off || t->dk_view.mipLevelCount != new_cnt);
  t->dk_view.mipLevelOffset = new_off;
  t->dk_view.mipLevelCount = new_cnt;
  if (changed) t->samp_dirty = 1;
  return changed;
}

static void tex_free_storage(DkGlesTexture *t) {
  if (t->has_storage && !t->is_buf_tex && t->img_off != UINT32_MAX) {
    dkgles_defer_img_free(t->img_pool, t->img_off);
  }
  t->img_pool = 0;
  t->img_off = UINT32_MAX;
  t->img_size = 0;
  t->has_storage = 0;
  t->mip_drop = 0;
  t->uploaded_mip_mask = 0;
  t->mip0_cleared = 0;
  t->astc_skip_flag = 0;
  t->is_buf_tex = 0;
  t->buf_tex_buf = 0;
  t->buf_tex_gpu = 0;
}

static void tex_clear_astc_void_slice(DkGlesTexture *t, uint16_t layer, int level) {
  if (!t || !t->has_storage || !t->is_compressed || !is_astc_dk_fmt(t->dk_fmt) || g_dk.astc_void_gpu == 0)
    return;
  if (level < 0 || level >= t->levels) return;
  int mw = t->width >> level; if (mw < 1) mw = 1;
  int mh = t->height >> level; if (mh < 1) mh = 1;
  uint32_t bw = 4, bh = 4, bpb = 16;
  dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &bpb);
  uint32_t bx = ((uint32_t)mw + bw - 1u) / bw;
  uint32_t by = ((uint32_t)mh + bh - 1u) / bh;
  uint32_t row_bytes = bx * bpb;
  if (row_bytes == 0 || row_bytes > 256u * 1024u) return;
  uint32_t chunk_by = (256u * 1024u) / row_bytes;
  if (chunk_by < 1u) chunk_by = 1u;
  DkImageView av;
  dkImageViewDefaults(&av, &t->dk_img);
  av.layerOffset = layer;
  av.layerCount = 1;
  av.mipLevelOffset = (uint8_t)level;
  av.mipLevelCount = 1;
  DkCopyBuf acb = { g_dk.astc_void_gpu, 0, 0 };
  for (uint32_t cur_by = 0; cur_by < by; cur_by += chunk_by) {
    uint32_t n_by = by - cur_by;
    if (n_by > chunk_by) n_by = chunk_by;
    uint32_t y0 = cur_by * bh;
    uint32_t ch = n_by * bh;
    if (y0 + ch > (uint32_t)mh) ch = (uint32_t)mh - y0;
    if (ch == 0) break;
    if (g_dk.frame_active && g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
    dkgles_ensure_frame();
    DkImageRect arc = { 0, y0, 0, (uint32_t)mw, ch, 1 };
    dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &acb, &av, &arc, 0);
    dkgles_note_gpfifo(1);
  }
  t->last_write_gen = g_dk.barrier_gen;
  g_dk.xfer_dirty |= DK_XFER_IMAGE;
}

static void tex_clear_zero_slice(DkGlesTexture *t, uint16_t layer, int level) {
  if (!t || !t->has_storage || t->is_compressed || t->is_depth || g_dk.zero_buf_gpu == 0)
    return;
  if (level < 0 || level >= t->levels) return;
  int mw = t->width >> level; if (mw < 1) mw = 1;
  int mh = t->height >> level; if (mh < 1) mh = 1;
  uint32_t bw = 1, bh = 1, gpu_bpp = 4;
  dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &gpu_bpp);
  uint32_t row_bytes = (uint32_t)mw * gpu_bpp;
  if (row_bytes == 0 || row_bytes > 256u * 1024u) return;
  uint32_t chunk_rows = (256u * 1024u) / row_bytes;
  if (chunk_rows < 1u) chunk_rows = 1u;
  DkImageView zv;
  dkImageViewDefaults(&zv, &t->dk_img);
  uint32_t rc_z = 0;
  if (t->target == GL_TEXTURE_3D) {
    rc_z = (uint32_t)layer;
  } else {
    zv.layerOffset = layer;
    zv.layerCount = 1;
  }
  zv.mipLevelOffset = (uint8_t)level;
  zv.mipLevelCount = 1;
  DkCopyBuf zcb = { g_dk.zero_buf_gpu, 0, 0 };
  for (uint32_t y0 = 0; y0 < (uint32_t)mh; y0 += chunk_rows) {
    uint32_t ch = (uint32_t)mh - y0;
    if (ch > chunk_rows) ch = chunk_rows;
    if (g_dk.frame_active && g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
    dkgles_ensure_frame();
    DkImageRect zrc = { 0, y0, rc_z, (uint32_t)mw, ch, 1 };
    dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &zcb, &zv, &zrc, 0);
    dkgles_note_gpfifo(1);
  }
  t->last_write_gen = g_dk.barrier_gen;
  g_dk.xfer_dirty |= DK_XFER_IMAGE;
}

static void tex_make_layout(GLenum target, int w, int h, int depth, int levels,
                            DkImageFormat dk_fmt, int is_comp, int is_depth,
                            uint32_t desc_idx, int log_tile1,
                            DkImageLayout *out_layout, uint32_t *out_sz, uint32_t *out_al) {
  DkImageLayoutMaker lm;
  dkImageLayoutMakerDefaults(&lm, g_dk.device);
  if (target == GL_TEXTURE_CUBE_MAP) {
    lm.type = DkImageType_Cubemap;
    lm.dimensions[2] = 1;
  } else if (target == GL_TEXTURE_2D_ARRAY) {
    lm.type = DkImageType_2DArray;
    lm.dimensions[2] = (uint32_t)depth;
  } else if (target == GL_TEXTURE_3D) {
    lm.type = DkImageType_3D;
    lm.dimensions[2] = (uint32_t)depth;
  } else {
    lm.type = DkImageType_2D;
    lm.dimensions[2] = 1;
  }
  lm.flags = is_comp ? 0u : (DkImageFlags_Usage2DEngine | DkImageFlags_UsageRender);
  lm.format = dk_fmt;
  lm.dimensions[0] = (uint32_t)w;
  lm.dimensions[1] = (uint32_t)h;
  lm.mipLevels = (uint32_t)levels;
  /* Workaround libdeko3d 0.5.0-1 m_tileH mismatch for h_blocks in {6,7,8}:
   * dkImageLayoutInitialize picks DkTileSize_TwoGobs while calcLevelOffset shrinks
   * mip 0 to 1 GOB (half size) and ImageInfo::fromImageView skips shrinking mip 0,
   * causing alternating-GOB self-corruption and 2x GPU DMA overflow into neighbors. */
  if (lm.type == DkImageType_2D || lm.type == DkImageType_2DArray ||
      lm.type == DkImageType_Cubemap || lm.type == DkImageType_CubemapArray) {
    uint32_t tbw = 1, tbh = 1, tbpb = 4;
    dkgles_get_fmt_metrics(dk_fmt, &tbw, &tbh, &tbpb);
    uint32_t h_blocks = ((uint32_t)h + tbh - 1u) / tbh;
    if (h_blocks >= 6u && h_blocks <= 8u) {
      lm.flags |= DkImageFlags_CustomTileSize;
      lm.tileSize = DkTileSize_OneGob;
      if (log_tile1) {
        g_dk.perf_tile1_fix++;
        static int s_tile1_log = 0;
        if (s_tile1_log < 16) {
          s_tile1_log++;
          debugPrintf("[dkgles3/TILE1] tex=%u tgt=0x%x %dx%dx%d lv=%d dk=%d bh=%u hblk=%u\n",
                      desc_idx, target, w, h, depth, levels, (int)dk_fmt, tbh, h_blocks);
        }
      }
    }
  }

  dkImageLayoutInitialize(out_layout, &lm);
  uint32_t sz = (uint32_t)dkImageLayoutGetSize(out_layout);
  uint32_t al = dkImageLayoutGetAlignment(out_layout);
  /* Tegra X1 SMMU nvAddressSpaceModify requires 64 KB aligned offset & size for special NvKind. */
  if (is_depth || al >= 0x10000u) {
    if (al < 0x10000u) al = 0x10000u;
    sz = (sz + 0xFFFFu) & ~0xFFFFu;
  }
  *out_sz = sz;
  *out_al = al;
}

int dkgles_compact_img_pools(int max_pools) {
  if (!g_dk.initialized || max_pools <= 0) return 0;
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) return 0;
  static int s_in_compact = 0;
  if (s_in_compact) return 0;
  s_in_compact = 1;

  dkgles_drain_all_deferred();

  static uint8_t s_fbo_tex[DK_MAX_TEXTURES];
  static uint32_t s_old_offs[1024];
  memset(s_fbo_tex, 0, sizeof(s_fbo_tex));
  for (GLuint fi = 1; fi < DK_MAX_FBOS; fi++) {
    DkGlesFbo *fb = &g_dk.fbos[fi];
    if (!fb->used) continue;
    for (int ci = 0; ci < DK_MAX_MRT; ci++) {
      if (!fb->color_is_rbo[ci] && fb->color_id[ci] > 0 && fb->color_id[ci] < DK_MAX_TEXTURES)
        s_fbo_tex[fb->color_id[ci]] = 1;
    }
    if (!fb->depth_is_rbo && fb->depth_id > 0 && fb->depth_id < DK_MAX_TEXTURES)
      s_fbo_tex[fb->depth_id] = 1;
  }

  int reclaimed = 0;
  for (int p = DK_MAX_IMG_POOLS - 1; p >= 1 && reclaimed < max_pools; p--) {
    if (!g_dk.img_pools[p].mem) continue;
    uint32_t pool_used = dkgles_pool_used_bytes(p);
    if (pool_used == 0) {
      uint32_t pool_mb = g_dk.img_pools[p].total_size >> 20;
      dkgles_destroy_empty_img_pool(p);
      reclaimed++;
      debugPrintf("[dkgles3] compacted img_pool[%d]: already empty -> reclaimed -%u MB (img=%u/%uMB)\n",
                  p, (unsigned)pool_mb,
                  (unsigned)(dkgles_img_used_bytes() >> 20),
                  (unsigned)(dkgles_img_total_bytes() >> 20));
      continue;
    }

    int has_rbo = 0;
    for (GLuint ri = 1; ri < DK_MAX_RBOS; ri++) {
      if (g_dk.rbos[ri].used && g_dk.rbos[ri].has_storage && g_dk.rbos[ri].img_pool == (uint8_t)p) {
        has_rbo = 1;
        break;
      }
    }
    if (has_rbo) continue;

    int skip_pool = 0;
    int tex_cnt = 0;
    uint32_t sum_sz = 0;
    for (GLuint tid = 1; tid < DK_MAX_TEXTURES; tid++) {
      DkGlesTexture *t = &g_dk.textures[tid];
      if (!t->used || !t->has_storage || t->is_buf_tex || t->img_pool != (uint8_t)p) continue;
      if (t->is_depth || t->target == GL_TEXTURE_3D || t->img_size == 0) {
        skip_pool = 1;
        break;
      }
      uint32_t bw = 1, bh = 1, bpb = 4;
      dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &bpb);
      uint32_t bx = ((uint32_t)t->width + bw - 1u) / bw;
      uint32_t by = ((uint32_t)t->height + bh - 1u) / bh;
      uint64_t slice0 = (uint64_t)bx * (uint64_t)by * (uint64_t)bpb;
      if (slice0 == 0 || slice0 > DK_STAGING_SIZE) {
        skip_pool = 1;
        break;
      }
      sum_sz += t->img_size;
      tex_cnt++;
      if (tex_cnt > 1024) { skip_pool = 1; break; }
    }
    if (skip_pool || tex_cnt == 0) continue;

    uint32_t lower_free = 0;
    for (int d = 0; d < p; d++) {
      if (!g_dk.img_pools[d].mem || g_dk.img_pools[d].large_only) continue;
      lower_free += dkgles_pool_free_bytes(d);
    }
    if (lower_free < sum_sz + (4u << 20)) continue;

    int n_old = 0;
    int all_moved = 1;
    int moved_fbo = 0;
    uint32_t moved_bytes = 0;

    for (GLuint tid = 1; tid < DK_MAX_TEXTURES; tid++) {
      DkGlesTexture *t = &g_dk.textures[tid];
      if (!t->used || !t->has_storage || t->is_buf_tex || t->img_pool != (uint8_t)p) continue;

      DkImageLayout layout;
      uint32_t sz = 0, al = 0;
      tex_make_layout(t->target, t->width, t->height, t->depth, t->levels,
                      t->dk_fmt, t->is_compressed, t->is_depth,
                      t->desc_idx, 0, &layout, &sz, &al);

      int dst = -1;
      uint32_t new_off = UINT32_MAX;
      int is_large = (sz >= (8u << 20));
      for (int d = 0; d < p; d++) {
        if (!g_dk.img_pools[d].mem) continue;
        if (!is_large && d >= 1 && g_dk.img_pools[d].large_only) continue;
        uint32_t off = dkgles_pool_alloc_in(d, sz, al);
        if (off != UINT32_MAX) { dst = d; new_off = off; break; }
      }
      if (dst < 0 || new_off == UINT32_MAX) {
        all_moved = 0;
        break;
      }

      DkImage new_img;
      dkImageInitialize(&new_img, &layout, g_dk.img_pools[dst].mem, new_off);

      int layers = 1;
      if (t->target == GL_TEXTURE_CUBE_MAP) layers = 6;
      else if (t->target == GL_TEXTURE_2D_ARRAY) layers = (t->depth > 0) ? t->depth : 1;

      uint32_t bw = 1, bh = 1, bpb = 4;
      dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &bpb);

      int copy_ok = 1;
      for (int lv = 0; lv < t->levels && copy_ok; lv++) {
        int mw = t->width >> lv; if (mw < 1) mw = 1;
        int mh = t->height >> lv; if (mh < 1) mh = 1;
        uint32_t bx = ((uint32_t)mw + bw - 1u) / bw;
        uint32_t by = ((uint32_t)mh + bh - 1u) / bh;
        uint32_t slice_bytes = bx * by * bpb;
        if (slice_bytes == 0) continue;
        for (int ly = 0; ly < layers; ly++) {
          dkgles_ensure_frame();
          if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
          DkStageAlloc tmp = dkgles_staging_alloc(slice_bytes, 256);
          if (!tmp.cpu) {
            copy_ok = 0;
            break;
          }
          DkImageView sv, dv;
          dkImageViewDefaults(&sv, &t->dk_img);
          dkImageViewDefaults(&dv, &new_img);
          sv.mipLevelOffset = (uint8_t)lv; sv.mipLevelCount = 1;
          dv.mipLevelOffset = (uint8_t)lv; dv.mipLevelCount = 1;
          if (t->target == GL_TEXTURE_CUBE_MAP || t->target == GL_TEXTURE_2D_ARRAY) {
            sv.layerOffset = (uint16_t)ly; sv.layerCount = 1;
            dv.layerOffset = (uint16_t)ly; dv.layerCount = 1;
          }
          DkCopyBuf cb = { tmp.gpu, 0, 0 };
          DkImageRect rc = { 0, 0, 0, (uint32_t)mw, (uint32_t)mh, 1 };
          dkCmdBufCopyImageToBuffer(g_dk.cmdbuf, &sv, &rc, &cb, 0);
          dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_L2Cache);
          dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &cb, &dv, &rc, 0);
          dkgles_note_gpfifo(3);
        }
      }

      if (!copy_ok) {
        dkgles_img_free((uint8_t)dst, new_off);
        all_moved = 0;
        break;
      }

      uint32_t old_off = t->img_off;
      uint8_t old_mip_off = t->dk_view.mipLevelOffset;
      uint8_t old_mip_cnt = t->dk_view.mipLevelCount;
      t->dk_img = new_img;
      dkImageViewDefaults(&t->dk_view, &t->dk_img);
      for (int c = 0; c < 4; c++) t->dk_view.swizzle[c] = t->swizzle[c];
      t->dk_view.mipLevelOffset = old_mip_off;
      t->dk_view.mipLevelCount = old_mip_cnt;
      t->img_pool = (uint8_t)dst;
      t->img_off = new_off;
      t->last_write_gen = g_dk.barrier_gen;
      g_dk.xfer_dirty |= DK_XFER_IMAGE;
      dkgles_flush_texture_desc(t);

      s_old_offs[n_old++] = old_off;
      moved_bytes += t->img_size;
      if (s_fbo_tex[tid]) moved_fbo = 1;
    }

    if (n_old > 0) {
      dkgles_flush_midframe();
      for (int k = 0; k < n_old; k++) {
        dkgles_img_free((uint8_t)p, s_old_offs[k]);
      }
      if (moved_fbo) dkgles_invalidate_rt();
    }

    if (all_moved && dkgles_pool_used_bytes(p) == 0) {
      uint32_t pool_mb = g_dk.img_pools[p].total_size >> 20;
      dkgles_destroy_empty_img_pool(p);
      reclaimed++;
      debugPrintf("[dkgles3] compacted img_pool[%d]: moved %d texs (%.1f MB) -> reclaimed -%u MB (img=%u/%uMB)\n",
                  p, n_old, (double)moved_bytes / (1024.0 * 1024.0), (unsigned)pool_mb,
                  (unsigned)(dkgles_img_used_bytes() >> 20),
                  (unsigned)(dkgles_img_total_bytes() >> 20));
    }
  }
  s_in_compact = 0;
  return reclaimed;
}

static int tex_alloc_storage_d(DkGlesTexture *t, int w, int h, int depth, int levels,
                               GLenum internal_fmt, GLenum fmt, GLenum type, int *need_rgb_expand,
                               int will_upload_full) {
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  if (w <= 0 || h <= 0) return 0;
  if (depth < 1) depth = 1;
  if (levels < 1) levels = 1;
  DkImageSwizzle swz[4];
  int is_comp = 0, is_depth = 0;
  DkImageFormat dk_fmt = dkgles_map_format(internal_fmt, fmt, type, swz, &is_comp, &is_depth, need_rgb_expand);
  /* Workaround: small (<64px) ETC2/EAC textures lose their right half under
   * deko3d + Ryujinx (AMD Vulkan software ETC2 decoder). Decode them cleanly
   * to RGBA8_Unorm[_sRGB] on CPU (+~3 KB for 32x32, keeps >=64x64 native). */
  DkImageFormat sw_fmt = DkImageFormat_None;
  int sw_etc2 = (is_comp && is_small_etc2_gl_fmt(internal_fmt ? internal_fmt : fmt, w, h, &sw_fmt)) ? 1 : 0;
  if (sw_etc2) {
    dk_fmt = sw_fmt;
    is_comp = 0;
  }

  /* Driver-level mip cap: Shipping UE4.25 ignores Python Streaming CVars and allocates
   * full 1024/2048 mip chains in compressed 2D textures (~400 MB VRAM on Ranked maps).
   * Drop top mips until max(w, h) <= 512 (keeps genuine UE4 mips, 4x-16x smaller VRAM,
   * zero impact on UI/FBO/Cubemap/2DArray/3D). */
  uint8_t mip_drop = 0;
  if (is_comp && !sw_etc2 &&
      (t->target == GL_TEXTURE_2D || t->target == GL_TEXTURE_2D_ARRAY ||
       t->target == GL_TEXTURE_CUBE_MAP)) {
    while (levels >= 2 && (w > 256 || h > 256)) {
      w = (w > 1) ? (w >> 1) : 1;
      h = (h > 1) ? (h >> 1) : 1;
      levels -= 1;
      mip_drop++;
    }
  }

  if (t->has_storage && t->width == w && t->height == h && t->depth == depth &&
      t->levels == levels && t->dk_fmt == dk_fmt && t->is_depth == is_depth &&
      t->sw_etc2 == (uint8_t)sw_etc2 && t->mip_drop == mip_drop) {
    return 1;
  }

  tex_free_storage(t);

  DkImageLayout layout;
  uint32_t sz = 0, al = 0;
  tex_make_layout(t->target, w, h, depth, levels, dk_fmt, is_comp, is_depth,
                  t->desc_idx, 1, &layout, &sz, &al);
  uint8_t pool_idx = 0;
  uint32_t off = dkgles_img_alloc(sz, al, &pool_idx);
  if (off == UINT32_MAX) {
    g_dk.perf_gl_drops++;
    static int s_ta_oom = 0;
    if (s_ta_oom < 16) {
      s_ta_oom++;
      debugPrintf("[dkgles3/DROP] texAlloc OOM %dx%dx%d lv=%d dk=%d sz=%u\n",
                  w, h, depth, levels, (int)dk_fmt, sz);
    }
    return 0;
  }

  dkgles_record_op("texAlloc %dx%dx%d lv=%d dk=%d depth=%d sz=%u al=%u",
                   w, h, depth, levels, (int)dk_fmt, is_depth, sz, al);
  dkImageInitialize(&t->dk_img, &layout, g_dk.img_pools[pool_idx].mem, off);
  dkImageViewDefaults(&t->dk_view, &t->dk_img);
  for (int c = 0; c < 4; c++) {
    if (!(t->swz_override_mask & (1u << c))) t->swizzle[c] = swz[c];
    t->dk_view.swizzle[c] = t->swizzle[c];
  }
  t->dk_view.mipLevelOffset = 0;
  t->dk_view.mipLevelCount = (uint8_t)levels;

  t->img_pool = pool_idx;
  t->img_off = off;
  t->img_size = sz;
  t->width = w;
  t->height = h;
  t->depth = depth;
  t->levels = levels;
  t->internal_fmt = internal_fmt;
  t->dk_fmt = dk_fmt;
  t->is_compressed = is_comp;
  t->sw_etc2 = (uint8_t)sw_etc2;
  t->mip_drop = mip_drop;
  if (mip_drop > 0) {
    g_dk.tex_mip_drop_cnt++;
    uint64_t mult = (1ULL << (2u * (unsigned)mip_drop)) - 1ULL;
    g_dk.tex_mip_drop_saved_bytes += (uint64_t)sz * mult;
  }
  t->is_depth = is_depth;
  t->has_storage = 1;
  t->uploaded_mip_mask = 0;
  t->mip0_cleared = 0;
  if (is_comp) t->samp_dirty = 1;
  dkgles_tex_apply_mip_range(t);
  if (is_comp) g_dk.tex_alloc_comp++;
  else g_dk.tex_alloc_raw++;
  if (t->target == GL_TEXTURE_CUBE_MAP) {
    static int s_cube_log = 0;
    if (s_cube_log < 24) {
      s_cube_log++;
      debugPrintf("[dkgles3/CUBE] tex=%u %dx%d lv=%d fmt=0x%x dk=%d comp=%d\n",
                  t->desc_idx, w, h, levels, (unsigned)internal_fmt, (int)dk_fmt, is_comp);
    }
  }

  /* Pre-initialize ASTC textures (2D when !will_upload_full, plus 2DArray / Cubemap)
   * with void-extent blocks so un-uploaded slices/mips never sample stale/zero VRAM as #FF00FF. */
  if (is_comp && is_astc_dk_fmt(dk_fmt) && g_dk.astc_void_gpu != 0 &&
      (t->target == GL_TEXTURE_2D_ARRAY || t->target == GL_TEXTURE_CUBE_MAP || !will_upload_full)) {
    int n_layers = (t->target == GL_TEXTURE_CUBE_MAP) ? 6
                 : (t->target == GL_TEXTURE_2D_ARRAY) ? depth : 1;
    for (int l = 0; l < levels; l++) {
      for (int z = 0; z < n_layers; z++) {
        tex_clear_astc_void_slice(t, (uint16_t)z, l);
      }
    }
  }

  if (!is_comp && !is_depth && !will_upload_full && w > 0 && h > 0 && sz <= 8u * 1024u * 1024u) {
    int n_layers = (t->target == GL_TEXTURE_CUBE_MAP) ? 6
                 : (t->target == GL_TEXTURE_2D_ARRAY || t->target == GL_TEXTURE_3D) ? depth : 1;
    for (int l = 0; l < levels; l++) {
      int ld = (t->target == GL_TEXTURE_3D) ? ((depth >> l) > 0 ? (depth >> l) : 1) : n_layers;
      for (int z = 0; z < ld; z++) {
        tex_clear_zero_slice(t, (uint16_t)z, l);
      }
    }
    t->mip0_cleared = 1;
    if (t->target == GL_TEXTURE_2D && dk_fmt == DkImageFormat_R8_Unorm) {
      t->uploaded_mip_mask |= 1u;
      dkgles_tex_apply_mip_range(t);
    }
  }
  t->desc_skip_srgb = (t->srgb_decode == 0x8A4Au /* GL_SKIP_DECODE_EXT */) ? 1u : 0u;
  dkgles_flush_texture_desc(t);
  return 1;
}

static int tex_alloc_storage(DkGlesTexture *t, int w, int h, int levels,
                             GLenum internal_fmt, GLenum fmt, GLenum type, int *need_rgb_expand,
                             int will_upload_full) {
  return tex_alloc_storage_d(t, w, h, 1, levels, internal_fmt, fmt, type, need_rgb_expand,
                             will_upload_full);
}

static uint16_t f32_to_f16(float f) {
  uint32_t x;
  memcpy(&x, &f, 4);
  uint32_t sign = (x >> 16) & 0x8000u;
  uint32_t raw_exp = (x >> 23) & 0xFFu;
  uint32_t mant = x & 0x7FFFFFu;
  if (raw_exp == 0xFFu && mant != 0u) return 0x0000u;
  int32_t exp = (int32_t)raw_exp - 127 + 15;
  if (exp <= 0) {
    if (exp < -10) return (uint16_t)sign;
    mant = (mant | 0x800000u) >> (1 - exp);
    return (uint16_t)(sign | ((mant + 0x1000u) >> 13));
  }
  if (exp >= 31) {
    return (uint16_t)(sign | 0x7BFFu);
  }
  return (uint16_t)(sign | ((uint32_t)exp << 10) | ((mant + 0x1000u) >> 13));
}

static inline uint16_t sanitize_f16_finite(uint16_t h) {
  if ((h & 0x7C00u) == 0x7C00u) {
    return (h & 0x03FFu) ? 0x0000u : (uint16_t)((h & 0x8000u) | 0x7BFFu);
  }
  return h;
}

static float f16_to_f32_finite(uint16_t h) {
  uint32_t sign = ((uint32_t)h & 0x8000u) << 16;
  uint32_t exp = (h >> 10) & 0x1Fu;
  uint32_t mant = h & 0x03FFu;
  if (exp == 31u) return mant ? 0.0f : (sign ? -65000.0f : 65000.0f);
  if (exp == 0u) {
    if (mant == 0u) {
      uint32_t z = sign;
      float f; memcpy(&f, &z, 4); return f;
    }
    int32_t e = 1;
    while ((mant & 0x0400u) == 0u) { mant <<= 1; e--; }
    mant &= 0x03FFu;
    uint32_t u = sign | ((uint32_t)(e + 112) << 23) | (mant << 13);
    float f; memcpy(&f, &u, 4); return f;
  }
  uint32_t u = sign | ((exp + 112u) << 23) | (mant << 13);
  float f; memcpy(&f, &u, 4); return f;
}

static void upload_tex_pixels(DkGlesTexture *t, uint16_t layer, int level, int x, int y, int w, int h,
                              GLenum fmt, GLenum type, const void *pixels, int need_rgb_expand) {
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  if (!t || !t->has_storage || t->is_compressed || w <= 0 || h <= 0) return;
  if (level < 0 || level >= t->levels) return;
  if (t->target == GL_TEXTURE_CUBE_MAP) {
    if (layer >= 6) return;
  } else if (t->target == GL_TEXTURE_2D_ARRAY) {
    if (layer >= t->depth) return;
  } else if (t->target == GL_TEXTURE_3D) {
    int md = t->depth >> level; if (md < 1) md = 1;
    if (layer >= md) return;
  } else {
    layer = 0;
  }

  DkGlContext *ctx = dkgles_cur_ctx();
  int mw = t->width >> level; if (mw < 1) mw = 1;
  int mh = t->height >> level; if (mh < 1) mh = 1;
  if (x < 0 || y < 0 || x >= mw || y >= mh) return;
  if (x + w > mw) w = mw - x;
  if (y + h > mh) h = mh - y;
  if (w <= 0 || h <= 0) return;

  uint32_t bw = 1, bh = 1, gpu_bpp = 4;
  dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &gpu_bpp);

  int bpp = fmt_bpp(fmt, type);
  uint32_t src_row = (uint32_t)(w * bpp);
  uint32_t align = (ctx->unpack_align > 0) ? (uint32_t)ctx->unpack_align : 4u;
  uint32_t src_pitch = (ctx->unpack_row_len > 0)
                         ? (uint32_t)(ctx->unpack_row_len * bpp)
                         : align_up32(src_row, align);
  size_t skip_bytes = (ctx->unpack_skip_rows > 0 ? (size_t)ctx->unpack_skip_rows * (size_t)src_pitch : 0u) +
                      (ctx->unpack_skip_pixels > 0 ? (size_t)ctx->unpack_skip_pixels * (size_t)bpp : 0u);
  const void *src_ptr = pixels;
  if (ctx->cur_unpack_buf > 0 && ctx->cur_unpack_buf < DK_MAX_BUFFERS && g_dk.buffers[ctx->cur_unpack_buf].used) {
    DkGlesBuffer *pbo = &g_dk.buffers[ctx->cur_unpack_buf];
    buf_ensure_cpu_shadow(pbo);
    size_t off = (size_t)(uintptr_t)pixels + skip_bytes;
    size_t need = (size_t)src_pitch * (size_t)(h - 1) + (size_t)src_row;
    if (!pbo->cpu_shadow || off + need > pbo->size) {
      g_dk.perf_gl_drops++;
      static int s_up_pbo_drop = 0;
      if (s_up_pbo_drop < 16) {
        s_up_pbo_drop++;
        debugPrintf("[dkgles3/DROP] uploadTex PBO fail tex=%u pbo=%u off=%zu need=%zu pboSz=%u shadow=%d\n",
                    t->desc_idx, ctx->cur_unpack_buf, off, need, pbo->size, pbo->cpu_shadow != NULL);
      }
      return;
    }
    src_ptr = pbo->cpu_shadow + off;
  } else if (!src_ptr || (uintptr_t)src_ptr < 0x10000u) {
    g_dk.perf_gl_drops++;
    static int s_up_ptr_drop = 0;
    if (s_up_ptr_drop < 16) {
      s_up_ptr_drop++;
      debugPrintf("[dkgles3/DROP] uploadTex bad ptr=%p tex=%u lv=%d %dx%d fmt=0x%x type=0x%x\n",
                  src_ptr, t->desc_idx, level, w, h, fmt, type);
    }
    return;
  } else if (skip_bytes) {
    src_ptr = (const uint8_t *)src_ptr + skip_bytes;
  }

  /* Clear unwritten region ONCE on first partial sub-upload so atlas padding /
   * unwritten rects never sample stale recycled img_pools[] VRAM. */
  if ((x > 0 || y > 0 || w < mw || h < mh) &&
      level >= 0 && level < 16 && !(t->uploaded_mip_mask & (1u << level)) &&
      !(level == 0 && t->mip0_cleared)) {
    tex_clear_zero_slice(t, layer, level);
  }

  int f32_to_f16_conv = (t->dk_fmt == DkImageFormat_RGBA16_Float && type == GL_FLOAT &&
                         (fmt == GL_RGBA || fmt == GL_RGB));
  int f16_rgb_expand = (t->dk_fmt == DkImageFormat_RGBA16_Float && fmt == GL_RGB &&
                        (type == GL_HALF_FLOAT || type == 0x8D61 /* GL_HALF_FLOAT_OES */));
  int f16_rgba_san = (t->dk_fmt == DkImageFormat_RGBA16_Float && fmt == GL_RGBA &&
                      (type == GL_HALF_FLOAT || type == 0x8D61 /* GL_HALF_FLOAT_OES */));
  int f16_to_f32_conv = (t->dk_fmt == DkImageFormat_RGBA32_Float &&
                         (type == GL_HALF_FLOAT || type == 0x8D61u /* GL_HALF_FLOAT_OES */) &&
                         (fmt == GL_RGBA || fmt == GL_RGB));
  int f32_to_r16f = (t->dk_fmt == DkImageFormat_R16_Float && type == GL_FLOAT && fmt == GL_RED);
  int f32_to_rg16f = (t->dk_fmt == DkImageFormat_RG16_Float && type == GL_FLOAT && fmt == GL_RG);
  int z16_from_f32 = (t->dk_fmt == DkImageFormat_Z16 && type == GL_FLOAT);
  int z16_from_u32 = (t->dk_fmt == DkImageFormat_Z16 && type == GL_UNSIGNED_INT);
  int z24_from_f32 = ((t->dk_fmt == DkImageFormat_Z24X8 || t->dk_fmt == DkImageFormat_Z24S8) && type == GL_FLOAT);
  int z24_from_u32 = ((t->dk_fmt == DkImageFormat_Z24X8 || t->dk_fmt == DkImageFormat_Z24S8) && type == GL_UNSIGNED_INT);
  uint32_t dst_bpp = f16_to_f32_conv ? 16u
                   : (f32_to_f16_conv || f16_rgb_expand) ? 8u
                   : f32_to_rg16f ? 4u
                   : f32_to_r16f ? 2u
                   : (z16_from_f32 || z16_from_u32) ? 2u
                   : (z24_from_f32 || z24_from_u32) ? 4u
                   : (need_rgb_expand ? 4u : (uint32_t)bpp);
  if (t->is_depth || fmt == 0x8D94 /* GL_RED_INTEGER */) {
    static int s_sys_tex_log = 0;
    if (s_sys_tex_log < 8) {
      s_sys_tex_log++;
      debugPrintf("[dkgles3/SYS-TEX] tex=%u lv=%d ly=%u %dx%d fmt=0x%x type=0x%x dk=%d bpp=%u/%u\n",
                  t->desc_idx, level, (unsigned)layer, w, h, fmt, type, (int)t->dk_fmt, dst_bpp, gpu_bpp);
    }
  }
  if (dst_bpp != gpu_bpp) {
    g_dk.perf_fmt_mismatch++;
    static int s_fmtm_log = 0;
    if (s_fmtm_log < 24) {
      s_fmtm_log++;
      debugPrintf("[dkgles3/DIAG-FMT] tex=%u %dx%d fmt=0x%x type=0x%x dk=%d dst_bpp=%u gpu_bpp=%u\n",
                  t->desc_idx, w, h, fmt, type, (int)t->dk_fmt, dst_bpp, gpu_bpp);
    }
  }
  uint32_t stage_bpp = (dst_bpp >= gpu_bpp) ? dst_bpp : gpu_bpp;
  uint32_t dst_row = (uint32_t)w * stage_bpp;
  uint32_t total = dst_row * (uint32_t)h;

  uint64_t tx_t0 = armGetSystemTick();
  if (g_dk.frame_active && g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
  DkStageAlloc st = dkgles_staging_alloc(total, 256);
  if (!st.cpu) {
    g_dk.perf_gl_drops++;
    static int s_up_stg_drop = 0;
    if (s_up_stg_drop < 16) {
      s_up_stg_drop++;
      debugPrintf("[dkgles3/DROP] uploadTex staging OOM tex=%u %dx%d bytes=%u\n",
                  t->desc_idx, w, h, total);
    }
    g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
    return;
  }
  if (dst_bpp != gpu_bpp)
    memset(st.cpu, 0, total);
  dkgles_record_op("texUpload ly=%u lv=%d %dx%d+%d,%d fmt=0x%x type=0x%x dk=%d bpp=%u/%u",
                   (unsigned)layer, level, w, h, x, y, fmt, type, (int)t->dk_fmt, dst_bpp, gpu_bpp);

  const uint8_t *sp = (const uint8_t *)src_ptr;
  uint8_t *dp = (uint8_t *)st.cpu;
  if (f32_to_f16_conv) {
    int ncomp = (fmt == GL_RGB) ? 3 : 4;
    for (int row = 0; row < h; row++) {
      const float *sr = (const float *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = f32_to_f16(sr[col * ncomp + 0]);
        dr[col * 4 + 1] = f32_to_f16(sr[col * ncomp + 1]);
        dr[col * 4 + 2] = f32_to_f16(sr[col * ncomp + 2]);
        dr[col * 4 + 3] = (ncomp == 4) ? f32_to_f16(sr[col * 4 + 3]) : 0x3C00u;
      }
    }
  } else if (f32_to_r16f) {
    for (int row = 0; row < h; row++) {
      const float *sr = (const float *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col] = f32_to_f16(sr[col]);
      }
    }
  } else if (f32_to_rg16f) {
    for (int row = 0; row < h; row++) {
      const float *sr = (const float *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col * 2 + 0] = f32_to_f16(sr[col * 2 + 0]);
        dr[col * 2 + 1] = f32_to_f16(sr[col * 2 + 1]);
      }
    }
  } else if (z16_from_f32) {
    for (int row = 0; row < h; row++) {
      const float *sr = (const float *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        float d = sr[col];
        if (d < 0.0f) d = 0.0f;
        else if (d > 1.0f) d = 1.0f;
        dr[col] = (uint16_t)(d * 65535.0f + 0.5f);
      }
    }
  } else if (z16_from_u32) {
    for (int row = 0; row < h; row++) {
      const uint32_t *sr = (const uint32_t *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col] = (uint16_t)(sr[col] >> 16);
      }
    }
  } else if (z24_from_f32) {
    for (int row = 0; row < h; row++) {
      const float *sr = (const float *)(sp + (size_t)row * src_pitch);
      uint32_t *dr = (uint32_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        float d = sr[col];
        if (d < 0.0f) d = 0.0f;
        else if (d > 1.0f) d = 1.0f;
        dr[col] = (uint32_t)(d * 16777215.0f + 0.5f);
      }
    }
  } else if (z24_from_u32) {
    for (int row = 0; row < h; row++) {
      const uint32_t *sr = (const uint32_t *)(sp + (size_t)row * src_pitch);
      uint32_t *dr = (uint32_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col] = sr[col] >> 8;
      }
    }
  } else if (f16_to_f32_conv) {
    int ncomp = (fmt == GL_RGB) ? 3 : 4;
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      float *dr = (float *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = f16_to_f32_finite(sr[col * ncomp + 0]);
        dr[col * 4 + 1] = f16_to_f32_finite(sr[col * ncomp + 1]);
        dr[col * 4 + 2] = f16_to_f32_finite(sr[col * ncomp + 2]);
        dr[col * 4 + 3] = (ncomp == 4) ? f16_to_f32_finite(sr[col * 4 + 3]) : 1.0f;
      }
    }
  } else if (f16_rgb_expand) {
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = sanitize_f16_finite(sr[col * 3 + 0]);
        dr[col * 4 + 1] = sanitize_f16_finite(sr[col * 3 + 1]);
        dr[col * 4 + 2] = sanitize_f16_finite(sr[col * 3 + 2]);
        dr[col * 4 + 3] = 0x3C00u;
      }
    }
  } else if (f16_rgba_san) {
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      uint16_t *dr = (uint16_t *)(dp + (size_t)row * dst_row);
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = sanitize_f16_finite(sr[col * 4 + 0]);
        dr[col * 4 + 1] = sanitize_f16_finite(sr[col * 4 + 1]);
        dr[col * 4 + 2] = sanitize_f16_finite(sr[col * 4 + 2]);
        dr[col * 4 + 3] = sanitize_f16_finite(sr[col * 4 + 3]);
      }
    }
  } else if (need_rgb_expand && fmt == GL_RGB && type == GL_UNSIGNED_BYTE) {
    for (int row = 0; row < h; row++) {
      const uint8_t *sr = sp + (size_t)row * src_pitch;
      uint8_t *dr = dp + (size_t)row * dst_row;
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = sr[col * 3 + 0];
        dr[col * 4 + 1] = sr[col * 3 + 1];
        dr[col * 4 + 2] = sr[col * 3 + 2];
        dr[col * 4 + 3] = 255;
      }
    }
  } else if (need_rgb_expand && fmt == GL_RGB && type == GL_UNSIGNED_SHORT_5_6_5) {
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      uint8_t *dr = dp + (size_t)row * dst_row;
      for (int col = 0; col < w; col++) {
        uint16_t px = sr[col];
        dr[col * 4 + 0] = (uint8_t)(((px >> 11) & 0x1Fu) * 255u / 31u);
        dr[col * 4 + 1] = (uint8_t)(((px >> 5)  & 0x3Fu) * 255u / 63u);
        dr[col * 4 + 2] = (uint8_t)(( px        & 0x1Fu) * 255u / 31u);
        dr[col * 4 + 3] = 255;
      }
    }
  } else if (need_rgb_expand && type == GL_UNSIGNED_SHORT_4_4_4_4) {
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      uint8_t *dr = dp + (size_t)row * dst_row;
      for (int col = 0; col < w; col++) {
        uint16_t px = sr[col];
        dr[col * 4 + 0] = (uint8_t)(((px >> 12) & 0xFu) * 17u);
        dr[col * 4 + 1] = (uint8_t)(((px >> 8)  & 0xFu) * 17u);
        dr[col * 4 + 2] = (uint8_t)(((px >> 4)  & 0xFu) * 17u);
        dr[col * 4 + 3] = (uint8_t)(( px        & 0xFu) * 17u);
      }
    }
  } else if (need_rgb_expand && type == GL_UNSIGNED_SHORT_5_5_5_1) {
    for (int row = 0; row < h; row++) {
      const uint16_t *sr = (const uint16_t *)(sp + (size_t)row * src_pitch);
      uint8_t *dr = dp + (size_t)row * dst_row;
      for (int col = 0; col < w; col++) {
        uint16_t px = sr[col];
        dr[col * 4 + 0] = (uint8_t)(((px >> 11) & 0x1Fu) * 255u / 31u);
        dr[col * 4 + 1] = (uint8_t)(((px >> 6)  & 0x1Fu) * 255u / 31u);
        dr[col * 4 + 2] = (uint8_t)(((px >> 1)  & 0x1Fu) * 255u / 31u);
        dr[col * 4 + 3] = (px & 1u) ? 255u : 0u;
      }
    }
  } else if (fmt == 0x80E1 /* GL_BGRA_EXT */ && type == GL_UNSIGNED_BYTE &&
             (t->dk_fmt == DkImageFormat_RGBA8_Unorm || t->dk_fmt == DkImageFormat_RGBA8_Unorm_sRGB) &&
             t->swizzle[0] == DkImageSwizzle_Red) {
    static int s_bgra_warn = 0;
    if (s_bgra_warn < 8) {
      s_bgra_warn++;
      debugPrintf("[dkgles3/WARN] BGRA->RGBA swap tex=%u %dx%d\n", t->desc_idx, w, h);
    }
    for (int row = 0; row < h; row++) {
      const uint8_t *sr = sp + (size_t)row * src_pitch;
      uint8_t *dr = dp + (size_t)row * dst_row;
      for (int col = 0; col < w; col++) {
        dr[col * 4 + 0] = sr[col * 4 + 2];
        dr[col * 4 + 1] = sr[col * 4 + 1];
        dr[col * 4 + 2] = sr[col * 4 + 0];
        dr[col * 4 + 3] = sr[col * 4 + 3];
      }
    }
  } else {
    uint32_t copy_row = (uint32_t)w * dst_bpp;
    if (src_pitch == dst_row && copy_row == dst_row) {
      memcpy(dp, sp, total);
    } else {
      for (int row = 0; row < h; row++) {
        memcpy(dp + (size_t)row * dst_row, sp + (size_t)row * src_pitch, copy_row);
      }
    }
  }

  DkImageView v;
  dkImageViewDefaults(&v, &t->dk_img);
  uint32_t rc_z = 0;
  if (t->target == GL_TEXTURE_3D) {
    rc_z = (uint32_t)layer;
  } else {
    v.layerOffset = layer;
    v.layerCount = 1;
  }
  v.mipLevelOffset = (uint8_t)level;
  v.mipLevelCount = 1;
  DkCopyBuf cb = { st.gpu, 0, 0 };
  DkImageRect rc = { (uint32_t)x, (uint32_t)y, rc_z, (uint32_t)w, (uint32_t)h, 1 };
  dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &cb, &v, &rc, 0);
  dkgles_note_gpfifo(1);
  if (t->target == GL_TEXTURE_CUBE_MAP) {
    static int s_cube_up_log = 0;
    if (s_cube_up_log < 16) {
      s_cube_up_log++;
      debugPrintf("[dkgles3/CUBE-UP] tex=%u ly=%u lv=%d %dx%d fmt=0x%x type=0x%x dk=%d\n",
                  t->desc_idx, (unsigned)layer, level, w, h, fmt, type, (int)t->dk_fmt);
    }
  }
  if (level >= 0 && level < 16) {
    uint16_t prev = t->uploaded_mip_mask;
    t->uploaded_mip_mask |= (uint16_t)(1u << level);
    if (t->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(t)) {
      dkgles_flush_texture_desc(t);
    }
  }
  t->last_write_gen = g_dk.barrier_gen;
  g_dk.xfer_dirty |= DK_XFER_IMAGE;
  g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
}

void dk_glActiveTexture(GLenum texture) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (texture >= GL_TEXTURE0 && texture < GL_TEXTURE0 + DK_MAX_TEX_UNITS)
    ctx->active_tex_unit = texture - GL_TEXTURE0;
  else {
    static int n_bad;
    if (n_bad < 10) { n_bad++; debugPrintf("[dkgles3] ActiveTexture out-of-range: 0x%x\n", texture); }
  }
}

void dk_glGenTextures(GLsizei n, GLuint *textures) {
  if (!textures) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (int pass = 0; pass < 2 && id == 0; pass++) {
      for (GLuint k = 1; k < DK_MAX_TEXTURES; k++) {
        if (!g_dk.textures[k].used && g_dk.frame_count >= g_dk.textures[k].retire_frame) {
          DkGlesTexture *t = &g_dk.textures[k];
          memset(t, 0, sizeof(*t));
          t->used = 1;
          t->img_off = UINT32_MAX;
          t->target = GL_TEXTURE_2D;
          t->base_level = 0;
          t->max_level = 1000;
          t->min_filter = GL_NEAREST_MIPMAP_LINEAR;
          t->mag_filter = GL_LINEAR;
          t->wrap_s = GL_REPEAT;
          t->wrap_t = GL_REPEAT;
          t->wrap_r = GL_REPEAT;
          t->compare_func = GL_LEQUAL;
          t->srgb_decode = 0x8A49u /* GL_DECODE_EXT */;
          t->desc_skip_srgb = 0;
          t->max_aniso = 1.0f;
          t->min_lod = -1000.0f;
          t->max_lod = 1000.0f;
          t->lod_bias = 0.0f;
          t->samp_dirty = 1;
          t->desc_idx = k;
          t->samp_idx = 0;
          id = k;
          break;
        }
      }
      if (id == 0 && pass == 0) {
        dkgles_drain_all_deferred();
        for (GLuint k = 1; k < DK_MAX_TEXTURES; k++) {
          if (!g_dk.textures[k].used) g_dk.textures[k].retire_frame = 0;
        }
      }
    }
    textures[i] = id;
    if (id == 0) {
      static int n_tf;
      if (!n_tf) { n_tf = 1; debugPrintf("[dkgles3] WARN: texture table FULL (DK_MAX_TEXTURES=%d)\n", DK_MAX_TEXTURES); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteTextures(GLsizei n, const GLuint *textures) {
  if (!textures) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = textures[i];
    if (id == 0 || id >= DK_MAX_TEXTURES) continue;
    if (g_dk.textures[id].astc_skip_flag) {
      static int s_astc_del_log = 0;
      if (s_astc_del_log < 16) {
        s_astc_del_log++;
        debugPrintf("[dkgles3/ASTC-DEL] tex=%u skip_state=%u frame=%lu\n",
                    id, g_dk.textures[id].astc_skip_flag, (unsigned long)g_dk.frame_count);
      }
    }
    tex_free_storage(&g_dk.textures[id]);
    g_dk.textures[id].retire_frame = g_dk.frame_count + DK_FB_COUNT + 1;
    g_dk.textures[id].used = 0;
    for (GLuint fi = 1; fi < DK_MAX_FBOS; fi++) {
      DkGlesFbo *fb = &g_dk.fbos[fi];
      if (!fb->used) continue;
      for (int ci = 0; ci < DK_MAX_MRT; ci++) {
        if (!fb->color_is_rbo[ci] && fb->color_id[ci] == id) fb->color_id[ci] = 0;
      }
      if (!fb->depth_is_rbo && fb->depth_id == id) fb->depth_id = 0;
    }
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      DkGlContext *ctx = &g_dk.contexts[ci];
      if (!ctx->used) continue;
      for (int u = 0; u < DK_MAX_TEX_UNITS; u++) {
        if (ctx->bound_tex_2d[u] == id) ctx->bound_tex_2d[u] = 0;
        if (ctx->bound_tex_cube[u] == id) ctx->bound_tex_cube[u] = 0;
        if (ctx->bound_tex_2d_array[u] == id) ctx->bound_tex_2d_array[u] = 0;
        if (ctx->bound_tex_3d[u] == id) ctx->bound_tex_3d[u] = 0;
        if (ctx->bound_tex_buffer[u] == id) ctx->bound_tex_buffer[u] = 0;
      }
    }
  }
  DK_UNLOCK();
}

void dk_glBindTexture(GLenum target, GLuint texture) {
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  uint32_t u = (ctx->active_tex_unit < DK_MAX_TEX_UNITS) ? ctx->active_tex_unit : 0;
  if (target == GL_TEXTURE_CUBE_MAP) {
    ctx->bound_tex_cube[u] = texture;
    if (texture > 0 && texture < DK_MAX_TEXTURES && g_dk.textures[texture].used)
      g_dk.textures[texture].target = GL_TEXTURE_CUBE_MAP;
  } else if (target == GL_TEXTURE_2D_ARRAY) {
    ctx->bound_tex_2d_array[u] = texture;
    if (texture > 0 && texture < DK_MAX_TEXTURES && g_dk.textures[texture].used)
      g_dk.textures[texture].target = GL_TEXTURE_2D_ARRAY;
  } else if (target == GL_TEXTURE_3D) {
    ctx->bound_tex_3d[u] = texture;
    if (texture > 0 && texture < DK_MAX_TEXTURES && g_dk.textures[texture].used)
      g_dk.textures[texture].target = GL_TEXTURE_3D;
  } else if (target == 0x8C2Au /* GL_TEXTURE_BUFFER */) {
    ctx->bound_tex_buffer[u] = texture;
    if (texture > 0 && texture < DK_MAX_TEXTURES && g_dk.textures[texture].used)
      g_dk.textures[texture].target = 0x8C2Au;
  } else if (target == GL_TEXTURE_2D || target == 0x8D65u /* GL_TEXTURE_EXTERNAL_OES */) {
    ctx->bound_tex_2d[u] = texture;
    if (texture > 0 && texture < DK_MAX_TEXTURES && g_dk.textures[texture].used)
      g_dk.textures[texture].target = GL_TEXTURE_2D;
  }
  DK_UNLOCK();
}

void dk_glTexBufferRange(GLenum target, GLenum internalformat, GLuint buffer,
                         GLintptr offset, GLsizeiptr size) {
  if (target != 0x8C2Au /* GL_TEXTURE_BUFFER */) return;
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    tex_free_storage(t);
    t->target = 0x8C2Au;
    t->is_buf_tex = 1;
    t->buf_tex_buf = buffer;
    t->buf_tex_fmt = internalformat;
    t->buf_tex_off = (offset > 0) ? (uint32_t)offset : 0u;
    t->buf_tex_sz = (size > 0) ? (uint32_t)size : 0u;
    t->buf_tex_gpu = 0;
    t->has_storage = (buffer != 0) ? 1 : 0;
  }
  DK_UNLOCK();
}

void dk_glTexBuffer(GLenum target, GLenum internalformat, GLuint buffer) {
  dk_glTexBufferRange(target, internalformat, buffer, 0, 0);
}

int dkgles_sync_buf_tex(DkGlesTexture *t) {
  if (!t || !t->used || !t->is_buf_tex) return 0;
  if (t->buf_tex_buf == 0 || t->buf_tex_buf >= DK_MAX_BUFFERS || !g_dk.buffers[t->buf_tex_buf].used) return 0;
  DkGlesBuffer *b = &g_dk.buffers[t->buf_tex_buf];
  DkGpuAddr base = dkgles_get_buffer_gpu(b);
  if (!base || b->size == 0) return 0;
  uint32_t off = t->buf_tex_off;
  if (off >= b->size) return 0;
  uint32_t avail = b->size - off;
  uint32_t sz = (t->buf_tex_sz > 0 && t->buf_tex_sz < avail) ? t->buf_tex_sz : avail;
  DkImageSwizzle swz[4];
  int is_comp = 0, is_depth = 0, expand = 0;
  DkImageFormat dk_fmt = dkgles_map_format(t->buf_tex_fmt, t->buf_tex_fmt, 0, swz, &is_comp, &is_depth, &expand);
  uint32_t bw = 1, bh = 1, bpb = 4;
  dkgles_get_fmt_metrics(dk_fmt, &bw, &bh, &bpb);
  if (bpb == 0) bpb = 4;
  uint32_t texels = sz / bpb;
  if (texels == 0) return 0;

  DkGpuAddr addr = base + off;
  if (t->buf_tex_gpu != addr || t->width != (int)texels || t->dk_fmt != dk_fmt) {
    DkMemBlock mem = NULL;
    uint32_t mem_off = 0;
    if (b->stage_gpu && base == b->stage_gpu &&
        b->stage_frame == g_dk.frame_count && b->stage_gen == g_dk.flush_gen) {
      mem = g_dk.staging_mem[g_dk.frame_slot];
      mem_off = (uint32_t)(base - g_dk.staging_gpu[g_dk.frame_slot]) + off;
    } else if (b->gpu_off != UINT32_MAX && b->gpu_pool < DK_MAX_DATA_POOLS &&
               g_dk.data_pools[b->gpu_pool].mem) {
      mem = g_dk.data_pools[b->gpu_pool].mem;
      mem_off = b->gpu_off + off;
    }
    if (!mem) return 0;
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, g_dk.device);
    lm.type = DkImageType_Buffer;
    lm.flags = 0;
    lm.format = dk_fmt;
    lm.dimensions[0] = texels;
    lm.dimensions[1] = 1;
    lm.dimensions[2] = 1;
    lm.mipLevels = 1;
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    dkImageInitialize(&t->dk_img, &layout, mem, mem_off);
    dkImageViewDefaults(&t->dk_view, &t->dk_img);
    for (int c = 0; c < 4; c++) t->dk_view.swizzle[c] = swz[c];
    t->dk_fmt = dk_fmt;
    t->width = (int)texels;
    t->height = 1;
    t->depth = 1;
    t->levels = 1;
    t->buf_tex_gpu = addr;
    dkgles_update_image_desc(t->desc_idx, &t->dk_view);
  }
  return 1;
}

void dk_glPixelStorei(GLenum pname, GLint param) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (pname == GL_UNPACK_ALIGNMENT) ctx->unpack_align = param;
  else if (pname == GL_PACK_ALIGNMENT) ctx->pack_align = param;
  else if (pname == GL_UNPACK_ROW_LENGTH) ctx->unpack_row_len = param;
  else if (pname == 0x0CF4u /* GL_UNPACK_SKIP_PIXELS */) ctx->unpack_skip_pixels = (param > 0) ? param : 0;
  else if (pname == 0x0CF3u /* GL_UNPACK_SKIP_ROWS */) ctx->unpack_skip_rows = (param > 0) ? param : 0;
  else if (pname == 0x806Eu /* GL_UNPACK_IMAGE_HEIGHT */) ctx->unpack_image_height = (param > 0) ? param : 0;
  else if (pname == 0x806Du /* GL_UNPACK_SKIP_IMAGES */) ctx->unpack_skip_images = (param > 0) ? param : 0;
  else {
    static int s_ps_warn = 0;
    if (s_ps_warn < 4) {
      s_ps_warn++;
      debugPrintf("[dkgles3/WARN] unhandled glPixelStorei pname=0x%x param=%d\n", pname, param);
    }
  }
}

void dk_glTexStorage2D(GLenum target, GLsizei levels, GLenum internalformat, GLsizei width, GLsizei height) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    int expand = 0;
    tex_alloc_storage(t, width, height, levels, internalformat, 0, 0, &expand, 0);
  }
  DK_UNLOCK();
}

void dk_glTexImage2D(GLenum target, GLint level, GLint internalformat,
                     GLsizei width, GLsizei height, GLint border,
                     GLenum format, GLenum type, const void *pixels) {
  (void)border;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    if (level > 0) {
      if (t->has_storage && level < t->levels && (pixels || ctx->cur_unpack_buf > 0)) {
        int expand = ((format == GL_RGB && t->dk_fmt != DkImageFormat_BGR565_Unorm) ||
                      ((type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_UNSIGNED_SHORT_5_5_5_1) &&
                       t->dk_fmt == DkImageFormat_RGBA8_Unorm)) ? 1 : 0;
        upload_tex_pixels(t, cube_face_layer(target), level, 0, 0, width, height, format, type, pixels, expand);
      } else if (pixels || ctx->cur_unpack_buf > 0) {
        static int s_ti_drop_log = 0;
        if (s_ti_drop_log < 8) {
          s_ti_drop_log++;
          debugPrintf("[dkgles3/WARN] texImage2D drop level=%d >= levels=%d (%dx%d fmt=0x%x)\n",
                      level, t->levels, width, height, (unsigned)internalformat);
        }
      }
    } else {
      int expand = 0;
      int will_upload = (pixels || ctx->cur_unpack_buf > 0) ? 1 : 0;
      int ok = 1;
      if (!(t->has_storage && t->levels > 1 && t->width == width && t->height == height)) {
        ok = tex_alloc_storage(t, width, height, 1, (GLenum)internalformat, format, type, &expand, will_upload);
      } else {
        DkImageSwizzle swz[4]; int ic = 0, idp = 0;
        dkgles_map_format((GLenum)internalformat, format, type, swz, &ic, &idp, &expand);
      }
      if (ok && will_upload) {
        upload_tex_pixels(t, cube_face_layer(target), level, 0, 0, width, height, format, type, pixels, expand);
      }
    }
  }
  DK_UNLOCK();
}

void dk_glTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                        GLsizei width, GLsizei height, GLenum format, GLenum type, const void *pixels) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage) {
    int expand = ((format == GL_RGB && t->dk_fmt != DkImageFormat_BGR565_Unorm) ||
                  ((type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_UNSIGNED_SHORT_5_5_5_1) &&
                   t->dk_fmt == DkImageFormat_RGBA8_Unorm)) ? 1 : 0;
    upload_tex_pixels(t, cube_face_layer(target), level, xoffset, yoffset, width, height, format, type, pixels, expand);
  }
  DK_UNLOCK();
}

static void upload_comp_tex(DkGlesTexture *t, const char *tag, uint16_t layer, int level,
                            int xoffset, int yoffset, int width, int height,
                            GLenum gl_fmt, GLsizei imageSize, const void *data) {
  if (g_dk.gl_thread && threadGetSelf() != g_dk.gl_thread) g_dk.perf_non_gl_ops++;
  if (!t || !t->has_storage || level < 0 || level >= t->levels || imageSize <= 0) return;
  if (t->target == GL_TEXTURE_CUBE_MAP) {
    if (layer >= 6) return;
  } else if (t->target == GL_TEXTURE_2D_ARRAY) {
    if (layer >= t->depth) return;
  } else if (t->target == GL_TEXTURE_3D) {
    int md = t->depth >> level; if (md < 1) md = 1;
    if (layer >= md) return;
  } else {
    layer = 0;
  }
  DkGlContext *ctx = dkgles_cur_ctx();
  if (t->sw_etc2) {
    int mw = t->width >> level; if (mw < 1) mw = 1;
    int mh = t->height >> level; if (mh < 1) mh = 1;
    if (xoffset < 0 || yoffset < 0 || xoffset >= mw || yoffset >= mh) return;
    if (xoffset + width > mw) width = mw - xoffset;
    if (yoffset + height > mh) height = mh - yoffset;
    if (width <= 0 || height <= 0) return;

    const void *src_ptr = data;
    if (ctx->cur_unpack_buf > 0 && ctx->cur_unpack_buf < DK_MAX_BUFFERS && g_dk.buffers[ctx->cur_unpack_buf].used) {
      DkGlesBuffer *pbo = &g_dk.buffers[ctx->cur_unpack_buf];
      buf_ensure_cpu_shadow(pbo);
      size_t off = (size_t)(uintptr_t)data;
      if (!pbo->cpu_shadow || off + (size_t)imageSize > pbo->size) return;
      src_ptr = pbo->cpu_shadow + off;
    } else if (!src_ptr || (uintptr_t)src_ptr < 0x10000u) {
      return;
    }

    if ((xoffset > 0 || yoffset > 0 || width < mw || height < mh) &&
        level >= 0 && level < 16 && !(t->uploaded_mip_mask & (1u << level)) &&
        !(level == 0 && t->mip0_cleared)) {
      tex_clear_zero_slice(t, layer, level);
    }

    uint64_t tx_t0 = armGetSystemTick();
    uint32_t total = (uint32_t)width * (uint32_t)height * 4u;
    if (g_dk.frame_active && g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
    DkStageAlloc st = dkgles_staging_alloc(total, 256);
    if (!st.cpu) { g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0; return; }
    if (!mb_etc2_decode_gl(gl_fmt ? gl_fmt : t->internal_fmt, (unsigned)width, (unsigned)height,
                           (const uint8_t *)src_ptr, (size_t)imageSize, (uint8_t *)st.cpu)) {
      memset(st.cpu, 0, total);
    }
    DkImageView v;
    dkImageViewDefaults(&v, &t->dk_img);
    uint32_t rc_z = 0;
    if (t->target == GL_TEXTURE_3D) {
      rc_z = (uint32_t)layer;
    } else {
      v.layerOffset = layer;
      v.layerCount = 1;
    }
    v.mipLevelOffset = (uint8_t)level;
    v.mipLevelCount = 1;
    DkCopyBuf cb = { st.gpu, 0, 0 };
    DkImageRect rc = { (uint32_t)xoffset, (uint32_t)yoffset, rc_z, (uint32_t)width, (uint32_t)height, 1 };
    dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &cb, &v, &rc, 0);
    dkgles_note_gpfifo(1);
    if (level >= 0 && level < 16) {
      uint16_t prev = t->uploaded_mip_mask;
      t->uploaded_mip_mask |= (uint16_t)(1u << level);
      if (t->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(t)) {
        dkgles_flush_texture_desc(t);
      }
    }
    t->last_write_gen = g_dk.barrier_gen;
    g_dk.xfer_dirty |= DK_XFER_IMAGE;
    g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
    return;
  }
  if (!t->is_compressed) {
    debugPrintf("[dkgles3/ERR] %s on non-compressed tex id=%u fmt=0x%x dk=%d\n",
                tag, t->desc_idx, gl_fmt, (int)t->dk_fmt);
    return;
  }
  int mw = t->width >> level; if (mw < 1) mw = 1;
  int mh = t->height >> level; if (mh < 1) mh = 1;
  if (xoffset < 0 || yoffset < 0 || xoffset >= mw || yoffset >= mh) return;
  if (xoffset + width > mw) width = mw - xoffset;
  if (yoffset + height > mh) height = mh - yoffset;
  if (width <= 0 || height <= 0) return;

  const void *src_ptr = data;
  if (ctx->cur_unpack_buf > 0 && ctx->cur_unpack_buf < DK_MAX_BUFFERS && g_dk.buffers[ctx->cur_unpack_buf].used) {
    DkGlesBuffer *pbo = &g_dk.buffers[ctx->cur_unpack_buf];
    buf_ensure_cpu_shadow(pbo);
    size_t off = (size_t)(uintptr_t)data;
    if (!pbo->cpu_shadow || off + (size_t)imageSize > pbo->size) {
      g_dk.perf_gl_drops++;
      static int s_pbo_warn = 0;
      if (s_pbo_warn < 16) {
        s_pbo_warn++;
        debugPrintf("[dkgles3/DROP] %s PBO fail tex=%u pbo=%u off=%zu imgSz=%d pboSz=%u hasShadow=%d\n",
                    tag, t->desc_idx, ctx->cur_unpack_buf, off, imageSize, pbo->size, pbo->cpu_shadow != NULL);
      }
      return;
    }
    src_ptr = pbo->cpu_shadow + off;
  } else if (!src_ptr || (uintptr_t)src_ptr < 0x10000u) {
    g_dk.perf_gl_drops++;
    static int s_src_warn = 0;
    if (s_src_warn < 16) {
      s_src_warn++;
      debugPrintf("[dkgles3/DROP] %s invalid src_ptr=%p tex=%u lv=%d %dx%d fmt=0x%x imgSz=%d\n",
                  tag, src_ptr, t->desc_idx, level, width, height, gl_fmt, imageSize);
    }
    return;
  }

  if (ctx->unpack_row_len != 0 || ctx->unpack_skip_pixels != 0 || ctx->unpack_skip_rows != 0) {
    static int s_comp_upk = 0;
    if (s_comp_upk < 8) {
      s_comp_upk++;
      debugPrintf("[dkgles3/WARN] compTex unpack state row=%d sp=%d sr=%d tex=%u\n",
                  ctx->unpack_row_len, ctx->unpack_skip_pixels, ctx->unpack_skip_rows, t->desc_idx);
    }
  }

  uint32_t bw = 4, bh = 4, bpb = 16;
  dkgles_get_fmt_metrics(t->dk_fmt, &bw, &bh, &bpb);
  uint32_t bx = ((uint32_t)width + bw - 1u) / bw;
  uint32_t by = ((uint32_t)height + bh - 1u) / bh;
  uint32_t need = bx * by * bpb;
  if (imageSize > 0 && (uint32_t)imageSize != need) {
    g_dk.perf_fmt_mismatch++;
    static int s_csz_log = 0;
    if (s_csz_log < 16) {
      s_csz_log++;
      debugPrintf("[dkgles3/DIAG-FMT] compTex size mismatch tex=%u lv=%d %dx%d fmt=0x%x dk=%d imgSz=%d need=%u\n",
                  t->desc_idx, level, width, height, gl_fmt, (int)t->dk_fmt, imageSize, need);
    }
  }
  uint32_t alloc_sz = ((uint32_t)imageSize > need) ? (uint32_t)imageSize : need;

  int is_astc = is_astc_dk_fmt(t->dk_fmt);
  if (is_astc && (xoffset > 0 || yoffset > 0 || width < mw || height < mh) &&
      level >= 0 && level < 16 && !(t->uploaded_mip_mask & (1u << level))) {
    tex_clear_astc_void_slice(t, layer, level);
  }

  uint64_t tx_t0 = armGetSystemTick();
  if (g_dk.frame_active && g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
  DkStageAlloc st = dkgles_staging_alloc(alloc_sz, 256);
  if (!st.cpu) {
    g_dk.perf_gl_drops++;
    static int s_cstg_drop = 0;
    if (s_cstg_drop < 16) {
      s_cstg_drop++;
      debugPrintf("[dkgles3/DROP] compTex staging OOM tex=%u %dx%d alloc_sz=%u\n",
                  t->desc_idx, width, height, alloc_sz);
    }
    g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
    return;
  }
  uint32_t copy_sz = ((uint32_t)imageSize < alloc_sz) ? (uint32_t)imageSize : alloc_sz;
  static const uint8_t kAstcVoid[16] = {
    0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
  };
  static const uint8_t kAstcWhite[16] = {
    0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF
  };
  if (is_astc) {
    uint32_t nblk = copy_sz / 16u;
    uint32_t zero_blk = 0, bad_blk = 0, ff_blk = 0, hdr_blk = 0;
    const uint8_t *sb = (const uint8_t *)src_ptr;
    uint8_t *db = (uint8_t *)st.cpu;
    uint64_t head_lo = 0, head_hi = 0;
    int is_heap_ptr_head = 0;
    for (uint32_t bi = 0; bi < nblk; bi++) {
      uint64_t lo, hi;
      memcpy(&lo, sb + (size_t)bi * 16u, 8);
      memcpy(&hi, sb + (size_t)bi * 16u + 8u, 8);
      if (bi == 0) { head_lo = lo; head_hi = hi; }
      if (nblk >= 4u && bi < 4u && (lo & 0xFu) == 0u) {
        uint64_t hi32 = lo >> 32;
        if ((hi32 >= 0x01u && hi32 <= 0x7Fu &&
             (hi == 0ULL || (hi <= 0x01000000ULL && (hi & 0xFu) == 0u))) ||
            (hi32 == 0u && lo >= 0x00100000ULL && hi == 0ULL)) {
          is_heap_ptr_head = 1;
        }
      }
      if ((lo | hi) == 0ULL) {
        memcpy(db + (size_t)bi * 16u, kAstcVoid, 16u);
        zero_blk++;
      } else if (lo == ~0ULL && hi == ~0ULL) {
        memcpy(db + (size_t)bi * 16u, kAstcVoid, 16u);
        ff_blk++;
        bad_blk++;
      } else {
        int is_valid_ldr_ve = ((lo & 0x1FFu) == 0x1FCu) && ((lo & 0xE00u) == 0xC00u);
        int is_hdr_ve = ((lo & 0x3FFu) == 0x3FCu) && (((lo >> 10) & 3u) == 3u);
        int is_bad = (((lo & 0xFu) == 0u) ||
                      (((lo & 0x1E3u) == 0x1E0u) && !is_valid_ldr_ve && !is_hdr_ve));
        if (is_bad) {
          bad_blk++;
          memcpy(db + (size_t)bi * 16u, kAstcVoid, 16u);
        } else if (is_hdr_ve) {
          hdr_blk++;
          memcpy(db + (size_t)bi * 16u, kAstcWhite, 16u);
        } else {
          int is_hdr_cem = 0;
          if ((lo & 0x1FFu) != 0x1FCu) {
            uint32_t parts_m1 = (uint32_t)((lo >> 11) & 3u);
            if (parts_m1 == 0u) {
              uint32_t cem = (uint32_t)((lo >> 13) & 0xFu);
              if (cem == 2u || cem == 3u || cem == 7u || cem == 11u || cem == 14u || cem == 15u)
                is_hdr_cem = 1;
            } else if (((lo >> 23) & 3u) == 0u) {
              uint32_t cem = (uint32_t)((lo >> 25) & 0xFu);
              if (cem == 2u || cem == 3u || cem == 7u || cem == 11u || cem == 14u || cem == 15u)
                is_hdr_cem = 1;
            }
          }
          if (is_hdr_cem) {
            hdr_blk++;
            memcpy(db + (size_t)bi * 16u, kAstcWhite, 16u);
          } else {
            memcpy(db + (size_t)bi * 16u, sb + (size_t)bi * 16u, 16u);
          }
        }
      }
    }
    uint32_t rem_in = copy_sz - nblk * 16u;
    if (rem_in) memcpy(db + (size_t)nblk * 16u, sb + (size_t)nblk * 16u, rem_in);
    if (zero_blk) g_dk.perf_astc_zero_fix += zero_blk;
    if (hdr_blk || ff_blk) {
      g_dk.perf_astc_hdr_or_ff += (uint64_t)hdr_blk + (uint64_t)ff_blk;
      static int s_astc_hdr_log = 0;
      if (s_astc_hdr_log < 24) {
        s_astc_hdr_log++;
        debugPrintf("[dkgles3/ASTC-HDR] tex=%u %dx%d lv=%d fmt=0x%x dk=%d hdr_blk=%u ff_blk=%u head=%016llx_%016llx\n",
                    t->desc_idx, width, height, level, gl_fmt, (int)t->dk_fmt,
                    hdr_blk, ff_blk, (unsigned long long)head_lo, (unsigned long long)head_hi);
      }
    }
    if (zero_blk > 0 || bad_blk > 0) {
      static int s_astc_diag = 0;
      if (s_astc_diag < 32) {
        s_astc_diag++;
        debugPrintf("[dkgles3/ASTC] tex=%u tgt=0x%x %dx%d lv=%d/%d fmt=0x%x dk=%d imgSz=%d need=%u pbo=%u zero_blk=%u bad_blk=%u head=%016llx_%016llx\n",
                    t->desc_idx, t->target, width, height, level, t->levels, gl_fmt, (int)t->dk_fmt,
                    imageSize, need, ctx->cur_unpack_buf, zero_blk, bad_blk,
                    (unsigned long long)head_lo, (unsigned long long)head_hi);
      }
    }
    int is_all_zero_mip  = (nblk >= 4u && zero_blk == nblk);
    int is_corrupt_mip   =
        (nblk >= 16u && (((bad_blk + zero_blk) * 100u >= nblk) || bad_blk >= 8u)) ||
        (nblk >= 4u && nblk < 16u && ((bad_blk + zero_blk) * 4u >= nblk));
    if (is_heap_ptr_head || is_all_zero_mip || is_corrupt_mip) {
      g_dk.perf_astc_guard_skips++;
      static int s_astc_guard_log = 0;
      if (s_astc_guard_log < 32) {
        s_astc_guard_log++;
        debugPrintf("[dkgles3/ASTC-GUARD] tex=%u lv=%d/%d %dx%d pbo=%u heap=%d all0=%d bad=%u hdr=%u head=%016llx_%016llx action=%s\n",
                    t->desc_idx, level, t->levels, width, height, ctx->cur_unpack_buf,
                    is_heap_ptr_head, is_all_zero_mip, bad_blk, hdr_blk,
                    (unsigned long long)head_lo, (unsigned long long)head_hi,
                    (t->levels > 1 && t->uploaded_mip_mask != 0 && level < t->levels - 1) ? "skip" : "void");
      }
      if (t->levels > 1 && t->uploaded_mip_mask != 0 && level < t->levels - 1) {
        t->astc_skip_flag = 1;
        g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
        return;
      }
      if (is_heap_ptr_head || is_corrupt_mip) {
        for (uint32_t bi = 0; bi < nblk; bi++) {
          memcpy(db + (size_t)bi * 16u, kAstcVoid, 16u);
        }
      }
    }
  } else {
    memcpy(st.cpu, src_ptr, copy_sz);
  }
  if (alloc_sz > copy_sz) {
    if (is_astc) {
      /* ARM ASTC void-extent black-transparent block (all-zero block renders #FF00FF on Tegra X1!) */
      uint8_t *tail = (uint8_t *)st.cpu + copy_sz;
      size_t rem = alloc_sz - copy_sz;
      size_t mis = (16u - (copy_sz & 15u)) & 15u;
      if (mis > rem) mis = rem;
      if (mis) { memset(tail, 0, mis); tail += mis; rem -= mis; }
      while (rem >= 16u) { memcpy(tail, kAstcVoid, 16u); tail += 16u; rem -= 16u; }
      if (rem) memset(tail, 0, rem);
    } else {
      memset((uint8_t *)st.cpu + copy_sz, 0, alloc_sz - copy_sz);
    }
  }

  dkgles_record_op("%s ly=%u lv=%d %dx%d+%d,%d fmt=0x%x dk=%d imgSz=%d need=%u",
                   tag, (unsigned)layer, level, width, height, xoffset, yoffset, gl_fmt, (int)t->dk_fmt, imageSize, need);

  DkImageView v;
  dkImageViewDefaults(&v, &t->dk_img);
  uint32_t rc_z = 0;
  if (t->target == GL_TEXTURE_3D) {
    rc_z = (uint32_t)layer;
  } else {
    v.layerOffset = layer;
    v.layerCount = 1;
  }
  v.mipLevelOffset = (uint8_t)level;
  v.mipLevelCount = 1;
  DkCopyBuf cb = { st.gpu, 0, 0 };
  DkImageRect rc = { (uint32_t)xoffset, (uint32_t)yoffset, rc_z, (uint32_t)width, (uint32_t)height, 1 };
  if (is_astc && width >= 128 && height <= 32) {
    static int s_thin_astc_log = 0;
    if (s_thin_astc_log < 16) {
      s_thin_astc_log++;
      debugPrintf("[dkgles3/ASTC-THIN] tex=%u %dx%d+%d,%d lv=%d/%d fmt=0x%x dk=%d imgSz=%d need=%u pbo=%u off=0x%x\n",
                  t->desc_idx, width, height, xoffset, yoffset, level, t->levels,
                  gl_fmt, (int)t->dk_fmt, imageSize, need, ctx->cur_unpack_buf, t->img_off);
    }
  }
  dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &cb, &v, &rc, 0);
  dkgles_note_gpfifo(1);
  if (t->target == GL_TEXTURE_CUBE_MAP) {
    static int s_cube_comp_log = 0;
    if (s_cube_comp_log < 16) {
      s_cube_comp_log++;
      debugPrintf("[dkgles3/CUBE-COMP] tex=%u ly=%u lv=%d %dx%d fmt=0x%x dk=%d imgSz=%d\n",
                  t->desc_idx, (unsigned)layer, level, width, height, gl_fmt, (int)t->dk_fmt, imageSize);
    }
  }
  t->last_write_gen = g_dk.barrier_gen;
  g_dk.xfer_dirty |= DK_XFER_IMAGE;
  if (level >= 0 && level < 16) {
    uint16_t prev = t->uploaded_mip_mask;
    t->uploaded_mip_mask |= (uint16_t)(1u << level);
    if (t->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(t)) {
      dkgles_flush_texture_desc(t);
    }
  }
  g_dk.perf_tex_ticks += armGetSystemTick() - tx_t0;
}

void dk_glCompressedTexImage2D(GLenum target, GLint level, GLenum internalformat,
                               GLsizei width, GLsizei height, GLint border,
                               GLsizei imageSize, const void *data) {
  (void)border;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    if (t->has_storage && t->mip_drop > 0) {
      if (level >= (GLint)t->mip_drop) {
        GLint dk_lv = level - (GLint)t->mip_drop;
        if (dk_lv < t->levels) {
          upload_comp_tex(t, "compTex2D", cube_face_layer(target), dk_lv, 0, 0, width, height, internalformat, imageSize, data);
        }
      }
    } else if (level > 0) {
      if (t->has_storage && level < t->levels) {
        upload_comp_tex(t, "compTex2D", cube_face_layer(target), level, 0, 0, width, height, internalformat, imageSize, data);
      } else {
        static int s_mip_drop_log = 0;
        if (s_mip_drop_log < 4) {
          s_mip_drop_log++;
          debugPrintf("[dkgles3/WARN] compTex2D level=%d >= levels=%d (%dx%d fmt=0x%x)\n",
                      level, t->levels, width, height, internalformat);
        }
      }
    } else {
      int ok = 1;
      if (!(t->has_storage && t->levels > 1 && t->width == width && t->height == height)) {
        int expand = 0;
        int will_upload = (data || ctx->cur_unpack_buf > 0) ? 1 : 0;
        ok = tex_alloc_storage(t, width, height, 1, internalformat, internalformat, 0, &expand, will_upload);
      }
      if (ok) {
        upload_comp_tex(t, "compTex2D", cube_face_layer(target), level, 0, 0, width, height, internalformat, imageSize, data);
      }
    }
  }
  DK_UNLOCK();
}

static void copy_image_sub_data_locked(GLuint srcName, GLenum srcTarget, GLint srcLevel,
                                       GLint srcX, GLint srcY, GLint srcZ,
                                       GLuint dstName, GLenum dstTarget, GLint dstLevel,
                                       GLint dstX, GLint dstY, GLint dstZ,
                                       GLsizei width, GLsizei height, GLsizei depth) {
  (void)srcTarget; (void)dstTarget;
  if (srcName == 0 || srcName >= DK_MAX_TEXTURES || !g_dk.textures[srcName].used || !g_dk.textures[srcName].has_storage) return;
  if (dstName == 0 || dstName >= DK_MAX_TEXTURES || !g_dk.textures[dstName].used || !g_dk.textures[dstName].has_storage) return;
  DkGlesTexture *st = &g_dk.textures[srcName];
  DkGlesTexture *dt = &g_dk.textures[dstName];
  srcLevel -= (GLint)st->mip_drop;
  dstLevel -= (GLint)dt->mip_drop;
  if (srcLevel < 0 || dstLevel < 0) return;
  if (srcLevel >= st->levels || dstLevel >= dt->levels) {
    g_dk.perf_gl_drops++;
    static int s_ci_lv = 0;
    if (s_ci_lv < 16) { s_ci_lv++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=level\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel); }
    return;
  }
  if (width <= 0 || height <= 0 || depth <= 0 || srcX < 0 || srcY < 0 || dstX < 0 || dstY < 0 || srcZ < 0 || dstZ < 0) {
    g_dk.perf_gl_drops++;
    static int s_ci_bn = 0;
    if (s_ci_bn < 16) { s_ci_bn++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=neg_bounds\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel); }
    return;
  }

  uint32_t sbw = 1, sbh = 1, sbpb = 4;
  uint32_t dbw = 1, dbh = 1, dbpb = 4;
  dkgles_get_fmt_metrics(st->dk_fmt, &sbw, &sbh, &sbpb);
  dkgles_get_fmt_metrics(dt->dk_fmt, &dbw, &dbh, &dbpb);
  if (sbw != dbw || sbh != dbh || sbpb != dbpb) {
    g_dk.perf_gl_drops++;
    static int s_ci_mm = 0;
    if (s_ci_mm < 16) { s_ci_mm++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=fmt_metrics(%ux%ux%u!=%ux%ux%u)\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel, sbw, sbh, sbpb, dbw, dbh, dbpb); }
    return;
  }

  int smw = st->width >> srcLevel; if (smw < 1) smw = 1;
  int smh = st->height >> srcLevel; if (smh < 1) smh = 1;
  int dmw = dt->width >> dstLevel; if (dmw < 1) dmw = 1;
  int dmh = dt->height >> dstLevel; if (dmh < 1) dmh = 1;
  if (srcX >= smw || srcY >= smh || dstX >= dmw || dstY >= dmh) {
    g_dk.perf_gl_drops++;
    static int s_ci_oob = 0;
    if (s_ci_oob < 16) { s_ci_oob++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=xy_oob\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel); }
    return;
  }
  if (srcX + width > smw) width = smw - srcX;
  if (dstX + width > dmw) width = dmw - dstX;
  if (srcY + height > smh) height = smh - srcY;
  if (dstY + height > dmh) height = dmh - dstY;
  if (width <= 0 || height <= 0) return;

  int s_max_z = (st->target == GL_TEXTURE_CUBE_MAP) ? 6 : (st->target == GL_TEXTURE_2D_ARRAY ? st->depth : (st->target == GL_TEXTURE_3D ? ((st->depth >> srcLevel) > 0 ? (st->depth >> srcLevel) : 1) : 1));
  int d_max_z = (dt->target == GL_TEXTURE_CUBE_MAP) ? 6 : (dt->target == GL_TEXTURE_2D_ARRAY ? dt->depth : (dt->target == GL_TEXTURE_3D ? ((dt->depth >> dstLevel) > 0 ? (dt->depth >> dstLevel) : 1) : 1));
  if (srcZ >= s_max_z || dstZ >= d_max_z) {
    g_dk.perf_gl_drops++;
    static int s_ci_zoob = 0;
    if (s_ci_zoob < 16) { s_ci_zoob++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=z_oob\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel); }
    return;
  }
  if (srcZ + depth > s_max_z) depth = s_max_z - srcZ;
  if (dstZ + depth > d_max_z) depth = d_max_z - dstZ;
  if (depth <= 0) return;

  uint32_t bx = ((uint32_t)width  + sbw - 1u) / sbw;
  uint32_t by = ((uint32_t)height + sbh - 1u) / sbh;
  uint32_t slice_bytes = bx * by * sbpb;
  if (slice_bytes == 0 || slice_bytes > 16u * 1024u * 1024u) return;

  if (st->is_compressed && !st->sw_etc2 && srcLevel >= 0 && srcLevel < 16 &&
      !(st->uploaded_mip_mask & (1u << srcLevel))) {
    static int s_copy_skip = 0;
    if (s_copy_skip < 16) {
      s_copy_skip++;
      debugPrintf("[dkgles3/WARN] CopyImage skipped un-uploaded src=%u lv=%d -> dst=%u lv=%d\n",
                  srcName, srcLevel, dstName, dstLevel);
    }
    return;
  }

  dkgles_ensure_frame();
  if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
  if (g_dk.xfer_dirty & DK_XFER_IMAGE)
    dkgles_flush_xfer_barrier();
  dkgles_record_op("copyImg(stg) %u(%d)->%u(%d) %dx%dx%d", srcName, srcLevel, dstName, dstLevel, width, height, depth);

  for (GLsizei z = 0; z < depth; z++) {
    if (dt->is_compressed && is_astc_dk_fmt(dt->dk_fmt) &&
        (dstX > 0 || dstY > 0 || width < dmw || height < dmh) &&
        dstLevel >= 0 && dstLevel < 16 && !(dt->uploaded_mip_mask & (1u << dstLevel))) {
      tex_clear_astc_void_slice(dt, (uint16_t)(dstZ + z), dstLevel);
    } else if (!dt->is_compressed && !dt->is_depth &&
               (dstX > 0 || dstY > 0 || width < dmw || height < dmh) &&
               dstLevel >= 0 && dstLevel < 16 && !(dt->uploaded_mip_mask & (1u << dstLevel)) &&
               !(dstLevel == 0 && dt->mip0_cleared)) {
      tex_clear_zero_slice(dt, (uint16_t)(dstZ + z), dstLevel);
    }
    if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
    DkStageAlloc tmp = dkgles_staging_alloc(slice_bytes, 256);
    if (!tmp.cpu) {
      g_dk.perf_gl_drops++;
      static int s_ci_stg = 0;
      if (s_ci_stg < 16) { s_ci_stg++; debugPrintf("[dkgles3/DROP] CopyImage drop src=%u(dk=%d lv=%d) dst=%u(dk=%d lv=%d) reason=staging_oom\n", srcName, (int)st->dk_fmt, srcLevel, dstName, (int)dt->dk_fmt, dstLevel); }
      break;
    }
    DkImageView sv, dv;
    dkImageViewDefaults(&sv, &st->dk_img);
    dkImageViewDefaults(&dv, &dt->dk_img);
    sv.mipLevelOffset = (uint8_t)srcLevel; sv.mipLevelCount = 1;
    dv.mipLevelOffset = (uint8_t)dstLevel; dv.mipLevelCount = 1;
    uint32_t sz_off = 0, dz_off = 0;
    if (st->target == GL_TEXTURE_CUBE_MAP || st->target == GL_TEXTURE_2D_ARRAY) {
      sv.layerOffset = (uint16_t)(srcZ + z); sv.layerCount = 1;
    } else if (st->target == GL_TEXTURE_3D) {
      sz_off = (uint32_t)(srcZ + z);
    }
    if (dt->target == GL_TEXTURE_CUBE_MAP || dt->target == GL_TEXTURE_2D_ARRAY) {
      dv.layerOffset = (uint16_t)(dstZ + z); dv.layerCount = 1;
    } else if (dt->target == GL_TEXTURE_3D) {
      dz_off = (uint32_t)(dstZ + z);
    }
    DkCopyBuf cb = { tmp.gpu, 0, 0 };
    DkImageRect sr = { (uint32_t)srcX, (uint32_t)srcY, sz_off, (uint32_t)width, (uint32_t)height, 1 };
    DkImageRect dr = { (uint32_t)dstX, (uint32_t)dstY, dz_off, (uint32_t)width, (uint32_t)height, 1 };
    dkCmdBufCopyImageToBuffer(g_dk.cmdbuf, &sv, &sr, &cb, 0);
    dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_L2Cache);
    dkCmdBufCopyBufferToImage(g_dk.cmdbuf, &cb, &dv, &dr, 0);
    dkgles_note_gpfifo(3);
  }
  dt->last_write_gen = g_dk.barrier_gen;
  g_dk.xfer_dirty |= DK_XFER_IMAGE;
  if (dstLevel >= 0 && dstLevel < 16) {
    uint16_t prev = dt->uploaded_mip_mask;
    dt->uploaded_mip_mask |= (uint16_t)(1u << dstLevel);
    if (!dt->is_depth && dt->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(dt)) {
      dkgles_flush_texture_desc(dt);
    }
  }

  static int s_copy_log = 0;
  if (s_copy_log < 8) {
    s_copy_log++;
    debugPrintf("[dkgles3] glCopyImageSubData(staging) src=%u(lv=%d dk=%d) -> dst=%u(lv=%d dk=%d) %dx%dx%d bytes=%u\n",
                srcName, srcLevel, (int)st->dk_fmt, dstName, dstLevel, (int)dt->dk_fmt, width, height, depth, slice_bytes);
  }
}

void dk_glCopyImageSubData(GLuint srcName, GLenum srcTarget, GLint srcLevel,
                           GLint srcX, GLint srcY, GLint srcZ,
                           GLuint dstName, GLenum dstTarget, GLint dstLevel,
                           GLint dstX, GLint dstY, GLint dstZ,
                           GLsizei width, GLsizei height, GLsizei depth) {
  DK_LOCK();
  copy_image_sub_data_locked(srcName, srcTarget, srcLevel, srcX, srcY, srcZ,
                             dstName, dstTarget, dstLevel, dstX, dstY, dstZ,
                             width, height, depth);
  DK_UNLOCK();
}

void dk_glUploadTexture2DDirect(GLuint tex, int w, int h, const void *rgba) {
  DK_LOCK();
  if (tex > 0 && tex < DK_MAX_TEXTURES && g_dk.textures[tex].used && w > 0 && h > 0 && rgba) {
    DkGlesTexture *t = &g_dk.textures[tex];
    int ok = 1;
    if (!t->has_storage || t->width != w || t->height != h || t->is_compressed) {
      int expand = 0;
      ok = tex_alloc_storage(t, w, h, 1, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, &expand, 1);
      if (ok) {
        t->min_filter = GL_LINEAR;
        t->mag_filter = GL_LINEAR;
        t->wrap_s = GL_CLAMP_TO_EDGE;
        t->wrap_t = GL_CLAMP_TO_EDGE;
        t->samp_dirty = 1;
      }
    }
    if (ok) {
      DkGlContext *ctx = dkgles_cur_ctx();
      GLuint saved_pbo = ctx->cur_unpack_buf;
      GLint  saved_row = ctx->unpack_row_len;
      GLint  saved_aln = ctx->unpack_align;
      GLint  saved_sp  = ctx->unpack_skip_pixels;
      GLint  saved_sr  = ctx->unpack_skip_rows;
      GLint  saved_ih  = ctx->unpack_image_height;
      GLint  saved_si  = ctx->unpack_skip_images;
      ctx->cur_unpack_buf = 0;
      ctx->unpack_row_len = 0;
      ctx->unpack_align = 4;
      ctx->unpack_skip_pixels = 0;
      ctx->unpack_skip_rows = 0;
      ctx->unpack_image_height = 0;
      ctx->unpack_skip_images = 0;
      dkgles_ensure_frame();
      upload_tex_pixels(t, 0, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba, 0);
      ctx->cur_unpack_buf = saved_pbo;
      ctx->unpack_row_len = saved_row;
      ctx->unpack_align = saved_aln;
      ctx->unpack_skip_pixels = saved_sp;
      ctx->unpack_skip_rows = saved_sr;
      ctx->unpack_image_height = saved_ih;
      ctx->unpack_skip_images = saved_si;
    }
  }
  DK_UNLOCK();
}

void dk_glCompressedTexSubImage2D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                                  GLsizei width, GLsizei height, GLenum format,
                                  GLsizei imageSize, const void *data) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage && imageSize > 0) {
    if (level < (GLint)t->mip_drop) {
      DK_UNLOCK();
      return;
    }
    GLint dk_lv = level - (GLint)t->mip_drop;
    if (dk_lv < t->levels) {
      upload_comp_tex(t, "compTexSub2D", cube_face_layer(target), dk_lv, xoffset, yoffset, width, height, format, imageSize, data);
    } else {
      g_dk.perf_gl_drops++;
      static int s_cts_drop = 0;
      if (s_cts_drop < 16) {
        s_cts_drop++;
        debugPrintf("[dkgles3/DROP] compTexSub2D tgt=0x%x lv=%d dk_lv=%d imgSz=%d hasT=%d hasSt=%d lvls=%d\n",
                    target, level, dk_lv, imageSize, t != NULL, t ? t->has_storage : 0, t ? t->levels : 0);
      }
    }
  } else {
    g_dk.perf_gl_drops++;
    static int s_cts_drop = 0;
    if (s_cts_drop < 16) {
      s_cts_drop++;
      debugPrintf("[dkgles3/DROP] compTexSub2D tgt=0x%x lv=%d imgSz=%d hasT=%d hasSt=%d lvls=%d\n",
                  target, level, imageSize, t != NULL, t ? t->has_storage : 0, t ? t->levels : 0);
    }
  }
  DK_UNLOCK();
}

void dk_glTexStorage3D(GLenum target, GLsizei levels, GLenum internalformat,
                       GLsizei width, GLsizei height, GLsizei depth) {
  if (target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_3D) return;
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && depth > 0) {
    if (target == GL_TEXTURE_3D) {
      g_dk.perf_tex3d_ops++;
      static int s_t3d_log = 0;
      if (s_t3d_log < 8) {
        s_t3d_log++;
        debugPrintf("[dkgles3/3D] glTexStorage3D tex=%u %dx%dx%d lv=%d fmt=0x%x\n",
                    t->desc_idx, width, height, depth, levels, internalformat);
      }
    }
    int expand = 0;
    tex_alloc_storage_d(t, width, height, depth, levels, internalformat, 0, 0, &expand, 0);
  }
  DK_UNLOCK();
}

void dk_glTexImage3D(GLenum target, GLint level, GLint internalformat,
                     GLsizei width, GLsizei height, GLsizei depth,
                     GLint border, GLenum format, GLenum type, const void *pixels) {
  (void)border;
  if (target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_3D) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && width > 0 && height > 0 && depth > 0) {
    if (target == GL_TEXTURE_3D) {
      g_dk.perf_tex3d_ops++;
      static int s_t3di_log = 0;
      if (s_t3di_log < 8) {
        s_t3di_log++;
        debugPrintf("[dkgles3/3D] glTexImage3D tex=%u lv=%d %dx%dx%d fmt=0x%x/0x%x/0x%x hasPx=%d\n",
                    t->desc_idx, level, width, height, depth, internalformat, format, type,
                    (pixels || ctx->cur_unpack_buf > 0) ? 1 : 0);
      }
    }
    int expand = 0;
    int ok = 1;
    if (level == 0) {
      if (!t->has_storage || t->width != width || t->height != height || t->depth != depth) {
        ok = tex_alloc_storage_d(t, width, height, depth, 1, (GLenum)internalformat, format, type, &expand, 0);
      }
    }
    if (ok && t->has_storage && level >= 0 && level < t->levels && (pixels || ctx->cur_unpack_buf > 0)) {
      dk_glTexSubImage3D(target, level, 0, 0, 0, width, height, depth, format, type, pixels);
    }
  }
  DK_UNLOCK();
}

void dk_glCompressedTexImage3D(GLenum target, GLint level, GLenum internalformat,
                               GLsizei width, GLsizei height, GLsizei depth,
                               GLint border, GLsizei imageSize, const void *data) {
  (void)border;
  if (target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_3D) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && width > 0 && height > 0 && depth > 0) {
    if (target == GL_TEXTURE_3D) g_dk.perf_tex3d_ops++;
    int expand = 0;
    int ok = 1;
    if (t->has_storage && t->mip_drop > 0) {
      if (level >= (GLint)t->mip_drop) {
        GLint dk_lv = level - (GLint)t->mip_drop;
        if (dk_lv < t->levels && imageSize > 0 && (data || ctx->cur_unpack_buf > 0)) {
          dk_glCompressedTexSubImage3D(target, level, 0, 0, 0, width, height, depth, internalformat, imageSize, data);
        }
      }
    } else {
      if (level == 0) {
        if (!t->has_storage || t->width != width || t->height != height || t->depth != depth) {
          ok = tex_alloc_storage_d(t, width, height, depth, 1, internalformat, internalformat, 0, &expand, 0);
        }
      }
      if (ok && t->has_storage && level >= 0 && level < t->levels && imageSize > 0 && (data || ctx->cur_unpack_buf > 0)) {
        dk_glCompressedTexSubImage3D(target, level, 0, 0, 0, width, height, depth, internalformat, imageSize, data);
      }
    }
  }
  DK_UNLOCK();
}

void dk_glTexSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
                        GLsizei width, GLsizei height, GLsizei depth,
                        GLenum format, GLenum type, const void *pixels) {
  if (target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_3D) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage && depth > 0 && zoffset >= 0 && level >= 0 && level < t->levels &&
      (pixels || ctx->cur_unpack_buf > 0)) {
    int max_d = (target == GL_TEXTURE_3D) ? (t->depth >> level) : t->depth;
    if (max_d < 1) max_d = 1;
    if (zoffset < max_d) {
      if (zoffset + depth > max_d) depth = max_d - zoffset;
      if (depth > 0) {
        int expand = ((format == GL_RGB && t->dk_fmt != DkImageFormat_BGR565_Unorm) ||
                      ((type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_UNSIGNED_SHORT_5_5_5_1) &&
                       t->dk_fmt == DkImageFormat_RGBA8_Unorm)) ? 1 : 0;
        int bpp = fmt_bpp(format, type);
        uint32_t row = (uint32_t)(width * bpp);
        uint32_t align = (ctx->unpack_align > 0) ? (uint32_t)ctx->unpack_align : 4u;
        uint32_t pitch = (ctx->unpack_row_len > 0) ? (uint32_t)(ctx->unpack_row_len * bpp) : align_up32(row, align);
        uint32_t img_h = (ctx->unpack_image_height > 0) ? (uint32_t)ctx->unpack_image_height : (uint32_t)height;
        size_t slice_sz = (size_t)pitch * (size_t)img_h;
        size_t skip_imgs = (ctx->unpack_skip_images > 0) ? ((size_t)ctx->unpack_skip_images * slice_sz) : 0u;
        for (GLsizei z = 0; z < depth; z++) {
          const void *p = (const void *)((uintptr_t)pixels + skip_imgs + (size_t)z * slice_sz);
          upload_tex_pixels(t, (uint16_t)(zoffset + z), level, xoffset, yoffset, width, height, format, type, p, expand);
        }
      }
    }
  }
  DK_UNLOCK();
}

void dk_glCompressedTexSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset, GLint zoffset,
                                  GLsizei width, GLsizei height, GLsizei depth,
                                  GLenum format, GLsizei imageSize, const void *data) {
  if (target != GL_TEXTURE_2D_ARRAY && target != GL_TEXTURE_3D) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage && depth > 0 && zoffset >= 0 && imageSize > 0 &&
      (data || ctx->cur_unpack_buf > 0)) {
    if (level < (GLint)t->mip_drop) {
      DK_UNLOCK();
      return;
    }
    GLint dk_lv = level - (GLint)t->mip_drop;
    if (dk_lv >= 0 && dk_lv < t->levels) {
      int max_d = (target == GL_TEXTURE_3D) ? (t->depth >> dk_lv) : t->depth;
      if (max_d < 1) max_d = 1;
      if (zoffset < max_d) {
        if (zoffset + depth > max_d) depth = max_d - zoffset;
        if (depth > 0) {
          static int s_c3d_log = 0;
          if (s_c3d_log < 8) {
            s_c3d_log++;
            debugPrintf("[dkgles3] compTexSub3D tex=%u tgt=0x%x ly=%d+%d lv=%d dk_lv=%d %dx%d fmt=0x%x imgSz=%d pbo=%u\n",
                        t->desc_idx, target, zoffset, depth, level, dk_lv, width, height, format, imageSize, ctx->cur_unpack_buf);
          }
          GLsizei per_slice = imageSize / depth;
          for (GLsizei z = 0; z < depth; z++) {
            const void *p = (const void *)((uintptr_t)data + (size_t)z * (size_t)per_slice);
            upload_comp_tex(t, "compTexSub3D", (uint16_t)(zoffset + z), dk_lv, xoffset, yoffset, width, height, format, per_slice, p);
          }
        }
      }
    }
  }
  DK_UNLOCK();
}

static const DkImageView *get_fbo_color_view_ex(GLuint fid, DkImageView *tmp_view,
                                                int *out_w, int *out_h,
                                                DkGlesTexture **out_tex, int *out_lvl);

void dk_glCopyTexSubImage2D(GLenum target, GLint level, GLint xo, GLint yo,
                            GLint x, GLint y, GLsizei w, GLsizei h) {
  if (w <= 0 || h <= 0) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage && !t->is_compressed && !t->is_depth &&
      level >= 0 && level < t->levels) {
    int sw = 0, sh = 0, slvl = 0;
    DkImageView sv_tmp;
    DkGlesTexture *stex = NULL;
    const DkImageView *sv = get_fbo_color_view_ex(ctx->cur_read_fbo, &sv_tmp, &sw, &sh, &stex, &slvl);
    (void)stex; (void)slvl;
    if (sv && sw > 0 && sh > 0) {
      int mw = t->width >> level; if (mw < 1) mw = 1;
      int mh = t->height >> level; if (mh < 1) mh = 1;
      int cw = w, ch = h;
      if (x < 0) { xo -= x; cw += x; x = 0; }
      if (y < 0) { yo -= y; ch += y; y = 0; }
      if (xo < 0) { x -= xo; cw += xo; xo = 0; }
      if (yo < 0) { y -= yo; ch += yo; yo = 0; }
      if (x + cw > sw) cw = sw - x;
      if (y + ch > sh) ch = sh - y;
      if (xo + cw > mw) cw = mw - xo;
      if (yo + ch > mh) ch = mh - yo;
      if (cw > 0 && ch > 0) {
        g_dk.perf_copy_tex2d++;
        static int s_cp2d_log = 0;
        if (s_cp2d_log < 8) {
          s_cp2d_log++;
          debugPrintf("[dkgles3] glCopyTexSubImage2D tex=%u tgt=0x%x lv=%d src=%u(%d,%d) dst=(%d,%d) %dx%d\n",
                      t->desc_idx, target, level, ctx->cur_read_fbo, x, y, xo, yo, cw, ch);
        }
        uint16_t layer = cube_face_layer(target);
        if ((xo > 0 || yo > 0 || cw < mw || ch < mh) &&
            level < 16 && !(t->uploaded_mip_mask & (1u << level)) &&
            !(level == 0 && t->mip0_cleared)) {
          tex_clear_zero_slice(t, layer, level);
        }
        dkgles_ensure_frame();
        if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
        DkImageView dv;
        dkImageViewDefaults(&dv, &t->dk_img);
        dv.mipLevelOffset = (uint8_t)level;
        dv.mipLevelCount = 1;
        dv.layerOffset = layer;
        dv.layerCount = 1;
        /* Convert GL bottom-left Y to Deko3D 2D engine top-left Y */
        DkImageRect sr = { (uint32_t)x,  (uint32_t)(sh - (y + ch)),  0, (uint32_t)cw, (uint32_t)ch, 1 };
        DkImageRect dr = { (uint32_t)xo, (uint32_t)(mh - (yo + ch)), 0, (uint32_t)cw, (uint32_t)ch, 1 };
        dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
        dkCmdBufBlitImage(g_dk.cmdbuf, sv, &sr, &dv, &dr, DkBlitFlag_FilterNearest, 0);
        dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
        dkgles_note_gpfifo(2);
        if (level < 16) {
          uint16_t prev = t->uploaded_mip_mask;
          t->uploaded_mip_mask |= (uint16_t)(1u << level);
          if (t->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(t)) {
            dkgles_flush_texture_desc(t);
          }
        }
        t->last_write_gen = g_dk.barrier_gen;
        g_dk.xfer_dirty = 0;
        g_dk.draws_since_barrier = 0;
        dkgles_invalidate_rt();
        g_dk.state_dirty = DK_DIRTY_ALL;
      }
    }
  }
  DK_UNLOCK();
}

void dk_glCopyTexImage2D(GLenum target, GLint level, GLenum internalformat,
                         GLint x, GLint y, GLsizei w, GLsizei h, GLint border) {
  (void)border;
  if (w <= 0 || h <= 0) return;
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && level == 0) {
    int expand = 0;
    if (tex_alloc_storage(t, w, h, 1, internalformat, 0, 0, &expand, 1)) {
      dk_glCopyTexSubImage2D(target, 0, 0, 0, x, y, w, h);
    }
  } else if (t && t->has_storage && level > 0 && level < t->levels) {
    dk_glCopyTexSubImage2D(target, level, 0, 0, x, y, w, h);
  }
  DK_UNLOCK();
}

void dk_glGenerateMipmap(GLenum target) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t && t->has_storage && t->levels > 1 && !t->is_compressed) {
    dkgles_ensure_frame();
    if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
    dkgles_record_op("genMipmap %dx%d lv=%d dk=%d", t->width, t->height, t->levels, (int)t->dk_fmt);
    dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    int nlayers = (t->target == GL_TEXTURE_CUBE_MAP) ? 6
                : (t->target == GL_TEXTURE_2D_ARRAY) ? t->depth : 1;
    for (int z = 0; z < nlayers; z++) {
      for (int l = 1; l < t->levels; l++) {
        if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
        int sw = t->width >> (l - 1); if (sw < 1) sw = 1;
        int sh = t->height >> (l - 1); if (sh < 1) sh = 1;
        int dw = t->width >> l; if (dw < 1) dw = 1;
        int dh = t->height >> l; if (dh < 1) dh = 1;
        DkImageView sv = t->dk_view;
        sv.layerOffset = (uint16_t)z; sv.layerCount = 1;
        sv.mipLevelOffset = (uint8_t)(l - 1); sv.mipLevelCount = 1;
        DkImageView dv = t->dk_view;
        dv.layerOffset = (uint16_t)z; dv.layerCount = 1;
        dv.mipLevelOffset = (uint8_t)l; dv.mipLevelCount = 1;
        DkImageRect sr = { 0, 0, 0, (uint32_t)sw, (uint32_t)sh, 1 };
        DkImageRect dr = { 0, 0, 0, (uint32_t)dw, (uint32_t)dh, 1 };
        dkCmdBufBlitImage(g_dk.cmdbuf, &sv, &sr, &dv, &dr, DkBlitFlag_FilterLinear, 0);
        dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
        g_dk.xfer_dirty = 0;
        g_dk.draws_since_barrier = 0;
      }
    }
    int ml = (t->levels < 16) ? t->levels : 16;
    uint16_t prev = t->uploaded_mip_mask;
    for (int l = 0; l < ml; l++) t->uploaded_mip_mask |= (uint16_t)(1u << l);
    if (t->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(t)) {
      dkgles_flush_texture_desc(t);
    }
  }
  DK_UNLOCK();
}

static DkImageSwizzle map_gl_swizzle(GLint p) {
  switch (p) {
    case GL_ZERO:  return DkImageSwizzle_Zero;
    case GL_ONE:   return DkImageSwizzle_One;
    case GL_RED:   return DkImageSwizzle_Red;
    case 0x1904 /* GL_GREEN */: return DkImageSwizzle_Green;
    case 0x1905 /* GL_BLUE */:  return DkImageSwizzle_Blue;
    case GL_ALPHA: return DkImageSwizzle_Alpha;
    default:       return DkImageSwizzle_Red;
  }
}

void dk_glTexParameteri(GLenum target, GLenum pname, GLint param) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    switch (pname) {
      case GL_TEXTURE_MIN_FILTER:   t->min_filter = (GLenum)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_MAG_FILTER:   t->mag_filter = (GLenum)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_WRAP_S:       t->wrap_s = (GLenum)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_WRAP_T:       t->wrap_t = (GLenum)param; t->samp_dirty = 1; break;
      case 0x8072 /* GL_TEXTURE_WRAP_R */: t->wrap_r = (GLenum)param; t->samp_dirty = 1; break;
      case 0x813A /* GL_TEXTURE_MIN_LOD */: t->min_lod = (float)param; t->samp_dirty = 1; break;
      case 0x813B /* GL_TEXTURE_MAX_LOD */: t->max_lod = (float)param; t->samp_dirty = 1; break;
      case 0x8501 /* GL_TEXTURE_LOD_BIAS */: t->lod_bias = (float)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_COMPARE_MODE: t->compare_mode = (GLenum)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_COMPARE_FUNC: t->compare_func = (GLenum)param; t->samp_dirty = 1; break;
      case GL_TEXTURE_BASE_LEVEL:
        if (t->base_level != param) {
          t->base_level = param;
          if (t->has_storage) { dkgles_tex_apply_mip_range(t); dkgles_flush_texture_desc(t); }
        }
        break;
      case GL_TEXTURE_MAX_LEVEL:
        if (t->max_level != param) {
          t->max_level = param;
          if (t->has_storage) { dkgles_tex_apply_mip_range(t); dkgles_flush_texture_desc(t); }
        }
        break;
      case 0x8E42 /* GL_TEXTURE_SWIZZLE_R */:
        t->swizzle[0] = t->dk_view.swizzle[0] = map_gl_swizzle(param);
        t->swz_override_mask |= 0x01u;
        dkgles_flush_texture_desc(t);
        break;
      case 0x8E43 /* GL_TEXTURE_SWIZZLE_G */:
        t->swizzle[1] = t->dk_view.swizzle[1] = map_gl_swizzle(param);
        t->swz_override_mask |= 0x02u;
        dkgles_flush_texture_desc(t);
        break;
      case 0x8E44 /* GL_TEXTURE_SWIZZLE_B */:
        t->swizzle[2] = t->dk_view.swizzle[2] = map_gl_swizzle(param);
        t->swz_override_mask |= 0x04u;
        dkgles_flush_texture_desc(t);
        break;
      case 0x8E45 /* GL_TEXTURE_SWIZZLE_A */:
        t->swizzle[3] = t->dk_view.swizzle[3] = map_gl_swizzle(param);
        t->swz_override_mask |= 0x08u;
        dkgles_flush_texture_desc(t);
        break;
      case 0x8A48 /* GL_TEXTURE_SRGB_DECODE_EXT */:
        if (t->srgb_decode != (GLenum)param) {
          t->srgb_decode = (GLenum)param;
          uint8_t skip = (param == 0x8A4A /* GL_SKIP_DECODE_EXT */) ? 1u : 0u;
          if (t->has_storage && t->desc_skip_srgb != skip) {
            t->desc_skip_srgb = skip;
            dkgles_flush_texture_desc(t);
          }
          static int s_srgb_tex_log = 0;
          if (s_srgb_tex_log < 4) {
            s_srgb_tex_log++;
            debugPrintf("[dkgles3] glTexParameteri SRGB_DECODE tex=%u val=0x%x (dk=%d)\n",
                        t->desc_idx, (unsigned)param, (int)t->dk_fmt);
          }
        }
        break;
      default: {
        static int s_tp_unh = 0;
        if (s_tp_unh < 16) {
          s_tp_unh++;
          debugPrintf("[dkgles3/SAMP-PARAM] unhandled glTexParameteri pname=0x%x val=0x%x\n",
                      pname, (unsigned)param);
        }
        break;
      }
    }
  }
  DK_UNLOCK();
}

void dk_glTexParameterf(GLenum target, GLenum pname, GLfloat param) {
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) { t->max_aniso = param; t->samp_dirty = 1; }
    else if (pname == 0x813A /* GL_TEXTURE_MIN_LOD */) { t->min_lod = param; t->samp_dirty = 1; }
    else if (pname == 0x813B /* GL_TEXTURE_MAX_LOD */) { t->max_lod = param; t->samp_dirty = 1; }
    else if (pname == 0x8501 /* GL_TEXTURE_LOD_BIAS */) { t->lod_bias = param; t->samp_dirty = 1; }
    else dk_glTexParameteri(target, pname, (GLint)param);
  }
  DK_UNLOCK();
}

void dk_glTexParameterfv(GLenum target, GLenum pname, const GLfloat *params) {
  if (!params) return;
  if (pname == 0x1004 /* GL_TEXTURE_BORDER_COLOR */) {
    DK_LOCK();
    DkGlesTexture *t = bound_tex_ptr(target);
    if (t) {
      memcpy(t->border_color, params, sizeof(t->border_color));
      t->samp_dirty = 1;
    }
    DK_UNLOCK();
    return;
  }
  dk_glTexParameterf(target, pname, params[0]);
}

void dk_glTexParameteriv(GLenum target, GLenum pname, const GLint *params) {
  if (!params) return;
  if (pname == 0x8E46 /* GL_TEXTURE_SWIZZLE_RGBA */) {
    DK_LOCK();
    DkGlesTexture *t = bound_tex_ptr(target);
    if (t) {
      for (int i = 0; i < 4; i++) {
        t->swizzle[i] = t->dk_view.swizzle[i] = map_gl_swizzle(params[i]);
      }
      t->swz_override_mask |= 0x0Fu;
      dkgles_flush_texture_desc(t);
    }
    DK_UNLOCK();
    return;
  }
  dk_glTexParameteri(target, pname, params[0]);
}

void dk_glGetTexParameteriv(GLenum target, GLenum pname, GLint *params) {
  if (!params) return;
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (t) {
    switch (pname) {
      case GL_TEXTURE_MIN_FILTER: *params = (GLint)t->min_filter; break;
      case GL_TEXTURE_MAG_FILTER: *params = (GLint)t->mag_filter; break;
      case GL_TEXTURE_WRAP_S:     *params = (GLint)t->wrap_s; break;
      case GL_TEXTURE_WRAP_T:     *params = (GLint)t->wrap_t; break;
      case 0x8A48 /* GL_TEXTURE_SRGB_DECODE_EXT */: *params = (GLint)t->srgb_decode; break;
      default: *params = 0; break;
    }
  }
  DK_UNLOCK();
}

void dk_glGetTexLevelParameteriv(GLenum target, GLint level, GLenum pname, GLint *params) {
  (void)level;
  if (!params) return;
  DK_LOCK();
  DkGlesTexture *t = bound_tex_ptr(target);
  if (!t) { *params = 0; }
  else if (pname == GL_TEXTURE_WIDTH) *params = t->width;
  else if (pname == GL_TEXTURE_HEIGHT) *params = t->height;
  else *params = 0;
  DK_UNLOCK();
}

void dk_glGetTexLevelParameterfv(GLenum target, GLint level, GLenum pname, GLfloat *params) {
  GLint v = 0;
  dk_glGetTexLevelParameteriv(target, level, pname, &v);
  if (params) *params = (GLfloat)v;
}

/* Sampler objects */
void dk_glGenSamplers(GLsizei n, GLuint *samplers) {
  if (!samplers) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (int pass = 0; pass < 2 && id == 0; pass++) {
      for (GLuint k = 1; k < DK_MAX_SAMPLER_OBJS; k++) {
        if (!g_dk.samplers[k].used && g_dk.frame_count >= g_dk.samplers[k].retire_frame) {
          DkGlesSamplerObj *s = &g_dk.samplers[k];
          memset(s, 0, sizeof(*s));
          s->used = 1;
          s->min_filter = GL_NEAREST_MIPMAP_LINEAR;
          s->mag_filter = GL_LINEAR;
          s->wrap_s = GL_REPEAT;
          s->wrap_t = GL_REPEAT;
          s->wrap_r = GL_REPEAT;
          s->compare_func = GL_LEQUAL;
          s->srgb_decode = 0x8A49u /* GL_DECODE_EXT */;
          s->max_aniso = 1.0f;
          s->min_lod = -1000.0f;
          s->max_lod = 1000.0f;
          s->lod_bias = 0.0f;
          s->dirty = 1;
          s->samp_idx = 0;
          id = k;
          break;
        }
      }
      if (id == 0 && pass == 0) {
        dkgles_drain_all_deferred();
        for (GLuint k = 1; k < DK_MAX_SAMPLER_OBJS; k++) {
          if (!g_dk.samplers[k].used) g_dk.samplers[k].retire_frame = 0;
        }
      }
    }
    samplers[i] = id;
    if (id == 0) {
      static int n_sf;
      if (!n_sf) { n_sf = 1; debugPrintf("[dkgles3] WARN: sampler obj table FULL (DK_MAX_SAMPLER_OBJS=%d)\n", DK_MAX_SAMPLER_OBJS); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteSamplers(GLsizei n, const GLuint *samplers) {
  if (!samplers) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = samplers[i];
    if (id == 0 || id >= DK_MAX_SAMPLER_OBJS) continue;
    g_dk.samplers[id].retire_frame = g_dk.frame_count + DK_FB_COUNT + 1;
    g_dk.samplers[id].used = 0;
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      DkGlContext *ctx = &g_dk.contexts[ci];
      if (!ctx->used) continue;
      for (int u = 0; u < DK_MAX_TEX_UNITS; u++)
        if (ctx->bound_sampler[u] == id) ctx->bound_sampler[u] = 0;
    }
  }
  DK_UNLOCK();
}

void dk_glBindSampler(GLuint unit, GLuint sampler) {
  DkGlContext *ctx = dkgles_cur_ctx();
  if (unit < DK_MAX_TEX_UNITS) ctx->bound_sampler[unit] = sampler;
}

void dk_glSamplerParameteri(GLuint sampler, GLenum pname, GLint param) {
  if (sampler == 0 || sampler >= DK_MAX_SAMPLER_OBJS) return;
  DK_LOCK();
  if (g_dk.samplers[sampler].used) {
    DkGlesSamplerObj *s = &g_dk.samplers[sampler];
    switch (pname) {
      case GL_TEXTURE_MIN_FILTER:   s->min_filter = (GLenum)param; s->dirty = 1; break;
      case GL_TEXTURE_MAG_FILTER:   s->mag_filter = (GLenum)param; s->dirty = 1; break;
      case GL_TEXTURE_WRAP_S:       s->wrap_s = (GLenum)param; s->dirty = 1; break;
      case GL_TEXTURE_WRAP_T:       s->wrap_t = (GLenum)param; s->dirty = 1; break;
      case 0x8072 /* GL_TEXTURE_WRAP_R */: s->wrap_r = (GLenum)param; s->dirty = 1; break;
      case 0x813A /* GL_TEXTURE_MIN_LOD */: s->min_lod = (float)param; s->dirty = 1; break;
      case 0x813B /* GL_TEXTURE_MAX_LOD */: s->max_lod = (float)param; s->dirty = 1; break;
      case 0x8501 /* GL_TEXTURE_LOD_BIAS */: s->lod_bias = (float)param; s->dirty = 1; break;
      case GL_TEXTURE_COMPARE_MODE: s->compare_mode = (GLenum)param; s->dirty = 1; break;
      case GL_TEXTURE_COMPARE_FUNC: s->compare_func = (GLenum)param; s->dirty = 1; break;
      case 0x8A48 /* GL_TEXTURE_SRGB_DECODE_EXT */:
        s->srgb_decode = (GLenum)param;
        {
          static int s_srgb_samp_log = 0;
          if (s_srgb_samp_log < 4) {
            s_srgb_samp_log++;
            debugPrintf("[dkgles3] glSamplerParameteri SRGB_DECODE samp=%u val=0x%x\n",
                        sampler, (unsigned)param);
          }
        }
        break;
      default: {
        static int s_sp_unh = 0;
        if (s_sp_unh < 16) {
          s_sp_unh++;
          debugPrintf("[dkgles3/SAMP-PARAM] unhandled glSamplerParameteri pname=0x%x val=0x%x\n",
                      pname, (unsigned)param);
        }
        break;
      }
    }
  }
  DK_UNLOCK();
}

void dk_glSamplerParameterf(GLuint sampler, GLenum pname, GLfloat param) {
  if (sampler == 0 || sampler >= DK_MAX_SAMPLER_OBJS) return;
  DK_LOCK();
  if (g_dk.samplers[sampler].used) {
    DkGlesSamplerObj *s = &g_dk.samplers[sampler];
    if (pname == GL_TEXTURE_MAX_ANISOTROPY_EXT) { s->max_aniso = param; s->dirty = 1; }
    else if (pname == 0x813A /* GL_TEXTURE_MIN_LOD */) { s->min_lod = param; s->dirty = 1; }
    else if (pname == 0x813B /* GL_TEXTURE_MAX_LOD */) { s->max_lod = param; s->dirty = 1; }
    else if (pname == 0x8501 /* GL_TEXTURE_LOD_BIAS */) { s->lod_bias = param; s->dirty = 1; }
    else dk_glSamplerParameteri(sampler, pname, (GLint)param);
  }
  DK_UNLOCK();
}

void dk_glSamplerParameterfv(GLuint sampler, GLenum pname, const GLfloat *params) {
  if (!params || sampler == 0 || sampler >= DK_MAX_SAMPLER_OBJS) return;
  if (pname == 0x1004 /* GL_TEXTURE_BORDER_COLOR */) {
    DK_LOCK();
    if (g_dk.samplers[sampler].used) {
      memcpy(g_dk.samplers[sampler].border_color, params, sizeof(g_dk.samplers[sampler].border_color));
      g_dk.samplers[sampler].dirty = 1;
    }
    DK_UNLOCK();
    return;
  }
  dk_glSamplerParameterf(sampler, pname, params[0]);
}

/* ---- Renderbuffers & Framebuffers -------------------------------------- */
void dk_glGenRenderbuffers(GLsizei n, GLuint *rbos) {
  if (!rbos) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (GLuint k = 1; k < DK_MAX_RBOS; k++) {
      if (!g_dk.rbos[k].used) {
        memset(&g_dk.rbos[k], 0, sizeof(g_dk.rbos[k]));
        g_dk.rbos[k].used = 1;
        g_dk.rbos[k].img_off = UINT32_MAX;
        id = k;
        break;
      }
    }
    rbos[i] = id;
    if (id == 0) {
      static int n_rf;
      if (!n_rf) { n_rf = 1; debugPrintf("[dkgles3] WARN: RBO table FULL (DK_MAX_RBOS=%d)\n", DK_MAX_RBOS); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteRenderbuffers(GLsizei n, const GLuint *rbos) {
  if (!rbos) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = rbos[i];
    if (id == 0 || id >= DK_MAX_RBOS) continue;
    DkGlesRbo *r = &g_dk.rbos[id];
    if (r->has_storage && r->img_off != UINT32_MAX) dkgles_defer_img_free(r->img_pool, r->img_off);
    memset(r, 0, sizeof(*r));
    r->img_off = UINT32_MAX;
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      if (g_dk.contexts[ci].used && g_dk.contexts[ci].cur_rbo == id)
        g_dk.contexts[ci].cur_rbo = 0;
    }
  }
  DK_UNLOCK();
}

void dk_glBindRenderbuffer(GLenum target, GLuint renderbuffer) {
  (void)target;
  dkgles_cur_ctx()->cur_rbo = renderbuffer;
}

void dk_glRenderbufferStorage(GLenum target, GLenum internalformat, GLsizei width, GLsizei height) {
  (void)target;
  if (width <= 0 || height <= 0) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  if (ctx->cur_rbo > 0 && ctx->cur_rbo < DK_MAX_RBOS && g_dk.rbos[ctx->cur_rbo].used) {
    DkGlesRbo *r = &g_dk.rbos[ctx->cur_rbo];
    if (r->has_storage && r->img_off != UINT32_MAX) {
      dkgles_defer_img_free(r->img_pool, r->img_off);
      r->img_pool = 0;
      r->img_off = UINT32_MAX;
      r->has_storage = 0;
    }
    DkImageSwizzle swz[4]; int ic = 0, idp = 0, exp = 0;
    DkImageFormat dk_fmt = dkgles_map_format(internalformat, internalformat, 0, swz, &ic, &idp, &exp);
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, g_dk.device);
    lm.type = DkImageType_2D;
    lm.flags = DkImageFlags_UsageRender | DkImageFlags_Usage2DEngine;
    lm.format = dk_fmt;
    lm.dimensions[0] = (uint32_t)width;
    lm.dimensions[1] = (uint32_t)height;
    lm.dimensions[2] = 1;
    {
      uint32_t tbw = 1, tbh = 1, tbpb = 4;
      dkgles_get_fmt_metrics(dk_fmt, &tbw, &tbh, &tbpb);
      uint32_t h_blocks = ((uint32_t)height + tbh - 1u) / tbh;
      if (h_blocks >= 6u && h_blocks <= 8u) {
        lm.flags |= DkImageFlags_CustomTileSize;
        lm.tileSize = DkTileSize_OneGob;
        g_dk.perf_tile1_fix++;
      }
    }
    DkImageLayout layout;
    dkImageLayoutInitialize(&layout, &lm);
    uint32_t sz = (uint32_t)dkImageLayoutGetSize(&layout);
    uint32_t al = dkImageLayoutGetAlignment(&layout);
    /* Tegra X1 SMMU nvAddressSpaceModify requires 64 KB aligned offset & size for special NvKind. */
    if (idp || al >= 0x10000u) {
      if (al < 0x10000u) al = 0x10000u;
      sz = (sz + 0xFFFFu) & ~0xFFFFu;
    }
    uint8_t pool_idx = 0;
    uint32_t off = dkgles_img_alloc(sz, al, &pool_idx);
    if (off != UINT32_MAX) {
      dkgles_record_op("rboAlloc %dx%d dk=%d depth=%d sz=%u al=%u",
                       width, height, (int)dk_fmt, idp, sz, al);
      dkImageInitialize(&r->dk_img, &layout, g_dk.img_pools[pool_idx].mem, off);
      dkImageViewDefaults(&r->dk_view, &r->dk_img);
      r->img_pool = pool_idx;
      r->img_off = off;
      r->img_size = sz;
      r->internal_fmt = internalformat;
      r->dk_fmt = dk_fmt;
      r->width = width;
      r->height = height;
      r->is_depth = idp;
      r->has_storage = 1;
      dkgles_invalidate_rt();
    }
  }
  DK_UNLOCK();
}

void dk_glRenderbufferStorageMultisample(GLenum target, GLsizei samples, GLenum internalformat, GLsizei width, GLsizei height) {
  (void)samples; /* 1x single-sample only */
  dk_glRenderbufferStorage(target, internalformat, width, height);
}

void dk_glGetRenderbufferParameteriv(GLenum target, GLenum pname, GLint *params) {
  (void)target;
  if (!params) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  if (ctx->cur_rbo == 0 || ctx->cur_rbo >= DK_MAX_RBOS) { *params = 0; }
  else {
    DkGlesRbo *r = &g_dk.rbos[ctx->cur_rbo];
    if (pname == GL_RENDERBUFFER_WIDTH) *params = r->width;
    else if (pname == GL_RENDERBUFFER_HEIGHT) *params = r->height;
    else if (pname == GL_RENDERBUFFER_INTERNAL_FORMAT) *params = (GLint)r->internal_fmt;
    else *params = 0;
  }
  DK_UNLOCK();
}

void dk_glGenFramebuffers(GLsizei n, GLuint *fbos) {
  if (!fbos) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = 0;
    for (GLuint k = 1; k < DK_MAX_FBOS; k++) {
      if (!g_dk.fbos[k].used) {
        memset(&g_dk.fbos[k], 0, sizeof(g_dk.fbos[k]));
        g_dk.fbos[k].used = 1;
        g_dk.fbos[k].draw_bufs[0] = GL_COLOR_ATTACHMENT0;
        g_dk.fbos[k].num_draw_bufs = 1;
        id = k;
        break;
      }
    }
    fbos[i] = id;
    if (id == 0) {
      static int n_ff;
      if (!n_ff) { n_ff = 1; debugPrintf("[dkgles3] WARN: FBO table FULL (DK_MAX_FBOS=%d)\n", DK_MAX_FBOS); }
    }
  }
  DK_UNLOCK();
}

void dk_glDeleteFramebuffers(GLsizei n, const GLuint *fbos) {
  if (!fbos) return;
  DK_LOCK();
  for (GLsizei i = 0; i < n; i++) {
    GLuint id = fbos[i];
    if (id == 0 || id >= DK_MAX_FBOS) continue;
    memset(&g_dk.fbos[id], 0, sizeof(g_dk.fbos[id]));
    for (int ci = 0; ci < DK_MAX_CONTEXTS; ci++) {
      if (!g_dk.contexts[ci].used) continue;
      if (g_dk.contexts[ci].cur_draw_fbo == id) g_dk.contexts[ci].cur_draw_fbo = 0;
      if (g_dk.contexts[ci].cur_read_fbo == id) g_dk.contexts[ci].cur_read_fbo = 0;
    }
    dkgles_invalidate_rt();
  }
  DK_UNLOCK();
}

void dk_glBindFramebuffer(GLenum target, GLuint fbo) {
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  if (target == GL_FRAMEBUFFER || target == GL_DRAW_FRAMEBUFFER) {
    if (ctx->cur_draw_fbo != fbo) { ctx->cur_draw_fbo = fbo; dkgles_invalidate_rt(); }
  }
  if (target == GL_FRAMEBUFFER || target == GL_READ_FRAMEBUFFER) {
    ctx->cur_read_fbo = fbo;
  }
  DK_UNLOCK();
}

static GLuint fbo_for_target(GLenum target) {
  DkGlContext *ctx = dkgles_cur_ctx();
  return (target == GL_READ_FRAMEBUFFER) ? ctx->cur_read_fbo : ctx->cur_draw_fbo;
}

void dk_glFramebufferTexture2D(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level) {
  DK_LOCK();
  GLuint fid = fbo_for_target(target);
  if (fid > 0 && fid < DK_MAX_FBOS && g_dk.fbos[fid].used) {
    if (texture > 0 && texture < DK_MAX_TEXTURES && (!g_dk.textures[texture].used || !g_dk.textures[texture].has_storage)) {
      g_dk.perf_gl_drops++;
      static int s_fbo_unalloc = 0;
      if (s_fbo_unalloc < 16) {
        s_fbo_unalloc++;
        debugPrintf("[dkgles3/DROP] FBO %u attach unallocated tex=%u\n", fid, texture);
      }
    }
    DkGlesFbo *f = &g_dk.fbos[fid];
    int layer = (int)cube_face_layer(textarget);
    if (attachment >= GL_COLOR_ATTACHMENT0 && attachment < GL_COLOR_ATTACHMENT0 + DK_MAX_MRT) {
      int idx = (int)(attachment - GL_COLOR_ATTACHMENT0);
      f->color_is_rbo[idx] = 0; f->color_id[idx] = texture; f->color_level[idx] = level; f->color_layer[idx] = layer;
    } else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
      f->depth_is_rbo = 0; f->depth_id = texture; f->depth_level = level; f->depth_layer = layer;
      f->has_stencil = (attachment == GL_DEPTH_STENCIL_ATTACHMENT);
    }
    dkgles_invalidate_rt();
  }
  DK_UNLOCK();
}

void dk_glFramebufferTextureLayer(GLenum target, GLenum attachment, GLuint texture, GLint level, GLint layer) {
  DK_LOCK();
  GLuint fid = fbo_for_target(target);
  if (fid > 0 && fid < DK_MAX_FBOS && g_dk.fbos[fid].used) {
    if (texture > 0 && texture < DK_MAX_TEXTURES && (!g_dk.textures[texture].used || !g_dk.textures[texture].has_storage)) {
      g_dk.perf_gl_drops++;
      static int s_fbol_unalloc = 0;
      if (s_fbol_unalloc < 16) {
        s_fbol_unalloc++;
        debugPrintf("[dkgles3/DROP] FBO %u attach unallocated tex=%u\n", fid, texture);
      }
    }
    DkGlesFbo *f = &g_dk.fbos[fid];
    if (attachment >= GL_COLOR_ATTACHMENT0 && attachment < GL_COLOR_ATTACHMENT0 + DK_MAX_MRT) {
      int idx = (int)(attachment - GL_COLOR_ATTACHMENT0);
      f->color_is_rbo[idx] = 0; f->color_id[idx] = texture; f->color_level[idx] = level; f->color_layer[idx] = layer;
      dkgles_invalidate_rt();
    } else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
      f->depth_is_rbo = 0; f->depth_id = texture; f->depth_level = level; f->depth_layer = layer;
      f->has_stencil = (attachment == GL_DEPTH_STENCIL_ATTACHMENT);
      dkgles_invalidate_rt();
    } else {
      dk_glFramebufferTexture2D(target, attachment, GL_TEXTURE_2D, texture, level);
    }
  }
  DK_UNLOCK();
}

void dk_glFramebufferRenderbuffer(GLenum target, GLenum attachment, GLenum rbo_target, GLuint renderbuffer) {
  (void)rbo_target;
  DK_LOCK();
  GLuint fid = fbo_for_target(target);
  if (fid > 0 && fid < DK_MAX_FBOS && g_dk.fbos[fid].used) {
    DkGlesFbo *f = &g_dk.fbos[fid];
    if (attachment >= GL_COLOR_ATTACHMENT0 && attachment < GL_COLOR_ATTACHMENT0 + DK_MAX_MRT) {
      int idx = (int)(attachment - GL_COLOR_ATTACHMENT0);
      f->color_is_rbo[idx] = 1; f->color_id[idx] = renderbuffer; f->color_level[idx] = 0; f->color_layer[idx] = 0;
    } else if (attachment == GL_DEPTH_ATTACHMENT || attachment == GL_DEPTH_STENCIL_ATTACHMENT) {
      f->depth_is_rbo = 1; f->depth_id = renderbuffer; f->depth_level = 0; f->depth_layer = 0;
      f->has_stencil = (attachment == GL_DEPTH_STENCIL_ATTACHMENT);
    }
    dkgles_invalidate_rt();
  }
  DK_UNLOCK();
}

GLenum dk_glCheckFramebufferStatus(GLenum target) {
  (void)target;
  return GL_FRAMEBUFFER_COMPLETE;
}

void dk_glGetFramebufferAttachmentParameteriv(GLenum target, GLenum attachment, GLenum pname, GLint *params) {
  if (!params) return;
  *params = 0;
  if (pname == 0x8210 /* GL_FRAMEBUFFER_ATTACHMENT_COLOR_ENCODING */) {
    DK_LOCK();
    GLuint fid = fbo_for_target(target);
    if (fid == 0) {
      *params = 0x2601 /* GL_LINEAR */;
    } else if (fid < DK_MAX_FBOS && g_dk.fbos[fid].used &&
               attachment >= GL_COLOR_ATTACHMENT0 && attachment < GL_COLOR_ATTACHMENT0 + DK_MAX_MRT) {
      int att = (int)(attachment - GL_COLOR_ATTACHMENT0);
      DkGlesFbo *f = &g_dk.fbos[fid];
      GLuint cid = f->color_id[att];
      DkImageFormat df = DkImageFormat_None;
      if (f->color_is_rbo[att] && cid > 0 && cid < DK_MAX_RBOS && g_dk.rbos[cid].has_storage) {
        df = g_dk.rbos[cid].dk_fmt;
      } else if (!f->color_is_rbo[att] && cid > 0 && cid < DK_MAX_TEXTURES && g_dk.textures[cid].has_storage) {
        df = g_dk.textures[cid].dk_fmt;
      }
      *params = dkgles_is_srgb_fmt(df) ? 0x8C40 /* GL_SRGB */ : 0x2601 /* GL_LINEAR */;
    }
    DK_UNLOCK();
  }
}

void dk_glDrawBuffers(GLsizei n, const GLenum *bufs) {
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  if (ctx->cur_draw_fbo > 0 && ctx->cur_draw_fbo < DK_MAX_FBOS && g_dk.fbos[ctx->cur_draw_fbo].used) {
    DkGlesFbo *f = &g_dk.fbos[ctx->cur_draw_fbo];
    int cnt = (n > DK_MAX_MRT) ? DK_MAX_MRT : (int)n;
    if (cnt < 0) cnt = 0;
    f->num_draw_bufs = cnt;
    for (int i = 0; i < cnt; i++) f->draw_bufs[i] = bufs ? bufs[i] : GL_NONE;
    dkgles_invalidate_rt();
  }
  DK_UNLOCK();
}
void dk_glReadBuffer(GLenum src) { (void)src; }
void dk_glInvalidateFramebuffer(GLenum target, GLsizei n, const GLenum *att) { (void)target; (void)n; (void)att; }

static const DkImageView *get_fbo_color_view_ex(GLuint fid, DkImageView *tmp_view,
                                                int *out_w, int *out_h,
                                                DkGlesTexture **out_tex, int *out_lvl) {
  if (out_tex) *out_tex = NULL;
  if (out_lvl) *out_lvl = 0;
  if (fid == 0) {
    *out_w = g_dk.fb_w; *out_h = g_dk.fb_h;
    return g_dk.lsfg_rt_view ? g_dk.lsfg_rt_view : &g_dk.sc_views[g_dk.sc_slot];
  }
  if (fid >= DK_MAX_FBOS || !g_dk.fbos[fid].used) return NULL;
  DkGlesFbo *f = &g_dk.fbos[fid];
  if (f->color_id[0] == 0) return NULL;
  if (f->color_is_rbo[0]) {
    DkGlesRbo *r = &g_dk.rbos[f->color_id[0]];
    if (!r->has_storage) return NULL;
    *out_w = r->width; *out_h = r->height;
    return &r->dk_view;
  } else {
    DkGlesTexture *t = &g_dk.textures[f->color_id[0]];
    if (!t->has_storage) return NULL;
    int lvl = f->color_level[0];
    if (lvl < 0) lvl = 0;
    if (lvl >= t->levels) lvl = t->levels - 1;
    int layer = f->color_layer[0];
    if (layer < 0) layer = 0;
    int w = t->width >> lvl; if (w < 1) w = 1;
    int h = t->height >> lvl; if (h < 1) h = 1;
    *out_w = w; *out_h = h;
    if (out_tex) *out_tex = t;
    if (out_lvl) *out_lvl = lvl;
    int is_layered = (t->target == GL_TEXTURE_CUBE_MAP ||
                      t->target == GL_TEXTURE_2D_ARRAY ||
                      t->target == GL_TEXTURE_3D);
    if (tmp_view && (is_layered || lvl > 0 || layer > 0 || t->dk_view.mipLevelOffset != 0 || t->dk_view.mipLevelCount != 1)) {
      *tmp_view = t->dk_view;
      tmp_view->mipLevelOffset = (uint8_t)lvl;
      tmp_view->mipLevelCount = 1;
      tmp_view->layerOffset = (uint16_t)layer;
      tmp_view->layerCount = 1;
      return tmp_view;
    }
    return &t->dk_view;
  }
}

const DkImageView *dkgles_get_read_fbo_color_view(GLuint fid, DkImageView *tmp_view,
                                                  int *out_w, int *out_h,
                                                  DkImageFormat *out_fmt) {
  if (out_w) *out_w = 0;
  if (out_h) *out_h = 0;
  if (out_fmt) *out_fmt = DkImageFormat_RGBA8_Unorm;
  if (fid == 0) {
    if (out_w) *out_w = g_dk.fb_w;
    if (out_h) *out_h = g_dk.fb_h;
    return g_dk.lsfg_rt_view ? g_dk.lsfg_rt_view : &g_dk.sc_views[g_dk.sc_slot];
  }
  if (fid >= DK_MAX_FBOS || !g_dk.fbos[fid].used) return NULL;
  DkGlesFbo *f = &g_dk.fbos[fid];
  if (f->color_id[0] == 0) return NULL;
  if (f->color_is_rbo[0]) {
    if (f->color_id[0] >= DK_MAX_RBOS) return NULL;
    DkGlesRbo *r = &g_dk.rbos[f->color_id[0]];
    if (!r->has_storage) return NULL;
    if (out_w) *out_w = r->width;
    if (out_h) *out_h = r->height;
    if (out_fmt) *out_fmt = r->dk_fmt;
    return &r->dk_view;
  }
  if (f->color_id[0] >= DK_MAX_TEXTURES) return NULL;
  DkGlesTexture *t = &g_dk.textures[f->color_id[0]];
  if (!t->has_storage) return NULL;
  int lvl = f->color_level[0];
  if (lvl < 0) lvl = 0;
  if (lvl >= t->levels) lvl = t->levels - 1;
  int layer = f->color_layer[0];
  if (layer < 0) layer = 0;
  int w = t->width >> lvl; if (w < 1) w = 1;
  int h = t->height >> lvl; if (h < 1) h = 1;
  if (out_w) *out_w = w;
  if (out_h) *out_h = h;
  if (out_fmt) *out_fmt = t->dk_fmt;
  int is_layered = (t->target == GL_TEXTURE_CUBE_MAP ||
                    t->target == GL_TEXTURE_2D_ARRAY ||
                    t->target == GL_TEXTURE_3D);
  if (tmp_view && (is_layered || lvl > 0 || layer > 0 ||
                   t->dk_view.mipLevelOffset != 0 || t->dk_view.mipLevelCount != 1)) {
    *tmp_view = t->dk_view;
    tmp_view->mipLevelOffset = (uint8_t)lvl;
    tmp_view->mipLevelCount = 1;
    tmp_view->layerOffset = (uint16_t)layer;
    tmp_view->layerCount = 1;
    return tmp_view;
  }
  return &t->dk_view;
}

void dk_glBlitFramebuffer(GLint sx0, GLint sy0, GLint sx1, GLint sy1,
                          GLint dx0, GLint dy0, GLint dx1, GLint dy1,
                          GLbitfield mask, GLenum filter) {
  if (!(mask & GL_COLOR_BUFFER_BIT)) return;
  DK_LOCK();
  DkGlContext *ctx = dkgles_cur_ctx();
  dkgles_ensure_frame();
  if (g_dk.gpfifo_est >= DK_MAX_GPFIFO_EST) dkgles_flush_midframe();
  int sw = 0, sh = 0, dw = 0, dh = 0, slvl = 0, dlvl = 0;
  DkImageView sv_tmp, dv_tmp;
  DkGlesTexture *stex = NULL, *dtex = NULL;
  const DkImageView *sv = get_fbo_color_view_ex(ctx->cur_read_fbo, &sv_tmp, &sw, &sh, &stex, &slvl);
  const DkImageView *dv = get_fbo_color_view_ex(ctx->cur_draw_fbo, &dv_tmp, &dw, &dh, &dtex, &dlvl);
  (void)stex; (void)slvl;
  if (sv && dv && sw > 0 && sh > 0 && dw > 0 && dh > 0) {
    uint32_t flags = (filter == GL_LINEAR) ? DkBlitFlag_FilterLinear : DkBlitFlag_FilterNearest;
    if ((sx0 > sx1) != (dx0 > dx1)) flags |= DkBlitFlag_FlipX;
    if ((sy0 > sy1) != (dy0 > dy1)) flags |= DkBlitFlag_FlipY;

    int sminx = sx0 < sx1 ? sx0 : sx1, smaxx = sx0 < sx1 ? sx1 : sx0;
    int sminy = sy0 < sy1 ? sy0 : sy1, smaxy = sy0 < sy1 ? sy1 : sy0;
    int dminx = dx0 < dx1 ? dx0 : dx1, dmaxx = dx0 < dx1 ? dx1 : dx0;
    int dminy = dy0 < dy1 ? dy0 : dy1, dmaxy = dy0 < dy1 ? dy1 : dy0;
    if (sminx < 0) sminx = 0;
    if (smaxx > sw) smaxx = sw;
    if (sminy < 0) sminy = 0;
    if (smaxy > sh) smaxy = sh;
    if (dminx < 0) dminx = 0;
    if (dmaxx > dw) dmaxx = dw;
    if (dminy < 0) dminy = 0;
    if (dmaxy > dh) dmaxy = dh;
    int srw = smaxx - sminx, srh = smaxy - sminy;
    int drw = dmaxx - dminx, drh = dmaxy - dminy;
    if (srw > 0 && srh > 0 && drw > 0 && drh > 0) {
      /* Convert GL bottom-left Y to Deko3D 2D blit top-left Y */
      int sy_top = sh - smaxy;
      int dy_top = dh - dmaxy;
      DkImageRect sr = { (uint32_t)sminx, (uint32_t)sy_top, 0, (uint32_t)srw, (uint32_t)srh, 1 };
      DkImageRect dr = { (uint32_t)dminx, (uint32_t)dy_top, 0, (uint32_t)drw, (uint32_t)drh, 1 };
      dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
      dkCmdBufBlitImage(g_dk.cmdbuf, sv, &sr, dv, &dr, flags, 0);
      dkgles_barrier(DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
      if (dtex && dlvl >= 0 && dlvl < 16) {
        uint16_t prev = dtex->uploaded_mip_mask;
        dtex->uploaded_mip_mask |= (uint16_t)(1u << dlvl);
        if (!dtex->is_depth && dtex->uploaded_mip_mask != prev && dkgles_tex_apply_mip_range(dtex)) {
          dkgles_flush_texture_desc(dtex);
        }
      }
      g_dk.xfer_dirty = 0;
      g_dk.draws_since_barrier = 0;
      dkgles_invalidate_rt();
      g_dk.state_dirty = DK_DIRTY_ALL;
    }
  }
  DK_UNLOCK();
}
