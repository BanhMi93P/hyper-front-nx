/* dk_ue4_ext.c -- UE4.25 OpenGLDrv GLES 3.1 / 3.2 entrypoints on top of dkgles3.
 * Keeps 100% native deko3d with ZERO Mesa/Vulkan dependencies. */
#include "dk_internal.h"
#include "../hf_log.h"

#include <stdint.h>
#include <string.h>

/* Fallback ETC2 decoder stub: Hyper Front uses 100% hardware ASTC on Switch */
int mb_etc2_decode_gl(unsigned gl_fmt, unsigned width, unsigned height,
                      const void *src, unsigned src_size, void *dst_rgba) {
  (void)src; (void)src_size; (void)dst_rgba;
  static int n_warn;
  if (n_warn < 8) {
    n_warn++;
    hf_log_printf("[dkgles3/WARN] Unexpected ETC2 tex fmt=0x%x %ux%u (Hyper Front expects ASTC)\n",
                  gl_fmt, width, height);
  }
  return 0;
}

/* ---- UE4.25 Separate Vertex Format (GLES 3.1) ---- */
static inline DkGlesVao *ue4_cur_vao(void) {
  DkGlContext *ctx = dkgles_cur_ctx();
  return (ctx->cur_vao > 0 && ctx->cur_vao < DK_MAX_VAOS && g_dk.vaos[ctx->cur_vao].used)
             ? &g_dk.vaos[ctx->cur_vao]
             : &ctx->default_vao;
}

static void ue4_sync_vbo_mask_for_attrib(DkGlesVao *vao, GLuint ai) {
  DkVtxAttrib *a = &vao->attribs[ai];
  if (!a->use_binding || a->binding_idx >= DK_MAX_ATTRIBS) return;
  if (vao->bindings[a->binding_idx].vbo != 0)
    vao->vbo_mask |= (uint16_t)(1u << ai);
  else
    vao->vbo_mask &= (uint16_t)~(1u << ai);
}

void dk_glBindVertexBuffer(GLuint bindingindex, GLuint buffer, GLintptr offset, GLsizei stride) {
  if (bindingindex < DK_MAX_ATTRIBS) {
    DK_LOCK();
    DkGlesVao *vao = ue4_cur_vao();
    vao->bindings[bindingindex].vbo = buffer;
    vao->bindings[bindingindex].offset = offset;
    vao->bindings[bindingindex].stride = stride;
    for (GLuint i = 0; i < DK_MAX_ATTRIBS; i++) {
      if (vao->attribs[i].use_binding && vao->attribs[i].binding_idx == bindingindex) {
        ue4_sync_vbo_mask_for_attrib(vao, i);
      }
    }
    DK_UNLOCK();
  }
  static int n_log = 0;
  if (n_log++ < 16) {
    hf_log_gl("glBindVertexBuffer(%u, buf=%u, off=%ld, stride=%d)\n",
              bindingindex, buffer, (long)offset, stride);
  }
}

void dk_glVertexAttribFormat(GLuint attribindex, GLint size, GLenum type,
                             GLboolean normalized, GLuint relativeoffset) {
  if (attribindex < DK_MAX_ATTRIBS) {
    DK_LOCK();
    DkGlesVao *vao = ue4_cur_vao();
    DkVtxAttrib *a = &vao->attribs[attribindex];
    a->size = size;
    a->type = type;
    a->normalized = normalized;
    a->rel_offset = relativeoffset;
    a->is_int = 0;
    if (!a->use_binding) a->binding_idx = attribindex;
    a->use_binding = 1;
    ue4_sync_vbo_mask_for_attrib(vao, attribindex);
    DK_UNLOCK();
  }
  static int n_log = 0;
  if (n_log++ < 16) {
    hf_log_gl("glVertexAttribFormat(%u, sz=%d, type=0x%x, norm=%d, rel=%u)\n",
              attribindex, size, type, (int)normalized, relativeoffset);
  }
}

void dk_glVertexAttribIFormat(GLuint attribindex, GLint size, GLenum type,
                              GLuint relativeoffset) {
  if (attribindex < DK_MAX_ATTRIBS) {
    DK_LOCK();
    DkGlesVao *vao = ue4_cur_vao();
    DkVtxAttrib *a = &vao->attribs[attribindex];
    a->size = size;
    a->type = type;
    a->normalized = GL_FALSE;
    a->rel_offset = relativeoffset;
    a->is_int = 1;
    if (!a->use_binding) a->binding_idx = attribindex;
    a->use_binding = 1;
    ue4_sync_vbo_mask_for_attrib(vao, attribindex);
    DK_UNLOCK();
  }
  static int n_log = 0;
  if (n_log++ < 16) {
    hf_log_gl("glVertexAttribIFormat(%u, sz=%d, type=0x%x, rel=%u)\n",
              attribindex, size, type, relativeoffset);
  }
}

