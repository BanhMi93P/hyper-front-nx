#ifndef HF_LOG_H
#define HF_LOG_H

#include <stddef.h>
#include <stdint.h>

void hf_log_init(void);
void hf_log_shutdown(void);
void hf_log_flush_all(void);

/* Standard runtime logger (writes to logs/runtime.log when debug=1) */
int hf_log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Always-on error/crash logger (mutex-free, malloc-free FsFile path for exception handler) */
void hf_crash_write_raw(const char *buf, size_t len);
int hf_crash_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Specialized trace logs */
void hf_log_gl(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void hf_log_jni(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void hf_log_shader_miss(uint64_t hash, const char *stage, const char *info);
void hf_log_dump_shader(uint64_t hash, unsigned gl_type, const char *src, size_t len);

/* Copies/dumps recent ring-buffer lines into crash.log (called from exception handler) */
size_t hf_log_copy_recent(char *dst, size_t cap);
void hf_log_dump_recent_to_crash(void);

/* Compatibility aliases expected by adapted megabonk-nx/dkgles3 modules */
int debugPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void debug_log_flush(void);

#endif /* HF_LOG_H */
