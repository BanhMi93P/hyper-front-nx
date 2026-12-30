"""Generate source/hf_imports.c covering 100% of non-GL/non-C++/_Z/non-NDK
undefined imports of libUE4.so and libc++_shared.so cleanly for devkitA64."""
import struct
import zipfile
from pathlib import Path

ROOT = Path(r"e:\!port\Hyper_Front_Offline")
UE4_PATH = ROOT / "data" / "staged" / "lib" / "arm64-v8a" / "libUE4.so"
APK_PATH = ROOT / "Hyper_Front_Offline_V3_13_Hotfix4.apk"
OUT = ROOT / "source" / "hf_imports.c"


def parse_elf_syms(data: bytes):
    e_phoff = struct.unpack_from("<Q", data, 32)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    loads = []
    dyn_off = dyn_sz = 0
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            "<IIQQQQQQ", data, e_phoff + i * e_phentsize
        )
        if p_type == 1:
            loads.append((p_flags, p_offset, p_vaddr, p_filesz, p_memsz))
        elif p_type == 2:
            dyn_off, dyn_sz = p_offset, p_filesz

    def va2off(va):
        for _, po, pv, pf, _ in loads:
            if pv <= va < pv + pf:
                return po + (va - pv)
        return None

    strtab = strsz = symtab = jmprel = pltsz = rela = relasz = 0
    for pos in range(dyn_off, dyn_off + dyn_sz, 16):
        tag, val = struct.unpack_from("<qQ", data, pos)
        if tag == 0:
            break
        elif tag == 5:
            strtab = val
        elif tag == 10:
            strsz = val
        elif tag == 6:
            symtab = val
        elif tag == 23:
            jmprel = val
        elif tag == 2:
            pltsz = val
        elif tag == 7:
            rela = val
        elif tag == 8:
            relasz = val

    stroff = va2off(strtab)
    symoff = va2off(symtab)
    dynstr = data[stroff:stroff + strsz]

    def gstr(idx):
        e = dynstr.find(b"\x00", idx)
        return dynstr[idx:e].decode("ascii", errors="ignore") if e != -1 else ""

    und = set()
    for va, sz in [(jmprel, pltsz), (rela, relasz)]:
        if not va or not sz:
            continue
        off = va2off(va)
        for p in range(off, off + sz, 24):
            r_off, r_info, r_add = struct.unpack_from("<QQq", data, p)
            if (r_info & 0xFFFFFFFF) in (1026, 1025, 257):
                sidx = r_info >> 32
                st_name, _, _, st_shndx = struct.unpack_from("<IBBH", data, symoff + sidx * 24)
                if st_shndx == 0:
                    und.add(gstr(st_name))

    exp = set()
    n = (stroff - symoff) // 24
    for i in range(1, n):
        st_name, _, _, st_shndx = struct.unpack_from("<IBBH", data, symoff + i * 24)
        if st_shndx != 0 and st_name < strsz:
            exp.add(gstr(st_name))
    return und, exp


# Symbols already handled by our dedicated subsystems:
# - GL/EGL -> dk_ue4_resolve_gl()
# - Android NDK (A*) -> hf_ndk_resolve()
# - C++ _Z* -> libc++_shared.so
# - Custom C shims below (with real implementations or safe stubs)

