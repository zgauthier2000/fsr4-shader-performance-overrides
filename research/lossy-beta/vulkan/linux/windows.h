// SPDX-License-Identifier: GPL-2.0-or-later
// linux/windows.h: the few Windows calls the Cyboman Vulkan host uses, for the native Linux library. Types come from Microsoft's DirectX-Headers (MIT, wsl/winadapter.h).
// Paths: the host cuts and joins paths with '\\'; the file calls here turn them into '/'.
#pragma once
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dlfcn.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include <wsl/winadapter.h>
#undef __declspec
#define __declspec(x) CY_DECL_##x
#define CY_DECL_dllexport __attribute__((visibility("default")))
#define CY_DECL_dllimport
#ifndef WINAPI
#define WINAPI
#endif
#ifndef MAX_PATH
#define MAX_PATH 4096
#endif
#ifndef INVALID_FILE_ATTRIBUTES
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#endif
#ifndef INVALID_HANDLE_VALUE
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#endif
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1u
#define CREATE_ALWAYS 2u
#define FILE_ATTRIBUTE_NORMAL 0x80u
#define DLL_PROCESS_ATTACH 1
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
typedef void* HMODULE_CY;
#ifndef HMODULE
#define HMODULE HMODULE_CY
#endif
#ifndef HINSTANCE
#define HINSTANCE HMODULE_CY
#endif
static inline std::string cyPath(const char* p) { std::string s = p ? p : ""; for (char& c : s) if (c == '\\') c = '/'; return s; }
static inline unsigned long GetTickCount() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned long)(t.tv_sec * 1000ull + t.tv_nsec / 1000000); }
static inline DWORD GetFileAttributesA(const char* p) { struct stat s; return stat(cyPath(p).c_str(), &s) ? INVALID_FILE_ATTRIBUTES : FILE_ATTRIBUTE_NORMAL; }
// the library's own path (null module = the program), with '\\' between the folders as the host expects
static inline DWORD GetModuleFileNameA(HMODULE m, char* o, DWORD n) {
    static const char here = 0; char b[MAX_PATH] = ""; Dl_info i;
    if (!m) { ssize_t k = readlink("/proc/self/exe", b, sizeof b - 1); b[k > 0 ? k : 0] = 0; } else if (dladdr(&here, &i) && i.dli_fname) { if (!realpath(i.dli_fname, b)) snprintf(b, sizeof b, "%s", i.dli_fname); }
    if (strlen(b) >= n) { if (n) *o = 0; return 0; } for (char* c = b; *c; c++) if (*c == '/') *c = '\\'; strcpy(o, b); return (DWORD)strlen(o); }
static inline HMODULE GetModuleHandleA(const char*) { return nullptr; }
static inline HMODULE LoadLibraryA(const char*) { return nullptr; }
static inline void* GetProcAddress(HMODULE, const char*) { return nullptr; }
static inline DWORD GetLastError() { return 0; }
static inline HANDLE CreateFileA(const char* p, DWORD, DWORD, void*, DWORD, DWORD, void*) { FILE* f = fopen(cyPath(p).c_str(), "w"); return f ? (HANDLE)f : INVALID_HANDLE_VALUE; }
static inline int WriteFile(HANDLE h, const void* b, DWORD n, DWORD* w, void*) { *w = (DWORD)fwrite(b, 1, n, (FILE*)h); fflush((FILE*)h); return 1; }
static inline FILE* cyOpen(const char* p, const char* m) { return fopen(cyPath(p).c_str(), m); }
// ini files: "[section]", "key=value", ';' or '#' comments; keys and sections in any case
static inline bool cyTrim(std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); s = a == std::string::npos ? "" : s.substr(a, b - a + 1); return !s.empty(); }
static inline DWORD GetPrivateProfileStringA(const char* sec, const char* key, const char* def, char* o, DWORD n, const char* file) {
    std::string v = def ? def : ""; if (FILE* f = cyOpen(file, "r")) { char l[2048]; bool in = false, got = false; const std::string head = "[" + std::string(sec) + "]";
        while (!got && fgets(l, sizeof l, f)) { std::string s = l; if (!cyTrim(s) || s[0] == ';' || s[0] == '#') continue; if (s[0] == '[') { in = !strcasecmp(s.c_str(), head.c_str()); continue; } size_t e = s.find('=');
            if (!in || e == std::string::npos) continue; std::string k = s.substr(0, e), x = s.substr(e + 1); cyTrim(k); cyTrim(x); if (!strcasecmp(k.c_str(), key)) { v = x; got = true; } } fclose(f); }
    if (!n) return 0; snprintf(o, n, "%s", v.c_str()); return (DWORD)strlen(o); }
// input.cpp: keys and writing the settings file
bool cyWriteIni(const char* sec, const char* key, const char* val, const char* file); bool cyKeyDown(int vk, bool menuKey); void cyPadCombo(bool on);
static inline int WritePrivateProfileStringA(const char* s, const char* k, const char* v, const char* f) { return cyWriteIni(s, k, v, cyPath(f).c_str()); }
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_HOME 0x24
#define VK_END 0x23
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_UP 0x26
#define VK_DOWN 0x28
#define VK_LEFT 0x25
#define VK_RIGHT 0x27
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_F1 0x70
#define VK_PAUSE 0x13
#define VK_SCROLL 0x91
