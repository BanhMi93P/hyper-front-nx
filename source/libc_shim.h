#ifndef HF_LIBC_SHIM_H
#define HF_LIBC_SHIM_H

#include <pthread.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
#include <time.h>
#include <zlib.h>

/* ---- Bionic TLS (tpidr_el0) ---- */
#define HF_BIONIC_TLS_SIZE 0x1000u

/* Installs a Bionic-compatible TLS block into tpidr_el0 (NEVER touches tpidrro_el0).
 * Slot 0 (TLS_SLOT_SELF) points to tls_buf; slot 5 (+0x28, STACK_GUARD) is 0. */
void hf_install_bionic_tls(void *tls_buf);

/* Stack canary guard matching tpidr_el0+0x28 */
extern uint64_t hf_stack_chk_guard;

/* ---- Fake Bionic __sF (stdin/stdout/stderr) ---- */
extern uint8_t hf_bionic_sF[3][0x100];

/* ---- Android -> Switch SD path virtualization ---- */
int hf_translate_path(const char *android_path, char *out, size_t cap);

/* ---- Bionic stat / dirent ---- */
struct hf_bionic_timespec {
  int64_t tv_sec;
  int64_t tv_nsec;
};

struct hf_bionic_stat {
  uint64_t st_dev;
  uint64_t st_ino;
  uint32_t st_mode;
  uint32_t st_nlink;
  uint32_t st_uid;
  uint32_t st_gid;
  uint64_t st_rdev;
  uint64_t __pad1;
  int64_t  st_size;
  int32_t  st_blksize;
  int32_t  __pad2;
  int64_t  st_blocks;
  struct hf_bionic_timespec st_atim;
  struct hf_bionic_timespec st_mtim;
  struct hf_bionic_timespec st_ctim;
  uint32_t __unused4;
  uint32_t __unused5;
};

struct hf_bionic_dirent {
  uint64_t d_ino;
  int64_t  d_off;
  uint16_t d_reclen;
  uint8_t  d_type;
  char     d_name[256];
};

struct hf_bionic_tm {
  int         tm_sec;
  int         tm_min;
  int         tm_hour;
  int         tm_mday;
  int         tm_mon;
  int         tm_year;
  int         tm_wday;
  int         tm_yday;
  int         tm_isdst;
  int         _pad;
  long        tm_gmtoff;
  const char *tm_zone;
};

/* ---- Bionic pthread_* & sem_* ---- */
int hf_pthread_mutexattr_init(int *attr);
int hf_pthread_mutexattr_destroy(int *attr);
int hf_pthread_mutexattr_settype(int *attr, int type);
int hf_pthread_mutex_init(pthread_mutex_t **uid, const int *attr);
int hf_pthread_mutex_destroy(pthread_mutex_t **uid);
int hf_pthread_mutex_lock(pthread_mutex_t **uid);
int hf_pthread_mutex_trylock(pthread_mutex_t **uid);
int hf_pthread_mutex_unlock(pthread_mutex_t **uid);
int hf_pthread_mutex_timedlock(pthread_mutex_t **uid, const struct timespec *abs);

int hf_pthread_condattr_init(int *attr);
int hf_pthread_condattr_destroy(int *attr);
int hf_pthread_cond_init(pthread_cond_t **cnd, const int *attr);
int hf_pthread_cond_destroy(pthread_cond_t **cnd);
int hf_pthread_cond_broadcast(pthread_cond_t **cnd);
int hf_pthread_cond_signal(pthread_cond_t **cnd);
int hf_pthread_cond_wait(pthread_cond_t **cnd, pthread_mutex_t **mtx);
int hf_pthread_cond_timedwait(pthread_cond_t **cnd, pthread_mutex_t **mtx, const struct timespec *abs);

int hf_pthread_rwlock_init(void **rw, const void *attr);
int hf_pthread_rwlock_destroy(void **rw);
int hf_pthread_rwlock_rdlock(void **rw);
int hf_pthread_rwlock_tryrdlock(void **rw);
int hf_pthread_rwlock_wrlock(void **rw);
int hf_pthread_rwlock_unlock(void **rw);

int hf_pthread_once(volatile int *once, void (*init)(void));

