// SPDX-License-Identifier: GPL-2.0-or-later
// host_crt.cpp: C runtime functions some hosts do not offer to a loaded DLL (getenv, memchr, wcstod and others). Ours take their place at link time; the __imp_ names catch calls from the static C++ library.
#include <windows.h>
#include <cstdint>
#include <cstdlib>
extern "C" {
char* cy_getenv(const char* n) { static thread_local char v[8][512]; static thread_local int k; char* o = v[k++ & 7]; DWORD r = GetEnvironmentVariableA(n, o, 512); return r && r < 512 ? o : nullptr; }
void* cy_memchr(const void* p, int c, size_t n) { const unsigned char* q = (const unsigned char*)p; for (; n--; q++) if (*q == (unsigned char)c) return (void*)q; return nullptr; }
void cy_assert(const char*, const char*, unsigned) { __debugbreak(); }
int cy_strerror_s(char* b, size_t n, int) { if (b && n) lstrcpynA(b, "error", (int)n); return 0; }
int* cy_sys_nerr() { static int n = 0; return &n; }
size_t cy_mbrtowc(wchar_t* w, const char* s, size_t n, void*) { if (!s || !n) return 0; if (w) *w = (unsigned char)*s; return *s ? 1 : 0; }
size_t cy_wcrtomb(char* s, wchar_t w, void*) { if (!s) return 1; *s = w < 128 ? (char)w : '?'; return 1; }
double cy_wcstod(const wchar_t* s, wchar_t** e) { char b[64]; int i = 0; while (i < 63 && s[i] && s[i] < 128) { b[i] = (char)s[i]; i++; } b[i] = 0; char* q; double d = strtod(b, &q); if (e) *e = (wchar_t*)s + (q - b); return d; }
DWORD WINAPI cy_apc(WORD) { SYSTEM_INFO s; GetSystemInfo(&s); return s.dwNumberOfProcessors; }
}
#define ALIAS(name, to) __asm__(".globl " name "\n.set " name ", " to "\n.section .rdata,\"dr\"\n.p2align 3\n.globl __imp_" name "\n__imp_" name ": .quad " to "\n.text\n");
ALIAS("getenv", "cy_getenv") ALIAS("memchr", "cy_memchr") ALIAS("_assert", "cy_assert") ALIAS("strerror_s", "cy_strerror_s") ALIAS("__sys_nerr", "cy_sys_nerr") ALIAS("mbrtowc", "cy_mbrtowc") ALIAS("wcrtomb", "cy_wcrtomb") ALIAS("wcstod", "cy_wcstod") ALIAS("GetActiveProcessorCount", "cy_apc")