void dk_glVertexAttribBinding(GLuint attribindex, GLuint bindingindex) {
  if (attribindex < DK_MAX_ATTRIBS && bindingindex < DK_MAX_ATTRIBS) {
    DK_LOCK();
    DkGlesVao *vao = ue4_cur_vao();
    DkVtxAttrib *a = &vao->attribs[attribindex];
    a->binding_idx = bindingindex;
    a->use_binding = 1;
    ue4_sync_vbo_mask_for_attrib(vao, attribindex);
    DK_UNLOCK();
  }
  static int n_log = 0;
  if (n_log++ < 16) {
    hf_log_gl("glVertexAttribBinding(%u -> %u)\n", attribindex, bindingindex);
  }
}

void dk_glVertexBindingDivisor(GLuint bindingindex, GLuint divisor) {
  if (bindingindex < DK_MAX_ATTRIBS) {
    DK_LOCK();
    DkGlesVao *vao = ue4_cur_vao();
    vao->bindings[bindingindex].divisor = divisor;
    DK_UNLOCK();
  }
  static int n_log = 0;
  if (n_log++ < 16) {
    hf_log_gl("glVertexBindingDivisor(%u, %u)\n", bindingindex, divisor);
  }
}

/* ---- UE4.25 Compute & Indirect stubs (logged for Phase 3 lowering) ---- */
void dk_glDispatchCompute(GLuint num_groups_x, GLuint num_groups_y, GLuint num_groups_z) {
  static int n_log;
  if (n_log < 16) {
    n_log++;
    hf_log_printf("[dkgles3/UE4] glDispatchCompute(%u, %u, %u) [Phase 3 stub]\n",
                  num_groups_x, num_groups_y, num_groups_z);
  }
}

void dk_glDispatchComputeIndirect(GLintptr indirect) {
  static int n_log;
  if (n_log < 8) {
    n_log++;
    hf_log_printf("[dkgles3/UE4] glDispatchComputeIndirect(0x%lx) [Phase 3 stub]\n", (long)indirect);
  }
}

void dk_glBindImageTexture(GLuint unit, GLuint texture, GLint level, GLboolean layered,
                           GLint layer, GLenum access, GLenum format) {
  static int s_logged;
  if (s_logged < 8) {
    s_logged++;
    hf_log_printf("[dkgles3/NOOP] glBindImageTexture(u=%u tex=%u lv=%d layered=%d ly=%d acc=0x%x fmt=0x%x)\n",
                  unit, texture, level, (int)layered, layer, access, format);
  }
}

void dk_glDrawArraysIndirect(GLenum mode, const void *indirect) {
  static int s_logged;
  if (s_logged < 8) {
    s_logged++;
    hf_log_printf("[dkgles3/NOOP] glDrawArraysIndirect(mode=0x%x ind=%p)\n", mode, indirect);
  }
}

void dk_glDrawElementsIndirect(GLenum mode, GLenum type, const void *indirect) {
  static int s_logged;
  if (s_logged < 8) {
    s_logged++;
    hf_log_printf("[dkgles3/NOOP] glDrawElementsIndirect(mode=0x%x type=0x%x ind=%p)\n", mode, type, indirect);
  }
}

/* ---- UE4.25 Fence / Sync & Queries ---- */
static uintptr_t g_next_sync = 1;

GLsync dk_glFenceSync(GLenum condition, GLbitfield flags) {
  (void)condition; (void)flags;
  return (GLsync)(g_next_sync++);
}

GLenum dk_glClientWaitSync(GLsync sync, GLbitfield flags, uint64_t timeout) {
  (void)sync; (void)flags; (void)timeout;
  return 0x911Au; /* GL_ALREADY_SIGNALED */
}

void dk_glDeleteSync(GLsync sync) {
  (void)sync;
}

void dk_glGenQueries(GLsizei n, GLuint *ids) {
  static GLuint next_q = 1;
  if (!ids) return;
  for (GLsizei i = 0; i < n; i++)
    ids[i] = next_q++;
}

void dk_glDeleteQueries(GLsizei n, const GLuint *ids) {
  (void)n; (void)ids;
}

void dk_glBeginQuery(GLenum target, GLuint id) {
  (void)target; (void)id;
}

void dk_glEndQuery(GLenum target) {
  (void)target;
}