int hf_pthread_attr_init(void *attr);
int hf_pthread_attr_destroy(void *attr);
int hf_pthread_attr_setdetachstate(void *attr, int state);
int hf_pthread_attr_setstacksize(void *attr, size_t stacksize);
int hf_pthread_attr_getstacksize(const void *attr, size_t *stacksize);
int hf_pthread_attr_setschedparam(void *attr, const void *param);

int hf_pthread_create(pthread_t *thread, const void *bionic_attr,
                      void *(*entry)(void *), void *arg);
int hf_pthread_join(pthread_t thread, void **retval);
void hf_set_game_thread_info(uintptr_t tid, uintptr_t ue4_base);
void hf_dump_thread_waits(void);
int hf_pthread_key_create(unsigned *key, void (*dtor)(void *));
int hf_pthread_key_delete(unsigned key);
void *hf_pthread_getspecific(unsigned key);
int hf_pthread_setspecific(unsigned key, const void *value);

int hf_sem_init(void **s, int pshared, unsigned int value);
int hf_sem_destroy(void **s);
int hf_sem_post(void **s);
int hf_sem_wait(void **s);
int hf_sem_trywait(void **s);
int hf_sem_timedwait(void **s, const struct timespec *abs);
int hf_sem_getvalue(void **s, int *val);

/* ---- Bionic clock ---- */
int hf_clock_gettime(int bionic_clk, struct timespec *ts);
int hf_clock_getres(int bionic_clk, struct timespec *ts);
struct hf_bionic_tm *hf_gmtime(const time_t *t);
struct hf_bionic_tm *hf_gmtime_r(const time_t *t, struct hf_bionic_tm *out);
struct hf_bionic_tm *hf_localtime(const time_t *t);
struct hf_bionic_tm *hf_localtime_r(const time_t *t, struct hf_bionic_tm *out);

/* ---- Bionic locale ---- */
void *hf_newlocale(int mask, const char *locale, void *base);
void  hf_freelocale(void *loc);
void *hf_uselocale(void *loc);

/* ---- fake_sF-aware stdio ---- */
FILE  *fopen_fake(const char *path, const char *mode);
int    fclose_fake(FILE *fp);
FILE  *hf_fopen(const char *p, const char *mode);
FILE  *hf_freopen(const char *p, const char *mode, FILE *fp);
size_t hf_fwrite(const void *ptr, size_t size, size_t n, FILE *f);
size_t hf_fread(void *ptr, size_t size, size_t n, FILE *f);
int    hf_fputc(int c, FILE *f);
int    hf_fputs(const char *s, FILE *f);
int    hf_fflush(FILE *f);
int    hf_fclose(FILE *f);
int    hf_fprintf(FILE *f, const char *fmt, ...);
int    hf_vfprintf(FILE *f, const char *fmt, va_list ap);
int    hf_getc(FILE *f);
int    hf_fgetc(FILE *f);
char  *hf_fgets(char *s, int n, FILE *f);
char  *hf_fgets_chk(char *s, int n, FILE *f, size_t ss);
int    hf_ungetc(int c, FILE *f);
int    hf_ferror(FILE *f);
int    hf_feof(FILE *f);
void   hf_clearerr(FILE *f);
int    hf_fileno(FILE *f);
int    hf_fseek(FILE *f, long off, int whence);
int    hf_fseeko(FILE *f, off_t off, int whence);
long   hf_ftell(FILE *f);
off_t  hf_ftello(FILE *f);
void   hf_setbuf(FILE *f, char *buf);
int    hf_setvbuf(FILE *f, char *buf, int mode, size_t size);

/* ---- Bionic fs / open / stat / dirent ---- */
int   hf_open(const char *p, int bionic_flags, ...);
int   hf_openat(int dirfd, const char *p, int bionic_flags, ...);
int   hf_open_2(const char *p, int bionic_flags);
int   hf_stat(const char *p, struct hf_bionic_stat *st);
int   hf_lstat(const char *p, struct hf_bionic_stat *st);
int   hf_fstat(int fd, struct hf_bionic_stat *st);
int   hf_fstatat(int dirfd, const char *p, struct hf_bionic_stat *st, int flags);
void *hf_opendir(const char *p);
void *hf_readdir(void *dirp);
int   hf_access(const char *p, int mode);
int   hf_mkdir(const char *p, unsigned mode);
int   hf_mkdirat(int dirfd, const char *p, unsigned mode);
int   hf_remove(const char *p);
int   hf_rename(const char *a, const char *b);
int   hf_renameat(int da, const char *a, int db, const char *b);
int   hf_unlink(const char *p);
int   hf_unlinkat(int dirfd, const char *p, int flags);
int   hf_rmdir(const char *p);
char *hf_realpath(const char *p, char *res);
int   hf_chdir(const char *p);

