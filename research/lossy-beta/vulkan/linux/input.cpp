// SPDX-License-Identifier: GPL-2.0-or-later
// input.cpp: keys for the built-in menu in the native Linux library, and writing the settings file.
// Keyboard: the program's own SDL (2 or 3), whose key table any code in the process may read; without SDL, X11. Controllers: the state of every game pad the user may read
// (/dev/input), polled 60 times a second; both sticks held for a third of a second = the menu key, D-pad = arrows, bottom face button = Enter. Nothing is taken away from the game.
#include <atomic>
#include <cerrno>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <linux/input.h>
#include <map>
#include <mutex>
#include <string>
#include <strings.h>
#include <sys/ioctl.h>
#include <thread>
#include <unistd.h>
#include <vector>
bool cyWriteIni(const char* sec, const char* key, const char* val, const char* file);
bool cyKeyDown(int vk, bool menuKey); void cyPadCombo(bool on);

namespace {
// Windows key code -> {SDL scancode, evdev key code}
bool code(int vk, int& sdl, int& ev) {
    static const int let[26] = {KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T, KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z};
    if (vk >= 'A' && vk <= 'Z') { sdl = 4 + vk - 'A'; ev = let[vk - 'A']; return true; } if (vk >= '1' && vk <= '9') { sdl = 30 + vk - '1'; ev = KEY_1 + vk - '1'; return true; } if (vk == '0') { sdl = 39; ev = KEY_0; return true; }
    if (vk >= 0x70 && vk <= 0x7B) { sdl = 58 + vk - 0x70; ev = vk <= 0x79 ? KEY_F1 + vk - 0x70 : vk == 0x7A ? KEY_F11 : KEY_F12; return true; } if (vk >= 0x7C && vk <= 0x87) { sdl = 104 + vk - 0x7C; ev = KEY_F13 + vk - 0x7C; return true; }
    static const int t[][3] = {{0x0D, 40, KEY_ENTER}, {0x1B, 41, KEY_ESC}, {0x2D, 73, KEY_INSERT}, {0x24, 74, KEY_HOME}, {0x21, 75, KEY_PAGEUP}, {0x2E, 76, KEY_DELETE}, {0x23, 77, KEY_END}, {0x22, 78, KEY_PAGEDOWN}, {0x27, 79, KEY_RIGHT}, {0x25, 80, KEY_LEFT},
        {0x28, 81, KEY_DOWN}, {0x26, 82, KEY_UP}, {0x13, 72, KEY_PAUSE}, {0x91, 71, KEY_SCROLLLOCK}}; for (auto& e : t) if (e[0] == vk) { sdl = e[1]; ev = e[2]; return true; } return false; }

typedef const unsigned char* (*SdlKeys)(int*);      // SDL 2: const Uint8*, SDL 3: const bool*
SdlKeys sdlKeys() {      // looked up again until found: the program may load SDL after this library
    static std::atomic<SdlKeys> f{nullptr}; static std::atomic<int> tries{0}; SdlKeys k = f.load(); if (k) return k; if (tries++ % 128 || tries > 128 * 64) return nullptr;
    k = (SdlKeys)dlsym(RTLD_DEFAULT, "SDL_GetKeyboardState"); for (const char* n : {"libSDL3.so.0", "libSDL2-2.0.so.0"}) if (!k) if (void* h = dlopen(n, RTLD_NOW | RTLD_NOLOAD | RTLD_LOCAL)) k = (SdlKeys)dlsym(h, "SDL_GetKeyboardState");
    if (k) f = k; return k; }
struct X11 { void* dpy = nullptr; int (*query)(void*, char*) = nullptr; X11() { if (!getenv("DISPLAY")) return; void* h = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL); if (!h) return; auto open = (void* (*)(const char*))dlsym(h, "XOpenDisplay"); query = (int (*)(void*, char*))dlsym(h, "XQueryKeymap"); if (open && query) dpy = open(nullptr); } };