DIRECT_STD = {
    # stdlib / memory
    "malloc", "calloc", "realloc", "free", "memalign", "posix_memalign",
    "atoi", "atol", "atof", "strtod", "strtof", "strtol", "strtoll", "strtoul", "strtoull", "strtold",
    "qsort", "bsearch", "div", "lldiv", "rand", "srand", "getenv", "putenv", "unsetenv",
    "abort", "exit", "_exit", "mbstowcs", "wcstombs", "mbtowc", "wctob", "btowc",
    # string / ctype / wchar
    "memchr", "memcmp", "memcpy", "memmove", "memset",
    "strcat", "strchr", "strcmp", "strcoll", "strcpy", "strcspn", "strdup", "strerror", "strerror_r",
    "strlcpy", "strlen", "strncat", "strncmp", "strncpy", "strnlen", "strpbrk", "strrchr", "strspn",
    "strstr", "strtok", "strtok_r", "strxfrm", "strcasecmp", "strncasecmp",
    "isalnum", "isalpha", "iscntrl", "isgraph", "islower", "isprint", "ispunct", "isspace", "isupper",
    "isxdigit", "tolower", "toupper",
    "iswalnum", "iswalpha", "iswblank", "iswcntrl", "iswdigit", "iswlower", "iswprint", "iswpunct",
    "iswspace", "iswupper", "iswxdigit", "towlower", "towupper",
    "wcscat", "wcschr", "wcscmp", "wcscpy", "wcscoll", "wcsftime", "wcslen", "wcsncat", "wcsncmp",
    "wcsncpy", "wcsrchr", "wcstok", "wcstol", "wcstod", "wcstof", "wcstoul", "wcstoull", "wcstoll",
    "wcstold", "wcsxfrm", "wmemchr", "wmemcmp", "wmemcpy", "wmemmove", "wmemset",
    "mbrlen", "mbrtowc", "mbsnrtowcs", "mbsrtowcs", "wcrtomb", "wcsnrtombs",
    # stdio (fake_sF-aware and path-virtualized wrappers live in libc_shim.c)
    "putchar", "puts", "printf", "sprintf", "snprintf", "sscanf", "vprintf", "vsnprintf",
    "vsscanf", "fdopen", "perror", "rewind", "swprintf", "vasprintf", "getline",
    # math
    "acos", "acosf", "acosh", "asin", "asinf", "asinh", "atan", "atan2", "atan2f", "atanf", "atanh",
    "cos", "cosf", "cosh", "sin", "sinf", "sinh", "sinhf", "tan", "tanf", "tanh",
    "exp", "exp2", "exp2f", "expf", "expm1", "log", "log10", "log10f", "log1p", "logf",
    "pow", "powf", "sqrt", "sqrtf", "hypot", "fmod", "fmodf", "modf", "modff", "frexp", "frexpf",
    "ldexp", "ldexpf", "erf", "erfc", "lrintf",
    # time / locale (clock_gettime/clock_getres use Bionic clockid mapping in libc_shim.c)
    "clock", "time", "difftime", "ctime", "gmtime", "gmtime_r",
    "localtime", "localtime_r", "mktime", "strftime", "tzset", "gettimeofday", "nanosleep", "usleep",
    "sleep", "setlocale", "localeconv",
    # zlib (linked -lz)
    "adler32", "compress2", "compressBound", "crc32", "deflate", "deflateCopy", "deflateEnd",
    "deflateInit2_", "deflateInit_", "deflateReset", "deflateSetDictionary",
    "inflateCopy", "inflateReset", "inflateSetDictionary", "zlibVersion",
    # basic POSIX / dir / fd (readdir, pipe, read, write, close wrapped in libc_shim.c)
    "closedir", "dup", "dup2", "fchdir", "fchmod", "fchown", "fcntl", "fdatasync", "fsync",
    "ftruncate", "getcwd", "isatty", "lseek", "rewinddir", "sync",
    "sched_yield", "getpid", "getppid", "getuid", "geteuid", "getgid", "getegid", "umask",
    "longjmp", "setjmp",
    # pthread (only ABI-identical primitives direct; mutex/cond/rwlock/once/attr/create/key/sem use libc_shim.c!)
    "pthread_detach", "pthread_equal", "pthread_exit",
    "pthread_join", "pthread_self",
}

OPENSL_SYMS = {
    "slCreateEngine",
    "SL_IID_ANDROIDCONFIGURATION", "SL_IID_ANDROIDSIMPLEBUFFERQUEUE",
    "SL_IID_BUFFERQUEUE", "SL_IID_ENGINE", "SL_IID_PLAY", "SL_IID_RECORD", "SL_IID_VOLUME",
}

