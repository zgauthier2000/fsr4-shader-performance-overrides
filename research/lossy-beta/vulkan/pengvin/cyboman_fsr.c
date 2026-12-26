// SPDX-License-Identifier: GPL-2.0-or-later
// cyboman_fsr.c: a PengVIn mod that lets PengVIn use the Cyboman FSR 4 DLL without changing PengVIn.
//
// PengVIn checks the SHA-256 of its AMD FSR DLL at every start (and downloads AMD's again if it differs), then loads the mods, then opens the DLL.
// This mod works in between: at load it moves AMD's file aside and puts the DLL from its own folder in place. As soon as that DLL runs (it writes its log when it is
// loaded) AMD's file goes back, so the next start's check passes. If PengVIn is stopped before that, its next start downloads AMD's file again by itself.
//
// Files it touches, all in <data>/deps/fsr4: amd_fidelityfx_upscaler_vk.dll, amd_fidelityfx_upscaler_vk.dll.cyboman-orig (AMD's, while ours is in place),
// cyboman-fsr4.ini (copied once, then yours) and cyboman-fsr4.log. Nothing else, no network.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "pengvin_mod.h"

#define DLL "amd_fidelityfx_upscaler_vk.dll"
#define INI "cyboman-fsr4.ini"
#define LOGF "cyboman-fsr4.log"

static const pengvin_host_api_t *H;
static char dir[PATH_MAX], own[PATH_MAX];
static bool swapped, watching;      // swapped: only the watcher thread changes it, or shutdown after the thread has ended
static atomic_bool stop;
static pthread_t watcher;
static struct timespec since;

static void say(pengvin_log_level_t l, const char *m) { H->log(H->ctx, l, (pengvin_utf8_t){(const uint8_t *)m, strlen(m)}); }
static bool path(char *o, const char *d, const char *n) { return snprintf(o, PATH_MAX, "%s/%s", d, n) < PATH_MAX; }
static bool there(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISREG(s.st_mode) && s.st_size > 0; }

// <config>/PengVIn/config.toml: [paths] deps = "...", when somebody moved the folder; else <data>/PengVIn/deps
static void deps(char *o) {
    char p[PATH_MAX], l[PATH_MAX + 64], v[PATH_MAX]; const char *h = getenv("HOME"), *c = getenv("XDG_CONFIG_HOME"), *d = getenv("XDG_DATA_HOME"); if (!h) h = "";
    if (d && *d == '/') snprintf(o, PATH_MAX, "%s/PengVIn/deps", d); else snprintf(o, PATH_MAX, "%s/.local/share/PengVIn/deps", h);
    if (c && *c == '/') snprintf(p, sizeof p, "%s/PengVIn/config.toml", c); else snprintf(p, sizeof p, "%s/.config/PengVIn/config.toml", h);
    FILE *f = fopen(p, "r"); if (!f) return;
    bool in = false;
    while (fgets(l, sizeof l, f)) {
        const char *q = l + strspn(l, " \t");
        if (*q == '[') in = !strncmp(q, "[paths]", 7);
        else if (in && sscanf(q, "deps = \"%4095[^\"]\"", v) == 1) { if (*v == '/') snprintf(o, PATH_MAX, "%s", v); else if (!strncmp(v, "~/", 2)) snprintf(o, PATH_MAX, "%s/%s", h, v + 2); }
    }
    fclose(f);
}

// a full copy under a temporary name, then renamed: the file is never half written under its real name
static bool copy(const char *from, const char *to) {
    char t[PATH_MAX]; if (snprintf(t, sizeof t, "%s.cyboman-tmp", to) >= (int)sizeof t) return false;
    int a = open(from, O_RDONLY | O_CLOEXEC); if (a < 0) return false;
    int b = open(t, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644); if (b < 0) { close(a); return false; }
    static char buf[1 << 20]; ssize_t n; bool ok = true;
    while (ok && (n = read(a, buf, sizeof buf)) != 0) { if (n < 0) { if (errno == EINTR) continue; ok = false; break; } for (ssize_t w = 0; w < n;) { ssize_t k = write(b, buf + w, (size_t)(n - w)); if (k <= 0) { ok = false; break; } w += k; } }
    ok = close(b) == 0 && ok; close(a);
    if (!ok || rename(t, to)) { unlink(t); return false; }
    return true;
}