struct Pads {
    std::atomic<uint32_t> st{0}; std::atomic<bool> stop{false}, started{false}; std::thread th; std::mutex m; std::condition_variable cv;      // bits: 1 menu, 2 up, 4 down, 8 left, 16 right, 32 enter
    static bool bit(const unsigned char* b, int k) { return b[k / 8] >> (k % 8) & 1; }
    void run() {
        std::map<std::string, int> fd; int tick = 0; int held = 0;
        while (!stop) {
            if (tick++ % 180 == 0) if (DIR* d = opendir("/dev/input")) { while (dirent* e = readdir(d)) { if (strncmp(e->d_name, "event", 5) || fd.count(e->d_name)) continue; const std::string p = std::string("/dev/input/") + e->d_name; int f = open(p.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue;
                unsigned char k[KEY_MAX / 8 + 1] = {}; if (ioctl(f, EVIOCGBIT(EV_KEY, sizeof k), k) >= 0 && bit(k, BTN_SOUTH) && bit(k, BTN_THUMBL) && bit(k, BTN_THUMBR)) fd[e->d_name] = f; else close(f); } closedir(d); }
            uint32_t s = 0; bool combo = false;
            for (auto i = fd.begin(); i != fd.end();) { unsigned char k[KEY_MAX / 8 + 1] = {}; if (ioctl(i->second, EVIOCGKEY(sizeof k), k) < 0) { close(i->second); i = fd.erase(i); continue; }
                combo |= bit(k, BTN_THUMBL) && bit(k, BTN_THUMBR); s |= (bit(k, BTN_DPAD_UP) ? 2 : 0) | (bit(k, BTN_DPAD_DOWN) ? 4 : 0) | (bit(k, BTN_DPAD_LEFT) ? 8 : 0) | (bit(k, BTN_DPAD_RIGHT) ? 16 : 0) | (bit(k, BTN_SOUTH) ? 32 : 0);
                input_absinfo a = {}; if (ioctl(i->second, EVIOCGABS(ABS_HAT0Y), &a) >= 0) s |= a.value < 0 ? 2 : a.value > 0 ? 4 : 0; a = {}; if (ioctl(i->second, EVIOCGABS(ABS_HAT0X), &a) >= 0) s |= a.value < 0 ? 8 : a.value > 0 ? 16 : 0; ++i; }
            held = combo ? held + 1 : 0; if (held >= 20) s |= 1; st = s; std::unique_lock<std::mutex> l(m); cv.wait_for(l, std::chrono::milliseconds(16), [&] { return stop.load(); }); }
        for (auto& i : fd) close(i.second); }
    void start() { if (started.exchange(true)) return; th = std::thread([this] { run(); }); atexit(end); }
    static void end();
};
Pads& pads() { static Pads& p = *new Pads; return p; }
void Pads::end() { Pads& p = pads(); { std::lock_guard<std::mutex> g(p.m); p.stop = true; } p.cv.notify_all(); if (p.th.joinable()) p.th.join(); }
std::atomic<bool> padOn{true};
}

void cyPadCombo(bool on) { padOn = on; }
bool cyKeyDown(int vk, bool menuKey) {
    if (padOn) { Pads& p = pads(); p.start(); const uint32_t s = p.st, b = menuKey ? 1 : vk == 0x26 ? 2 : vk == 0x28 ? 4 : vk == 0x25 ? 8 : vk == 0x27 ? 16 : vk == 0x0D ? 32 : 0; if (s & b) return true; }
    int sc, ev; if (!vk || !code(vk, sc, ev)) return false;
    if (SdlKeys k = sdlKeys()) { int n = 0; const unsigned char* t = k(&n); return t && sc < n && t[sc]; }
    static X11& x = *new X11; if (!x.dpy) return false; char m[32] = {}; x.query(x.dpy, m); return m[(ev + 8) / 8 % 32] >> ((ev + 8) % 8) & 1; }

// one key of an ini file: its line is replaced (or added at the end of its section); everything else, comments too, stays
bool cyWriteIni(const char* sec, const char* key, const char* val, const char* file) {
    std::vector<std::string> L; if (FILE* f = fopen(file, "r")) { char b[4096]; while (fgets(b, sizeof b, f)) { std::string s = b; while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back(); L.push_back(s); } fclose(f); }
    const std::string head = std::string("[") + sec + "]", line = std::string(key) + "=" + val; int in = -1, last = -1; bool done = false;
    for (size_t i = 0; i < L.size(); i++) { size_t a = L[i].find_first_not_of(" \t"); if (a == std::string::npos) continue; const char* s = L[i].c_str() + a; if (*s == '[') { if (in >= 0) break; if (!strncasecmp(s, head.c_str(), head.size())) in = last = (int)i; continue; } if (in < 0) continue; last = (int)i;
        if (*s == ';' || *s == '#') continue; const size_t n = strlen(key); if (!strncasecmp(s, key, n) && s[n + strspn(s + n, " \t")] == '=') { L[i] = line; done = true; break; } }
    if (!done) { if (in < 0) { L.push_back(head); last = (int)L.size() - 1; } L.insert(L.begin() + last + 1, line); }
    const std::string t = std::string(file) + ".tmp"; FILE* f = fopen(t.c_str(), "w"); if (!f) return false; bool ok = true; for (auto& s : L) ok = fprintf(f, "%s\n", s.c_str()) >= 0 && ok; ok = fclose(f) == 0 && ok; if (!ok || rename(t.c_str(), file)) { remove(t.c_str()); return false; } return true; }