SPECIAL_HANDLERS = {
    "__android_log_print": "hf_android_log_print",
    "__errno": "hf_errno",
    "__sF": "hf_bionic_sF",
    "__stack_chk_guard": "&hf_stack_chk_guard",
    "__stack_chk_fail": "hf_stack_chk_fail",
    "__system_property_get": "hf_sysprop_get",
    "__cxa_atexit": "hf_cxa_atexit",
    "__cxa_finalize": "hf_cxa_finalize",
    "__cxa_thread_atexit_impl": "hf_cxa_thread_atexit_impl",
    "__memcpy_chk": "hf_memcpy_chk",
    "__memmove_chk": "hf_memmove_chk",
    "__memset_chk": "hf_memset_chk",
    "__strlen_chk": "hf_strlen_chk",
    "__strcpy_chk": "hf_strcpy_chk",
    "__strncpy_chk": "hf_strncpy_chk",
    "__strncpy_chk2": "hf_strncpy_chk2",
    "__strcat_chk": "hf_strcat_chk",
    "__strchr_chk": "hf_strchr_chk",
    "__strrchr_chk": "hf_strrchr_chk",
    "__vsnprintf_chk": "hf_vsnprintf_chk",
    "__vsprintf_chk": "hf_vsprintf_chk",
    "__fgets_chk": "hf_fgets_chk",
    "__open_2": "hf_open_2",
    "__read_chk": "hf_read_chk",
    "__FD_ISSET_chk": "hf_fd_isset_chk",
    "__FD_SET_chk": "hf_fd_set_chk",
    "__get_h_errno": "hf_get_h_errno",
    "__sched_cpucount": "hf_sched_cpucount",
    "__libc_current_sigrtmin": "hf_sigrtmin",
    "__libc_current_sigrtmax": "hf_sigrtmax",
    "pipe": "hf_pipe",
    "read": "hf_read",
    "write": "hf_write",
    "close": "hf_close",
    "fopen": "hf_fopen",
    "freopen": "hf_freopen",
    "fclose": "hf_fclose",
    "fflush": "hf_fflush",
    "fgetc": "hf_fgetc",
    "fgets": "hf_fgets",
    "fputc": "hf_fputc",
    "fputs": "hf_fputs",
    "fread": "hf_fread",
    "fwrite": "hf_fwrite",
    "fseek": "hf_fseek",
    "fseeko": "hf_fseeko",
    "ftell": "hf_ftell",
    "ftello": "hf_ftello",
    "feof": "hf_feof",
    "ferror": "hf_ferror",
    "clearerr": "hf_clearerr",
    "getc": "hf_getc",
    "getc_unlocked": "hf_getc",
    "ungetc": "hf_ungetc",
    "fprintf": "hf_fprintf",
    "vfprintf": "hf_vfprintf",
    "setbuf": "hf_setbuf",
    "setvbuf": "hf_setvbuf",
    "fileno": "hf_fileno",
    "open": "hf_open",
    "openat": "hf_openat",
    "opendir": "hf_opendir",
    "readdir": "hf_readdir",
    "stat": "hf_stat",
    "lstat": "hf_lstat",
    "fstat": "hf_fstat",
    "fstatat": "hf_fstatat",
    "clock_gettime": "hf_clock_gettime",
    "clock_getres": "hf_clock_getres",
    "pthread_mutexattr_init": "hf_pthread_mutexattr_init",
    "pthread_mutexattr_destroy": "hf_pthread_mutexattr_destroy",
    "pthread_mutexattr_settype": "hf_pthread_mutexattr_settype",
    "pthread_mutex_init": "hf_pthread_mutex_init",
    "pthread_mutex_destroy": "hf_pthread_mutex_destroy",
    "pthread_mutex_lock": "hf_pthread_mutex_lock",
    "pthread_mutex_trylock": "hf_pthread_mutex_trylock",
    "pthread_mutex_unlock": "hf_pthread_mutex_unlock",
    "pthread_condattr_init": "hf_pthread_condattr_init",
    "pthread_condattr_destroy": "hf_pthread_condattr_destroy",
    "pthread_cond_init": "hf_pthread_cond_init",
    "pthread_cond_destroy": "hf_pthread_cond_destroy",
    "pthread_cond_broadcast": "hf_pthread_cond_broadcast",
    "pthread_cond_signal": "hf_pthread_cond_signal",
    "pthread_cond_wait": "hf_pthread_cond_wait",
    "pthread_cond_timedwait": "hf_pthread_cond_timedwait",
    "pthread_rwlock_init": "hf_pthread_rwlock_init",
    "pthread_rwlock_destroy": "hf_pthread_rwlock_destroy",
    "pthread_rwlock_rdlock": "hf_pthread_rwlock_rdlock",
    "pthread_rwlock_tryrdlock": "hf_pthread_rwlock_tryrdlock",
    "pthread_rwlock_wrlock": "hf_pthread_rwlock_wrlock",
    "pthread_rwlock_unlock": "hf_pthread_rwlock_unlock",
    "pthread_once": "hf_pthread_once",
    "pthread_attr_init": "hf_pthread_attr_init",
    "pthread_attr_destroy": "hf_pthread_attr_destroy",
    "pthread_attr_setdetachstate": "hf_pthread_attr_setdetachstate",
    "pthread_attr_setstacksize": "hf_pthread_attr_setstacksize",
    "pthread_create": "hf_pthread_create",
    "pthread_key_create": "hf_pthread_key_create",
    "pthread_key_delete": "hf_pthread_key_delete",
    "pthread_getspecific": "hf_pthread_getspecific",
    "pthread_setspecific": "hf_pthread_setspecific",
    "sem_init": "hf_sem_init",
    "sem_destroy": "hf_sem_destroy",
    "sem_post": "hf_sem_post",
    "sem_wait": "hf_sem_wait",
    "sem_trywait": "hf_sem_trywait",
    "sem_timedwait": "hf_sem_timedwait",
    "access": "hf_access",
    "mkdir": "hf_mkdir",
    "mkdirat": "hf_mkdirat",
    "remove": "hf_remove",
    "rename": "hf_rename",
    "renameat": "hf_renameat",
    "unlink": "hf_unlink",
    "unlinkat": "hf_unlinkat",
    "rmdir": "hf_rmdir",
    "realpath": "hf_realpath",
    "chdir": "hf_chdir",
    "dlopen": "hf_dlopen",
    "dlsym": "hf_dlsym",
    "dlclose": "hf_dlclose",
    "dlerror": "hf_dlerror",
    "dladdr": "hf_dladdr",
    "dl_iterate_phdr": "hf_so_dl_iterate_phdr",
    "inflate": "hf_inflate",
    "inflateInit_": "hf_inflateInit_",
    "inflateInit2_": "hf_inflateInit2_",
    "inflateEnd": "hf_inflateEnd",
    "mmap": "hf_mmap",
    "munmap": "hf_munmap",
    "mprotect": "hf_mprotect",
    "mremap": "hf_mremap",
    "msync": "hf_stub_zero",
    "syscall": "hf_syscall",
    "sysconf": "hf_sysconf",
    "sysinfo": "hf_sysinfo",
    "getauxval": "hf_getauxval",
    "gettid": "hf_gettid",
    "pread": "hf_pread",
    "pread64": "hf_pread64",
    "pwrite": "hf_pwrite",
    "pwrite64": "hf_pwrite64",
    "lseek64": "hf_lseek64",
    "ftruncate64": "hf_ftruncate64",
    "sincos": "hf_sincos",
    "sincosf": "hf_sincosf",
    "memrchr": "hf_memrchr",
    "basename": "hf_basename",
    "arc4random_buf": "hf_arc4random_buf",
    "android_set_abort_message": "hf_set_abort_msg",
    "pthread_setname_np": "hf_stub_zero",
    "pthread_condattr_setclock": "hf_stub_zero",
    "pthread_getschedparam": "hf_stub_zero",
    "pthread_setschedparam": "hf_stub_zero",
    "pthread_sigmask": "hf_stub_zero",
    "pthread_kill": "hf_stub_zero",
    "fchdir": "hf_stub_zero",
    "fchown": "hf_stub_zero",
    "fdatasync": "hf_stub_zero",
    "getegid": "hf_stub_zero",
    "geteuid": "hf_stub_zero",
    "getgid": "hf_stub_zero",
    "getppid": "hf_stub_zero",
    "getuid": "hf_stub_zero",
    "posix_memalign": "hf_posix_memalign",
    "sync": "hf_stub_zero",
    "umask": "hf_stub_zero",
    "environ": "&hf_environ_ptr",
    "getline": "hf_stub_neg1",
    "vasprintf": "hf_stub_neg1",
    "daylight": "&hf_daylight",
    "timezone": "&hf_timezone",
    "tzname": "hf_tzname",
    "slCreateEngine": "slCreateEngine",
    "SL_IID_ANDROIDCONFIGURATION": "&SL_IID_ANDROIDCONFIGURATION",
    "SL_IID_ANDROIDSIMPLEBUFFERQUEUE": "&SL_IID_ANDROIDSIMPLEBUFFERQUEUE",
    "SL_IID_BUFFERQUEUE": "&SL_IID_BUFFERQUEUE",
    "SL_IID_ENGINE": "&SL_IID_ENGINE",
    "SL_IID_PLAY": "&SL_IID_PLAY",
    "SL_IID_RECORD": "&SL_IID_RECORD",
    "SL_IID_VOLUME": "&SL_IID_VOLUME",
    "clock_nanosleep": "hf_stub_zero",
    "clock_settime": "hf_stub_neg1",
    "gethostname": "hf_gethostname",
    "uname": "hf_uname",
    "getrlimit": "hf_stub_zero",
    "setrlimit": "hf_stub_zero",
    "getrusage": "hf_stub_zero",
    "sched_get_priority_max": "hf_sched_max",
    "sched_get_priority_min": "hf_sched_min",
    "sched_getaffinity": "hf_stub_zero",
    "sched_setaffinity": "hf_stub_zero",
    "statfs": "hf_stub_neg1",
    "statvfs": "hf_stub_neg1",
    "fstatvfs": "hf_stub_neg1",
    "pathconf": "hf_pathconf",
    "fpathconf": "hf_pathconf",
    "newlocale": "hf_newlocale",
    "uselocale": "hf_uselocale",
    "freelocale": "hf_freelocale",
    "strtold_l": "hf_strtold_l",
    "strtoll_l": "hf_strtoll_l",
    "strtoull_l": "hf_strtoull_l",
    "__ctype_get_mb_cur_max": "hf_mb_cur_max",
}


