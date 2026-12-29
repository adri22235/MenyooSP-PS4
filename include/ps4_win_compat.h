#pragma once

#define SI_CONVERT_GENERIC 1

#ifdef __cplusplus
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <math.h>
#include <time.h>
#include <type_traits>

#ifndef __int8
#define __int8 char
#endif
#ifndef __int16
#define __int16 short
#endif
#ifndef __int32
#define __int32 int
#endif
#ifndef __int64
#define __int64 long long
#endif

#ifndef __fastcall
#define __fastcall
#endif
#ifndef __stdcall
#define __stdcall
#endif
#ifndef __cdecl
#define __cdecl
#endif
#ifndef __thiscall
#define __thiscall
#endif
#ifndef __forceinline
#define __forceinline inline
#endif
#ifndef WINAPI
#define WINAPI
#endif
#ifndef CALLBACK
#define CALLBACK
#endif
#ifndef __declspec
#define __declspec(x)
#endif

typedef int32_t BOOL;
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

typedef uint8_t BYTE, UCHAR, BOOLEAN, UINT8, *PBYTE, *LPBYTE;
typedef uint16_t WORD, USHORT, UINT16, *PWORD, *LPWORD;
typedef int32_t INT, INT32, LONG, *PINT, *PLONG;
typedef uint32_t UINT, UINT32, DWORD, ULONG, *PUINT, *PDWORD, *LPDWORD;
typedef int64_t LONG_PTR, *PLONG_PTR;
typedef long long INT64;
typedef uint64_t ULONG_PTR, DWORD_PTR, SIZE_T;
typedef unsigned long long UINT64, DWORD64, ULONG64, *PUINT64, *PDWORD64;
typedef float FLOAT;
typedef wchar_t WCHAR, *LPWSTR, *PWSTR;
typedef const wchar_t *LPCWSTR, *PCWSTR;
typedef char CHAR, *LPSTR, *PSTR, *PCHAR;
typedef const char *LPCSTR, *PCSTR;
typedef void *HANDLE, *HMODULE, *HINSTANCE, *HWND, *PVOID, *LPVOID;
typedef const void *LPCVOID;

typedef struct _MODULEINFO {
    LPVOID lpBaseOfDll;
    DWORD SizeOfImage;
    LPVOID EntryPoint;
} MODULEINFO, *LPMODULEINFO;

#ifndef MAX_PATH
#define MAX_PATH 260
#endif
#ifndef MAXDWORD
#define MAXDWORD 0xFFFFFFFFU
#endif

#ifndef DLL_PROCESS_ATTACH
#define DLL_PROCESS_ATTACH 1
#endif
#ifndef DLL_PROCESS_DETACH
#define DLL_PROCESS_DETACH 0
#endif

#ifndef PAGE_EXECUTE_READWRITE
#define PAGE_EXECUTE_READWRITE 0x40
#endif
#ifndef ERROR_ALREADY_EXISTS
#define ERROR_ALREADY_EXISTS 183
#endif
#ifndef FILE_ATTRIBUTE_READONLY
#define FILE_ATTRIBUTE_READONLY 1
#endif
#ifndef CF_TEXT
#define CF_TEXT 1
#endif
#ifndef ZeroMemory
#define ZeroMemory(dst, sz) memset((dst), 0, (sz))
#endif
#ifndef RtlZeroMemory
#define RtlZeroMemory(dst, sz) memset((dst), 0, (sz))
#endif

#ifdef __cplusplus
extern "C" {
#endif

DWORD ps4_get_tick_count(void);
uint64_t ps4_get_tick_count64(void);
void ps4_sleep_ms(DWORD ms);
DWORD ps4_get_last_error(void);
int ps4_path_is_directory(const char* path);
BOOL ps4_create_directory(const char* path);
HMODULE ps4_get_module_handle(const char* name);
DWORD ps4_get_module_filename_a(HMODULE mod, LPSTR buf, DWORD sz);
DWORD ps4_get_module_filename_w(HMODULE mod, LPWSTR buf, DWORD sz);
BOOL ps4_get_module_info(HANDLE proc, HMODULE mod, LPMODULEINFO info, DWORD cb);
int16_t ps4_get_async_key_state(int vKey);

#ifdef __cplusplus
}
#endif