static void restore(void) {
    char f[PATH_MAX], o[PATH_MAX]; if (!swapped) return;
    path(f, dir, DLL); path(o, dir, DLL ".cyboman-orig");
    if (rename(o, f) == 0) say(PENGVIN_LOG_INFO, "AMD's DLL is back in place for the next start's check"); else say(PENGVIN_LOG_ERROR, "AMD's DLL could not be put back: PengVIn will download it again at the next start");
    swapped = false;
}

static bool loaded(void) {      // our DLL writes a new log when it is loaded
    char l[PATH_MAX]; struct stat s; path(l, dir, LOGF);
    return stat(l, &s) == 0 && (s.st_mtim.tv_sec > since.tv_sec || (s.st_mtim.tv_sec == since.tv_sec && s.st_mtim.tv_nsec >= since.tv_nsec));
}

static void *watch(void *u) {
    (void)u; const struct timespec ms200 = {0, 200000000};
    while (!atomic_load(&stop)) { if (loaded()) { say(PENGVIN_LOG_INFO, "the Cyboman FSR 4 DLL is loaded (Insert opens its menu)"); restore(); break; } nanosleep(&ms200, NULL); }
    return NULL;
}
static void down(uintptr_t u) {
    (void)u; atomic_store(&stop, true); if (watching) { pthread_join(watcher, NULL); watching = false; }
    if (swapped) { say(PENGVIN_LOG_WARN, "the DLL was never loaded in this session: is FSR 4 the chosen upscaler?"); restore(); }
}

__attribute__((visibility("default"))) bool pengvin_mod_entry(const pengvin_host_api_t *host, pengvin_mod_callbacks_t *cb) {
    if (host->abi_version != PENGVIN_MOD_ABI_VERSION || host->size < offsetof(pengvin_host_api_t, actions_ext) || cb->size < sizeof *cb) return false;
    H = host; char d[PATH_MAX], from[PATH_MAX], f[PATH_MAX], o[PATH_MAX], i[PATH_MAX], m[PATH_MAX * 2];
    if (!host->mod_dir.len || host->mod_dir.len >= sizeof own) { say(PENGVIN_LOG_ERROR, "PengVIn did not say where this mod is: install it as a folder"); return false; }
    memcpy(own, host->mod_dir.data, host->mod_dir.len); own[host->mod_dir.len] = 0;
    deps(d); if (!path(dir, d, "fsr4") || !path(from, own, DLL) || !path(f, dir, DLL) || !path(o, dir, DLL ".cyboman-orig")) return false;
    if (!there(from)) { say(PENGVIN_LOG_ERROR, DLL " is missing from this mod's folder"); return false; }
    if (!there(f)) { snprintf(m, sizeof m, "no AMD FSR DLL in %s: choose FSR 4 as the upscaler in PengVIn first", dir); say(PENGVIN_LOG_ERROR, m); return false; }
    path(i, dir, INI); if (access(i, F_OK)) { char fi[PATH_MAX]; path(fi, own, INI); if (!copy(fi, i)) say(PENGVIN_LOG_WARN, "the settings file could not be copied: the defaults apply"); }
    clock_gettime(CLOCK_REALTIME_COARSE, &since);
    if (rename(f, o)) { say(PENGVIN_LOG_ERROR, "AMD's DLL could not be moved aside: nothing changed"); return false; }
    if (!copy(from, f)) { rename(o, f); say(PENGVIN_LOG_ERROR, "the Cyboman DLL could not be copied: AMD's stays"); return false; }
    swapped = true; cb->shutdown = down; watching = pthread_create(&watcher, NULL, watch, NULL) == 0;
    snprintf(m, sizeof m, "Cyboman FSR 4 DLL in place in %s", dir); say(PENGVIN_LOG_INFO, m); return true;
}