def main():
    ue4_und, _ = parse_elf_syms(UE4_PATH.read_bytes())
    with zipfile.ZipFile(APK_PATH) as z:
        cpp_und, cpp_exp = parse_elf_syms(z.read("lib/arm64-v8a/libc++_shared.so"))

    needed = sorted((ue4_und | cpp_und) - cpp_exp)
    entries = []
    for s in needed:
        if (s.startswith("gl") or s.startswith("egl")) and not s.startswith("glob"):
            continue
        if s.startswith("A") and (s.startswith(("AAsset", "AConfig", "AInput", "AKey", "ALooper", "AMotion", "ANative"))):
            continue
        if s in SPECIAL_HANDLERS:
            entries.append((s, f"(void *){SPECIAL_HANDLERS[s]}"))
        elif s in DIRECT_STD:
            entries.append((s, f"(void *){s}"))
        elif s in OPENSL_SYMS:
            entries.append((s, f"(void *){s}"))
        else:
            # Safe generic ENOSYS/-1 stub for non-essential Linux/Android syscalls
            # (fork, execv, ptrace, epoll, socket, termios, grp/pwd, etc.)
            entries.append((s, "(void *)hf_stub_neg1"))

    lines = [
        "/* Auto-generated by tools/gen_imports_table.py -- 100% coverage for libUE4.so + libc++_shared.so */",
        "#include \"so_util.h\"",
        "#include \"android_ndk_shim.h\"",
        "#include \"hf_log.h\"",
        "#include \"libc_shim.h\"",
        "",
        "#include <ctype.h>",
        "#include <dirent.h>",
        "#include <errno.h>",
        "#include <fcntl.h>",
        "#include <locale.h>",
        "#include <malloc.h>",
        "#include <math.h>",
        "#include <pthread.h>",
        "#include <semaphore.h>",
        "#include <setjmp.h>",
        "#include <stdarg.h>",
        "#include <stdint.h>",
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "#include <string.h>",
        "#include <strings.h>",
        "#include <switch.h>",
        "#include <sys/stat.h>",
        "#include <sys/time.h>",
        "#include <time.h>",
        "#include <unistd.h>",
        "#include <wchar.h>",
        "#include <wctype.h>",
        "#include <zlib.h>",
        "",
        "extern void *dk_ue4_resolve_gl(const char *name);",
        "extern int hf_translate_path(const char *in, char *out, size_t cap);",
        "",
        "/* ---- Safe stub helpers ---- */",
        "static int hf_stub_zero(void) { return 0; }",
        "static int hf_posix_memalign(void **p, size_t a, size_t s) { if (!p) return EINVAL; *p = memalign(a, s); return *p ? 0 : ENOMEM; }",
        "static long hf_syscall(long num, ...) {",
        "  if (num == 178) return (long)(uintptr_t)pthread_self(); /* SYS_gettid (arm64) */",
        "  if (num == 172) return (long)getpid();    /* SYS_getpid */",
        "  if (num == 24)  return 0;                  /* SYS_sched_yield */",
        "  static int s_sc = 0;",
        "  if (s_sc++ < 15) hf_log_printf(\"[syscall] unhandled nr=%ld ra=%p\\n\", num, __builtin_return_address(0));",
        "  errno = ENOSYS; return -1;",
        "}",
        "static int hf_stub_neg1(void) {",
        "  static int s_neg1 = 0;",
        "  if (s_neg1++ < 25) {",
        "    void *ra = __builtin_return_address(0);",
        "    hf_log_printf(\"[stub/NEG1] ra=%p\\n\", ra);",
        "  }",
        "  errno = ENOSYS;",
        "  return -1;",
        "}",
        "static int hf_sched_max(int p) { (void)p; return 63; }",
        "static int hf_sched_min(int p) { (void)p; return 1; }",
        "static long hf_pathconf(const void *a, int b) { (void)a; (void)b; return 256; }",
        "static size_t hf_mb_cur_max(void) { return 1; }",
        "static int hf_gettid(void) { return (int)(uintptr_t)pthread_self(); }",
        "static int hf_sigrtmin(void) { return 35; }",
        "static int hf_sigrtmax(void) { return 64; }",
        "static int hf_sched_cpucount(size_t sz, const void *set) { (void)sz; (void)set; return 3; }",
        "static int g_h_errno = 0;",
        "static int *hf_get_h_errno(void) { return &g_h_errno; }",
        "static int *hf_errno(void) { return &errno; }",
        "static void hf_stack_chk_fail(void) { hf_crash_printf(\"[FATAL] __stack_chk_fail triggered!\\n\"); abort(); }",
        "static char *hf_environ_arr[] = {",
        "  \"HOME=/switch/Hyper-Front-nx/files\",",
        "  \"LANG=C.UTF-8\",",
        "  \"LC_ALL=C.UTF-8\",",
        "  \"PYTHONUTF8=1\",",
        "  NULL",
        "};",
        "static char **hf_environ_ptr = hf_environ_arr;",
        "static int hf_daylight = 0;",
        "static long hf_timezone = 0;",
        "static char *hf_tzname[2] = { \"UTC\", \"UTC\" };",
        "",
        "/* ---- OpenSL ES stubs (Phase 2 clean, audren backend in Phase 4) ---- */",
        "static uint32_t SL_IID_ANDROIDCONFIGURATION_VAL = 1;",
        "static uint32_t SL_IID_ANDROIDSIMPLEBUFFERQUEUE_VAL = 2;",
        "static uint32_t SL_IID_BUFFERQUEUE_VAL = 3;",
        "static uint32_t SL_IID_ENGINE_VAL = 4;",
        "static uint32_t SL_IID_PLAY_VAL = 5;",
        "static uint32_t SL_IID_RECORD_VAL = 6;",
        "static uint32_t SL_IID_VOLUME_VAL = 7;",
        "static void *SL_IID_ANDROIDCONFIGURATION = &SL_IID_ANDROIDCONFIGURATION_VAL;",
        "static void *SL_IID_ANDROIDSIMPLEBUFFERQUEUE = &SL_IID_ANDROIDSIMPLEBUFFERQUEUE_VAL;",
        "static void *SL_IID_BUFFERQUEUE = &SL_IID_BUFFERQUEUE_VAL;",
        "static void *SL_IID_ENGINE = &SL_IID_ENGINE_VAL;",
        "static void *SL_IID_PLAY = &SL_IID_PLAY_VAL;",
        "static void *SL_IID_RECORD = &SL_IID_RECORD_VAL;",
        "static void *SL_IID_VOLUME = &SL_IID_VOLUME_VAL;",
        "static uint32_t slCreateEngine(void **pEngine, uint32_t nOpt, const void *opts, uint32_t nIf, const void *ids, const void *req) {",
        "  (void)nOpt; (void)opts; (void)nIf; (void)ids; (void)req;",
        "  hf_log_printf(\"[opensles] slCreateEngine stub called (Phase 4 audren sink)\\n\");",
        "  if (pEngine) *pEngine = NULL;",
        "  return 0; /* SL_RESULT_SUCCESS */",
        "}",
        "",
        "/* ---- Logging & System Properties ---- */",
        "static int hf_android_log_print(int prio, const char *tag, const char *fmt, ...) {",
        "  (void)prio; char msg[512]; va_list ap; va_start(ap, fmt);",
        "  vsnprintf(msg, sizeof(msg), fmt ? fmt : \"\", ap); va_end(ap);",
        "  return hf_log_printf(\"[UE4/%s] %s\\n\", tag ? tag : \"?\", msg);",
        "}",
        "static int hf_sysprop_get(const char *key, char *val) {",
        "  if (!val) return 0;",
        "  val[0] = '\\0';",
        "  if (!key) return 0;",
        "  if (strcmp(key, \"ro.build.version.release\") == 0) strcpy(val, \"11\");",
        "  else if (strcmp(key, \"ro.build.version.sdk\") == 0) strcpy(val, \"30\");",
        "  else if (strcmp(key, \"ro.product.model\") == 0) strcpy(val, \"Nintendo Switch\");",
        "  else if (strcmp(key, \"ro.product.manufacturer\") == 0) strcpy(val, \"Nintendo\");",
        "  else if (strcmp(key, \"ro.hardware\") == 0) strcpy(val, \"tegra210\");",
        "  else if (strcmp(key, \"ro.product.cpu.abi\") == 0) strcpy(val, \"arm64-v8a\");",
        "  return (int)strlen(val);",
        "}",
        "static void hf_set_abort_msg(const char *msg) { hf_crash_printf(\"[libc++/ABORT] %s\\n\", msg ? msg : \"?\"); }",
        "static int hf_cxa_atexit(void (*f)(void *), void *arg, void *dso) { (void)f; (void)arg; (void)dso; return 0; }",
        "static void hf_cxa_finalize(void *dso) { (void)dso; }",
        "static int hf_cxa_thread_atexit_impl(void (*f)(void *), void *arg, void *dso) { (void)f; (void)arg; (void)dso; return 0; }",
        "",
        "/* ---- Fortify *_chk wrappers ---- */",
        "static void *hf_memcpy_chk(void *d, const void *s, size_t n, size_t ds) { (void)ds; return memcpy(d, s, n); }",
        "static void *hf_memmove_chk(void *d, const void *s, size_t n, size_t ds) { (void)ds; return memmove(d, s, n); }",
        "static void *hf_memset_chk(void *d, int c, size_t n, size_t ds) { (void)ds; return memset(d, c, n); }",
        "static size_t hf_strlen_chk(const char *s, size_t ss) { (void)ss; return strlen(s); }",
        "static char *hf_strcpy_chk(char *d, const char *s, size_t ds) { (void)ds; return strcpy(d, s); }",
        "static char *hf_strncpy_chk(char *d, const char *s, size_t n, size_t ds) { (void)ds; return strncpy(d, s, n); }",
        "static char *hf_strncpy_chk2(char *d, const char *s, size_t n, size_t ds, size_t ss) { (void)ds; (void)ss; return strncpy(d, s, n); }",
        "static char *hf_strcat_chk(char *d, const char *s, size_t ds) { (void)ds; return strcat(d, s); }",
        "static char *hf_strchr_chk(const char *s, int c, size_t ss) { (void)ss; return strchr(s, c); }",
        "static char *hf_strrchr_chk(const char *s, int c, size_t ss) { (void)ss; return strrchr(s, c); }",
        "static int hf_vsnprintf_chk(char *s, size_t n, int fl, size_t ss, const char *fmt, va_list ap) { (void)fl; (void)ss; return vsnprintf(s, n, fmt, ap); }",
        "static int hf_vsprintf_chk(char *s, int fl, size_t ss, const char *fmt, va_list ap) { (void)fl; return vsnprintf(s, ss, fmt, ap); }",
        "static ssize_t hf_read_chk(int fd, void *buf, size_t n, size_t bsz) { (void)bsz; return read(fd, buf, n); }",
        "static int hf_fd_isset_chk(int fd, const void *set, size_t sz) { (void)fd; (void)set; (void)sz; return 0; }",
        "static void hf_fd_set_chk(int fd, void *set, size_t sz) { (void)fd; (void)set; (void)sz; }",
        "",
        "/* ---- Dynamic linker (dlopen/dlsym/dladdr) ---- */",
        "static const char *hf_dlerror(void) { return NULL; }",
        "static int hf_dlclose(void *h) { (void)h; return 0; }",
        "static void *hf_dlopen(const char *name, int flags) {",
        "  (void)flags;",
        "  hf_log_printf(\"[dl] dlopen(%s)\\n\", name ? name : \"NULL\");",
        "  return (void *)(uintptr_t)1;",
        "}",
        "static void *hf_dlsym(void *h, const char *sym) {",
        "  (void)h;",
        "  if (!sym) return NULL;",
        "  void *r = hf_import_resolve(sym);",
        "  if (r) { hf_log_printf(\"[dl] dlsym(%s) -> %p [shim]\\n\", sym, r); return r; }",
        "  r = hf_so_resolve_external(sym);",
        "  hf_log_printf(\"[dl] dlsym(%s) -> %p [%s]\\n\", sym, r, r ? \"so\" : \"NULL\");",
        "  return r;",
        "}",
        "static int hf_dladdr(const void *addr, void *info) { (void)addr; (void)info; return 0; }",
        "",
        "/* ---- Memory / Misc helpers ---- */",
        "static void *hf_mremap(void *old, size_t old_sz, size_t new_sz, int flags, ...) { (void)old; (void)old_sz; (void)new_sz; (void)flags; return (void *)-1; }",
        "static unsigned long hf_getauxval(unsigned long t) { (void)t; return 0; }",
        "static int hf_ftruncate64(int fd, int64_t len) { return ftruncate(fd, (off_t)len); }",
        "static void hf_sincos(double x, double *s, double *c) { if (s) *s = sin(x); if (c) *c = cos(x); }",
        "static void hf_sincosf(float x, float *s, float *c) { if (s) *s = sinf(x); if (c) *c = cosf(x); }",
        "static void *hf_memrchr(const void *s, int c, size_t n) {",
        "  const unsigned char *p = (const unsigned char *)s + n;",
        "  while (n--) { if (*--p == (unsigned char)c) return (void *)p; }",
        "  return NULL;",
        "}",
        "static char *hf_basename(char *p) {",
        "  if (!p || !*p) return \".\";",
        "  char *s = strrchr(p, '/');",
        "  return s ? s + 1 : p;",
        "}",
        "static void hf_arc4random_buf(void *buf, size_t n) { randomGet(buf, n); }",
        "static int hf_gethostname(char *name, size_t len) { if (!name || !len) return -1; strncpy(name, \"switch\", len - 1); name[len - 1] = '\\0'; return 0; }",
        "static int hf_uname(void *buf) { if (buf) memset(buf, 0, 390); return 0; }",
        "static long double hf_strtold_l(const char *s, char **e, void *l) { (void)l; return strtold(s, e); }",
        "static long long hf_strtoll_l(const char *s, char **e, int b, void *l) { (void)l; return strtoll(s, e, b); }",
        "static unsigned long long hf_strtoull_l(const char *s, char **e, int b, void *l) { (void)l; return strtoull(s, e, b); }",
        "",
        "static const struct { const char *name; void *addr; } kHfImports[] = {",
    ]
    for s, expr in entries:
        lines.append(f'  {{ "{s}", {expr} }},')
    lines += [
        "  { NULL, NULL }",
        "};",
        "",
        "void *hf_import_resolve(const char *name) {",
        "  if (!name || !name[0]) return NULL;",
        "  if ((name[0] == 'g' && name[1] == 'l') || (name[0] == 'e' && name[1] == 'g' && name[2] == 'l')) {",
        "    void *gl = dk_ue4_resolve_gl(name);",
        "    if (gl) return gl;",
        "  }",
        "  if (name[0] == 'A') {",
        "    void *ndk = hf_ndk_resolve(name);",
        "    if (ndk) return ndk;",
        "  }",
        "  for (size_t i = 0; kHfImports[i].name; i++) {",
        "    if (kHfImports[i].name[0] == name[0] && strcmp(kHfImports[i].name, name) == 0)",
        "      return kHfImports[i].addr;",
        "  }",
        "  return NULL;",
        "}",
    ]
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"[gen] Generated {OUT} with {len(entries)} entries!")


if __name__ == "__main__":
    main()