inline DWORD GetTickCount(void) { return ps4_get_tick_count(); }
inline uint64_t GetTickCount64(void) { return ps4_get_tick_count64(); }
inline void Sleep(DWORD ms) { ps4_sleep_ms(ms); }
inline DWORD GetLastError(void) { return ps4_get_last_error(); }
inline HANDLE GetCurrentProcess(void) { return (HANDLE)(uintptr_t)0xFFFFFFFFFFFFFFFFULL; }
inline BOOL DisableThreadLibraryCalls(HMODULE) { return TRUE; }
inline HMODULE GetModuleHandleA(LPCSTR name) { return ps4_get_module_handle(name); }
inline HMODULE GetModuleHandleW(LPCWSTR) { return ps4_get_module_handle(nullptr); }
inline DWORD GetModuleFileNameA(HMODULE mod, LPSTR buf, DWORD sz) { return ps4_get_module_filename_a(mod, buf, sz); }
inline DWORD GetModuleFileNameW(HMODULE mod, LPWSTR buf, DWORD sz) { return ps4_get_module_filename_w(mod, buf, sz); }
inline BOOL GetModuleInformation(HANDLE proc, HMODULE mod, LPMODULEINFO info, DWORD cb) { return ps4_get_module_info(proc, mod, info, cb); }
inline BOOL VirtualProtect(LPVOID, SIZE_T, DWORD, PDWORD oldProt) { if (oldProt) *oldProt = PAGE_EXECUTE_READWRITE; return TRUE; }
inline BOOL IsBadReadPtr(const void* p, uintptr_t) { return p == nullptr ? TRUE : FALSE; }
inline BOOL PathIsDirectoryA(LPCSTR path) { return ps4_path_is_directory(path) ? TRUE : FALSE; }
inline BOOL CreateDirectoryA(LPCSTR path, LPVOID) { return ps4_create_directory(path); }
inline DWORD GetFileAttributes(LPCWSTR) { return 0; }
inline DWORD GetFileAttributesA(LPCSTR) { return 0; }
inline BOOL SetFileAttributesW(LPCWSTR, DWORD) { return TRUE; }
inline BOOL OpenClipboard(HWND) { return FALSE; }
inline BOOL CloseClipboard(void) { return TRUE; }
inline HANDLE GetClipboardData(UINT) { return nullptr; }
inline LPVOID GlobalLock(HANDLE) { return nullptr; }
inline BOOL GlobalUnlock(HANDLE) { return TRUE; }
inline DWORD mciSendStringA(LPCSTR, LPSTR, UINT, HWND) { return 0; }
inline int16_t GetAsyncKeyState(int vKey) { return ps4_get_async_key_state(vKey); }
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a ? a : "", b ? b : ""); }
inline int _strnicmp(const char* a, const char* b, size_t n) { return strncasecmp(a ? a : "", b ? b : "", n); }
inline int localtime_s(struct tm* _tm, const time_t* _time) {
    if (!_tm || !_time) return EINVAL;
    struct tm* res = localtime(_time);
    if (!res) return EINVAL;
    *_tm = *res;
    return 0;
}

#ifndef VK_NUMPAD0
#define VK_NUMPAD0 0x60
#define VK_NUMPAD1 0x61
#define VK_NUMPAD2 0x62
#define VK_NUMPAD3 0x63
#define VK_NUMPAD4 0x64
#define VK_NUMPAD5 0x65
#define VK_NUMPAD6 0x66
#define VK_NUMPAD7 0x67
#define VK_NUMPAD8 0x68
#define VK_NUMPAD9 0x69
#define VK_MULTIPLY 0x6A
#define VK_ADD 0x6B
#define VK_SEPARATOR 0x6C
#define VK_SUBTRACT 0x6D
#define VK_DECIMAL 0x6E
#define VK_DIVIDE 0x6F
#define VK_OEM_1 0xBA
#define VK_OEM_PLUS 0xBB
#define VK_OEM_COMMA 0xBC
#define VK_OEM_MINUS 0xBD
#define VK_OEM_PERIOD 0xBE
#define VK_OEM_2 0xBF
#define VK_OEM_3 0xC0
#define VK_OEM_4 0xDB
#define VK_OEM_5 0xDC
#define VK_OEM_6 0xDD
#define VK_OEM_7 0xDE
#define VK_OEM_8 0xDF
#endif

template <typename T, typename U>
inline constexpr typename std::common_type<T, U>::type min(const T& a, const U& b) {
    using R = typename std::common_type<T, U>::type;
    return (static_cast<R>(a) < static_cast<R>(b)) ? static_cast<R>(a) : static_cast<R>(b);
}

template <typename T, typename U>
inline constexpr typename std::common_type<T, U>::type max(const T& a, const U& b) {
    using R = typename std::common_type<T, U>::type;
    return (static_cast<R>(a) > static_cast<R>(b)) ? static_cast<R>(a) : static_cast<R>(b);
}

inline int strcpy_s(char* dst, size_t dstsz, const char* src) {
    if (!dst || !dstsz) return EINVAL;
    if (!src) { dst[0] = '\0'; return EINVAL; }
    size_t len = strnlen(src, dstsz);
    if (len >= dstsz) {
        memcpy(dst, src, dstsz - 1);
        dst[dstsz - 1] = '\0';
        return ERANGE;
    }
    memcpy(dst, src, len + 1);
    return 0;
}

template <size_t N>
inline int strcpy_s(char (&dst)[N], const char* src) {
    return strcpy_s(dst, N, src);
}

inline int strcat_s(char* dst, size_t dstsz, const char* src) {
    if (!dst || !dstsz) return EINVAL;
    if (!src) return EINVAL;
    size_t dlen = strnlen(dst, dstsz);
    if (dlen >= dstsz) return ERANGE;
    return strcpy_s(dst + dlen, dstsz - dlen, src);
}

template <size_t N>
inline int strcat_s(char (&dst)[N], const char* src) {
    return strcat_s(dst, N, src);
}

inline int memcpy_s(void* dst, size_t dstsz, const void* src, size_t count) {
    if (!count) return 0;
    if (!dst || !src || count > dstsz) return EINVAL;
    memcpy(dst, src, count);
    return 0;
}

inline int sprintf_s(char* dst, size_t dstsz, const char* fmt, ...) {
    if (!dst || !dstsz || !fmt) return -1;
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(dst, dstsz, fmt, ap);
    va_end(ap);
    dst[dstsz - 1] = '\0';
    return r;
}

template <size_t N>
inline int sprintf_s(char (&dst)[N], const char* fmt, ...) {
    if (!fmt) return -1;
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(dst, N, fmt, ap);
    va_end(ap);
    dst[N - 1] = '\0';
    return r;
}

#endif // __cplusplus