/* ---- Fake fd pipes (android_native_app_glue) ---- */
/* ---- Fake fd pipes & special device wrappers ---- */
extern volatile int g_hf_py_trace;
int     hf_pipe(int fds[2]);
int     hf_fakefd_is_fake(int fd);
size_t  hf_fakefd_available(int fd);
int     hf_fcntl(int fd, int cmd, ...);
int     hf_ioctl(int fd, unsigned long req, ...);
int     hf_usleep(unsigned int usec);
int     hf_nanosleep(const struct timespec *req, struct timespec *rem);
int     hf_isatty(int fd);
int     hf_dup(int oldfd);
int     hf_dup2(int oldfd, int newfd);
ssize_t hf_read(int fd, void *buf, size_t count);
ssize_t hf_write(int fd, const void *buf, size_t count);
int     hf_close(int fd);
ssize_t hf_pread(int fd, void *buf, size_t n, off_t off);
ssize_t hf_pread64(int fd, void *buf, size_t n, int64_t off);
ssize_t hf_pwrite(int fd, const void *buf, size_t n, off_t off);
ssize_t hf_pwrite64(int fd, const void *buf, size_t n, int64_t off);
int64_t hf_lseek64(int fd, int64_t off, int wh);
off_t   hf_lseek(int fd, off_t off, int wh);

/* ---- Offline BSD socket shim (fd 512..639 < FD_SETSIZE) ---- */
int     hf_socket(int domain, int type, int proto);
int     hf_socketpair(int domain, int type, int proto, int sv[2]);
int     hf_setsockopt(int fd, int level, int optname, const void *optval, unsigned optlen);
int     hf_getsockopt(int fd, int level, int optname, void *optval, unsigned *optlen);
int     hf_bind(int fd, const void *addr, unsigned addrlen);
int     hf_listen(int fd, int backlog);
int     hf_accept(int fd, void *addr, unsigned *addrlen);
int     hf_connect(int fd, const void *addr, unsigned addrlen);
ssize_t hf_send(int fd, const void *buf, size_t len, int flags);
ssize_t hf_sendto(int fd, const void *buf, size_t len, int flags, const void *dest, unsigned addrlen);
ssize_t hf_sendmsg(int fd, const void *msg, int flags);
ssize_t hf_recv(int fd, void *buf, size_t len, int flags);
ssize_t hf_recvfrom(int fd, void *buf, size_t len, int flags, void *src, unsigned *addrlen);
ssize_t hf_recvmsg(int fd, void *msg, int flags);
int     hf_shutdown(int fd, int how);
int     hf_getsockname(int fd, void *addr, unsigned *addrlen);
int     hf_getpeername(int fd, void *addr, unsigned *addrlen);
int     hf_poll(void *fds_ptr, unsigned long nfds, int timeout_ms);
int     hf_select(int nfds, void *rfds, void *wfds, void *efds, void *tv_ptr);
int     hf_epoll_create(int size);
int     hf_epoll_create1(int flags);
int     hf_epoll_ctl(int epfd, int op, int fd, void *event);
int     hf_epoll_wait(int epfd, void *events, int maxevents, int timeout_ms);
int     hf_eventfd(unsigned int initval, int flags);

/* ---- Bionic memory mapping & sysconf/sysinfo ---- */
void *hf_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int   hf_munmap(void *addr, size_t len);
int   hf_mprotect(void *addr, size_t len, int prot);
int   hf_madvise(void *addr, size_t len, int advice);
void  hf_mmap_get_stats(uint64_t *anon_mb, uint64_t *file_mb, uint64_t *madv_mb);
long  hf_sysconf(int name);
int   hf_sysinfo(void *si);

/* ---- zlib wrappers (version-safe + diagnostics) ---- */
int hf_inflateInit_(z_streamp strm, const char *version, int stream_size);
int hf_inflateInit2_(z_streamp strm, int windowBits, const char *version, int stream_size);
int hf_inflate(z_streamp strm, int flush);
int hf_inflateEnd(z_streamp strm);

/* Legacy helper */
void *libc_shim_resolve(const char *name);

#endif /* HF_LIBC_SHIM_H */