void dk_glGetQueryObjectuiv(GLuint id, GLenum pname, GLuint *params) {
  (void)id;
  if (!params) return;
  if (pname == 0x8867u) /* GL_QUERY_RESULT_AVAILABLE */
    *params = 1u;
  else
    *params = 1u; /* Conservative visible result for occlusion queries */
}

/* ---- UE4.25 Program Binary & 3D texture stubs ---- */
void dk_glProgramParameteri(GLuint program, GLenum pname, GLint value) {
  (void)program; (void)pname; (void)value;
}

void dk_glCopyTexSubImage3D(GLenum target, GLint level, GLint xoffset, GLint yoffset,
                            GLint zoffset, GLint x, GLint y, GLsizei width, GLsizei height) {
  static int s_logged;
  if (s_logged < 8) {
    s_logged++;
    hf_log_printf("[dkgles3/NOOP] glCopyTexSubImage3D(t=0x%x lv=%d dst=%d,%d,%d src=%d,%d %dx%d)\n",
                  target, level, xoffset, yoffset, zoffset, x, y, width, height);
  }
}

void dk_glHint(GLenum target, GLenum mode) {
  (void)target; (void)mode;
}

EGLBoolean dk_eglBindAPI(EGLenum api) {
  (void)api;
  return EGL_TRUE;
}

void *dk_ue4_resolve_gl(const char *name) {
  if (!name) return NULL;
  static const struct { const char *n; void *fn; } kUe4[] = {
      { "glBindVertexBuffer",        (void *)dk_glBindVertexBuffer },
      { "glVertexAttribFormat",      (void *)dk_glVertexAttribFormat },
      { "glVertexAttribIFormat",     (void *)dk_glVertexAttribIFormat },
      { "glVertexAttribBinding",     (void *)dk_glVertexAttribBinding },
      { "glVertexBindingDivisor",    (void *)dk_glVertexBindingDivisor },
      { "glDispatchCompute",         (void *)dk_glDispatchCompute },
      { "glDispatchComputeIndirect", (void *)dk_glDispatchComputeIndirect },
      { "glBindImageTexture",        (void *)dk_glBindImageTexture },
      { "glDrawArraysIndirect",      (void *)dk_glDrawArraysIndirect },
      { "glDrawElementsIndirect",    (void *)dk_glDrawElementsIndirect },
      { "glFenceSync",               (void *)dk_glFenceSync },
      { "glClientWaitSync",          (void *)dk_glClientWaitSync },
      { "glDeleteSync",              (void *)dk_glDeleteSync },
      { "glGenQueries",              (void *)dk_glGenQueries },
      { "glDeleteQueries",           (void *)dk_glDeleteQueries },
      { "glBeginQuery",              (void *)dk_glBeginQuery },
      { "glEndQuery",                (void *)dk_glEndQuery },
      { "glGetQueryObjectuiv",       (void *)dk_glGetQueryObjectuiv },
      { "glProgramParameteri",       (void *)dk_glProgramParameteri },
      { "glProgramBinary",           (void *)dk_glProgramBinary },
      { "glProgramBinaryOES",        (void *)dk_glProgramBinary },
      { "glGetProgramBinary",        (void *)dk_glGetProgramBinary },
      { "glGetProgramBinaryOES",     (void *)dk_glGetProgramBinary },
      { "glTexImage3D",              (void *)dk_glTexImage3D },
      { "glCopyTexSubImage3D",       (void *)dk_glCopyTexSubImage3D },
      { "glCopyImageSubData",        (void *)dk_glCopyImageSubData },
      { "glCopyImageSubDataEXT",     (void *)dk_glCopyImageSubData },
      { "glCopyImageSubDataOES",     (void *)dk_glCopyImageSubData },
      { "glClearBufferiv",           (void *)dk_glClearBufferiv },
      { "glTexBuffer",               (void *)dk_glTexBuffer },
      { "glTexBufferEXT",            (void *)dk_glTexBuffer },
      { "glTexBufferOES",            (void *)dk_glTexBuffer },
      { "glTexBufferRange",          (void *)dk_glTexBufferRange },
      { "glTexBufferRangeEXT",       (void *)dk_glTexBufferRange },
      { "glTexBufferRangeOES",       (void *)dk_glTexBufferRange },
      { "glHint",                    (void *)dk_glHint },
      { "eglBindAPI",                (void *)dk_eglBindAPI },
      { NULL, NULL }
  };
  for (int i = 0; kUe4[i].n; i++) {
    if (strcmp(kUe4[i].n, name) == 0)
      return kUe4[i].fn;
  }
  return dkgles_get_proc_address(name);
}
