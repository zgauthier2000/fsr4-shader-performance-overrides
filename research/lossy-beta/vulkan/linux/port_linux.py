#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""port_linux.py <source made by ../port.py> <out.cpp> <../menu.inc> <out menu_linux.inc>: the places that differ in the native Linux library. Every edit must match exactly once, or this stops."""
import sys
s = open(sys.argv[1]).read()
def rep(a, b, n=1):
    global s
    if s.count(a) != n: sys.exit(f'{s.count(a)} matches (want {n}): {a[:90]}')
    s = s.replace(a, b)
rep('#include "beta2/fsr4preset.inc"', 'static volatile int32_t gFsr4PresetSeen = -1; template <class... A> static inline void fsr4PresetProbe(A...) {}      // OptiScaler\'s preset hook: Windows only')
# the background compile of the other model: a program may close its device, or end, while it runs. Closing a context and leaving the program both wait for it.
rep('    std::thread([d, lite, fl]() {', '''    static std::once_flag once; std::call_once(once, [] { atexit(bgWait); }); { std::lock_guard<std::mutex> g(bgM); bgN++; }
    std::thread([d, lite, fl]() { struct Done { ~Done() { std::lock_guard<std::mutex> g(bgM); if (!--bgN) bgC.notify_all(); } } done;''')
i = s.index('static HMODULE self;'); s = s[:i] + '#include <condition_variable>\nstatic std::mutex bgM; static std::condition_variable bgC; static int bgN = 0; static void bgWait() { std::unique_lock<std::mutex> l(bgM); bgC.wait(l, [] { return bgN == 0; }); }\n' + s[i:]
rep('__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* c, const ffxAllocationCallbacks* m) {', '__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* c, const ffxAllocationCallbacks* m) {\n    bgWait();')
rep('#include "menu.inc"', '#include "menu_linux.inc"')
open(sys.argv[2], 'w').write(s)
# the menu: pad keys, and a pad switch in the settings file
s = open(sys.argv[3]).read()
rep('static bool bHit(int slot, int vk) { static DWORD next[8]; static bool was[8]; if (!vk) return false;', 'static bool bHit(int slot, int vk) { static DWORD next[8]; static bool was[8];')
rep('const bool d = GetAsyncKeyState(vk) & 0x8000;', 'const bool d = cyKeyDown(vk, slot == 0);')
rep('bIJKL = !_stricmp(v, "ijkl");', 'bIJKL = !_stricmp(v, "ijkl"); GetPrivateProfileStringA(iniSec, "MenuPad", "on", v, sizeof v, inif); cyPadCombo(_stricmp(v, "off") != 0);')
rep('"I/K: move   J/L: change   Enter: press" : "Up/Down: move   Left/Right: change   Enter: press"', '"I/K: move   J/L: change   Enter: press   (pad: D-pad, A)" : "Up/Down: move   Left/Right: change   Enter: press   (pad: D-pad, A)"')
open(sys.argv[4], 'w').write(s)
