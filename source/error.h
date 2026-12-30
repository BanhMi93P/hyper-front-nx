#ifndef HF_COMPAT_ERROR_H
#define HF_COMPAT_ERROR_H

void fatal_error(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

#endif /* HF_COMPAT_ERROR_H */
