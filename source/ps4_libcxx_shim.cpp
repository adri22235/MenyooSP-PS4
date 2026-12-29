#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <ctype.h>
#include <wctype.h>
#include <time.h>
#include <locale.h>
#include <errno.h>
#include <sys/stat.h>
#include <dirent.h>
#ifdef d_fileno
#undef d_fileno
#endif
#include <orbis/libkernel.h>

#include "ps4_bridge.h"
#include "ps4_win_compat.h"

extern "C" {

// Linker script boundaries from link_prx.x
typedef void (*InitFn)(void);
extern InitFn __init_array_start[] __attribute__((weak));
extern InitFn __init_array_end[] __attribute__((weak));
extern InitFn __fini_array_start[] __attribute__((weak));
extern InitFn __fini_array_end[] __attribute__((weak));

// Sony libkernel & libSceLibcInternal symbols + crtprx __dso_handle
extern int* __error(void);
extern void __cxa_finalize(void* dso_handle);
extern void* __dso_handle;

__attribute__((naked)) static void ps4_call_with_stack(void* new_stack_top, void (*fn)(void)) {
    __asm__ volatile(
        "pushq %rbp\n\t"
        "movq %rsp, %rbp\n\t"
        "movq %rdi, %rsp\n\t"
        "callq *%rsi\n\t"
        "movq %rbp, %rsp\n\t"
        "popq %rbp\n\t"
        "retq\n\t"
    );
}

static void ps4_run_init_array_inner(void) {
    if (__init_array_start && __init_array_end) {
        int idx = 0;
        for (InitFn* fn = __init_array_start; fn < __init_array_end; ++fn, ++idx) {
            uintptr_t val = (uintptr_t)(*fn);
            if (val != 0 && val != (uintptr_t)-1) {
                char msg[64];
                snprintf(msg, sizeof(msg), "  ctor %d -> %p", idx, (void*)val);
                ps4_boot_log(msg);
                (*fn)();
            }
        }
    }
    ps4_boot_log("3b. all init_array ctors done");
}

void ps4_run_init_array(void) {
    static bool s_ran = false;
    if (s_ran) return;
    s_ran = true;

    constexpr size_t kStackSize = 1024 * 1024;
    void* mem = nullptr;
    if (sceKernelMmap(nullptr, kStackSize, 0x03 /*RW*/, 0x1002 /*MAP_ANON|MAP_PRIVATE*/, -1, 0, &mem) == 0 && mem) {
        uintptr_t top = (reinterpret_cast<uintptr_t>(mem) + kStackSize) & ~0xFULL;
        ps4_call_with_stack(reinterpret_cast<void*>(top), &ps4_run_init_array_inner);
        sceKernelMunmap(mem, kStackSize);
    } else {
        ps4_run_init_array_inner();
    }
}

void ps4_run_fini_array(void) {
    __cxa_finalize(&__dso_handle);
    if (__fini_array_start && __fini_array_end) {
        for (InitFn* fn = __fini_array_end; fn > __fini_array_start; ) {
            --fn;
            uintptr_t val = (uintptr_t)(*fn);
            if (val != 0 && val != (uintptr_t)-1) {
                (*fn)();
            }
        }
    }
}

int* __errno_location(void) {
    return __error();
}

size_t __ctype_get_mb_cur_max(void) {
    return 1;
}

void __assert_fail(const char* expr, const char* file, unsigned int line, const char* func) {
    (void)expr;
    (void)file;
    (void)line;
    (void)func;
    abort();
}

int __cxa_thread_atexit_impl(void (*dtor)(void*), void* obj, void* dso) {
    (void)dtor;
    (void)obj;
    (void)dso;
    return 0;
}

// POSIX message catalog stubs for libc++
typedef void* nl_catd;
nl_catd catopen(const char*, int) { return (nl_catd)-1; }
char* catgets(nl_catd, int, int, const char* s) { return (char*)s; }
int catclose(nl_catd) { return 0; }

// Minimal C locale object & *_l wrappers forwarding to libSceLibcInternal
static int g_dummy_locale = 0;

locale_t newlocale(int mask, const char* name, locale_t base) {
    (void)mask; (void)name; (void)base;
    return (locale_t)&g_dummy_locale;
}
locale_t uselocale(locale_t loc) {
    (void)loc;
    return (locale_t)&g_dummy_locale;
}
void freelocale(locale_t loc) {
    (void)loc;
}

int isdigit_l(int c, locale_t) { return (isdigit)(c); }
int islower_l(int c, locale_t) { return (islower)(c); }
int isupper_l(int c, locale_t) { return (isupper)(c); }
int isxdigit_l(int c, locale_t) { return (isxdigit)(c); }
int tolower_l(int c, locale_t) { return (tolower)(c); }
int toupper_l(int c, locale_t) { return (toupper)(c); }

int iswalpha_l(wint_t c, locale_t) { return (iswalpha)(c); }
int iswblank_l(wint_t c, locale_t) { return (iswblank)(c); }
int iswcntrl_l(wint_t c, locale_t) { return (iswcntrl)(c); }
int iswdigit_l(wint_t c, locale_t) { return (iswdigit)(c); }
int iswlower_l(wint_t c, locale_t) { return (iswlower)(c); }
int iswprint_l(wint_t c, locale_t) { return (iswprint)(c); }
int iswpunct_l(wint_t c, locale_t) { return (iswpunct)(c); }
int iswspace_l(wint_t c, locale_t) { return (iswspace)(c); }
int iswupper_l(wint_t c, locale_t) { return (iswupper)(c); }
int iswxdigit_l(wint_t c, locale_t) { return (iswxdigit)(c); }
wint_t towlower_l(wint_t c, locale_t) { return (towlower)(c); }
wint_t towupper_l(wint_t c, locale_t) { return (towupper)(c); }

int strcoll_l(const char* s1, const char* s2, locale_t) { return strcoll(s1, s2); }
size_t strxfrm_l(char* dst, const char* src, size_t n, locale_t) { return strxfrm(dst, src, n); }
int wcscoll_l(const wchar_t* s1, const wchar_t* s2, locale_t) { return wcscoll(s1, s2); }
size_t wcsxfrm_l(wchar_t* dst, const wchar_t* src, size_t n, locale_t) { return wcsxfrm(dst, src, n); }
size_t strftime_l(char* s, size_t max, const char* fmt, const struct tm* tm, locale_t) {
    return strftime(s, max, fmt, tm);
}

size_t mbsnrtowcs(wchar_t* dst, const char** src, size_t nms, size_t len, mbstate_t* ps) {
    (void)ps;
    if (!src || !*src) return 0;
    const unsigned char* s = (const unsigned char*)(*src);
    size_t written = 0;
    size_t read = 0;
    while (read < nms && s[read] != '\0') {
        if (dst && written >= len) break;
        unsigned char c = s[read];
        wchar_t wc = (wchar_t)c;
        size_t adv = 1;
        if ((c & 0xE0) == 0xC0 && read + 1 < nms && (s[read + 1] & 0xC0) == 0x80) {
            wc = ((wchar_t)(c & 0x1F) << 6) | (s[read + 1] & 0x3F);
            adv = 2;
        } else if ((c & 0xF0) == 0xE0 && read + 2 < nms && (s[read + 1] & 0xC0) == 0x80 && (s[read + 2] & 0xC0) == 0x80) {
            wc = ((wchar_t)(c & 0x0F) << 12) | ((wchar_t)(s[read + 1] & 0x3F) << 6) | (s[read + 2] & 0x3F);
            adv = 3;
        } else if ((c & 0xF8) == 0xF0 && read + 3 < nms && (s[read + 1] & 0xC0) == 0x80 && (s[read + 2] & 0xC0) == 0x80 && (s[read + 3] & 0xC0) == 0x80) {
            wc = ((wchar_t)(c & 0x07) << 18) | ((wchar_t)(s[read + 1] & 0x3F) << 12) | ((wchar_t)(s[read + 2] & 0x3F) << 6) | (s[read + 3] & 0x3F);
            adv = 4;
        }
        if (dst) dst[written] = wc;
        written++;
        read += adv;
    }
    if (read < nms && s[read] == '\0') {
        if (dst && written < len) {
            dst[written] = L'\0';
            *src = nullptr;
        } else if (!dst) {
            *src = nullptr;
        } else {
            *src = (const char*)(s + read);
        }
    } else if (dst) {
        *src = (const char*)(s + read);
    }
    return written;
}

size_t wcsnrtombs(char* dst, const wchar_t** src, size_t nwc, size_t len, mbstate_t* ps) {
    (void)ps;
    if (!src || !*src) return 0;
    const wchar_t* s = *src;
    size_t written = 0;
    size_t read = 0;
    while (read < nwc && s[read] != L'\0') {
        uint32_t wc = (uint32_t)s[read];
        char tmp[4];
        size_t bytes = 0;
        if (wc < 0x80) {
            tmp[0] = (char)wc;
            bytes = 1;
        } else if (wc < 0x800) {
            tmp[0] = (char)(0xC0 | (wc >> 6));
            tmp[1] = (char)(0x80 | (wc & 0x3F));
            bytes = 2;
        } else if (wc < 0x10000) {
            tmp[0] = (char)(0xE0 | (wc >> 12));
            tmp[1] = (char)(0x80 | ((wc >> 6) & 0x3F));
            tmp[2] = (char)(0x80 | (wc & 0x3F));
            bytes = 3;
        } else {
            tmp[0] = (char)(0xF0 | (wc >> 18));
            tmp[1] = (char)(0x80 | ((wc >> 12) & 0x3F));
            tmp[2] = (char)(0x80 | ((wc >> 6) & 0x3F));
            tmp[3] = (char)(0x80 | (wc & 0x3F));
            bytes = 4;
        }
        if (dst && written + bytes > len) break;
        if (dst) memcpy(dst + written, tmp, bytes);
        written += bytes;
        read++;
    }
    if (read < nwc && s[read] == L'\0') {
        if (dst && written < len) {
            dst[written] = '\0';
            *src = nullptr;
        } else if (!dst) {
            *src = nullptr;
        } else {
            *src = s + read;
        }
    } else if (dst) {
        *src = s + read;
    }
    return written;
}

// Local implementations to keep risky GNU/BSD symbols out of .dynsym on Orbis
int bcmp(const void* s1, const void* s2, size_t n) {
    return memcmp(s1, s2, n);
}
int fseeko(FILE* stream, off_t offset, int whence) {
    return fseek(stream, static_cast<long>(offset), whence);
}
off_t ftello(FILE* stream) {
    return static_cast<off_t>(ftell(stream));
}

// POSIX stubs unused at runtime except as libc++ filesystem references
int fchmodat(int, const char*, mode_t, int) { *__error() = ENOSYS; return -1; }
int link(const char*, const char*) { *__error() = ENOSYS; return -1; }
long pathconf(const char*, int) { *__error() = ENOSYS; return -1; }
ssize_t readlink(const char*, char*, size_t) { *__error() = ENOSYS; return -1; }
int symlink(const char*, const char*) { *__error() = ENOSYS; return -1; }
long syscall(long, ...) { *__error() = ENOSYS; return -1; }
int utimensat(int, const char*, const struct timespec[2], int) { *__error() = ENOSYS; return -1; }

// Win32 compat functions implemented cleanly atop libkernel
static DWORD g_last_win_err = 0;

DWORD ps4_get_tick_count(void) {
    return (DWORD)(sceKernelGetProcessTime() / 1000ULL);
}

uint64_t ps4_get_tick_count64(void) {
    return sceKernelGetProcessTime() / 1000ULL;
}

void ps4_sleep_ms(DWORD ms) {
    sceKernelUsleep((uint32_t)ms * 1000U);
}

DWORD ps4_get_last_error(void) {
    return g_last_win_err;
}

static void norm_slashes(const char* in, char* out, size_t cap) {
    if (!in || !cap) { if (cap) out[0] = '\0'; return; }
    size_t i = 0;
    for (; in[i] && i + 1 < cap; ++i) {
        out[i] = (in[i] == '\\') ? '/' : in[i];
    }
    out[i] = '\0';
}

int ps4_path_is_directory(const char* path) {
    if (!path || !*path) return 0;
    char norm[512];
    norm_slashes(path, norm, sizeof(norm));
    OrbisKernelStat st;
    if (sceKernelStat(norm, &st) != 0) return 0;
    return S_ISDIR(st.st_mode) ? 1 : 0;
}

struct __dirstream {
    int32_t fd;
    int32_t pos;
    int32_t len;
    bool eof;
    char buf[4096];
    struct dirent ent;
};

DIR* opendir(const char* name) {
    if (!name || !*name) {
        *__error() = ENOENT;
        return nullptr;
    }
    char norm[512];
    norm_slashes(name, norm, sizeof(norm));
    OrbisKernelStat st{};
    if (sceKernelStat(norm, &st) != 0) {
        *__error() = ENOENT;
        return nullptr;
    }
    if (!S_ISDIR(st.st_mode)) {
        *__error() = ENOTDIR;
        return nullptr;
    }
    int32_t fd = sceKernelOpen(norm, 0 /*O_RDONLY*/, 0);
    if (fd < 0) {
        *__error() = EACCES;
        return nullptr;
    }
    DIR* dirp = static_cast<DIR*>(calloc(1, sizeof(DIR)));
    if (!dirp) {
        sceKernelClose(fd);
        *__error() = ENOMEM;
        return nullptr;
    }
    dirp->fd = fd;
    return dirp;
}

struct dirent* readdir(DIR* dirp) {
    if (!dirp || dirp->fd < 0) return nullptr;
    for (;;) {
        if (dirp->pos >= dirp->len) {
            if (dirp->eof) return nullptr;
            int32_t n = sceKernelGetdents(dirp->fd, dirp->buf, static_cast<int>(sizeof(dirp->buf)));
            if (n <= 0) {
                dirp->eof = true;
                return nullptr;
            }
            dirp->pos = 0;
            dirp->len = n;
        }
        if (dirp->pos + 8 > dirp->len) {
            dirp->eof = true;
            return nullptr;
        }
        const struct dirent* raw = reinterpret_cast<const struct dirent*>(dirp->buf + dirp->pos);
        uint16_t reclen = raw->d_reclen;
        if (reclen < 8 || dirp->pos + reclen > dirp->len) {
            dirp->eof = true;
            return nullptr;
        }
        dirp->pos += reclen;
        if (raw->d_fileno == 0) continue;

        memset(&dirp->ent, 0, sizeof(dirp->ent));
        dirp->ent.d_fileno = raw->d_fileno;
        dirp->ent.d_reclen = reclen;
        dirp->ent.d_type = raw->d_type;
        uint16_t maxBytes = static_cast<uint16_t>(reclen - 8);
        uint8_t nlen = raw->d_namlen;
        if (nlen > 255) nlen = 255;
        if (nlen > maxBytes) nlen = static_cast<uint8_t>(maxBytes);
        if (nlen > 0) memcpy(dirp->ent.d_name, raw->d_name, nlen);
        dirp->ent.d_name[nlen] = '\0';
        dirp->ent.d_namlen = nlen;
        return &dirp->ent;
    }
}

int closedir(DIR* dirp) {
    if (!dirp) return -1;
    if (dirp->fd >= 0) {
        sceKernelClose(dirp->fd);
        dirp->fd = -1;
    }
    free(dirp);
    return 0;
}

BOOL ps4_create_directory(const char* path) {
    if (!path || !*path) return FALSE;
    char norm[512];
    norm_slashes(path, norm, sizeof(norm));
    // Ensure parent components exist gracefully
    size_t len = strlen(norm);
    for (size_t i = 1; i < len; ++i) {
        if (norm[i] == '/') {
            norm[i] = '\0';
            sceKernelMkdir(norm, 0777);
            norm[i] = '/';
        }
    }
    int rc = sceKernelMkdir(norm, 0777);
    if (rc == 0) {
        g_last_win_err = 0;
        return TRUE;
    }
    if (*__error() == EEXIST || ps4_path_is_directory(norm)) {
        g_last_win_err = ERROR_ALREADY_EXISTS;
        return FALSE;
    }
    g_last_win_err = (DWORD)(*__error());
    return FALSE;
}

HMODULE ps4_get_module_handle(const char*) {
    return (HMODULE)(uintptr_t)g_ps4_game_base;
}

DWORD ps4_get_module_filename_a(HMODULE, LPSTR buf, DWORD sz) {
    const char* path = "/data/menyoosp_ps4.prx";
    if (!buf || !sz) return 0;
    size_t n = strlen(path);
    if (n >= sz) n = sz - 1;
    memcpy(buf, path, n);
    buf[n] = '\0';
    return (DWORD)n;
}

DWORD ps4_get_module_filename_w(HMODULE, LPWSTR buf, DWORD sz) {
    const wchar_t* path = L"/data/menyoosp_ps4.prx";
    if (!buf || !sz) return 0;
    size_t n = wcslen(path);
    if (n >= sz) n = sz - 1;
    for (size_t i = 0; i < n; ++i) buf[i] = path[i];
    buf[n] = L'\0';
    return (DWORD)n;
}

BOOL ps4_get_module_info(HANDLE, HMODULE, LPMODULEINFO info, DWORD cb) {
    if (!info || cb < sizeof(MODULEINFO)) return FALSE;
    info->lpBaseOfDll = (LPVOID)(uintptr_t)g_ps4_game_base;
    info->SizeOfImage = (DWORD)g_ps4_game_size;
    info->EntryPoint = (LPVOID)(uintptr_t)g_ps4_game_base;
    return TRUE;
}

} // extern "C"
