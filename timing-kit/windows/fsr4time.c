// SPDX-License-Identifier: GPL-2.0-or-later
// fsr4time.exe: the Windows timing kit. Times FSR 4.1.1 as a game runs it, through AMD's FidelityFX API on
// Direct3D 12, with each upscaler DLL from the pack next to it (dlls.pack.zst) or from a folder dlls\<name>\ a tester adds,
// on made-up frames. No game, no OptiScaler. Derived from research/pruning/fsr4img.c.
//
//   fsr4time.exe            runs every DLL (pack and dlls\) at 1080p, 1440p and 4K output with the Balanced preset's render size and
//                           with Ultra Performance's (a third of the output), still and moving picture, in rounds (the DLLs in
//                           name order, then in reverse order, and so on) for about 15 minutes, at least two rounds; prints a
//                           summary, saves it as results-<time>.txt and offers to send it
//   fsr4time.exe --run <name> <results file>     (used by the first form: one DLL, in a process of its own)
//   fsr4time.exe --quick    1080p and 4K only
//   fsr4time.exe --all-presets   also the Quality and Performance render sizes (twice the sizes; the rounds get 30 minutes unless --minutes)
//   fsr4time.exe --once     one round only
//   fsr4time.exe --minutes N   the time the rounds may take (default 15)
//   fsr4time.exe --no-questions   asks nothing at the end and sends nothing
//   fsr4time.exe --send-test   sends one message that says it is a test (to check that sending works)
//   FSR4TIME_CRASHTEST=<name>  (for testing) the run of the DLL <name> reads address 0x18C, as a crash inside a driver would
//   FSR4TIME_HANGTEST=<name>   (for testing) the run of the DLL <name> never ends, as a hung driver call would
//   FSR4TIME_LIMIT=<seconds>   (for testing) the time limit of one DLL's run (default: see RunLimit)
//   FSR4TIME_DRYSEND=<file>    (for testing) what would be sent is written to <file> instead
//   FSR4TIME_AGILITYONLY=1     (for testing) only the runtime choice (SetupRuntime: offer, check, probe), then end
//   FSR4TIME_NOWAIT=1          (for testing) win10-helper.exe opened by hand does not wait for Enter
//   FSR4TIME_FORCE_D3D12=1     (for testing) treat Windows' own runtime as too old (below shader model 6.6), as on Windows 10;
//                              =2 also accept any probe that made a device (Proton does not load D3D12\'s runtime, so its probe never says "from the kit")
//   win10-helper.exe --probe (used by SetupRuntime) prints the GPU line of a device made with Microsoft's runtime from D3D12\
//
// Vulkan slots (2026-11-13): pack DLLs named vk-... are AMD's FidelityFX upscaler DLL for Vulkan or builds of it, timed the same way through Vulkan (vkrun.c);
// they need amd_fidelityfx_loader_vk.dll next to the program, and run on AMD RX 6000 / RX 7000 graphics and their built-in relatives only.
//
// What is timed: the GPU time of one upscale call (prepass, 12 model passes, postpass and the small shaders around
// them), from a timestamp before to one after, 200 calls back to back after 40 to warm up. For a lossy DLL the
// two kinds of frame are also given apart. The summary gives a fingerprint of the picture each DLL produces from
// the still scene and from the moving one (the run's last frame) and names the first DLL above it that produced the same picture, byte for byte.
//
// Build (llvm-mingw): x86_64-w64-mingw32-clang -std=c11 -O1 -DZSTD_DISABLE_ASM -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES -DMINIZ_NO_ARCHIVE_WRITING_APIS
//                     -DMINIZ_NO_TIME -I<FidelityFX>/api/include -I<FidelityFX>/upscalers/include -Izstd/lib -Izstd/lib/common -Iminiz
//                     fsr4time.c miniz/miniz.c zstd/lib/common/*.c zstd/lib/decompress/*.c -o fsr4time.exe
//                     -ld3d12 -ldxgi -ldxguid -lwinhttp -ladvapi32 -lversion -lbcrypt -static
// The DLLs come as one pack, dlls.pack.zst (made by the project's mkpack.py and zstd -19 --long=27). Each run takes its DLL out of the pack next to the
// program and the next run overwrites it, so one DLL at a time is on disk (none at the end); DLLs a tester adds are read from dlls\<name>\.
// hook.inc is written by mkhook.py (the address results are sent to, scrambled; see ../submit.py).
#define COBJMACROS
#define WIDL_C_INLINE_WRAPPERS
#define WIN32_LEAN_AND_MEAN
#define _WINDOWS
#include <windows.h>
#include <winver.h>
#include <winhttp.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <fcntl.h>

#include "ffx_api.h"
#define ZSTD_STATIC_LINKING_ONLY
#include "zstd.h"      // zstd/: the decompression part of Zstandard 1.5.7, for the DLL pack
#include "miniz.h"     // miniz/: miniz 3.0.2 (MIT), to take D3D12Core.dll out of Microsoft's Agility SDK package (Windows 10, see GetAgility)
#include <bcrypt.h>
#include "tweetnacl/tweetnacl.h"      // tweetnacl/: TweetNaCl 20140427 (public domain): the channel's Ed25519 signature, the downloaded pack's encoding
#include "kitkeys.h"      // made by the project's mkkeys.py, not in the repo: the public signing key, and the pack encoding key in two parts
#include "ffx_api_loader.h"
#include "ffx_upscale.h"
#include "dx12/ffx_api_dx12.h"
#include "vkrun.h"      // (2026-11-13) the Vulkan run of vk-... slots (vkrun.c, built with the FidelityFX SDK 2.4.0 headers)

#ifndef KIT_VERSION      // the builder passes -DKIT_VERSION="\"windows <version>\"" (since the next kit: kit 2026-10-20 was first built still
#define KIT_VERSION "windows 2026-10-20"      // saying 2026-10-19, because this line was not changed)
#endif
#define WARM 40
#define TIMED 200
#define PHASES 72      // the most jitter steps any size uses (Ultra Performance: 8 x 3 x 3, what FSR asks a game for)
#define MAXROUNDS 8
#define MAXDLLS 100     // DLLs in one run (pack + tester folders); a study run has 16 (RDNA2) or 18 (RDNA3)
#define MAXROWS 1600   // summary lines: DLL x size x still/moving (a study run with --all-presets: 18 x 12 x 2 = 432; a DLL with several model variants: once per variant)
#define MAXKEPT 28     // runs a row can hold (an all-nighter: up to its 24 rounds)
#define MAXRUNS 12     // a DLL's runs: one per round, and up to four more where its runs disagreed (the re-timing after the rounds)
#define RUN_LIMIT_MIN 10      // a DLL's run that takes longer is stopped and noted (a hung driver call), and the kit goes on with the next DLL:
                              // the limit until a first run has finished on this PC; after that RUN_LIMIT_TIMES x the longest finished run,
                              // at least RUN_LIMIT_FLOOR minutes and at most RUN_LIMIT_MIN, in whole minutes (kit 2026-10-21: a hung run cost
                              // 10 minutes on every card, while finished runs take about 0.5 to 2 minutes)
#define RUN_LIMIT_TIMES 3
#define RUN_LIMIT_FLOOR 2

static FILE* out;      // the results file of this run
static void Say(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt); vprintf(fmt, a); va_end(a);
    if (out) { va_start(a, fmt); vfprintf(out, fmt, a); va_end(a); fflush(out); }
    fflush(stdout);
}

// A run that crashes (inside the loader, the upscaler DLL or the driver) used to stop on Windows' "Application Error" box, once per
// DLL, and the tester got no summary (issue #34). Now the run writes what crashed and where into the results as a FAILED line (the
// summary's failure list, which is also sent) and ends; the parent goes on with the next DLL. Exit code 3 = crash recorded by the run.
static const char* run_name = "?";
static void FileVersion(const char* path, char* v, size_t n) {
    v[0] = 0;
    DWORD h = 0, sz = GetFileVersionInfoSizeA(path, &h);
    if (!sz || sz > 1 << 20) return;
    void* buf = malloc(sz);
    VS_FIXEDFILEINFO* fi = NULL;
    UINT len = 0;
    if (buf && GetFileVersionInfoA(path, 0, sz, buf) && VerQueryValueA(buf, "\\", (void**)&fi, &len) && fi && len >= sizeof(*fi))
        snprintf(v, n, " %u.%u.%u.%u", (unsigned)HIWORD(fi->dwFileVersionMS), (unsigned)LOWORD(fi->dwFileVersionMS), (unsigned)HIWORD(fi->dwFileVersionLS), (unsigned)LOWORD(fi->dwFileVersionLS));
    free(buf);
}
static LONG WINAPI Crashed(EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    const char* at = (const char*)r->ExceptionAddress;
    HMODULE m = NULL;
    char mod[MAX_PATH] = "unknown module", ver[48] = "", extra[96] = "";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, at, &m) && m) {
        GetModuleFileNameA(m, mod, sizeof(mod));
        FileVersion(mod, ver, sizeof(ver));
    }
    const char* b = strrchr(mod, '\\');
    b = b ? b + 1 : mod;
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
        snprintf(extra, sizeof(extra), ", %s address 0x%llx", r->ExceptionInformation[0] == 1 ? "writing" : r->ExceptionInformation[0] == 8 ? "running code at" : "reading",
                 (unsigned long long)r->ExceptionInformation[1]);
    Say("R|%s|FAILED|crashed: exception 0x%08lx in %s%s at +0x%llx%s\n", run_name, (unsigned long)r->ExceptionCode, b, ver,
        (unsigned long long)(m ? (uintptr_t)(at - (const char*)m) : (uintptr_t)at), extra);
    TerminateProcess(GetCurrentProcess(), 3);
    return EXCEPTION_EXECUTE_HANDLER;
}

#define CHECK(x)                                                                                              \
    do {                                                                                                      \
        HRESULT hr_ = (x);                                                                                    \
        if (FAILED(hr_)) { Say("FAILED %s: 0x%08lx (line %d)\n", #x, (unsigned long)hr_, __LINE__); exit(1); } \
    } while (0)

static ID3D12Device* device;
static ID3D12CommandQueue* queue;
static ID3D12CommandAllocator* allocator;
static ID3D12GraphicsCommandList* list;
static ID3D12Fence* fence;
static UINT64 fence_value;
static HANDLE fence_event;

static void Submit(void) {
    CHECK(ID3D12GraphicsCommandList_Close(list));
    ID3D12CommandList* lists[] = {(ID3D12CommandList*)list};
    ID3D12CommandQueue_ExecuteCommandLists(queue, 1, lists);
    CHECK(ID3D12CommandQueue_Signal(queue, fence, ++fence_value));
    CHECK(ID3D12Fence_SetEventOnCompletion(fence, fence_value, fence_event));
    WaitForSingleObject(fence_event, INFINITE);
    CHECK(ID3D12CommandAllocator_Reset(allocator));
    CHECK(ID3D12GraphicsCommandList_Reset(list, allocator, NULL));
}

static ID3D12Resource* Texture(DXGI_FORMAT format, UINT w, UINT h, bool uav) {
    D3D12_HEAP_PROPERTIES heap = {.Type = D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC desc = {.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D, .Width = w, .Height = h, .DepthOrArraySize = 1,
                                .MipLevels = 1, .Format = format, .SampleDesc = {1, 0},
                                .Flags = uav ? D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS : D3D12_RESOURCE_FLAG_NONE};
    ID3D12Resource* r;
    CHECK(ID3D12Device_CreateCommittedResource(device, &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, NULL,
                                               &IID_ID3D12Resource, (void**)&r));
    return r;
}

static ID3D12Resource* Buffer(D3D12_HEAP_TYPE type, UINT64 size) {
    D3D12_HEAP_PROPERTIES heap = {.Type = type};
    D3D12_RESOURCE_DESC desc = {.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER, .Width = size, .Height = 1, .DepthOrArraySize = 1,
                                .MipLevels = 1, .SampleDesc = {1, 0}, .Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
    ID3D12Resource* r;
    CHECK(ID3D12Device_CreateCommittedResource(device, &heap, D3D12_HEAP_FLAG_NONE, &desc,
                                               type == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST,
                                               NULL, &IID_ID3D12Resource, (void**)&r));
    return r;
}

static struct FfxApiResource Resource(ID3D12Resource* r, uint32_t format, uint32_t state) {
    D3D12_RESOURCE_DESC desc = ID3D12Resource_GetDesc(r);
    struct FfxApiResource o = {0};
    o.resource = r; o.state = state;
    o.description.type = FFX_API_RESOURCE_TYPE_TEXTURE2D; o.description.format = format;
    o.description.width = (uint32_t)desc.Width; o.description.height = desc.Height; o.description.depth = 1; o.description.mipCount = 1;
    o.description.usage = state == FFX_API_RESOURCE_STATE_UNORDERED_ACCESS ? FFX_API_RESOURCE_USAGE_UAV : 0;
    return o;
}

static uint16_t Half(float f) {
    uint32_t x;
    memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    const int exp = (int)((x >> 23) & 0xffu) - 127 + 15;
    if (exp <= 0) return (uint16_t)sign;
    return (uint16_t)(sign | ((uint32_t)exp << 10) | ((x >> 13) & 0x3ffu));
}

// The made-up picture: a function of a point of the "world", periodic with period 192 pixels of the output, so
// that a camera moving a whole number of pixels per frame repeats after 16 frames. Soft gradients, thin lines
// and fine texture, to give the model something like a game picture to work on.
static uint32_t Hash(uint32_t x, uint32_t y) {
    uint32_t h = x * 0x9E3779B1u ^ y * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    return h;
}
static void World(float wx, float wy, float* rgb) {
    wx -= 192.0f * (float)(int)(wx / 192.0f); if (wx < 0) wx += 192.0f;
    wy -= 192.0f * (float)(int)(wy / 192.0f); if (wy < 0) wy += 192.0f;
    const uint32_t cx = (uint32_t)(wx / 6.0f), cy = (uint32_t)(wy / 6.0f);
    const float n = (float)(Hash(cx, cy) & 255u) / 255.0f, g = wx / 192.0f, v = wy / 192.0f;
    const float tri = g < 0.5f ? 2 * g : 2 - 2 * g, trv = v < 0.5f ? 2 * v : 2 - 2 * v;
    const bool line = ((uint32_t)wx % 24u) < 2u || ((uint32_t)(wx + wy) % 32u) < 2u;
    float r = 0.15f + 0.5f * tri + 0.12f * n, gr = 0.12f + 0.45f * trv + 0.10f * n, b = 0.2f + 0.3f * (1 - tri) + 0.15f * n;
    if (line) { r = 0.9f; gr = 0.85f; b = 0.7f; }
    rgb[0] = r; rgb[1] = gr; rgb[2] = b;
}

// (2026-11-14, user: "the timing kit is still using lots of cpu and hardly any gpu") the made-up frames are drawn on all CPU cores: each pixel is computed on
// its own, so the frame is bit for bit the one a single thread draws; before, one core drew every frame of every size for every DLL (over 100 million pixels a
// size at 4K) while the GPU waited.
typedef struct { uint16_t* buf; UINT rw, rh, y0, y1; float sx, sy, jx, jy, ox, oy; } PaintJob;
static DWORD WINAPI PaintRows(LPVOID a) {
    const PaintJob* j = (const PaintJob*)a;
    for (UINT y = j->y0; y < j->y1; ++y)
        for (UINT x = 0; x < j->rw; ++x) {
            float rgb[3];
            World(((float)x + 0.5f - j->jx) / j->sx - 0.5f + j->ox, ((float)y + 0.5f - j->jy) / j->sy - 0.5f + j->oy, rgb);
            uint16_t* q = j->buf + ((size_t)y * j->rw + x) * 4;
            q[0] = Half(rgb[0]); q[1] = Half(rgb[1]); q[2] = Half(rgb[2]); q[3] = Half(1.0f);
        }
    return 0;
}
static void PaintFrame(uint16_t* buf, unsigned rw, unsigned rh, float sx, float sy, float jx, float jy, float ox, float oy) {
    SYSTEM_INFO si; GetSystemInfo(&si); int n = (int)si.dwNumberOfProcessors; if (n < 1) n = 1; if (n > 32) n = 32;
    PaintJob jobs[32]; HANDLE th[32]; int started = 0;
    for (int k = 0; k < n; ++k) {
        jobs[k] = (PaintJob){buf, rw, rh, (UINT)((uint64_t)rh * k / n), (UINT)((uint64_t)rh * (k + 1) / n), sx, sy, jx, jy, ox, oy};
        th[k] = k ? CreateThread(NULL, 0, PaintRows, &jobs[k], 0, NULL) : NULL;
        if (k && !th[k]) PaintRows(&jobs[k]); else if (k) ++started;
    }
    PaintRows(&jobs[0]);
    for (int k = 1; k < n; ++k) if (th[k]) { WaitForSingleObject(th[k], INFINITE); CloseHandle(th[k]); }
}
static float Halton(int i, int b) {
    float f = 1, r = 0;
    while (i > 0) { f /= (float)b; r += f * (float)(i % b); i /= b; }
    return r;
}

// (2026-11-14) one upload buffer, reused for every upload of a run (it grows when a bigger upload comes): a new buffer per upload page-faulted every
// page of it (under Proton about 2,500 major faults a second, one CPU core busy between the timed calls). The timed calls are not affected either way.
static ID3D12Resource* stage_up; static UINT64 stage_up_size;
static void UploadRows(ID3D12Resource* tex, UINT w, UINT h, UINT bpp, const uint8_t* src) {
    const UINT pitch = (w * bpp + 255) & ~255u;
    if ((UINT64)pitch * h > stage_up_size) { if (stage_up) ID3D12Resource_Release(stage_up); stage_up = Buffer(D3D12_HEAP_TYPE_UPLOAD, (UINT64)pitch * h); stage_up_size = (UINT64)pitch * h; }
    ID3D12Resource* up = stage_up;
    uint8_t* data;
    CHECK(ID3D12Resource_Map(up, 0, NULL, (void**)&data));
    for (UINT y = 0; y < h; ++y) memcpy(data + (size_t)y * pitch, src + (size_t)y * w * bpp, (size_t)w * bpp);
    ID3D12Resource_Unmap(up, 0, NULL);
    D3D12_RESOURCE_DESC desc = ID3D12Resource_GetDesc(tex);
    D3D12_TEXTURE_COPY_LOCATION dst = {.pResource = tex, .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    D3D12_TEXTURE_COPY_LOCATION s = {.pResource = up, .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    s.PlacedFootprint.Footprint.Format = desc.Format; s.PlacedFootprint.Footprint.Width = w; s.PlacedFootprint.Footprint.Height = h;
    s.PlacedFootprint.Footprint.Depth = 1; s.PlacedFootprint.Footprint.RowPitch = pitch;
    ID3D12GraphicsCommandList_CopyTextureRegion(list, &dst, 0, 0, 0, &s, NULL);
    Submit();
}

// When a DLL's two runs give different pictures, the summary also says how different. Whole frames of every run would be gigabytes, so the first run
// leaves a small record per 16x16-pixel block of its last frame (a hash and the sum of its color values) in a file, and the second run compares its
// own blocks with it and reports: how many blocks differ, the area they lie in, and the largest shift of a block's mean value.
#define BLK 16
struct BlockRec { uint64_t hash; float sum; };
static float HalfToFloat(uint16_t h) {
    const int e = (h >> 10) & 31, m = h & 1023;
    float v = e == 0 ? (float)m / 1024.0f / 16384.0f : e == 31 ? 0.0f : (1.0f + (float)m / 1024.0f) * (e >= 15 ? (float)(1u << (e - 15)) : 1.0f / (float)(1u << (15 - e)));
    return (h & 0x8000) ? -v : v;
}
static void CompareBlocks(const uint8_t* data, UINT pitch, UINT ow, UINT oh, const char* key, uint64_t* whole) {
    const UINT bw = (ow + BLK - 1) / BLK, bh = (oh + BLK - 1) / BLK, n = bw * bh;
    struct BlockRec* now = (struct BlockRec*)calloc(n, sizeof(*now));
    for (UINT i = 0; i < n; ++i) now[i].hash = 1469598103934665603ull;
    for (UINT y = 0; y < oh; ++y) {
        const uint8_t* row = data + (size_t)y * pitch;
        for (UINT x = 0; x < ow; ++x) {
            struct BlockRec* b = &now[(y / BLK) * bw + x / BLK];
            for (int c = 0; c < 8; ++c) { b->hash ^= row[x * 8 + c]; b->hash *= 1099511628211ull; }
            const uint16_t* px = (const uint16_t*)(row + x * 8);
            b->sum += HalfToFloat(px[0]) + HalfToFloat(px[1]) + HalfToFloat(px[2]);
        }
    }
    uint64_t kh = 1469598103934665603ull;
    for (const char* q = key; *q; ++q) { kh ^= (uint8_t)*q; kh *= 1099511628211ull; }
    char file[64];
    snprintf(file, sizeof(file), "blocks-%016llx.tmp", (unsigned long long)kh);
    FILE* f = fopen(file, "rb");
    if (!f) {      // the first run: leave the record
        f = fopen(file, "wb");
        if (f) { fwrite(now, sizeof(*now), n, f); fclose(f); }
    } else {       // the second run: compare
        struct BlockRec* was = (struct BlockRec*)calloc(n, sizeof(*was));
        const size_t got = fread(was, sizeof(*was), n, f);
        fclose(f);
        if (getenv("FSR4TIME_POKE")) { now[bw + 5].hash ^= 1; now[bw + 5].sum += 0.768f; now[2 * bw + 7].hash ^= 1; *whole ^= 1; }      // test switch: pretend two blocks came out differently
        if (got == n) {
            UINT nd = 0, x0 = bw, y0 = bh, x1 = 0, y1 = 0;
            double worst = 0;
            for (UINT i = 0; i < n; ++i)
                if (was[i].hash != now[i].hash) {
                    const UINT bx = i % bw, by = i / bw;
                    ++nd; if (bx < x0) x0 = bx; if (bx > x1) x1 = bx; if (by < y0) y0 = by; if (by > y1) y1 = by;
                    double d = ((double)now[i].sum - (double)was[i].sum) / (BLK * BLK * 3); if (d < 0) d = -d;
                    if (d > worst) worst = d;
                }
            // key | blocks that differ | blocks in all | area in pixels: x0, y0, x1, y1 | largest shift of a block's mean value (1 = full scale)
            if (nd) Say("D|%s|%u|%u|%u|%u|%u|%u|%.6f\n", key, nd, n, x0 * BLK, y0 * BLK, (x1 + 1) * BLK - 1 < ow - 1 ? (x1 + 1) * BLK - 1 : ow - 1, (y1 + 1) * BLK - 1 < oh - 1 ? (y1 + 1) * BLK - 1 : oh - 1, worst);
        }
        free(was);
    }
    free(now);
}

static void DeleteBlockRecords(void) {      // the records the first runs leave for the second ones
    WIN32_FIND_DATAA fd;
    HANDLE fh = FindFirstFileA("blocks-*.tmp", &fd);
    if (fh != INVALID_HANDLE_VALUE) { do DeleteFileA(fd.cFileName); while (FindNextFileA(fh, &fd)); FindClose(fh); }
}

// How far a picture is from AMD's (since kit 2026-10-20; a fingerprint only says "the same" or "not"; report 16243817, an RX 7900 XT on Windows
// 10 with Microsoft's newer runtime, gave a different fingerprint for every DLL, AMD's own forms included). The reference DLLs (1-amd-shaders, and
// 1b-amd-shaders-dots-split, the reference on RDNA2) leave their last frame per output size, render size and scene in a file, as 8-bit display
// values (the color clamped to 0..1, a 2.2 gamma, 0..255: what a screen would show, so rounding that no screen shows comes out identical).
// Every other DLL compares its own last frame with each file there and reports: dB (PSNR, 255 = full scale), the share of values more than one
// display level apart, and the largest difference in levels. The files (up to about 25 MB each at 4K) are deleted when the run ends.
static const char* REFS[] = {"1-amd-shaders", "1b-amd-shaders-dots-split"};
static uint8_t* DisplayLut(void) {      // half-float bits -> 8-bit display level
    static uint8_t* lut = NULL;
    if (!lut) {
        lut = (uint8_t*)malloc(65536);
        for (int i = 0; i < 65536; ++i) {
            float v = HalfToFloat((uint16_t)i); if (!(v > 0)) v = 0; if (v > 1) v = 1;
            lut[i] = (uint8_t)(255.0 * pow(v, 1.0 / 2.2) + 0.5);
        }
    }
    return lut;
}
static uint64_t KeyHash(const char* a, const char* b) {
    uint64_t kh = 1469598103934665603ull;
    for (const char* q = a; *q; ++q) { kh ^= (uint8_t)*q; kh *= 1099511628211ull; }
    kh ^= '|'; kh *= 1099511628211ull;
    for (const char* q = b; *q; ++q) { kh ^= (uint8_t)*q; kh *= 1099511628211ull; }
    return kh;
}
static void ComparePicture(const uint8_t* data, UINT pitch, UINT ow, UINT oh, const char* label, const char* key, const char* pkey) {
    const uint8_t* lut = DisplayLut();
    const size_t n = (size_t)ow * oh * 3;
    uint8_t* now = (uint8_t*)malloc(n);
    for (UINT y = 0; y < oh; ++y) {
        const uint16_t* row = (const uint16_t*)(data + (size_t)y * pitch);
        for (UINT x = 0; x < ow; ++x) for (int c = 0; c < 3; ++c) now[((size_t)y * ow + x) * 3 + c] = lut[row[x * 4 + c]];
    }
    if (getenv("FSR4TIME_POKEPIC") && strcmp(label, REFS[0]) && strcmp(label, REFS[1])) now[n / 2] ^= 8;      // test switch: one value of every other DLL off by 8 levels
    char file[96];
    for (int r = 0; r < 2; ++r) {
        snprintf(file, sizeof(file), "pic-%016llx.tmp", (unsigned long long)KeyHash(REFS[r], pkey));
        if (!strcmp(label, REFS[r])) {      // a reference: leave its picture (once)
            FILE* f = fopen(file, "rb");
            if (f) fclose(f);
            else if ((f = fopen(file, "wb"))) { fwrite(now, 1, n, f); fclose(f); }
            continue;
        }
        FILE* f = fopen(file, "rb");
        if (!f) continue;
        uint8_t* ref = (uint8_t*)malloc(n);
        const size_t got = fread(ref, 1, n, f);
        fclose(f);
        if (got == n) {
            double sse = 0; size_t over = 0; int worst = 0;
            for (size_t i = 0; i < n; ++i) {
                const int d = (int)now[i] - (int)ref[i], a = d < 0 ? -d : d;
                sse += (double)d * d; if (a > 1) ++over; if (a > worst) worst = a;
            }
            const double db = sse > 0 ? 10.0 * log10(255.0 * 255.0 / (sse / (double)n)) : -1;      // -1: identical at display precision
            // key | reference DLL | dB (-1 = identical on screen) | share of values more than 1 level off | largest difference in levels
            Say("P|%s|%s|%.2f|%.6f|%d\n", key, REFS[r], db, (double)over / (double)n, worst);
        }
        free(ref);
    }
    free(now);
}
static void DeletePictureRecords(void) {
    WIN32_FIND_DATAA fd;
    HANDLE fh = FindFirstFileA("pic-*.tmp", &fd);
    if (fh != INVALID_HANDLE_VALUE) { do DeleteFileA(fd.cFileName); while (FindNextFileA(fh, &fd)); FindClose(fh); }
}

static uint64_t HashOutput(ID3D12Resource* output, UINT ow, UINT oh, const char* key, const char* label, const char* pkey) {
    const UINT pitch = (ow * 8 + 255) & ~255u;
    ID3D12Resource* rb = Buffer(D3D12_HEAP_TYPE_READBACK, (UINT64)pitch * oh);
    D3D12_TEXTURE_COPY_LOCATION src = {.pResource = output, .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
    D3D12_TEXTURE_COPY_LOCATION dst = {.pResource = rb, .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
    dst.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; dst.PlacedFootprint.Footprint.Width = ow;
    dst.PlacedFootprint.Footprint.Height = oh; dst.PlacedFootprint.Footprint.Depth = 1; dst.PlacedFootprint.Footprint.RowPitch = pitch;
    D3D12_RESOURCE_BARRIER b = {.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION};
    b.Transition.pResource = output; b.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b);
    ID3D12GraphicsCommandList_CopyTextureRegion(list, &dst, 0, 0, 0, &src, NULL);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b);
    Submit();
    uint8_t* data;
    CHECK(ID3D12Resource_Map(rb, 0, NULL, (void**)&data));
    uint64_t h = 1469598103934665603ull;
    for (UINT y = 0; y < oh; ++y)
        for (UINT x = 0; x < ow * 8; ++x) { h ^= data[(size_t)y * pitch + x]; h *= 1099511628211ull; }
    if (key) CompareBlocks(data, pitch, ow, oh, key, &h);
    if (key && label && pkey) ComparePicture(data, pitch, ow, oh, label, key, pkey);
    ID3D12Resource_Unmap(rb, 0, NULL);
    ID3D12Resource_Release(rb);
    return h;
}

static uint64_t PictureOf(const uint8_t* data, unsigned pitch, unsigned ow, unsigned oh, const char* key, const char* label, const char* pkey) {      // (vkrun.c's readback)
    uint64_t h = 1469598103934665603ull;
    for (UINT y = 0; y < oh; ++y)
        for (UINT x = 0; x < ow * 8; ++x) { h ^= data[(size_t)y * pitch + x]; h *= 1099511628211ull; }
    if (key) CompareBlocks(data, pitch, ow, oh, key, &h);
    if (key && label && pkey) ComparePicture(data, pitch, ow, oh, label, key, pkey);
    return h;
}
static void SayV(const char* fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a); if (out) { va_start(a, fmt); vfprintf(out, fmt, a); va_end(a); fflush(out); } fflush(stdout); }
// (2026-11-13) Vulkan slots: a pack DLL whose name starts with vk- is AMD's FidelityFX upscaler DLL for Vulkan (or a build of it). It is put next to the
// program as amd_fidelityfx_upscaler_vk.dll and timed by vkrun.c (Vulkan device on the same graphics, same sizes, scenes and lines as RunOne).
static bool VkSlot(const char* name) { return !strncmp(name, "vk-", 3); }
static const char* UpscalerFile(const char* name) { return VkSlot(name) ? "amd_fidelityfx_upscaler_vk.dll" : "amd_fidelityfx_upscaler_dx12.dll"; }
static void Message(uint32_t type, const wchar_t* message) { Say("  FFX %s: %ls\n", type == FFX_API_MESSAGE_TYPE_ERROR ? "error" : "warning", message); }
static int CmpD(const void* a, const void* b) { double x = *(const double*)a, y = *(const double*)b; return x < y ? -1 : x > y; }
static double Median(double* v, int n) { qsort(v, n, sizeof(double), CmpD); return n ? v[n / 2] : 0; }

// The DirectX 12 Agility SDK (since kit 2026-10-18.2): Windows uses D3D12\D3D12Core.dll next to the program when that folder is there, as games
// do with their own copy, instead of the runtime built into Windows (Windows 10's is older; a GTX 1660 SUPER on Windows 10 crashed inside it in
// every run, 2026-10-18). Without the folder Windows uses its own runtime, as before. The version must match the D3D12Core.dll shipped.
// OFF in fsr4time.exe since kit 2026-10-18.3: on Windows 11 23H2 (build 22631) every device creation then failed with 0x887E0003
// (D3D12_ERROR_INVALID_REDIST) although no D3D12\ folder was there (report 013B3D90, 2026-10-18); 24H2 (26100) ran. Since kit 2026-10-19 the
// exports are in a second program, win10-helper.exe (the same source built with -DKIT_D3D12_EXPORTS), which runs the DLLs only on a PC whose
// own runtime offers less than shader model 6.6 and only once D3D12\ holds Microsoft's checked runtime (SetupRuntime below).
#ifdef KIT_D3D12_EXPORTS
__declspec(dllexport) const UINT D3D12SDKVersion = 615;
__declspec(dllexport) const char* D3D12SDKPath = ".\\D3D12\\";
#endif
static int study = 0;      // --study (run-study.cmd, since kit 2026-10-19): 2 or 3 = the RDNA2 / RDNA3 study set of the pack instead of the normal DLLs
// RDNA2: RX 6000 cards (Navi 21 to 24, 73A0-743F) and, since kit 2026-10-18.2, the RDNA2 chips built into processors: Van Gogh 163F (Steam Deck
// LCD), Sephiroth 1435 (Steam Deck OLED), Rembrandt 1681 (Radeon 680M / 660M), Mendocino 1506 (610M), Raphael 164E (Ryzen 7000 desktop, 7045
// laptops), Granite Ridge 13C0 (Ryzen 9000 desktop). RDNA3 (for the study, since kit 2026-10-19): RX 7000 cards (Navi 31 to 33, 7440-749F;
// seen in reports: 744C, 747E, 7480) and the RDNA3 / 3.5 chips built into processors: Phoenix 15BF (780M / 760M, seen), Phoenix 2 15C8,
// Strix Point 150E (890M / 880M, seen), Krackan 1114, Strix Halo 1586.
static bool IsRdna2(unsigned ven, unsigned dev) {
    return ven == 0x1002 && ((dev >= 0x73A0 && dev <= 0x743F) || dev == 0x163F || dev == 0x1435 || dev == 0x1681 || dev == 0x1506 || dev == 0x164E || dev == 0x13C0);
}
static bool IsRdna3(unsigned ven, unsigned dev) {
    return ven == 0x1002 && ((dev >= 0x7440 && dev <= 0x749F) || dev == 0x15BF || dev == 0x15C8 || dev == 0x150E || dev == 0x1114 || dev == 0x1586);
}
// The lean kit (2026-10-26; user: "the next kit we release gives us the best data possible so we can know how much faster our exact and lossy builds are
// vs amds 4.1.2 driver timings on the gpu it was run on"): a normal run times the builds made for this kind of graphics. RX 6000 cards: the RX 6000 (r2)
// builds and, for comparison, the RX 7000 (r3) ones; RX 7000 cards the reverse; graphics built into processors only their own flavor (a short run);
// other graphics the igpu-r3 flavor (the one meant for them). AMD's own FSR 4.1.2 for the card (d-2 = its RX 6000 model, d-3 = its RX 7000 model;
// on built-in graphics its Lite model, lt1) is timed beside them, so the summary can say how far each build is from it.
static bool IsApu(unsigned ven, unsigned dev) {      // the RDNA2 / RDNA3 chips built into processors (the lists above)
    return ven == 0x1002 && (dev == 0x163F || dev == 0x1435 || dev == 0x1681 || dev == 0x1506 || dev == 0x164E || dev == 0x13C0 ||
                             dev == 0x15BF || dev == 0x15C8 || dev == 0x150E || dev == 0x1114 || dev == 0x1586);
}
static int gclass = 0;      // 2 / 3: an RX 6000 / RX 7000 card; 12 / 13: RDNA2 / RDNA3 built-in graphics; 0: other graphics
static const char* own_fl = "igpu-r3";      // this graphics' flavor of the n-exact / n-lossy builds
static const char* cross_fl = NULL;         // the other desktop flavor, timed for comparison on RX 6000 / RX 7000 cards
static bool FlavorIs(const char* t, const char* fl) { const size_t n = strlen(fl); return !strncmp(t, fl, n) && (t[n] == 0 || t[n] == '-'); }
static const char* DriverRef(void) { return gclass == 2 ? "d-2-driver-rx6000" : gclass == 3 ? "d-3-driver-rx7000" : (gclass == 12 || gclass == 13) ? "lt1-reference" : NULL; }
static bool GpuIds(unsigned* ven, unsigned* dev, char* name, size_t n) {      // the adapter the runs use (high performance), without a device
    IDXGIFactory6* f6 = NULL; IDXGIAdapter1* ad = NULL; bool ok = false;
    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory6, (void**)&f6)) &&
        SUCCEEDED(IDXGIFactory6_EnumAdapterByGpuPreference(f6, 0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, &IID_IDXGIAdapter1, (void**)&ad))) {
        DXGI_ADAPTER_DESC1 d;
        if (SUCCEEDED(IDXGIAdapter1_GetDesc1(ad, &d))) { *ven = d.VendorId; *dev = d.DeviceId; snprintf(name, n, "%ls", d.Description); ok = true; }
        IDXGIAdapter1_Release(ad);
    }
    if (f6) IDXGIFactory6_Release(f6);
    return ok;
}
// which pack DLLs a run takes: the normal run every DLL but the study sets; a study run AMD's two references, the exact DLL and its own set
// (the Durandal test DLLs were in study runs for a while on 2026-10-19; the user reversed that the same day)
static int normgen = 0;      // a normal run on RDNA2 / RDNA3 graphics (2 / 3): it also takes its generation's pass 11 tests (since the next kit)
static bool Pass11Test(const char* name) {      // <g>-f1-exact (the build the tests are compared with), <g>-t1-tiled-pass11, <g>-t2-amd-cut-pass11
    return !strncmp(name + 6, "f1-", 3) || !strncmp(name + 6, "t1-", 3) || !strncmp(name + 6, "t2-", 3);
}
static bool PackingTest(const char* name) {      // rdna2-p1..p5: the RX 6000 packing test (since kit 2026-10-22 also in RDNA2 normal runs)
    return !strncmp(name, "rdna2-p", 7) && name[7] >= '1' && name[7] <= '9';
}
static bool StudyOnly(const char* name) {      // since kit 2026-10-22: release dll-2026-10-19's DLLs stay in the pack as the study sets' baselines only
    return !strcmp(name, "2-exact") || !strcmp(name, "3-lossy") || !strcmp(name, "3b-lossy2");
}
static bool Wanted(const char* name) {
    const bool s2 = !strncmp(name, "rdna2-", 6), s3 = !strncmp(name, "rdna3-", 6);
    if (VkSlot(name)) return !study && (gclass == 2 || gclass == 3 || gclass == 12 || gclass == 13);      // (2026-11-13) Vulkan slots: AMD RDNA2 / RDNA3 graphics
    if (!study) {      // the lean kit's normal run (see gclass above)
        if (!strncmp(name, "n-exact-", 8) || !strncmp(name, "n-lossy-", 8)) return FlavorIs(name + 8, own_fl) || (cross_fl && FlavorIs(name + 8, cross_fl));
        if (!strncmp(name, "d-2-", 4) || !strncmp(name, "d-3-", 4)) return true;      // AMD's RX 6000 / RX 7000 models: on every graphics (2026-10-28: AMD's 4.1.2 vs its 4.1.1 on each card)
        if (s2) return gclass == 2;      // the RX 6000-only test DLLs (rdna2-...)
        if (s3) return gclass == 3;
        (void)Pass11Test; (void)PackingTest;
        return !StudyOnly(name);
    }
    // since the next kit: also the released lossy and lossy2 DLLs, which the study set's family lossy DLLs (rdna2-f2/f3, rdna3-f2/f3) are
    // compared with; the family DLLs are named rdna2-f* / rdna3-f*, so they come with their generation's study set and stay out of normal runs
    return !strncmp(name, "1-", 2) || !strncmp(name, "1b-", 3) || !strcmp(name, "2-exact") || !strcmp(name, "3-lossy") || !strcmp(name, "3b-lossy2")
        || (study == 2 ? s2 : s3);
}
static void CreateDevice(char* gpu, size_t gpu_len) {
    IDXGIFactory6* f6 = NULL;
    IDXGIAdapter1* ad = NULL;
    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory6, (void**)&f6)))
        IDXGIFactory6_EnumAdapterByGpuPreference(f6, 0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, &IID_IDXGIAdapter1, (void**)&ad);
    CHECK(D3D12CreateDevice((IUnknown*)ad, D3D_FEATURE_LEVEL_12_0, &IID_ID3D12Device, (void**)&device));
    snprintf(gpu, gpu_len, "?");
    if (ad) {
        DXGI_ADAPTER_DESC1 d;
        LARGE_INTEGER umd = {0};
        IDXGIAdapter1_GetDesc1(ad, &d);
        IDXGIAdapter1_CheckInterfaceSupport(ad, &IID_IDXGIDevice, &umd);
        snprintf(gpu, gpu_len, "%ls (PCI %04x:%04x, %u MB), driver %u.%u.%u.%u", d.Description, d.VendorId, d.DeviceId, (unsigned)(d.DedicatedVideoMemory >> 20),
                 (unsigned)(umd.QuadPart >> 48) & 0xffff, (unsigned)(umd.QuadPart >> 32) & 0xffff, (unsigned)(umd.QuadPart >> 16) & 0xffff, (unsigned)umd.QuadPart & 0xffff);
    }
    // what the Direct3D 12 runtime in use offers (since kit 2026-10-18.2): its version, whether it is the kit's copy or Windows' own, and
    // the highest shader model the device reports (FSR 4's INT8 shaders need 6.6)
    char rv[64] = " unknown", where[16] = "";
    HMODULE core = GetModuleHandleA("D3D12Core.dll");
    if (core) {
        char path[MAX_PATH];
        if (GetModuleFileNameA(core, path, sizeof(path))) { FileVersion(path, rv, sizeof(rv)); snprintf(where, sizeof(where), "%s", strstr(path, "\\D3D12\\") ? " from the kit" : " built in"); }
    }
    int smv = 0;
    for (int m = 0x69; m >= 0x51 && !smv; --m) {
        D3D12_FEATURE_DATA_SHADER_MODEL sm = {(D3D_SHADER_MODEL)m};
        if (SUCCEEDED(ID3D12Device_CheckFeatureSupport(device, D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm)))) smv = (int)sm.HighestShaderModel;
    }
    const size_t gl = strlen(gpu);
    snprintf(gpu + gl, gpu_len - gl, ", D3D12 runtime%s%s, shader model %d.%d", rv[0] ? rv : " unknown", where, smv >> 4, smv & 15);
    D3D12_COMMAND_QUEUE_DESC qd = {.Type = D3D12_COMMAND_LIST_TYPE_DIRECT};
    CHECK(ID3D12Device_CreateCommandQueue(device, &qd, &IID_ID3D12CommandQueue, (void**)&queue));
    CHECK(ID3D12Device_CreateCommandAllocator(device, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&allocator));
    CHECK(ID3D12Device_CreateCommandList(device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, NULL, &IID_ID3D12GraphicsCommandList, (void**)&list));
    CHECK(ID3D12Device_CreateFence(device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**)&fence));
    fence_event = CreateEventA(NULL, FALSE, FALSE, NULL);
}

// One DLL (the one next to the exe), every size and scene. Lines "R|..." are what the summary is made from.
// (2026-10-28) "busy GPU" runs: a pack DLL listed a second time as <name>@busy is timed with the GPU's caches flushed before every frame (a copy of BUSY_BYTES
// between two buffers, outside the timed span), as a game's own rendering would leave them; the kit alone otherwise times the upscaler with warm caches, which once hid an
// occupancy effect a game showed (2026-10-11). Only the Lite test builds lt14 / lt15 / lt16 get such a second entry.
#define BUSY_BYTES (192ull << 20)      // larger than the biggest Infinity Cache of RX 6000 / RX 7000 cards (128 MB)
static bool busy = false;
static char chan_busy[1024], chan_both[1024], chan_passes[1024]; static bool chan_passes_auto = false;      // (2026-12-04) pack.<os>.passes_auto
static int pass_total = 0, pass_done = 0; static ULONGLONG pass_t0 = 0; static double pass_est_ms = 0, pass_after_ms = 0; static ULONGLONG pass_ms = 0;      // the progress row during a per-pass round      // from the signed channel file of a downloaded pack: comma lists (see fsr4update.inc)
static bool InList(const char* name, const char* list, bool prefix) {
    for (const char* l = list; *l; ) {
        const char* e = strchr(l, ','); const size_t n = e ? (size_t)(e - l) : strlen(l);
        if (n && !strncmp(name, l, n) && (prefix || !name[n])) return true;
        l = e ? e + 1 : l + n;
    }
    return false;
}
static bool BusyTwin(const char* name) { return chan_busy[0] ? InList(name, chan_busy, false) : !strcmp(name, "lt14-test") || !strcmp(name, "lt15-test") || !strcmp(name, "lt16-test"); }
static bool BothTimes(const char* name) { return chan_both[0] ? InList(name, chan_both, true) : !strncmp(name, "lt5", 3) || !strncmp(name, "lt6", 3) || !strncmp(name, "lt7", 3) || !strncmp(name, "lt8", 3) || !strncmp(name, "lt9", 3) || !strncmp(name, "lt10", 4); }
static bool all_presets = false;      // --all-presets: Quality and Performance sizes too (passed on to each DLL's run as "all")
// Quality / Performance render size and jitter steps for an output, as AMD's loader reports them (the query FSR offers a game); if the
// query fails, FSR's own formula (output / ratio, rounded down; 8 x ratio^2 steps)
static void PresetSize(ffxFunctions* fx, uint32_t ow, uint32_t oh, uint32_t mode, double ratio, UINT* rw, UINT* rh, int* phases) {
    uint32_t w = 0, h = 0; int32_t n = 0;
    struct ffxQueryDescUpscaleGetRenderResolutionFromQualityMode q = {0};
    q.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE; q.displayWidth = ow; q.displayHeight = oh; q.qualityMode = mode;
    q.pOutRenderWidth = &w; q.pOutRenderHeight = &h;
    if (fx->Query(NULL, &q.header) != FFX_API_RETURN_OK || !w || !h) { w = (uint32_t)(ow / ratio); h = (uint32_t)(oh / ratio); }
    struct ffxQueryDescUpscaleGetJitterPhaseCount j = {0};
    j.header.type = FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT; j.renderWidth = w; j.displayWidth = ow; j.pOutPhaseCount = &n;
    if (fx->Query(NULL, &j.header) != FFX_API_RETURN_OK || n <= 0) n = (int32_t)(8.0 * ((double)ow / w) * ((double)ow / w));
    if (n > PHASES) n = PHASES;
    *rw = w; *rh = h; *phases = n;
}
// ---- per-pass timing (2026-11-02; FSR4TIME_PASSES=1, set by --passes and the all-nighter for a run of its own): a GPU timestamp before and after every dispatch the DLL records, by replacing Dispatch and
// SetPipelineState in the command list's table. Moving scene, Balanced (and since build 5 Performance) only. Lines T|name|size|even or odd frame|dispatch number|pipeline number|frames|groups x|y|z|mean us of the dispatch|mean us from its end to the next one's start. No R lines: the timestamps may disturb the totals.
#define PT_MAX 48
static bool pt_mode = false, pt_on = false; static int pt_n = 0, pt_cur = -1, pt_npipes = 0; static void* pt_pipes[64]; static ID3D12QueryHeap* pt_qh;
static struct { int pipe; UINT x, y, z; } pt_d[PT_MAX];
typedef void (STDMETHODCALLTYPE* PtDispatchFn)(ID3D12GraphicsCommandList*, UINT, UINT, UINT);
typedef void (STDMETHODCALLTYPE* PtPipeFn)(ID3D12GraphicsCommandList*, ID3D12PipelineState*);
static PtDispatchFn pt_real_dispatch; static PtPipeFn pt_real_pipe;
// FSR4TIME_DROP="<dispatch numbers>" (2026-11-02; a measuring switch, for this project's own runs): those dispatches of each frame are not recorded, nor the barriers right after them: what would dropping them from the DLL gain, and does the picture change?
static char pt_drop[256]; static int pt_i = 0; static bool pt_after_drop = false; typedef void (STDMETHODCALLTYPE* PtBarrierFn)(ID3D12GraphicsCommandList*, UINT, const D3D12_RESOURCE_BARRIER*); static PtBarrierFn pt_real_barrier;
static void STDMETHODCALLTYPE PtBarrier(ID3D12GraphicsCommandList* l, UINT n, const D3D12_RESOURCE_BARRIER* b) { if (pt_after_drop) { bool allu = true; for (UINT i = 0; i < n; ++i) allu = allu && b[i].Type == D3D12_RESOURCE_BARRIER_TYPE_UAV; if (allu) return; } pt_real_barrier(l, n, b); }
static bool PtDropThis(void) { char t[16], *p = pt_drop; int k = pt_i++; snprintf(t, sizeof(t), ",%d,", k); return strstr(p, t) != NULL; }
static void STDMETHODCALLTYPE PtDispatch(ID3D12GraphicsCommandList* l, UINT x, UINT y, UINT z) {
    if (pt_drop[0]) { const bool d = PtDropThis(); pt_after_drop = d; if (d) return; }
    if (!pt_on || pt_n >= PT_MAX) { pt_real_dispatch(l, x, y, z); return; }
    const int i = pt_n++; pt_d[i].pipe = pt_cur; pt_d[i].x = x; pt_d[i].y = y; pt_d[i].z = z;
    ID3D12GraphicsCommandList_EndQuery(l, pt_qh, D3D12_QUERY_TYPE_TIMESTAMP, 2 + 2 * i);
    pt_real_dispatch(l, x, y, z);
    ID3D12GraphicsCommandList_EndQuery(l, pt_qh, D3D12_QUERY_TYPE_TIMESTAMP, 3 + 2 * i);
}
static void STDMETHODCALLTYPE PtPipe(ID3D12GraphicsCommandList* l, ID3D12PipelineState* s) {
    int k = 0; while (k < pt_npipes && pt_pipes[k] != s) ++k;
    if (k == pt_npipes && k < 64) pt_pipes[pt_npipes++] = s;
    pt_cur = k; pt_real_pipe(l, s);
}
static void PtInstall(void) {
    ID3D12GraphicsCommandListVtbl* v = (ID3D12GraphicsCommandListVtbl*)list->lpVtbl; DWORD old;
    if (VirtualProtect(v, sizeof(*v), PAGE_READWRITE, &old)) { pt_real_dispatch = v->Dispatch; pt_real_pipe = v->SetPipelineState; v->Dispatch = PtDispatch; v->SetPipelineState = PtPipe; pt_real_barrier = v->ResourceBarrier; v->ResourceBarrier = PtBarrier; VirtualProtect(v, sizeof(*v), old, &old); }
    else { pt_mode = false; pt_drop[0] = 0; }
}
// (2026-11-15, program build 5) PtHook(true / false): the same hooks for the automatic per-pass sample (PassSample below), put in only around those calls and taken
// out again, so the timed calls run unhooked as before. Not used when --passes or FSR4TIME_DROP already put them in.
static bool PtHook(bool on) {
    ID3D12GraphicsCommandListVtbl* v = (ID3D12GraphicsCommandListVtbl*)list->lpVtbl; DWORD old;
    if (!VirtualProtect(v, sizeof(*v), PAGE_READWRITE, &old)) return false;
    if (on) { pt_real_dispatch = v->Dispatch; pt_real_pipe = v->SetPipelineState; pt_real_barrier = v->ResourceBarrier; v->Dispatch = PtDispatch; v->SetPipelineState = PtPipe; v->ResourceBarrier = PtBarrier; }
    else { v->Dispatch = pt_real_dispatch; v->SetPipelineState = pt_real_pipe; v->ResourceBarrier = pt_real_barrier; }
    VirtualProtect(v, sizeof(*v), old, &old); return true;
}
// FSR4TIME_PSAMPLE=",name,name," (set by the main program for the timing runs: AMD's shaders, this card's own exact build, plain Lite and Lite exact): those DLLs get the sample
static bool PSampleWanted(const char* name) {
    const char* e = getenv("FSR4TIME_PSAMPLE"); char k[96];
    if (!e || !e[0]) return false;
    snprintf(k, sizeof(k), ",%s,", name); return strstr(e, k) != NULL;
}
#define PSAMPLE_N 30
static bool size800 = false;      // the 1280x800 size: built-in graphics and all-nighter runs (set in main)
static int RunOne(const char* name, bool quick) {
    char gpu[256];
    CreateDevice(gpu, sizeof(gpu));
    HMODULE loader = LoadLibraryA("amd_fidelityfx_loader_dx12.dll");
    if (!loader) { Say("R|%s|FAILED|no amd_fidelityfx_loader_dx12.dll next to the program\n", name); return 1; }
    ffxFunctions ffx;
    ffxLoadFunctions(&ffx, loader);
    uint64_t count = 0, ids[32];
    const char* names[32];
    struct ffxQueryDescGetVersions versions = {0};
    versions.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; versions.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE;
    versions.device = device; versions.outputCount = &count;
    ffx.Query(NULL, &versions.header);
    if (count > 32) count = 32;
    versions.versionIds = ids; versions.versionNames = names;
    ffx.Query(NULL, &versions.header);
    // every FSR 4 version the DLL offers on this GPU is timed. AMD's 4.1.1 DLL offers one here; a DLL that carries several
    // variants of the model (say one per GPU generation) gets a block of lines for each, in the order the DLL lists them
    uint64_t vid[8];
    const char* vname[8];
    int nv = 0;
    for (uint64_t i = 0; i < count; ++i) {
        if (nv >= 8 || !(!strncmp(names[i], "4.", 2) || !strncmp(names[i], "fsr4", 4))) continue;      // AMD's "4.1.1" and this project's
        // "4.1.1-...-cyboman" names (also "fsr4..." ones, which no release uses: OptiScaler reads the version from the name, so names keep x.y.z first)
        // (2026-11-07) a version id listed twice is timed once: on RX 9000 cards the kit's lt1-reference lists one id twice (f5a5ca1e01001001
        // on an RX 9070 XT, the same picture both times), which made every run there time the same model twice. AMD's own 4.1.1 DLL lists two
        // different ids there ("4.1.2 *" f5a5ca1e81001002 and "4.1.1" f5a5ca1e01001001), both its FP8 version; those are still both timed
        bool dup = false;
        for (int k = 0; k < nv; ++k) dup = dup || vid[k] == ids[i];
        if (!dup) { vid[nv] = ids[i]; vname[nv++] = names[i]; }
    }
    if (getenv("FSR4TIME_TWICE") && nv == 1) { vid[1] = vid[0]; vname[1] = vname[0]; nv = 2; }      // for testing the lines of a DLL with two variants: the one version, listed twice
    if (!nv) { Say("R|%s|FAILED|this DLL offers no FSR 4 on this GPU (%llu versions listed)\n", name, (unsigned long long)count); return 1; }
    Say("G|%s\n", gpu);

    // the Balanced preset's render size (16 jitter steps, as in every kit before) and Ultra Performance's (72 steps, as FSR asks a game for)
    // with --all-presets also Quality (" Q") and Performance (" P") at each output, sized by PresetSize (after the six above, so their order
    // and figures stay those of every kit before)
    struct { UINT ow, oh, rw, rh; int phases; const char* tag; } sizes[14] = {
        {1920, 1080, 1130, 636, 16, ""}, {2560, 1440, 1506, 848, 16, ""}, {3840, 2160, 2260, 1272, 16, ""},
        {1920, 1080, 640, 360, 72, " UP"}, {2560, 1440, 853, 480, 72, " UP"}, {3840, 2160, 1280, 720, 72, " UP"}};
    int nsizes = 6;
    { const char* e8 = getenv("FSR4TIME_800P"); if (e8 && e8[0] && strcmp(e8, "0")) size800 = true; }
    // (2026-11-03, user: "add 800p size ... for the deck") 1280x800 Balanced (render 754x472: output / 1.7 rounded up to even, as the three above) on built-in graphics
    // (the Steam Deck's screen size, and the 1080p size class's in-between case) and in every all-nighter run; after the six, so their order stays as before
    if (size800) { sizes[nsizes].ow = 1280; sizes[nsizes].oh = 800; sizes[nsizes].rw = 754; sizes[nsizes].rh = 472; sizes[nsizes].phases = 16; sizes[nsizes].tag = ""; ++nsizes; }
    const bool pt_req = getenv("FSR4TIME_PASSES") && getenv("FSR4TIME_PASSES")[0];      // (2026-12-04) a per-pass run also times the Performance preset's sizes
    if (all_presets || pt_req)
        for (int m = 0; m < 2; ++m)
            for (int o = 0; o < 3; ++o) {
                if (!all_presets && !m) continue;
                sizes[nsizes].ow = sizes[o].ow; sizes[nsizes].oh = sizes[o].oh; sizes[nsizes].tag = m ? " P" : " Q";
                PresetSize(&ffx, sizes[o].ow, sizes[o].oh, m ? FFX_UPSCALE_QUALITY_MODE_PERFORMANCE : FFX_UPSCALE_QUALITY_MODE_QUALITY, m ? 2.0 : 1.5,
                           &sizes[nsizes].rw, &sizes[nsizes].rh, &sizes[nsizes].phases);
                ++nsizes;
            }
    ID3D12QueryHeap* qh;
    pt_mode = getenv("FSR4TIME_PASSES") && getenv("FSR4TIME_PASSES")[0];
    D3D12_QUERY_HEAP_DESC qhd = {.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP, .Count = 2 + 2 * PT_MAX};
    CHECK(ID3D12Device_CreateQueryHeap(device, &qhd, &IID_ID3D12QueryHeap, (void**)&qh));
    ID3D12Resource* qbuf = Buffer(D3D12_HEAP_TYPE_READBACK, 8 * (2 + 2 * PT_MAX));
    pt_qh = qh; if (getenv("FSR4TIME_DROP")) snprintf(pt_drop, sizeof(pt_drop), ",%s,", getenv("FSR4TIME_DROP")); if (pt_mode || pt_drop[0]) PtInstall();
    UINT64 freq = 0;
    CHECK(ID3D12CommandQueue_GetTimestampFrequency(queue, &freq));
    ID3D12Resource *busy_src = NULL, *busy_dst = NULL;
    if (busy) {      // the source is read and the destination written every frame: both stream through the caches
        busy_src = Buffer(D3D12_HEAP_TYPE_DEFAULT, BUSY_BYTES); busy_dst = Buffer(D3D12_HEAP_TYPE_DEFAULT, BUSY_BYTES);
        D3D12_RESOURCE_BARRIER b = {.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION};
        b.Transition.pResource = busy_src; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b); Submit();
    }

    for (int vi = 0; vi < nv; ++vi) {
        const uint64_t chosen = vid[vi];
        const char* chosen_name = vname[vi];
        char label[64], idtext[40] = "";      // with one variant the lines carry the folder's name alone, as before
        if (nv == 1) snprintf(label, sizeof(label), "%s", name);
        else { snprintf(label, sizeof(label), "%.40s, variant %d of %d", name, vi + 1, nv); snprintf(idtext, sizeof(idtext), ", id %llx", (unsigned long long)chosen); }
        for (int si = 0; si < nsizes; ++si) {
            if (quick && sizes[si].ow == 2560) continue;
            if (pt_mode && sizes[si].tag[0] && strcmp(sizes[si].tag, " P")) continue;      // (2026-12-04) per pass: Balanced, 800p and Performance
            const UINT ow = sizes[si].ow, oh = sizes[si].oh, rw = sizes[si].rw, rh = sizes[si].rh;
            const int phases = sizes[si].phases;
            char sz[24];      // the size as the summary names it: the output, and " UP" / " Q" / " P" for the presets other than Balanced
            snprintf(sz, sizeof(sz), "%ux%u%s", ow, oh, sizes[si].tag);
            struct ffxCreateBackendDX12Desc backend = {0};
            backend.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12; backend.device = device;
            struct ffxOverrideVersion ov = {0};
            ov.header.type = FFX_API_DESC_TYPE_OVERRIDE_VERSION; ov.versionId = chosen; ov.header.pNext = &backend.header;
            ID3D12Resource* color[PHASES];
            for (int p = 0; p < phases; ++p) color[p] = Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, rw, rh, false);
            ID3D12Resource* depth = Texture(DXGI_FORMAT_R32_FLOAT, rw, rh, false);
            ID3D12Resource* motion = Texture(DXGI_FORMAT_R16G16_FLOAT, rw, rh, false);
            ID3D12Resource* output = Texture(DXGI_FORMAT_R16G16B16A16_FLOAT, ow, oh, true);
            uint16_t* cbuf = malloc((size_t)rw * rh * 8);
            float* dbuf = malloc((size_t)rw * rh * 4);
            uint16_t* mbuf = malloc((size_t)rw * rh * 4);
            for (size_t i = 0; i < (size_t)rw * rh; ++i) dbuf[i] = 0.5f;
            UploadRows(depth, rw, rh, 4, (const uint8_t*)dbuf);
            const float sx = (float)rw / (float)ow, sy = (float)rh / (float)oh;
            for (int scene = pt_mode ? 1 : 0; scene < 2; ++scene) {            // 0: nothing moves; 1: the camera pans 12, 6 output pixels per frame
                const int vx = scene ? 12 : 0, vy = scene ? 6 : 0;
                for (size_t i = 0; i < (size_t)rw * rh; ++i) { mbuf[2 * i] = Half((float)vx * sx); mbuf[2 * i + 1] = Half((float)vy * sy); }
                UploadRows(motion, rw, rh, 4, (const uint8_t*)mbuf);
                float jx[PHASES], jy[PHASES];
                for (int p = 0; p < phases; ++p) {
                    jx[p] = Halton(p + 1, 2) - 0.5f; jy[p] = Halton(p + 1, 3) - 0.5f;
                    PaintFrame(cbuf, rw, rh, sx, sy, jx[p], jy[p], (float)(vx * p), (float)(vy * p));
                    UploadRows(color[p], rw, rh, 8, (const uint8_t*)cbuf);
                }
                struct ffxCreateContextDescUpscale create = {0};
                create.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; create.header.pNext = &ov.header;
                create.flags = FFX_UPSCALE_ENABLE_HIGH_DYNAMIC_RANGE | FFX_UPSCALE_ENABLE_AUTO_EXPOSURE;
                create.maxRenderSize.width = ow; create.maxRenderSize.height = oh; create.maxUpscaleSize.width = ow; create.maxUpscaleSize.height = oh;
                create.fpMessage = Message;
                ffxContext context = NULL;
                ffxReturnCode_t rc = ffx.CreateContext(&context, &create.header, NULL);
                if (rc != FFX_API_RETURN_OK) { Say("R|%s|FAILED|create context %d at %s\n", label, (int)rc, sz); goto next_variant; }
                struct ffxQueryGetProviderVersion provider = {0};
                provider.header.type = FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION;
                ffx.Query(&context, &provider.header);
                static double ms[TIMED], even[TIMED], odd[TIMED];
                int ne = 0, no = 0;
                static double pt_dur[2][PT_MAX], pt_gap[2][PT_MAX]; static int pt_frames[2], pt_count[2]; memset(pt_dur, 0, sizeof(pt_dur)); memset(pt_gap, 0, sizeof(pt_gap)); pt_frames[0] = pt_frames[1] = 0; pt_count[0] = pt_count[1] = -1; static struct { int pipe; UINT x, y, z; } pt_k[2][PT_MAX];
                for (int frame = 0; frame < WARM + TIMED; ++frame) {
                    pt_n = 0; pt_i = 0; pt_after_drop = false; pt_on = pt_mode && frame >= WARM;
                    const int p = frame % phases;
                    struct ffxDispatchDescUpscale d = {0};
                    d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE; d.commandList = list;
                    d.color = Resource(color[p], FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                    d.depth = Resource(depth, FFX_API_SURFACE_FORMAT_R32_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                    d.motionVectors = Resource(motion, FFX_API_SURFACE_FORMAT_R16G16_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                    d.output = Resource(output, FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
                    d.jitterOffset.x = jx[p]; d.jitterOffset.y = jy[p];
                    d.motionVectorScale.x = d.motionVectorScale.y = 1.0f;
                    d.renderSize.width = rw; d.renderSize.height = rh; d.upscaleSize.width = ow; d.upscaleSize.height = oh;
                    d.enableSharpening = false; d.sharpness = 0.5f; d.frameTimeDelta = 10.0f; d.preExposure = 1.0f; d.reset = frame == 0;
                    d.cameraNear = 0.05f; d.cameraFar = 3000.0f; d.cameraFovAngleVertical = 0.75f; d.viewSpaceToMetersFactor = 1.0f;
                    if (busy) ID3D12GraphicsCommandList_CopyBufferRegion(list, busy_dst, 0, busy_src, 0, BUSY_BYTES);      // caches flushed (not timed)
                    ID3D12GraphicsCommandList_EndQuery(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 0);
                    rc = ffx.Dispatch(&context, &d.header);
                    if (rc != FFX_API_RETURN_OK) { Say("R|%s|FAILED|dispatch %d at %s\n", label, (int)rc, sz); goto next_variant; }
                    ID3D12GraphicsCommandList_EndQuery(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 1);
                    ID3D12GraphicsCommandList_ResolveQueryData(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 0, 2 + 2 * pt_n, qbuf, 0);
                    Submit();
                    if (frame >= WARM) {
                        UINT64* t;
                        D3D12_RANGE rr = {0, (SIZE_T)(8 * (2 + 2 * pt_n))};
                        CHECK(ID3D12Resource_Map(qbuf, 0, &rr, (void**)&t));
                        const double v = (double)(t[1] - t[0]) * 1000.0 / (double)freq;
                        if (pt_on) {
                            const int f = jx[p] < 0; const double us = 1e6 / (double)freq;
                            if (pt_count[f] < 0 || pt_count[f] == pt_n) {      // a frame with another number of dispatches would not line up: left out, and the count says so
                                pt_count[f] = pt_n; ++pt_frames[f];
                                for (int i = 0; i < pt_n; ++i) {
                                    pt_dur[f][i] += (double)(t[3 + 2 * i] - t[2 + 2 * i]) * us; if (i + 1 < pt_n) pt_gap[f][i] += (double)(t[4 + 2 * i] - t[3 + 2 * i]) * us; else pt_gap[f][i] += (double)(t[1] - t[3 + 2 * i]) * us;
                                    pt_k[f][i].pipe = pt_d[i].pipe; pt_k[f][i].x = pt_d[i].x; pt_k[f][i].y = pt_d[i].y; pt_k[f][i].z = pt_d[i].z;
                                }
                            }
                        }
                        ID3D12Resource_Unmap(qbuf, 0, NULL);
                        ms[frame - WARM] = v;
                        if (jx[p] < 0) odd[no++] = v; else even[ne++] = v;      // a lossy DLL skips the model where the jitter's x is negative
                    }
                }
                if (pt_mode) {
                    pt_on = false;
                    for (int f = 0; f < 2; ++f) for (int i = 0; i < pt_count[f]; ++i)
                        Say("T|%s|%s|%s|%d|%d|%d|%u|%u|%u|%.2f|%.2f\n", label, sz, f ? "odd" : "even", i, pt_k[f][i].pipe, pt_frames[f], pt_k[f][i].x, pt_k[f][i].y, pt_k[f][i].z, pt_dur[f][i] / pt_frames[f], pt_gap[f][i] / pt_frames[f]);
                    ffx.DestroyContext(&context, NULL);
                    continue;
                }
                double sum = 0, fastest = ms[0], swing = 0;
                for (int i = 0; i < TIMED; ++i) { sum += ms[i]; if (ms[i] < fastest) fastest = ms[i]; if (i) swing += fabs(ms[i] - ms[i - 1]); }      // (2026-11-10) swing: in call order, before Median sorts ms
                swing /= TIMED - 1;
                const double med = Median(ms, TIMED), me = Median(even, ne), mo = Median(odd, no);
                const double p95 = ms[(TIMED * 95) / 100], p99 = ms[(TIMED * 99) / 100];      // ms is sorted now
                char key[256];      // names this DLL, version, size and scene: the same in its two runs
                snprintf(key, sizeof(key), "%s|%s%s|%s|%s", label, provider.versionName ? provider.versionName : chosen_name, idtext, sz, scene ? "moving" : "still");
                char pkey[64];      // size, render size and scene, without the DLL: the reference pictures' key
                snprintf(pkey, sizeof(pkey), "%s|%ux%u|%s", sz, rw, rh, scene ? "moving" : "still");
                const uint64_t h = HashOutput(output, ow, oh, key, label, pkey);      // the last frame of the run: the still scene's picture, or the moving scene's after the same 240 frames
                // name | version name the DLL reports | output | render | scene | mean | median | median where jitter x >= 0 | where < 0 | fastest | picture hash
                Say("R|%s|%s%s|%s|%ux%u|%s|%.4f|%.4f|%.4f|%.4f|%.4f|%016llx\n", label, provider.versionName ? provider.versionName : chosen_name, idtext, sz, rw, rh,
                    scene ? "moving" : "still", sum / TIMED, med, me, mo, fastest, (unsigned long long)h);
                // (2026-11-10, user: frame-to-frame spread) F| name | version | output | render | scene | 95th / 99th percentile call | mean change from one call to the next (ms): a lossy DLL that
                // skips the network on every other frame alternates (large change); one that runs every frame, or refreshes tiles, does not. Older report readers skip this line.
                Say("F|%s|%s%s|%s|%ux%u|%s|%.4f|%.4f|%.4f\n", label, provider.versionName ? provider.versionName : chosen_name, idtext, sz, rw, rh, scene ? "moving" : "still", p95, p99, swing);
                // (2026-11-15, program build 5, user: "the per-pass sample should be automatic") PER-PASS SAMPLE: for the DLLs in FSR4TIME_PSAMPLE, after the moving scene's timed calls and
                // its picture (both above, unchanged), PSAMPLE_N more calls with a GPU timestamp before and after each dispatch (the --passes hooks, put in only for these calls). Lines
                // S|name|version|size|render|moving|dispatch|pipeline|calls|groups x|y|z|mean us|mean us to the next dispatch's start; dispatch -1 = from the call's start to the first
                // dispatch, -2 = the whole call. A failure prints S|...|FAILED|why and the run goes on. Normal sizes 1080p and larger only; not with --passes or FSR4TIME_DROP.
                if (scene == 1 && !pt_mode && !pt_drop[0] && !busy && !sizes[si].tag[0] && ow >= 1920 && PSampleWanted(name)) {
                    const char* vn = provider.versionName ? provider.versionName : chosen_name;
                    if (!PtHook(true)) Say("S|%s|%s%s|%s|%ux%u|moving|FAILED|the command list could not be hooked\n", label, vn, idtext, sz, rw, rh);
                    else {
                        static double sd[PT_MAX], sg[PT_MAX]; static struct { int pipe; UINT x, y, z; } sk[PT_MAX];
                        double s_start = 0, s_whole = 0; int sn = -1, sf = 0, sbad = 0; bool fail = false;
                        memset(sd, 0, sizeof(sd)); memset(sg, 0, sizeof(sg));
                        for (int k = 0; k < PSAMPLE_N; ++k) {
                            const int frame = WARM + TIMED + k, p = frame % phases;
                            struct ffxDispatchDescUpscale d = {0};
                            d.header.type = FFX_API_DISPATCH_DESC_TYPE_UPSCALE; d.commandList = list;
                            d.color = Resource(color[p], FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                            d.depth = Resource(depth, FFX_API_SURFACE_FORMAT_R32_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                            d.motionVectors = Resource(motion, FFX_API_SURFACE_FORMAT_R16G16_FLOAT, FFX_API_RESOURCE_STATE_COMMON);
                            d.output = Resource(output, FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT, FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
                            d.jitterOffset.x = jx[p]; d.jitterOffset.y = jy[p];
                            d.motionVectorScale.x = d.motionVectorScale.y = 1.0f;
                            d.renderSize.width = rw; d.renderSize.height = rh; d.upscaleSize.width = ow; d.upscaleSize.height = oh;
                            d.enableSharpening = false; d.sharpness = 0.5f; d.frameTimeDelta = 10.0f; d.preExposure = 1.0f; d.reset = false;
                            d.cameraNear = 0.05f; d.cameraFar = 3000.0f; d.cameraFovAngleVertical = 0.75f; d.viewSpaceToMetersFactor = 1.0f;
                            pt_n = 0; pt_i = 0; pt_after_drop = false; pt_on = true;
                            ID3D12GraphicsCommandList_EndQuery(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 0);
                            rc = ffx.Dispatch(&context, &d.header);
                            pt_on = false;
                            if (rc != FFX_API_RETURN_OK) { Say("S|%s|%s%s|%s|%ux%u|moving|FAILED|dispatch %d\n", label, vn, idtext, sz, rw, rh, (int)rc); fail = true; Submit(); break; }
                            ID3D12GraphicsCommandList_EndQuery(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 1);
                            ID3D12GraphicsCommandList_ResolveQueryData(list, qh, D3D12_QUERY_TYPE_TIMESTAMP, 0, 2 + 2 * pt_n, qbuf, 0);
                            Submit();
                            UINT64* t; D3D12_RANGE rr = {0, (SIZE_T)(8 * (2 + 2 * pt_n))};
                            if (FAILED(ID3D12Resource_Map(qbuf, 0, &rr, (void**)&t))) { Say("S|%s|%s%s|%s|%ux%u|moving|FAILED|timestamps could not be read\n", label, vn, idtext, sz, rw, rh); fail = true; break; }
                            const double us = 1e6 / (double)freq;
                            if (pt_n > 0 && (sn < 0 || sn == pt_n)) {      // a call with another number of dispatches would not line up: left out and counted
                                sn = pt_n; ++sf; s_start += (double)(t[2] - t[0]) * us; s_whole += (double)(t[1] - t[0]) * us;
                                for (int i = 0; i < pt_n; ++i) {
                                    sd[i] += (double)(t[3 + 2 * i] - t[2 + 2 * i]) * us; sg[i] += (double)((i + 1 < pt_n ? t[4 + 2 * i] : t[1]) - t[3 + 2 * i]) * us;
                                    sk[i].pipe = pt_d[i].pipe; sk[i].x = pt_d[i].x; sk[i].y = pt_d[i].y; sk[i].z = pt_d[i].z;
                                }
                            } else ++sbad;
                            ID3D12Resource_Unmap(qbuf, 0, NULL);
                        }
                        PtHook(false);
                        if (!fail && sf > 0) {
                            Say("S|%s|%s%s|%s|%ux%u|moving|-1|-1|%d|0|0|0|%.2f|0\n", label, vn, idtext, sz, rw, rh, sf, s_start / sf);
                            for (int i = 0; i < sn; ++i)
                                Say("S|%s|%s%s|%s|%ux%u|moving|%d|%d|%d|%u|%u|%u|%.2f|%.2f\n", label, vn, idtext, sz, rw, rh, i, sk[i].pipe, sf, sk[i].x, sk[i].y, sk[i].z, sd[i] / sf, sg[i] / sf);
                            Say("S|%s|%s%s|%s|%ux%u|moving|-2|-1|%d|0|0|0|%.2f|%d\n", label, vn, idtext, sz, rw, rh, sf, s_whole / sf, sbad);
                        } else if (!fail) Say("S|%s|%s%s|%s|%ux%u|moving|FAILED|no call with dispatches recorded\n", label, vn, idtext, sz, rw, rh);
                    }
                }
                ffx.DestroyContext(&context, NULL);
            }
            for (int p = 0; p < phases; ++p) ID3D12Resource_Release(color[p]);
            ID3D12Resource_Release(depth); ID3D12Resource_Release(motion); ID3D12Resource_Release(output);
            free(cbuf); free(dbuf); free(mbuf);
        }
    next_variant:;
    }
    return 0;
}

// ---- the first form: every DLL, each in a process of its own (the loader takes the DLL next to the exe)
#include "hook.inc"      // _hook_bytes[], _hook_key[]: where results are sent, stored scrambled (see mkhook.py)

static void HookUrl(wchar_t* host, wchar_t* path) {
    char u[256];
    const int n = (int)sizeof(_hook_bytes);
    for (int i = 0; i < n; ++i) u[i] = (char)(_hook_bytes[n - 1 - i] ^ _hook_key[i % (int)sizeof(_hook_key)] ^ (uint8_t)(i * 7));
    u[n] = 0;
    const char* h = strstr(u, "://") + 3;
    const char* p = strchr(h, '/');
    int i = 0;
    for (const char* c = h; c < p; ++c) host[i++] = (wchar_t)*c;
    host[i] = 0; i = 0;
    for (const char* c = p; *c; ++c) path[i++] = (wchar_t)*c;
    path[i] = 0;
}

// The results go to the project's channel as one message: a short line (the report ID, the card, how the run went) with the whole summary
// attached as a file. (Kits before 2026-10-18 pasted the summary in pieces of up to 1,800 characters, the channel's limit being 2,000, and
// the pieces of one report could end up apart.)
#define BOUNDARY "fsr4kit-7c3e9a1b5d2f8e60"
static void JsonText(char* d, size_t cap, const char* s) {      // s as the inside of a JSON string (printable ASCII and line ends only)
    size_t n = 0;
    for (; *s && n + 3 < cap; ++s) {
        const unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { d[n++] = '\\'; d[n++] = (char)c; }
        else if (c == '\n') { d[n++] = '\\'; d[n++] = 'n'; }
        else if (c >= 32 && c < 127) d[n++] = (char)c;
    }
    d[n] = 0;
}
// A whole text file as a string (malloc'd; NULL if missing, empty or over 1.5 MB)
static char* ReadText(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    char* b = (char*)malloc(1536 * 1024 + 1); size_t n = b ? fread(b, 1, 1536 * 1024 + 1, f) : 0;
    fclose(f);
    if (!b || n == 0 || n > 1536 * 1024) { free(b); return NULL; }
    b[n] = 0; return b;
}
// The message with one or two attached text files (filename2/file2 NULL: one). Since kit 2026-10-18 a report attaches the summary and the
// per-run file results-raw.txt.
static bool Send(const char* message, const char* filename, const char* file, const char* filename2, const char* file2) {
    static char body[1 << 21];
    char msg[2048];
    JsonText(msg, sizeof(msg), message);
    const int two = filename2 && file2;
    int n = snprintf(body, sizeof(body),
                     "--" BOUNDARY "\r\nContent-Disposition: form-data; name=\"payload_json\"\r\nContent-Type: application/json\r\n\r\n"
                     "{\"allowed_mentions\":{\"parse\":[]},\"content\":\"%s\",\"attachments\":[{\"id\":0,\"filename\":\"%s\"}%s%s%s]}\r\n",
                     msg, filename, two ? ",{\"id\":1,\"filename\":\"" : "", two ? filename2 : "", two ? "\"}" : "");
    for (int k = 0; k <= two && n >= 0; ++k) {
        const char* fn = k ? filename2 : filename; const char* f = k ? file2 : file;
        const int len = (int)strlen(f);
        int h = snprintf(body + n, sizeof(body) - n, "--" BOUNDARY "\r\nContent-Disposition: form-data; name=\"files[%d]\"; filename=\"%s\"\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n", k, fn);
        if (h < 0 || n + h + len + 64 > (int)sizeof(body)) return false;
        n += h; memcpy(body + n, f, (size_t)len); n += len;
        n += snprintf(body + n, sizeof(body) - n, "\r\n");
    }
    if (n < 0) return false;
    n += snprintf(body + n, sizeof(body) - n, "--" BOUNDARY "--\r\n");
    if (getenv("FSR4TIME_DRYSEND")) {      // for testing: the request's body goes to this file instead
        FILE* t = fopen(getenv("FSR4TIME_DRYSEND"), "wb");
        if (t) { fwrite(body, 1, (size_t)n, t); fclose(t); }
        printf("Test: written to %s, nothing sent.\n", getenv("FSR4TIME_DRYSEND"));
        return t != NULL;
    }
    wchar_t host[128], path[256];
    HookUrl(host, path);
    bool ok = false;
    HINTERNET s = WinHttpOpen(L"fsr4-timing-kit", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (r && WinHttpSendRequest(r, L"Content-Type: multipart/form-data; boundary=" BOUNDARY "\r\n", (DWORD)-1, body, (DWORD)n, (DWORD)n, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, len2 = sizeof(code);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &len2, NULL);
        ok = code >= 200 && code < 300;
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}

// ---- Windows 10 and the DirectX 12 Agility SDK (since kit 2026-10-18.2; user, 2026-10-18). Windows 10's own Direct3D 12 runtime is older than
// the one games bring with them (Microsoft's Agility SDK, a D3D12Core.dll in the game's folder); a GTX 1660 SUPER on Windows 10 crashed inside
// it in every run while FSR 4 worked in games there. On Windows 10 the kit offers to fetch Microsoft's runtime from Microsoft's own package on
// nuget.org (Microsoft.Direct3D.D3D12 1.615.1), checks both the package and the file against their SHA-256, and puts D3D12Core.dll in
// D3D12\ here, which this program asks Windows to use (D3D12SDKVersion / D3D12SDKPath above). The kit itself does not carry Microsoft's file:
// the tester fetches it from Microsoft, under Microsoft's license. Only after a yes; never with --no-questions.
#define AGILITY_HOST L"api.nuget.org"
#define AGILITY_PATH L"/v3-flatcontainer/microsoft.direct3d.d3d12/1.615.1/microsoft.direct3d.d3d12.1.615.1.nupkg"
#define AGILITY_PKG_SHA "20b67ae94eda93b9e1712362647d4c7b7d3b2d9150fded15950294d81611f17d"
#define AGILITY_DLL_SHA "07d286c306f8117321422affd9e6388c12d0fb4be1c7fc689d9e899324feeb24"
#define AGILITY_LICENSE "https://www.nuget.org/packages/Microsoft.Direct3D.D3D12/1.615.1/license"
static DWORD WindowsBuild(void) {      // the real build number (GetVersionEx reports what the manifest asks for)
    typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW*);
    RtlGetVersionFn f = (RtlGetVersionFn)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
    OSVERSIONINFOW v = {.dwOSVersionInfoSize = sizeof(v)};
    return f && f(&v) == 0 ? v.dwBuildNumber : 0;
}
static bool Sha256Hex(const void* data, size_t n, char out[65]) {
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL; UCHAR d[32]; bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 && BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0 &&
        BCryptHashData(h, (PUCHAR)data, (ULONG)n, 0) == 0 && BCryptFinishHash(h, d, sizeof(d), 0) == 0) {
        for (int i = 0; i < 32; ++i) snprintf(out + 2 * i, 3, "%02x", d[i]);
        ok = true;
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
static uint8_t* Download(const wchar_t* host, const wchar_t* path, size_t* n) {      // HTTPS GET into memory (at most 64 MB); NULL on any failure
    uint8_t* buf = NULL; size_t len = 0, cap = 0; bool ok = false;
    HINTERNET s = WinHttpOpen(L"fsr4-timing-kit", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, host, INTERNET_DEFAULT_HTTPS_PORT, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)) {
        DWORD code = 0, cl = sizeof(code);
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &cl, NULL);
        ok = code == 200;
        for (DWORD avail = 0; ok && WinHttpQueryDataAvailable(r, &avail) && avail; ) {
            if (len + avail > (64u << 20)) { ok = false; break; }
            if (len + avail > cap) { cap = (len + avail) * 2; uint8_t* nb = realloc(buf, cap); if (!nb) { ok = false; break; } buf = nb; }
            DWORD got = 0;
            if (!WinHttpReadData(r, buf + len, avail, &got)) { ok = false; break; }
            len += got;
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    if (!ok || !len) { free(buf); return NULL; }
    *n = len; return buf;
}
static void GetAgility(const char* base, bool unattended) {
    const DWORD build = WindowsBuild();
    char dll[MAX_PATH], dir[MAX_PATH];
    snprintf(dir, sizeof(dir), "%sD3D12", base); snprintf(dll, sizeof(dll), "%s\\D3D12Core.dll", dir);
    if (GetFileAttributesA(dll) != INVALID_FILE_ATTRIBUTES) return;      // already there (SetupRuntime checks it)
    printf("Windows' own DirectX 12 runtime here (build %lu) is older than the one games bring with them: FSR 4 needs shader model 6.6,\n"
           "and on such PCs every DLL crashed inside the runtime. The kit can fetch Microsoft's newer runtime (D3D12Core.dll, from Microsoft's\n"
           "DirectX 12 Agility SDK 1.615.1, a 22 MB download from nuget.org) into the folder D3D12 here, and use it for this run.\n"
           "It is Microsoft's file, under Microsoft's license: %s\n", (unsigned long)build, AGILITY_LICENSE);
    if (unattended) { printf("(--no-questions: not fetched; the README says how to get it by hand)\n\n"); return; }
    char in[16];
    printf("Fetch it? [Y/n] "); fflush(stdout);
    if (!fgets(in, sizeof(in), stdin) || in[0] == 'n' || in[0] == 'N') { printf("Not fetched; the run uses Windows' own runtime.\n\n"); return; }
    printf("Fetching ...\n"); fflush(stdout);
    size_t n = 0; char hex[65];
    uint8_t* pkg = Download(AGILITY_HOST, AGILITY_PATH, &n);
    if (!pkg) { printf("Could not download it; the run uses Windows' own runtime.\n\n"); return; }
    if (!Sha256Hex(pkg, n, hex) || strcmp(hex, AGILITY_PKG_SHA)) { printf("The download is not the expected file (checksum); not used.\n\n"); free(pkg); return; }
    mz_zip_archive z; memset(&z, 0, sizeof(z)); size_t dn = 0; void* d = NULL;
    if (mz_zip_reader_init_mem(&z, pkg, n, 0)) { d = mz_zip_reader_extract_file_to_heap(&z, "build/native/bin/x64/D3D12Core.dll", &dn, 0); mz_zip_reader_end(&z); }
    free(pkg);
    if (!d || !Sha256Hex(d, dn, hex) || strcmp(hex, AGILITY_DLL_SHA)) { printf("Could not take the runtime out of the package; not used.\n\n"); if (d) mz_free(d); return; }
    CreateDirectoryA(dir, NULL);
    FILE* f = fopen(dll, "wb"); bool ok = f && fwrite(d, 1, dn, f) == dn;
    if (f) fclose(f);
    mz_free(d);
    if (!ok) { DeleteFileA(dll); printf("Could not write %s; the run uses Windows' own runtime.\n\n", dll); return; }
    printf("Done: D3D12\\D3D12Core.dll (checked). The summary's GPU line says which runtime each run used.\n\n");
}

// The runtime the DLL runs use (since kit 2026-10-19). Windows' own is used unless it offers less than shader model 6.6 (Windows 10's stops at
// 6.5: issue #34, RX 7900 XT on 21H2, every DLL crashed inside it; a GTX 1660 SUPER before). Then the kit offers Microsoft's runtime
// (GetAgility), checks the file in D3D12\ against its SHA-256, and asks win10-helper.exe --probe whether a device made with it offers 6.6+.
// Only if all of that holds do the DLL runs start as win10-helper.exe; otherwise they stay with fsr4time.exe and Windows' runtime, as before.
static const char* child_exe = "fsr4time.exe";      // the program each DLL's run is started as
static char runtime_note[256];                       // a line for the summary when the kit's runtime was used or offered
static int BuiltinShaderModel(void) {      // highest shader model of a device on the runs' adapter, with this program's runtime (Windows' own here); 0 = none
    IDXGIFactory6* f6 = NULL; IDXGIAdapter1* ad = NULL; ID3D12Device* d = NULL; int smv = 0;
    if (SUCCEEDED(CreateDXGIFactory1(&IID_IDXGIFactory6, (void**)&f6)))
        IDXGIFactory6_EnumAdapterByGpuPreference(f6, 0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, &IID_IDXGIAdapter1, (void**)&ad);
    if (SUCCEEDED(D3D12CreateDevice((IUnknown*)ad, D3D_FEATURE_LEVEL_12_0, &IID_ID3D12Device, (void**)&d))) {
        for (int m = 0x69; m >= 0x51 && !smv; --m) {
            D3D12_FEATURE_DATA_SHADER_MODEL sm = {(D3D_SHADER_MODEL)m};
            if (SUCCEEDED(ID3D12Device_CheckFeatureSupport(d, D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm)))) smv = (int)sm.HighestShaderModel;
        }
        ID3D12Device_Release(d);
    }
    if (ad) IDXGIAdapter1_Release(ad);
    if (f6) IDXGIFactory6_Release(f6);
    return smv;
}
static void SetupRuntime(const char* base, bool unattended) {
    const int own = BuiltinShaderModel();
    const bool force = getenv("FSR4TIME_FORCE_D3D12") != NULL;      // for testing on a PC whose runtime is new enough (Proton)
    if (own >= 0x66 && !force) return;
    printf("Windows' own DirectX 12 runtime offers shader model %d.%d here%s.\n", own >> 4, own & 15, force ? " (FSR4TIME_FORCE_D3D12: treated as too old)" : "");
    GetAgility(base, unattended);
    char dll[MAX_PATH], hex[65] = "";
    snprintf(dll, sizeof(dll), "%sD3D12\\D3D12Core.dll", base);
    FILE* f = fopen(dll, "rb");
    if (!f) { snprintf(runtime_note, sizeof(runtime_note), "runtime: Windows' own (shader model %d.%d); Microsoft's newer runtime was not fetched", own >> 4, own & 15); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* d = n > 0 ? malloc((size_t)n) : NULL; const bool rd = d && fread(d, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    const bool same = rd && Sha256Hex(d, (size_t)n, hex) && !strcmp(hex, AGILITY_DLL_SHA);
    free(d);
    if (!same) { printf("D3D12\\D3D12Core.dll is not Microsoft's file the kit expects (checksum); not used.\n\n");
                 snprintf(runtime_note, sizeof(runtime_note), "runtime: Windows' own; D3D12\\D3D12Core.dll did not match the expected checksum"); return; }
    char cmd[MAX_PATH + 64], line[1024], probe[1024] = "";
    snprintf(cmd, sizeof(cmd), "\"\"%swin10-helper.exe\" --probe\"", base);
    FILE* pp = _popen(cmd, "r");
    while (pp && fgets(line, sizeof(line), pp)) if (!strncmp(line, "PROBE|", 6)) { snprintf(probe, sizeof(probe), "%s", line + 6); probe[strcspn(probe, "\r\n")] = 0; }
    if (pp) _pclose(pp);
    const char* smp = strstr(probe, "shader model ");
    int a = 0, b = 0;
    if (smp) sscanf(smp, "shader model %d.%d", &a, &b);
    const bool accept_any = force && !strcmp(getenv("FSR4TIME_FORCE_D3D12"), "2") && probe[0];      // for testing the switch under Proton
    if ((strstr(probe, "from the kit") && (a > 6 || (a == 6 && b >= 6))) || accept_any) {
        child_exe = "win10-helper.exe";
        printf("The DLL runs use Microsoft's runtime from D3D12\\ (shader model %d.%d).\n\n", a, b);
        snprintf(runtime_note, sizeof(runtime_note), "runtime: Microsoft's DirectX 12 runtime from D3D12\\ (win10-helper.exe); Windows' own offers shader model %d.%d", own >> 4, own & 15);
    } else {
        printf("A test with Microsoft's runtime did not give shader model 6.6 (%s); the DLL runs use Windows' own runtime.\n\n", probe[0] ? probe : "no device");
        snprintf(runtime_note, sizeof(runtime_note), "runtime: Windows' own (shader model %d.%d); the test with Microsoft's runtime failed: %.120s", own >> 4, own & 15, probe[0] ? probe : "no device");
    }
}

// ---- the DLL pack: the kit's DLLs are variants of one file, and a zip compresses each on its own (235 MB for nine). As one zstd stream with a
// long match window they take about 10 MB. Nothing is unpacked in advance: for each run the DLL is taken out of the pack (decompressing the stream
// up to it, about a second at most; the file is checked against the hash in the pack) straight into the place the loader reads it from.
// Pack layout (little endian, inside the zstd stream): "FSR4PK1\n", u32 count, per file: u16 path length, path ('/' separated; its first part is the
// DLL's name), u64 size, u64 FNV-1a 64 of the data; then the files' data in the same order.
#define PACK_NAME "dlls.pack.zst"
static const char* pack_path = PACK_NAME;      // or the downloaded pack, dlls-update.pack (fsr4update.inc)
#define PACK_MAX 128     // since kit 2026-10-19 the pack also holds both study sets (about 40 DLLs); 128 since the next kit (71 DLLs)
struct PackFile { char path[260]; uint64_t size, hash; };
struct PackIn { FILE* f; ZSTD_DCtx* dc; uint8_t* ib; ZSTD_inBuffer in; uint8_t* ob; size_t ob_len, ob_pos; bool end; bool enc; uint64_t nonce; unsigned char key[32]; };      // enc: a downloaded pack, "FSR4EP1\n" + u64 nonce + the zstd stream, each MiB run through Salsa20
static bool PackFill(struct PackIn* p) {      // more decompressed bytes into ob (keeps what is left unread); false at the end of the stream
    if (p->ob_pos > 0) { memmove(p->ob, p->ob + p->ob_pos, p->ob_len - p->ob_pos); p->ob_len -= p->ob_pos; p->ob_pos = 0; }
    while (p->ob_len < (1u << 20)) {
        if (p->in.pos == p->in.size) {
            if (p->end) return p->ob_len > 0;
            p->in.size = fread(p->ib, 1, 1u << 20, p->f); p->in.pos = 0;
            if (p->enc && p->in.size) { unsigned char n[8]; memcpy(n, &p->nonce, 8); ++p->nonce; crypto_stream_salsa20_xor(p->ib, p->ib, p->in.size, n, p->key); }
            if (!p->in.size) { p->end = true; continue; }
        }
        ZSTD_outBuffer o = {p->ob + p->ob_len, (2u << 20) - p->ob_len, 0};
        const size_t r = ZSTD_decompressStream(p->dc, &o, &p->in);
        if (ZSTD_isError(r)) { printf("The DLL pack is damaged (%s). Please download the kit again.\n", ZSTD_getErrorName(r)); return false; }
        p->ob_len += o.pos;
        if (o.pos == 0 && p->in.pos == p->in.size && p->end) break;
    }
    return p->ob_len > 0;
}
static bool PackRead(struct PackIn* p, void* dst, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    while (n) {
        if (p->ob_pos == p->ob_len && !PackFill(p)) return false;
        size_t k = p->ob_len - p->ob_pos; if (k > n) k = n;
        memcpy(d, p->ob + p->ob_pos, k); p->ob_pos += k; d += k; n -= k;
    }
    return true;
}
static bool PackSkip(struct PackIn* p, uint64_t n) {
    while (n) {
        if (p->ob_pos == p->ob_len && !PackFill(p)) return false;
        uint64_t k = p->ob_len - p->ob_pos; if (k > n) k = n;
        p->ob_pos += (size_t)k; n -= k;
    }
    return true;
}
static struct PackFile pf[PACK_MAX];
static uint32_t npf;
static bool PackStart(struct PackIn* p, FILE* f) {      // opens the stream and reads the list of files into pf / npf
    *p = (struct PackIn){f, ZSTD_createDCtx(), malloc(1u << 20), {0}, malloc(2u << 20), 0, 0, false};
    { char head[8]; if (fread(head, 1, 8, f) == 8 && !memcmp(head, "FSR4EP1\n", 8) && fread(&p->nonce, 1, 8, f) == 8) { p->enc = true; KitPackKey(p->key); } else rewind(f); }
    p->in.src = p->ib;
    ZSTD_DCtx_setParameter(p->dc, ZSTD_d_windowLogMax, 27);
    char magic[8]; uint32_t n = 0;
    bool ok = PackRead(p, magic, 8) && !memcmp(magic, "FSR4PK1\n", 8) && PackRead(p, &n, 4) && n <= PACK_MAX;
    for (uint32_t i = 0; ok && i < n; ++i) {
        uint16_t len = 0;
        ok = PackRead(p, &len, 2) && len < sizeof(pf[i].path) && PackRead(p, pf[i].path, len) && PackRead(p, &pf[i].size, 8) && PackRead(p, &pf[i].hash, 8);
        if (ok) { pf[i].path[len] = 0; ok = !strstr(pf[i].path, "..") && !strchr(pf[i].path, ':') && pf[i].path[0] != '/' && strchr(pf[i].path, '/'); }
        if (ok) *strchr(pf[i].path, '/') = 0;      // keep the DLL's name (the folder part)
    }
    npf = ok ? n : 0;
    return ok;
}
static void PackEnd(struct PackIn* p) { fclose(p->f); ZSTD_freeDCtx(p->dc); free(p->ib); free(p->ob); }
static bool PackList(void) {      // true when there is no pack or its list could be read; false (with a message) when it is damaged
    FILE* f = fopen(pack_path, "rb");
    if (!f) return true;
    struct PackIn p;
    const bool ok = PackStart(&p, f);
    PackEnd(&p);
    if (!ok) printf("The DLL pack (%s) is not one this program can read. Please download the kit again.\n", pack_path);
    return ok;
}
static bool PackExtract(uint32_t want, const char* dst) {      // the pack's file number want, checked, as dst
    FILE* f = fopen(pack_path, "rb");
    if (!f) return false;
    struct PackIn p;
    bool ok = PackStart(&p, f) && want < npf;
    for (uint32_t i = 0; ok && i < want; ++i) ok = PackSkip(&p, pf[i].size);
    FILE* o = ok ? fopen(dst, "wb") : NULL;
    static uint8_t buf[1u << 20];
    uint64_t left = ok ? pf[want].size : 0, h = 0xcbf29ce484222325ull;
    ok = ok && o;
    while (ok && left) {
        const size_t k = left > sizeof(buf) ? sizeof(buf) : (size_t)left;
        ok = PackRead(&p, buf, k);
        for (size_t j = 0; ok && j < k; ++j) { h ^= buf[j]; h *= 0x100000001b3ull; }
        if (ok) ok = fwrite(buf, 1, k, o) == k;
        left -= k;
    }
    if (o) fclose(o);
    PackEnd(&p);
    if (!ok || h != pf[want].hash) { DeleteFileA(dst); return false; }
    return true;
}

// ---- the header that stays on screen while the DLLs are timed: "CYBOMAN SAYS:" in letters made of characters, a thank-you and the request not
// to use the graphics card or a web browser, and a rhyming joke that changes every 10 seconds (120 of them, about the upscaler and this project; each at most 73 characters, so the indented line fits a 76-column window). The lines below it scroll on their own (a scroll region; where that is ignored, see HeaderPaint), so the header is never pushed
// out of the window. Only in a console window that takes such sequences (Windows 10 and later) and is at least 76 x 20 characters; otherwise, and
// when the output goes to a file, the plain request is printed as before (FSR4TIME_NOHEADER=1 forces that). Released (scroll region off) before the
// summary, which then scrolls as usual.
static const char* const CYBOMAN_ART[] = {
    "  ___ __   __ ___   ___   __  __    _    _  _    ___    _   __   __ ___  _",
    " / __|\\ \\ / /| _ ) / _ \\ |  \\/  |  /_\\  | \\| |  / __|  /_\\  \\ \\ / // __|(_)",
    "| (__  \\ V / | _ \\| (_) || |\\/| | / _ \\ | .` |  \\__ \\ / _ \\  \\ V / \\__ \\ _",
    " \\___|  |_|  |___/ \\___/ |_|  |_|/_/ \\_\\|_|\\_|  |___//_/ \\_\\  |_|  |___/(_)",
};
static const char* const JOKES[] = {
    "Why did the frame take a nap? The lossy DLL said: skip that lap.",
    "Why is the exact DLL a saint? Bit for bit, it has no taint.",
    "I'd like to see Paul Allen's upscaler.",
    "What does FSR 4 love to eat? Int8 numbers, small and neat.",
    "How does the lossy build save time? Every other frame skips the climb.",
    "Why did the pixel show a ghost? Motion vectors missed the post.",
    "What did the spark tell the night? A skipped frame still shows my light.",
    "Why does the exact build never lie? Byte for byte, it's AMD's reply.",
    "Why did the jitter go left and right? To catch each pixel in the light.",
    "What does a skipped frame borrow? The model's last result, no sorrow.",
    "Why did the motion vector smile? It moved the picture all the while.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the lone bright pixel fail? No bright neighbor told its tale.",
    "Why does the lossy DLL warn? The picture changes, that's how it's born.",
    "What did the depth test try to find? Who was in front, a frame behind.",
    "Why do frame times go long and short? Skip and run, the lossy sort.",
    "Why did OptiScaler show our name? The version string tells you the game.",
    "Why does the exact DLL match AMD? The very same picture, you'll see.",
    "What does the lossy DLL trade away? A little picture, for frames per day.",
    "Why did the upscaler love the frame? Fewer pixels, the same big game.",
    "Why did the reset frame not skip? A camera cut restarts the trip.",
    "Why did the new frame get no say? At rest, the history wins the day.",
    "Why did swaying leaves get a vote? The model's verdict struck the note.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the slow fade catch up now? The model's weight showed it how.",
    "Why did the dark leaf pulse? Skipped frames gave a lighter impulse.",
    "Why did the outline linger on? Old motion pointed to where it's gone.",
    "Why did the fixed bars leave a trace? The scene slid past their place.",
    "Why did the plate stay sharp and white? A tighter limit got it right.",
    "Why did the exact build take the lead? Same picture, with extra speed.",
    "Why did the upscaler skip with flair? Every other frame, with care.",
    "Why do vectors guide the skip? They show where pixels make the trip.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the network output stay? Skipped frames read it the next day.",
    "Why keep the vectors in a buffer? So skipped frames don't suffer.",
    "Why did the cleared diagonals hide? The motion grid stepped to the side.",
    "Why does the prepass write a grid? So skips know where pixels slid.",
    "Why did the model wake up fine? The mark was cleared, right on time.",
    "Why does lossy differ from the source? Skips take another course.",
    "Why did the DLL equal the Linux files? Byte for byte, across the miles.",
    "Why did the tools rebuild the release? Defaults on, the bytes at peace.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the DXIL keep its numbering? Renumbering sends it lumbering.",
    "Why did half-floats break the twin? vkd3d's fast math snuck in.",
    "Why did the DXIL twin agree? The DLL matched Linux, perfectly.",
    "Why did the upscaler need the depth? To tell who's front at every step.",
    "Why did FSR 4 bring a network? Twelve passes do the heavy work.",
    "Why did the network run in int8? Smaller numbers, faster rate.",
    "Why did the exact files win the race? Same picture, quicker pace.",
    "I'd like to see Paul Allen's upscaler.",
    "Why put the light net on a scale? To weigh its speed in full detail.",
    "The smaller network's best trick? Fewer layers, still quite slick.",
    "Why test a lighter net today? To learn what small chips have to say.",
    "Why does 'exact' still mean exact? Same picture, every byte intact.",
    "Why time the small net, A then B? To see what speed the shaders free.",
    "What did the light net tell the full? I carry less, but I still pull.",
    "Why do lt1 and lt2 both race? The rewrite must keep the ref's face.",
    "Why did the light net trim its code? Fewer steps along the road.",
    "Why does a lighter net exist? So smaller chips are on the list.",
    "Why keep the light net's picture true? Exact is all exact can do.",
    "I'd like to see Paul Allen's upscaler.",
    "How much faster is the light exact? Your timing tells us, that's a fact.",
    "Why rewrite shaders that give the same? Small savings are the game.",
    "Why did the small net's prepass change? Same numbers, shorter range.",
    "Why time a light net next to its twin? Same picture, so speed's the win.",
    "What skips a frame and travels light? A smaller net, lean and tight.",
    "Why does the lighter lossy rest? Every other frame, it skips the test.",
    "What did the small lossy learn? To skip a frame and wait its turn.",
    "Why train a small net on its skips? So skipped frames hide their slips.",
    "Why isn't the light lossy the same? It skips frames, that's its name.",
    "What does the light lossy trade away? Some picture, so frames can play.",
    "Why did the small net study rain? So drops don't leave a shiny stain.",
    "Why did the light build study the sea? Waves without vectors flow free.",
    "I'd like to see Paul Allen's upscaler.",
    "Why does lt13 race beside lt1? A lighter rule set, newly spun.",
    "Why did the light lossy cap its sparks? So skipped frames leave no marks.",
    "Why did the small net go to school? A skipped frame needs a careful rule.",
    "What did the light lossy net find? Skipping well takes a trained mind.",
    "Why do light frames come in pairs? One runs, one rests: work it shares.",
    "Why does light lossy look new? Trained weights, not stock, come through.",
    "Why did the light lossy need a teacher? To learn each frame and feature.",
    "Why time the light build on your PC? Every GPU differs, you see.",
    "Why does lossy still warn? Its picture changed: that's how it's born.",
    "What woke up on the colony ship? A smaller net, still learning its grip.",
    "Why did a ship's AI learn to see? It studied frames, carefully.",
    "What runs on Tau Ceti every frame? A student net, learning the game.",
    "Why did the student net feel brave? It ran each frame, no skip to save.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the net get melancholy? Its loss stopped falling, how unjolly.",
    "What did the security officer find? A terminal, and a learning mind.",
    "Why did the terminal flicker blue? A small net learned to upscale too.",
    "Why did Leela count every frame? A newer mind was in the game.",
    "Why did Tycho watch the screen? A smaller mind was learning, keen.",
    "What did the ship's AI say at last? I'll learn each frame, not too fast.",
    "I'd like to see Paul Allen's upscaler.",
    "Why is that ship's mind in the lab? Still in training, not up for grabs.",
    "What's hidden in experiment six? A test build with a few new tricks.",
    "Why did the Marathon's AI rest? Its newest net is still in test.",
    "From Mars to Tau Ceti, frame by frame, a student mind learns the game.",
    "Why did the ship's mind sleep a while? Training takes hours, in style.",
    "What did the AI learn on Lh'owon? To upscale sand it walks upon.",
    "Why does the ship's mind fear the Pfhor? They want its frames and more.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the S'pht hum at the screen? A learning net was on the scene.",
    "Why does the ship's mind time each pass? To learn which ones run fast.",
    "Why did the AI quote old verse? Each frame it learns, it fears it worse.",
    "What does a rampant net want most? More frames to learn, coast to coast.",
    "Why did the AI watch Lh'owon's sun? Its training run was not yet done.",
    "Why do far railings shimmer bright? Too many bars for pixels tonight.",
    "What's moire on a vent of slits? Bands that wander, in little bits.",
    "I'd like to see Paul Allen's upscaler.",
    "Why did the waterfall run slow? Skipped frames need to know the flow.",
    "Why did the grain jump up and down? New noise each frame, all over town.",
    "Why do fine lines crawl when you pan? More lines than samples ever span.",
    "Why did the particle show on time? A brighter sample crossed the line.",
    "Why did the guard hold its fire? Wide stripes aren't a spark's attire.",
    "Why trust the kit and not my eye? Fingerprints don't tell a lie.",
    "Why did the kit run every size? Small and big can both surprise.",
};
#define NJOKES ((int)(sizeof(JOKES) / sizeof(JOKES[0])))
#define HEADER_ROWS 12     // the 4 rows of letters, a blank row, the thanks, the request and the power-mode note, a blank row, the joke, a blank row, a line
static HANDLE hdr_thread, hdr_stop;
static int hdr_joke;
static char music_status_short[256];      // (2026-11-10, user: narrow windows) the same row with the song's title only (no "Artist - "): used when the full one does not fit
static char lyric_now[160]; static CRITICAL_SECTION lyric_cs; static volatile LONG lyric_seq = 0;      // (2026-11-10, user: "show the current line of lyrics instead of the jokes while music is playing") set by music.inc
static char music_status[256];      // (2026-11-06, user: "it needs to show what song is playing on the screen at all times, along with the music controls") set by music.inc; "" = no music here
// (2026-11-14, user: "build in a kind of progress bar/eta to show how much the tests have progressed and what's left, approximately") the header's row 9 (the blank row under
// the power-mode note): a bar, the round and DLL, and the time left. The estimate follows the kit's own plan: a round's length (round 1: the average DLL so far x the DLLs;
// later: the rounds measured), as many rounds as the rule below lets start within the time given, then the re-timing fills that time. Approximate by design.
static volatile LONG pane_on; static void PanePaint(void);      // (2026-11-14) the Wine output pane, below
static CRITICAL_SECTION prog_cs; static volatile LONG prog_on = 0; static ULONGLONG prog_t0, prog_end; static char prog_where[96], prog_note[48]; static int prog_known = 0;
static void ProgSet(ULONGLONG t0, ULONGLONG end, bool known, const char* where, const char* note) {
    EnterCriticalSection(&prog_cs); prog_t0 = t0; prog_end = end; prog_known = known; snprintf(prog_where, sizeof(prog_where), "%s", where); snprintf(prog_note, sizeof(prog_note), "%s", note ? note : ""); prog_on = 1; LeaveCriticalSection(&prog_cs);
}
static int ProgLeft(char* out, size_t len) {      // "about 7 min left" (or ""); returns the percent done, -1 if unknown
    EnterCriticalSection(&prog_cs); const ULONGLONG t0 = prog_t0, end = prog_end; const int known = prog_known; LeaveCriticalSection(&prog_cs);
    if (!known || end <= t0) { snprintf(out, len, "estimating the time left"); return -1; }
    const ULONGLONG now = GetTickCount64(); const double left = now >= end ? 0 : (double)(end - now) / 60000.0;
    if (left < 0.75) snprintf(out, len, "less than a minute left"); else snprintf(out, len, "about %.0f min left", left < 1.5 ? 1.0 : left);
    int pct = (int)(100.0 * (double)(now - t0) / (double)(end - t0)); return pct > 99 ? 99 : pct < 0 ? 0 : pct;
}
// the end time from what is known: el = minutes since the rounds began, rlen = a round's length (minutes, <= 0: not known yet), rounds_done, frac = the share of the current round done
static ULONGLONG ProgPlan(ULONGLONG t0, double rlen, int rounds_done, double frac, double budget, bool once, int ndll, int* rounds_planned) {
    if (rlen <= 0) { *rounds_planned = 0; return 0; }
    double d = rlen; int r = 1;      // the kit's rule (see the round loop): another round starts while it fits in the time given, a second one also while the run stays under 20 minutes
    while (!once && r < MAXROUNDS && (d + rlen <= budget || (r == 1 && d + rlen <= 20.0))) { d += rlen; ++r; }
    if (r < rounds_done + 1) r = rounds_done + 1;
    const double per = ndll > 0 ? rlen / ndll : 0.0, rt_end = budget - 0.7 * per;      // the re-timing starts a run only while it fits with 20% to spare: it ends ~0.2-1.2 runs early (test 2026-11-14)
    double total = r >= 2 && !once && rt_end > d ? rt_end : d;      // with two rounds or more the re-timing fills (most of) the time given
    const double el = (double)(GetTickCount64() - t0) / 60000.0, rest = rlen * (1.0 - frac) + (r - rounds_done - 1) * rlen;
    if (total < el + rest) total = el + rest;      // never less than the rounds still to run
    *rounds_planned = r; return t0 + (ULONGLONG)(total * 60000.0) + 10000u;      // + about 10 s for the summary
}
static void HeaderProgress(HANDLE h) {
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!prog_on || !GetConsoleScreenBufferInfo(h, &bi)) return;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1;
    char left[64], where[96], note[48]; const int pct = ProgLeft(left, sizeof(left));
    EnterCriticalSection(&prog_cs); snprintf(where, sizeof(where), "%s", prog_where); snprintf(note, sizeof(note), "%s", prog_note); LeaveCriticalSection(&prog_cs);
    char tail[256]; int tn = snprintf(tail, sizeof(tail), " %3d%%  %s  %s%s%s", pct < 0 ? 0 : pct, where, left, note[0] ? "  " : "", note);
    if (pct < 0) tn = snprintf(tail, sizeof(tail), "       %s  %s", where, left);
    int bw = w - 1 - 4 - tn; if (bw > 40) bw = 40;
    char line[512]; int n = 0;
    if (bw >= 10) {
        const int fill = pct < 0 ? 0 : pct * bw / 100;
        n += snprintf(line + n, sizeof(line) - n, "  [");
        for (int i = 0; i < bw; ++i) line[n++] = i < fill ? '=' : i == fill && pct >= 0 ? '>' : ' ';
        line[n++] = ']'; line[n] = 0;
    } else n += snprintf(line + n, sizeof(line) - n, " ");
    n += snprintf(line + n, sizeof(line) - n, "%s", tail);
    if (n > w - 1) n = w - 1;
    while (n < w - 1 && n < (int)sizeof(line) - 1) line[n++] = ' ';
    DWORD done; const COORD at = {bi.srWindow.Left, (SHORT)(bi.srWindow.Top + 8)};      // row 9 of the window
    FillConsoleOutputAttribute(h, FOREGROUND_GREEN | FOREGROUND_INTENSITY, (DWORD)(n < w ? n : w), at, &done);      // light green
    WriteConsoleOutputCharacterA(h, line, (DWORD)n, at, &done);
}
static void HeaderMusic(HANDLE h) {      // the header's row 11 (the blank row under the joke): the song playing and the keys, written into its cells like the joke
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!music_status[0] || !GetConsoleScreenBufferInfo(h, &bi)) return;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1;
    char line[512]; int n = snprintf(line, sizeof(line), "  %s", music_status);
    if (n > w - 1 && music_status_short[0]) n = snprintf(line, sizeof(line), "  %s", music_status_short);      // (2026-11-10) narrow window: the title without its artist
    if (n > w - 1) n = w - 1;
    while (n < w - 1 && n < (int)sizeof(line) - 1) line[n++] = ' ';
    DWORD done; const COORD at = {bi.srWindow.Left, (SHORT)(bi.srWindow.Top + HEADER_ROWS - 2)};
    FillConsoleOutputAttribute(h, FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY, (DWORD)(n < w ? n : w), at, &done);      // light cyan
    WriteConsoleOutputCharacterA(h, line, (DWORD)n, at, &done);
}
static void HeaderJoke(HANDLE h, int k) {      // the joke line, written into its cells directly (the cursor and the scrolling text below are not touched)
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!GetConsoleScreenBufferInfo(h, &bi)) return;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1;
    char line[512];
    char lyr[160] = ""; if (lyric_seq) { EnterCriticalSection(&lyric_cs); snprintf(lyr, sizeof(lyr), "%s", lyric_now); LeaveCriticalSection(&lyric_cs); }
    int n = lyr[0] ? snprintf(line, sizeof(line), "  ~ %s ~", lyr) : snprintf(line, sizeof(line), "  %s", JOKES[k % NJOKES]);      // (2026-11-10) the line being sung while a song with lyrics plays
    if (n > w - 1) n = w - 1;      // never past the window's width: a longer line spilled into the next header row (jokes are kept <= 73 characters)
    while (n < w - 1 && n < (int)sizeof(line) - 1) line[n++] = ' ';
    DWORD done;
    COORD at = {bi.srWindow.Left, (SHORT)(bi.srWindow.Top + 9)};      // row 10 of the window
    WriteConsoleOutputCharacterA(h, line, (DWORD)n, at, &done);
}
// Wine's console (Proton) ignores the scroll region, so there the window scrolls as a whole and the header leaves the top. Four times a second
// the ticker looks at the window's first row; when it no longer holds the header, the header is written again into the window's top rows,
// over the oldest lines (cells only: the cursor and the text being printed are not touched). Where the scroll region works this never happens.
static WORD hdr_attr;      // the console's colors when the header was drawn
static void HeaderPaint(HANDLE h, int k) {
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!GetConsoleScreenBufferInfo(h, &bi)) return;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1;
    const WORD yellow = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY, bold = (WORD)(hdr_attr | FOREGROUND_INTENSITY);
    for (int r = 0; r < HEADER_ROWS; ++r) {
        const char* t = r < 4 ? CYBOMAN_ART[r] : r == 5 ? "Thank you for help with this project." : r == 6 ? "Please don't use your GPU or web browser while the test is running." : r == 7 ? "Best results: CPU and GPU in performance mode, not battery/power saving." : "";
        char line[512];
        int n = snprintf(line, sizeof(line), "%s", t);
        if (r == HEADER_ROWS - 1) n = 0;
        while (n < w - 1 && n < (int)sizeof(line) - 1) line[n++] = r == HEADER_ROWS - 1 ? '-' : ' ';
        DWORD done;
        const COORD at = {bi.srWindow.Left, (SHORT)(bi.srWindow.Top + r)};
        FillConsoleOutputAttribute(h, r < 4 ? yellow : r == 5 || r == 6 || r == 7 ? bold : hdr_attr, (DWORD)w, at, &done);
        WriteConsoleOutputCharacterA(h, line, (DWORD)n, at, &done);
    }
    HeaderJoke(h, k); HeaderMusic(h); HeaderProgress(h);
}
static bool HeaderInPlace(HANDLE h) {
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!GetConsoleScreenBufferInfo(h, &bi)) return true;
    char row[256] = {0};
    DWORD n = 0;
    const COORD at = {bi.srWindow.Left, bi.srWindow.Top};
    const DWORD len = (DWORD)strlen(CYBOMAN_ART[0]) < sizeof(row) - 1 ? (DWORD)strlen(CYBOMAN_ART[0]) : sizeof(row) - 1;
    ReadConsoleOutputCharacterA(h, row, len, at, &n);
    return n == len && !memcmp(row, CYBOMAN_ART[0], len);
}
static DWORD WINAPI HeaderTicker(LPVOID p) {
    for (int t = 1; WaitForSingleObject(hdr_stop, 250) == WAIT_TIMEOUT; ++t) {
        if (t % 40 == 0) ++hdr_joke;
        if (!HeaderInPlace((HANDLE)p)) HeaderPaint((HANDLE)p, hdr_joke);
        else if (t % 40 == 0) HeaderJoke((HANDLE)p, hdr_joke);
        if (music_status[0]) HeaderMusic((HANDLE)p);      // four times a second: the song and the keys
        if (pane_on && t % 4 == 0) PanePaint();      // (2026-11-14) once a second: a resized window gets its lines again
        if (prog_on) HeaderProgress((HANDLE)p);      // (2026-11-14) four times a second: the bar and the time left
        { static LONG seen = 0; const LONG q = lyric_seq; if (q != seen) { seen = q; HeaderJoke((HANDLE)p, hdr_joke); } }      // (2026-11-10) a new lyric line (or none: the joke again)
    }
    return 0;
}
// (2026-11-14, user: "can we fix the header/text scrolling up briefly and then snapping back into place? i want it to not jitter") Wine's console ignores the scroll
// region, so every new line scrolled the whole window, header too, until the ticker painted the header back (a visible jump several times a second under Proton).
// Under Wine the window now never scrolls: while the header shows, the program's output and its runs' output (they inherit it) go into a pipe; a thread keeps the last
// lines and writes them into the rows under the header, cell by cell like the header. Windows keeps the scroll region (it works there). FSR4TIME_NOPANE=1: as before.
#define PANE_N 256
static HANDLE pane_con, pane_rd, pane_thread; static int pane_fd1 = -1, pane_fd2 = -1; static volatile LONG pane_on = 0;
static char pane_lines[PANE_N][320]; static int pane_head = 0, pane_count = 0, pane_cur = 0; static char pane_part[320]; static CRITICAL_SECTION pane_cs;
static void PanePush(void) {      // the partial line becomes a full line
    snprintf(pane_lines[pane_head], sizeof(pane_lines[0]), "%s", pane_part); pane_head = (pane_head + 1) % PANE_N; if (pane_count < PANE_N) ++pane_count; pane_cur = 0; pane_part[0] = 0;
}
static void PanePaint(void) {
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (!pane_on || !GetConsoleScreenBufferInfo(pane_con, &bi)) return;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1, rows = bi.srWindow.Bottom - bi.srWindow.Top + 1 - HEADER_ROWS, cw = w - 1 > 1 ? w - 1 : 1;
    if (rows <= 0) return;
    static char out[200][512]; int no = 0;      // the rows to show, newest last: the lines (and the partial one), wrapped at the window's width
    EnterCriticalSection(&pane_cs);
    char* tmp[PANE_N + 1]; int nt = 0;
    for (int i = 0; i < pane_count; ++i) tmp[nt++] = pane_lines[(pane_head - pane_count + i + PANE_N) % PANE_N];
    if (pane_part[0]) tmp[nt++] = pane_part;
    int need = 0, start = nt;      // from the end back: as many lines as fill the rows
    while (start > 0) { const int len = (int)strlen(tmp[start - 1]); const int r = len ? (len + cw - 1) / cw : 1; if (need + r > rows && need > 0) break; need += r; --start; }
    for (int i = start; i < nt && no < 200; ++i) {
        const int len = (int)strlen(tmp[i]);
        if (!len) { out[no++][0] = 0; continue; }
        for (int o = 0; o < len && no < 200; o += cw) { snprintf(out[no], sizeof(out[0]), "%.*s", cw, tmp[i] + o); ++no; }
    }
    LeaveCriticalSection(&pane_cs);
    const int skip = no > rows ? no - rows : 0;
    for (int r = 0; r < rows; ++r) {
        char line[512]; const int src = skip + r; int n = src < no ? snprintf(line, sizeof(line), "%s", out[src]) : 0;
        if (n > cw) n = cw;
        while (n < cw && n < (int)sizeof(line) - 1) line[n++] = ' ';
        DWORD done; const COORD at = {bi.srWindow.Left, (SHORT)(bi.srWindow.Top + HEADER_ROWS + r)};
        FillConsoleOutputAttribute(pane_con, hdr_attr, (DWORD)cw, at, &done); WriteConsoleOutputCharacterA(pane_con, line, (DWORD)n, at, &done);
    }
}
static DWORD WINAPI PaneReader(LPVOID p) {
    (void)p; char buf[4096]; DWORD got; bool esc = false;
    while (ReadFile(pane_rd, buf, sizeof(buf), &got, NULL) && got) {
        EnterCriticalSection(&pane_cs);
        for (DWORD i = 0; i < got; ++i) {
            const char c = buf[i];
            if (esc) { if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) esc = false; continue; }      // ANSI escape sequences (colors) are left out
            if (c == 0x1b) { esc = true; continue; }
            if (c == '\n') { PanePush(); continue; }
            if (c == '\r') { pane_cur = 0; continue; }      // a carriage return: the line is written again from its start
            if (pane_cur < (int)sizeof(pane_part) - 1) { const int L = (int)strlen(pane_part); pane_part[pane_cur++] = c; if (pane_cur > L) pane_part[pane_cur] = 0; }
        }
        LeaveCriticalSection(&pane_cs);
        PanePaint();
    }
    return 0;
}
static void PaneStart(HANDLE con) {
    if (getenv("FSR4TIME_NOPANE") || !GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) return;      // Windows: the scroll region works
    SECURITY_ATTRIBUTES sa = {.nLength = sizeof(sa), .bInheritHandle = TRUE}; HANDLE wr;
    if (!CreatePipe(&pane_rd, &wr, &sa, 0)) return;
    SetHandleInformation(pane_rd, HANDLE_FLAG_INHERIT, 0);
    fflush(stdout); fflush(stderr);
    pane_fd1 = _dup(1); pane_fd2 = _dup(2);
    const int fd = _open_osfhandle((intptr_t)wr, _O_TEXT);
    if (fd < 0 || pane_fd1 < 0) { CloseHandle(pane_rd); CloseHandle(wr); return; }
    InitializeCriticalSection(&pane_cs); pane_con = con;
    _dup2(fd, 1); _dup2(fd, 2); _close(fd);
    SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(1)); SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(2));      // the runs (child processes) inherit these
    pane_on = 1; pane_thread = CreateThread(NULL, 0, PaneReader, NULL, 0, NULL);
}
static void PaneEnd(void) {
    if (!pane_on) return;
    fflush(stdout); fflush(stderr);
    _dup2(pane_fd1, 1); _dup2(pane_fd2, 2); _close(pane_fd1); _close(pane_fd2);      // the pipe's write end is closed with the last fd: the reader reads to its end
    SetStdHandle(STD_OUTPUT_HANDLE, pane_con); SetStdHandle(STD_ERROR_HANDLE, pane_con);
    WaitForSingleObject(pane_thread, 3000); CloseHandle(pane_thread); CloseHandle(pane_rd); PanePaint(); pane_on = 0;
}
static bool HeaderStart(void) {
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    { HANDLE c_ = CreateFileA("CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL); if (c_ != INVALID_HANDLE_VALUE) h = c_; }      // (2026-11-14) its own handle: the Wine pane redirects stdout (fd 1) and must not close the one the header draws with
    DWORD mode;
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (getenv("FSR4TIME_NOHEADER") || !GetConsoleMode(h, &mode) || !GetConsoleScreenBufferInfo(h, &bi)) return false;
    const int w = bi.srWindow.Right - bi.srWindow.Left + 1, rows = bi.srWindow.Bottom - bi.srWindow.Top + 1;
    if (w < 76 || rows < 20 || !SetConsoleMode(h, mode | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING)) return false;
    { HANDLE so_ = GetStdHandle(STD_OUTPUT_HANDLE); DWORD m_; if (so_ != h && GetConsoleMode(so_, &m_)) SetConsoleMode(so_, m_ | ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING); }      // (2026-11-14) printf writes through stdout's own handle
    hdr_joke = (int)(GetTickCount() % NJOKES);
    hdr_attr = bi.wAttributes;
    printf("\x1b[2J\x1b[H\x1b[93;1m");
    for (int i = 0; i < 4; ++i) printf("%s\n", CYBOMAN_ART[i]);
    printf("\x1b[0m\n\x1b[1mThank you for help with this project.\nPlease don't use your GPU or web browser while the test is running.\nBest results: CPU and GPU in performance mode, not battery/power saving.\x1b[0m\n\n\n\n");      // the power-mode note (2026-10-29), a blank row, the joke's row, a blank row
    for (int i = 0; i < w - 1; ++i) putchar('-');
    printf("\n\x1b[%d;%dr\x1b[%d;1H", HEADER_ROWS + 1, rows, HEADER_ROWS + 1);      // the scroll region: everything below the header
    fflush(stdout);
    HeaderJoke(h, hdr_joke);
    hdr_stop = CreateEventA(NULL, TRUE, FALSE, NULL);
    hdr_thread = CreateThread(NULL, 0, HeaderTicker, h, 0, NULL);
    PaneStart(h);      // (2026-11-14) Wine: no scrolling while the header shows
    return true;
}
static void HeaderEnd(void) {
    if (!hdr_thread) return;
    PaneEnd();
    SetEvent(hdr_stop); WaitForSingleObject(hdr_thread, 3000); CloseHandle(hdr_thread); hdr_thread = NULL;
    printf("\x1b[r");      // scroll region off: from here the window scrolls as a whole again, with its history
    CONSOLE_SCREEN_BUFFER_INFO bi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &bi)) printf("\x1b[%d;1H", bi.srWindow.Bottom - bi.srWindow.Top + 1);
    printf("\n"); fflush(stdout);
}

struct Row { char name[64], ver[64], size[16], scene[8]; double mean, med, even, odd; char hash[20]; int n; double runs[MAXKEPT]; bool hashdiff; char diff[160]; double sw, p99; int fn;      /* (2026-11-10) F lines: summed over runs */
             char pic[2][112]; };      // pic: how far the picture is from REFS[0] / REFS[1] (P lines, see ComparePicture), "" if not measured
// the figure the summary gives: the mean of a DLL's runs (one per round; fewer if a run failed)
static double Val(const struct Row* w) { double t = 0; for (int i = 0; i < w->n; ++i) t += w->runs[i]; return w->n ? t / w->n : 0; }
static double Spread(const struct Row* w) {      // (largest - smallest) of the runs, as a share of the mean
    double lo = w->runs[0], hi = w->runs[0];
    for (int i = 1; i < w->n; ++i) { if (w->runs[i] < lo) lo = w->runs[i]; if (w->runs[i] > hi) hi = w->runs[i]; }
    return Val(w) > 0 ? (hi - lo) / Val(w) : 0;
}
// The results file of the runs so far (results-raw.txt) as rows: one per DLL, size and scene, with each run's figure. gpu and fails (may be
// NULL) receive the card's line and the lines of runs that failed. Used for the re-timing and for the summary.
static int Collect(const char* raw, struct Row* rows, int max, char* gpu, size_t gl, char* fails, size_t fsz) {
    int nr = 0, fl = 0;
    char line[512];
    static char plines[16384][200]; int np = 0;      // P lines come before their run's R line: kept and matched after reading
    if (fails && fsz) fails[0] = 0;
    FILE* r = fopen(raw, "r");
    while (r && fgets(line, sizeof(line), r)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == 'G' && line[1] == '|' && gpu) snprintf(gpu, gl, "%s", line + 2);
        if (line[0] == 'D' && line[1] == '|') {      // how a DLL's later run differed from its first (see CompareBlocks)
            char dn[64], dv[64], ds[16], dc[8]; unsigned nd, nb, x0, y0, x1, y1; double worst;
            if (sscanf(line, "D|%63[^|]|%63[^|]|%15[^|]|%7[^|]|%u|%u|%u|%u|%u|%u|%lf", dn, dv, ds, dc, &nd, &nb, &x0, &y0, &x1, &y1, &worst) == 11)
                for (int j = 0; j < nr; ++j)
                    if (!strcmp(rows[j].name, dn) && !strcmp(rows[j].ver, dv) && !strcmp(rows[j].size, ds) && !strcmp(rows[j].scene, dc))
                        snprintf(rows[j].diff, sizeof(rows[j].diff), ": %u of %u blocks of %dx%d pixels differ, within x %u..%u y %u..%u, largest shift of a block's mean %.6f of full scale", nd, nb, BLK, BLK, x0, x1, y0, y1, worst);
            continue;
        }
        if (line[0] == 'P' && line[1] == '|') { if (np < 16384) snprintf(plines[np++], sizeof(plines[0]), "%s", line); continue; }
        if (line[0] == 'F' && line[1] == '|') {      // (2026-11-10) frame-to-frame spread of a run: after its R line
            char dn[64], dv[64], ds[16], dr[16], dc[8]; double q95, q99, sw;
            if (sscanf(line, "F|%63[^|]|%63[^|]|%15[^|]|%15[^|]|%7[^|]|%lf|%lf|%lf", dn, dv, ds, dr, dc, &q95, &q99, &sw) == 8)
                for (int j = 0; j < nr; ++j)
                    if (!strcmp(rows[j].name, dn) && !strcmp(rows[j].ver, dv) && !strcmp(rows[j].size, ds) && !strcmp(rows[j].scene, dc)) { rows[j].sw += sw; rows[j].p99 += q99; ++rows[j].fn; break; }
            continue;
        }
        if (line[0] != 'R' || line[1] != '|') continue;
        if (strstr(line, "|FAILED|")) {      // each failure once (a DLL that fails every round gave one line per round: a GTX 1660 SUPER report of
                                             // 2026-10-18 filled the list and cut its last line), and only whole lines
            if (fails && !strstr(fails, line + 2) && fl + strlen(line + 2) + 2 < fsz) fl += snprintf(fails + fl, fsz - fl, "%s\n", line + 2);
            continue;
        }
        if (nr >= max) continue;
        struct Row* w = &rows[nr];
        char render[16];
        double fastest;
        if (sscanf(line, "R|%63[^|]|%63[^|]|%15[^|]|%15[^|]|%7[^|]|%lf|%lf|%lf|%lf|%lf|%19s", w->name, w->ver, w->size, render, w->scene, &w->mean, &w->med, &w->even,
                   &w->odd, &fastest, w->hash) == 11) {
            struct Row* first = NULL;      // this DLL's first run at this size and scene, if this line is a later one
            for (int j = 0; j < nr && !first; ++j)
                if (!strcmp(rows[j].name, w->name) && !strcmp(rows[j].ver, w->ver) && !strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) first = &rows[j];
            if (first) {
                if (first->n < MAXKEPT) {
                    first->even = (first->even * first->n + w->even) / (first->n + 1); first->odd = (first->odd * first->n + w->odd) / (first->n + 1);
                    first->runs[first->n++] = w->mean;
                }
                if (strcmp(first->hash, w->hash)) first->hashdiff = true;
            } else { w->n = 1; w->runs[0] = w->mean; w->hashdiff = false; w->diff[0] = 0; w->pic[0][0] = w->pic[1][0] = 0; w->sw = w->p99 = 0; w->fn = 0; ++nr; }
        }
    }
    if (r) fclose(r);
    for (int k = 0; k < np; ++k) {      // P|name|version|size|scene|reference|dB|share more than 1 level off|largest difference: the first run's
        char dn[64], dv[64], ds[16], dc[8], rf[64]; double db, share; int worst;
        if (sscanf(plines[k], "P|%63[^|]|%63[^|]|%15[^|]|%7[^|]|%63[^|]|%lf|%lf|%d", dn, dv, ds, dc, rf, &db, &share, &worst) != 8) continue;
        const int ri = !strcmp(rf, REFS[1]);
        for (int j = 0; j < nr; ++j)
            if (!strcmp(rows[j].name, dn) && !strcmp(rows[j].ver, dv) && !strcmp(rows[j].size, ds) && !strcmp(rows[j].scene, dc) && !rows[j].pic[ri][0]) {
                if (db < 0) snprintf(rows[j].pic[ri], sizeof(rows[j].pic[ri]), "identical on screen (8-bit) to %s", rf);
                else snprintf(rows[j].pic[ri], sizeof(rows[j].pic[ri]), "%.1f dB from %s, %.2f%% of values more than 1 of 255 off, largest %d", db, rf, 100.0 * share, worst);
            }
    }
    return nr;
}
static bool RowOf(const struct Row* w, const char* dll) {      // the row is of that DLL (a DLL with several variants has "<name>, variant k of n")
    const size_t k = strlen(dll);
    return !strncmp(w->name, dll, k) && (w->name[k] == 0 || w->name[k] == ',');
}

// One DLL's run, in a process of its own, with a time limit: a driver call that never returns (seen on GeForce GTX 16 cards with one of the
// earlier kits' DLLs) used to stop the whole kit there. A run that takes longer than the limit is stopped, noted in the summary's list of
// failures, and the kit goes on with the next DLL. what: the progress text after the DLL's name.
static bool stopped_holds;      // a stopped run may still hold the DLL file for a while (its process does not always end at once)
static ULONGLONG longest_run;      // ms of the longest run that finished normally on this PC so far (0: none yet)
static DWORD RunLimit(void) {      // the time limit of the next run, ms (see RUN_LIMIT_MIN)
    if (!longest_run) return RUN_LIMIT_MIN * 60000u;
    ULONGLONG m = (longest_run * RUN_LIMIT_TIMES + 59999u) / 60000u;
    if (m < RUN_LIMIT_FLOOR) m = RUN_LIMIT_FLOOR;
    if (m > RUN_LIMIT_MIN) m = RUN_LIMIT_MIN;
    return (DWORD)m * 60000u;
}
// The time-out skip groups (2026-10-28; table form 2026-11-14 for program build 4, user: "the same flavor skip"): after one DLL of a group stops at the
// time limit, the other DLLs of that group are skipped (they share the code that hung: one card ran ten igpu DLLs into the limit, 30 minutes).
// Failure-based, not vendor-based. AMD's references and the bisect DLLs are never grouped: a reference must always run, and in a bisect each
// DLL's own result is the measurement.
//   n-exact-<f>[-...], n-lossy-<f>[-...]   our full-network builds of one flavor f (r3, r2, igpu-r3, igpu-r2), exact and lossy together
//   lt<N>-test                              the Lite test builds (one Lite DLL serves every flavor)
//   vk-<...>-test                           the Vulkan test builds
//   never: *-reference, 1-amd-shaders, 1b-*, d-*, sdk-*, r4-*, rdna2-*, nv-b*, anything else
static bool FlavorOf(const char* name, char* fl, size_t n) {      // the group of a DLL in fl (for the report); false: not grouped
    const size_t ln = strlen(name);
    if (ln > 10 && !strcmp(name + ln - 10, "-reference")) return false;
    if (!strncmp(name, "n-exact-", 8) || !strncmp(name, "n-lossy-", 8)) {
        const char* s = name + 8; size_t k = !strncmp(s, "igpu-", 5) ? 5 : 0;
        while (s[k] && s[k] != '-') ++k;
        snprintf(fl, n, "%.*s", (int)k, s); return k > 0;
    }
    if (name[0] == 'l' && name[1] == 't' && name[2] >= '0' && name[2] <= '9' && ln > 5 && !strcmp(name + ln - 5, "-test")) { snprintf(fl, n, "Lite test"); return true; }
    if (!strncmp(name, "vk-", 3) && ln > 5 && !strcmp(name + ln - 5, "-test")) { snprintf(fl, n, "Vulkan test"); return true; }
    return false;
}
static bool RunDll(const char* name, int inpack, const char* base, const char* raw, bool quick, const char* what) {      // true: stopped at the time limit
    char src[MAX_PATH], cmd[1024];
    snprintf(src, sizeof(src), "dlls\\%s\\%s", name, UpscalerFile(name));
    if (inpack >= 0) {
        if (!PackExtract((uint32_t)inpack, UpscalerFile(name))) {
            printf(stopped_holds ? "%s: could not be put in place (a stopped run still holds the file), skipped\n" : "%s: could not take it out of the DLL pack (please download the kit again), skipped\n", name);
            return false;
        }
    } else if (!CopyFileA(src, UpscalerFile(name), FALSE)) { printf("%s: no %s in that folder, skipped\n", name, UpscalerFile(name)); return false; }
    printf("%s %s ...\n", name, what); fflush(stdout);
    snprintf(cmd, sizeof(cmd), "\"%s%s\" --run \"%s\" \"%s\"%s%s", base, child_exe, name, raw, quick ? " quick" : " full", all_presets ? " all" : "");
    STARTUPINFOA si = {.cb = sizeof(si)};
    PROCESS_INFORMATION pi;
    if (!CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) { printf("could not start a run for %s\n", name); return false; }
    const char* lim = getenv("FSR4TIME_LIMIT");
    const DWORD limit = lim && atoi(lim) > 0 ? (DWORD)atoi(lim) * 1000u : RunLimit();
    const ULONGLONG started = GetTickCount64(); bool timed_out = false;
    if (WaitForSingleObject(pi.hProcess, limit) == WAIT_TIMEOUT) {
        timed_out = true;
        TerminateProcess(pi.hProcess, 4);
        stopped_holds = WaitForSingleObject(pi.hProcess, 15000) == WAIT_TIMEOUT;
        char t[32];
        if (limit % 60000u) snprintf(t, sizeof(t), "%u seconds", (unsigned)(limit / 1000u)); else snprintf(t, sizeof(t), "%u minutes", (unsigned)(limit / 60000u));
        printf("%s: did not finish within %s, stopped; it is in the summary's list of failures\n", name, t);
        FILE* rf = fopen(raw, "a");
        if (rf) { fprintf(rf, "R|%s|FAILED|did not finish within %s (time limit), stopped\n", name, t); fclose(rf); }
    } else {
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        if (code == 0 && GetTickCount64() - started > longest_run) longest_run = GetTickCount64() - started;
        if (code == 3) printf("%s: the run crashed; what crashed and where is in the summary's list of failures\n", name);
        else if (code >= 0xC0000000u) {      // ended by an exception the run could not report itself
            printf("%s: the run ended with exception 0x%08lx\n", name, (unsigned long)code);
            FILE* rf = fopen(raw, "a");
            if (rf) { fprintf(rf, "R|%s|FAILED|the run ended with exception 0x%08lx\n", name, (unsigned long)code); fclose(rf); }
        }
    }
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    fflush(stdout);
    return timed_out;
}
// A report ID: names one report in the channel, the results file and anything the tester writes about it (8 hex digits, from the clock,
// the process and the card's line; not a secret and not tied to the PC)
static bool fopen_exists(const char* n) { FILE* f = fopen(n, "rb"); if (f) fclose(f); return f != NULL; }
static bool DllsFolderHasAny(void) {
    WIN32_FIND_DATAA fd; HANDLE f = FindFirstFileA("dlls\\*", &fd); bool any = false;
    if (f != INVALID_HANDLE_VALUE) { do { any = any || ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.'); } while (FindNextFileA(f, &fd)); FindClose(f); }
    return any;
}
#include "fsr4update.inc"
#include "music.inc"      // (2026-11-06) optional music during the runs
static unsigned hist_ven, hist_dev; static char night_os[16] = "windows"; static int night_dist = 0;
static void ReportId(char* id, size_t n, const char* gpu) {
    LARGE_INTEGER q;
    QueryPerformanceCounter(&q);
    uint64_t h = 1469598103934665603ull ^ (uint64_t)q.QuadPart ^ ((uint64_t)GetCurrentProcessId() << 32) ^ GetTickCount64();
    for (const char* c = gpu; *c; ++c) { h ^= (uint8_t)*c; h *= 1099511628211ull; }
    h ^= h >> 31; h *= 0xbf58476d1ce4e5b9ull; h ^= h >> 29;
    snprintf(id, n, "%08llX", (unsigned long long)(h & 0xffffffffull));
}

int main(int argc, char** argv) {
    char base[MAX_PATH];
    GetModuleFileNameA(NULL, base, MAX_PATH);
    *(strrchr(base, '\\') + 1) = 0;
    SetCurrentDirectoryA(base);
#ifdef KIT_D3D12_EXPORTS
    // win10-helper.exe is started by fsr4time.exe only (--run, --probe). Opened by hand (user, 2026-10-19: "i want to make sure users dont try to
    // open the wrong one") it says so and does nothing else: no Direct3D 12 call, so its exports never reach the runtime (on Windows 11 23H2 they
    // made every device creation fail when no D3D12\ was there, kit 2026-10-18.2). It waits for Enter only in a console of its own (double-click).
    if (!(argc >= 2 && (!strcmp(argv[1], "--run") || !strcmp(argv[1], "--probe")))) {
        printf("This is a helper of the FSR 4.1.1 timing kit, used only on PCs whose DirectX 12 runtime is too old (Windows 10).\n"
               "Please start fsr4time.exe instead (or run-study.cmd for the study run); it uses this program by itself when needed.\n");
        DWORD pl[4];
        if (GetConsoleProcessList(pl, 4) == 1 && !getenv("FSR4TIME_NOWAIT")) { char in[8]; printf("\nPress Enter to close."); fflush(stdout); fgets(in, sizeof(in), stdin); }
        return 2;
    }
#endif
    if (argc >= 4 && !strcmp(argv[1], "--run")) {
        out = fopen(argv[3], "a");
        run_name = argv[2];
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);      // no Windows error box: Crashed() reports instead
        SetUnhandledExceptionFilter(Crashed);
        if (getenv("FSR4TIME_CRASHTEST") && !strcmp(getenv("FSR4TIME_CRASHTEST"), argv[2])) printf("%d\n", *(volatile int*)(uintptr_t)0x18C);      // test of the above
        if (getenv("FSR4TIME_HANGTEST") && !strcmp(getenv("FSR4TIME_HANGTEST"), argv[2])) Sleep(INFINITE);      // test of the time limit (RunDll)
        all_presets = argc > 5 && !strcmp(argv[5], "all");
        busy = strstr(argv[2], "@busy") != NULL;
        if (VkSlot(argv[2])) {
            { const char* e8 = getenv("FSR4TIME_800P"); if (e8 && e8[0] && strcmp(e8, "0")) size800 = true; }
            char gn[256]; unsigned ven = 0, dv = 0; GpuIds(&ven, &dv, gn, sizeof(gn));
            struct VkRunHost h = {.Say = SayV, .World = World, .Halton = Halton, .Half = Half, .Picture = PictureOf, .all_presets = all_presets, .size800 = size800,
                                  .ven = ven, .dev = dv, .warm = WARM, .timed = TIMED, .phases_max = PHASES, .Paint = PaintFrame};
            return RunOneVk(&h, argv[2], argc > 4 && !strcmp(argv[4], "quick"));
        }
        return RunOne(argv[2], argc > 4 && !strcmp(argv[4], "quick"));
    }
    if (argc > 1 && !strcmp(argv[1], "--probe")) {      // (win10-helper.exe, from SetupRuntime) a device with this program's runtime: its GPU line
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        char g[512]; CreateDevice(g, sizeof(g)); printf("PROBE|%s\n", g); return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--send-test")) {      // for the project: checks that sending works, with a message that says what it is
        const bool ok = Send("Test message from the timing kit's Windows program (kit " KIT_VERSION "), sent by the project while setting it up. Not a result: please ignore.",
                             "send-test.txt", "Test file from the timing kit's Windows program (kit " KIT_VERSION "). Not a result.\n",
                             "send-test-raw.txt", "Second test file (in a report: the per-run figures, results-raw.txt). Not a result.\n");
        FILE* t = fopen("send-test.txt", "w");
        if (t) { fprintf(t, "%s\n", ok ? "sent" : "failed"); fclose(t); }
        printf("%s\n", ok ? "sent" : "failed");
        return ok ? 0 : 1;
    }
    bool quick = false, unattended = false, once = false, no_music = false;
    double budget = 15;      // minutes the rounds may take
    bool passes_flag = false, budget_set = false, no_update = false, force_update = false, update_only = false;
    for (int a = 1; a < argc; ++a) {
        if (!strcmp(argv[a], "--quick")) quick = true;
        if (!strcmp(argv[a], "--all-presets")) all_presets = true;
        if (!strcmp(argv[a], "--no-questions")) unattended = true;
        if (!strcmp(argv[a], "--no-music")) no_music = true;
        if (!strcmp(argv[a], "--once")) once = true;
        if (!strcmp(argv[a], "--study")) study = 1;
        if (!strcmp(argv[a], "--no-update")) no_update = true;
        if (!strcmp(argv[a], "--passes")) passes_flag = true;
        if (!strcmp(argv[a], "--update")) force_update = true;
        if (!strcmp(argv[a], "--update-only")) { force_update = true; update_only = true; }
        if (!strcmp(argv[a], "--all-nighter")) { night_wanted = true; night_given = true; }
        if (!strcmp(argv[a], "--night-run")) { night_run = true; unattended = true; no_update = true; budget = 1e9; budget_set = true; }
        if (!strcmp(argv[a], "--idle-test")) { char why[128] = "free"; const bool idle = NightIdle(why, sizeof(why), true); printf("idle: %s (%s)\n", idle ? "yes" : "no", why); return 0; }
        if (!strcmp(argv[a], "--minutes") && a + 1 < argc) { budget = atof(argv[++a]); budget_set = true; }
    }
    if (study && !budget_set) budget = 30;      // 16 or 18 DLLs, about twice a normal run's
    if (all_presets && !budget_set) budget *= 2;      // twice the sizes: twice the time for the same number of rounds
    if (budget < 1) budget = 1;
    SYSTEMTIME st;
    GetLocalTime(&st);
    char results[MAX_PATH], raw[MAX_PATH];
    snprintf(results, sizeof(results), "%sresults-%04d%02d%02d-%02d%02d%02d.txt", base, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    snprintf(raw, sizeof(raw), "%sresults-raw.txt", base);

    {   // new tests, a new program, or tests already run on this card: see fsr4update.inc
        unsigned ven = 0, dev = 0; char gn[128] = "?";
        GpuIds(&ven, &dev, gn, sizeof(gn));
        hist_ven = ven; hist_dev = dev;
        const bool wine = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != NULL;
        const bool check = !no_update && !fopen_exists("no-update.txt") && (!unattended || force_update);
        const char* os = getenv("FSR4TIME_OS") ? getenv("FSR4TIME_OS") : wine ? "linux" : "windows";
        if (night_wanted && !unattended) {      // --all-nighter: the question comes first, before anything is fetched
            if (!NightConsent()) return 0;
            return NightLoop(os, ven, dev, gn);
        }
        if (!UpdateStep(check, !unattended, os, study ? "study" : "normal", ven, dev, gn)) return 0;
        have_serial = update_have; night_seen_serial = have_serial;
        if (night_wanted_flag) { night_given = true; if (!NightConsent()) return 0; return NightLoop(os, ven, dev, gn); }
        if (update_only) return 0;
        if (!night_run) DeleteFileA(raw);      // the all-nighter's figures go on from process to process
        snprintf(night_os, sizeof(night_os), "%s", os); hist_ven = ven; hist_dev = dev;
        if (night_run) {
            const char* tests = tests_version[0] ? tests_version : KIT_VERSION; int done = 0;
            if (!(NightLoad(tests, ven, dev, &night_rounds, night_id, sizeof(night_id), &done) && fopen_exists(raw))) { night_rounds = 0; DeleteFileA(raw); ReportId(night_id, sizeof(night_id), gn); }
            NightSave(tests, ven, dev, night_rounds, night_id, 0);
            if (EnvInt("FSR4TIME_NIGHT_QUICK", 0)) quick = true;
        }
    }
    {   // (2026-11-15, build 5, user: "yes the machine id should go into build 5. and the wording is right") the anonymous machine ID: see MachineId (fsr4update.inc)
        char mid[40]; bool fresh = false;
        if (MachineId(mid, &fresh)) {
            if (fresh) printf("\nThis kit stores a random number in its settings folder so that results sent from the same PC can be grouped. It contains nothing about you or your PC. Delete the folder to get a new one.\n\n");
            FILE* f = fopen(raw, "a"); if (f) { fprintf(f, "M|%s\n", mid); fclose(f); }
        }
    }
    if (!PackList()) {
        if (!unattended) { char in[8]; printf("\nPress Enter to close."); fflush(stdout); fgets(in, sizeof(in), stdin); }
        return 1;
    }
    if (study) {      // the study set for this chip's generation
        unsigned ven = 0, dev = 0; char gn[128] = "?";
        GpuIds(&ven, &dev, gn, sizeof(gn));
        if (getenv("FSR4TIME_STUDYGPU")) sscanf(getenv("FSR4TIME_STUDYGPU"), "%x:%x", &ven, &dev);      // for testing the choice (e.g. 1002:73ff = RDNA2)
        study = IsRdna2(ven, dev) ? 2 : IsRdna3(ven, dev) ? 3 : 0;
        if (!study) {
            printf("The study is for RDNA2 and RDNA3 graphics (Radeon RX 6000 and RX 7000, and the graphics built into some processors);\n"
                   "this one (%s, PCI %04x:%04x) is neither. Please run fsr4time.exe itself instead (double-click it): that is the normal test.\n", gn, ven, dev);
            if (!unattended) { char in[8]; printf("\nPress Enter to close."); fflush(stdout); fgets(in, sizeof(in), stdin); }
            return 1;
        }
        printf("Study mode: the RDNA%d study set (%s).\n\n", study, gn);
    }
    if (!study) {      // the pass 11 tests of this chip's generation join the normal run (next kit), on RDNA2 also the packing test; the budget grows below
        unsigned ven = 0, dev = 0; char gn[128] = "?";
        GpuIds(&ven, &dev, gn, sizeof(gn));
        if (getenv("FSR4TIME_STUDYGPU")) sscanf(getenv("FSR4TIME_STUDYGPU"), "%x:%x", &ven, &dev);      // for testing the choice (e.g. 1002:73ff = RDNA2)
        normgen = IsRdna2(ven, dev) ? 2 : IsRdna3(ven, dev) ? 3 : 0;
        const bool apu = IsApu(ven, dev);
        gclass = normgen ? (apu ? 10 + normgen : normgen) : 0;
        size800 = apu || night_run || EnvInt("FSR4TIME_800P", 0);
        if (size800) _putenv("FSR4TIME_800P=1");      // the timing runs are child processes (--run): they read it from here
        own_fl = gclass == 2 ? "r2" : gclass == 3 ? "r3" : gclass == 12 ? "igpu-r2" : "igpu-r3"; cross_fl = gclass == 2 ? "r3" : gclass == 3 ? "r2" : NULL;
        if (!night_run && !getenv("FSR4TIME_PSAMPLE")) {      // (2026-11-15, build 5) the DLLs that get the automatic per-pass sample (see RunOne; the timing runs read it from here)
            char e[200]; snprintf(e, sizeof(e), "FSR4TIME_PSAMPLE=,1-amd-shaders,n-exact-%s,lt1-reference,lt135-test,", own_fl); _putenv(e);
        }
    }
    SetupRuntime(base, unattended);      // Windows' own runtime unless it offers less than shader model 6.6 (Windows 10); see there
    if (getenv("FSR4TIME_AGILITYONLY")) return 0;      // for testing the runtime choice alone (no DLL runs)
    // the DLLs: the pack's, and folders a tester added to dlls\ (a pack DLL wins over a folder of the same name, such as one an earlier
    // kit unpacked); AMD's shaders first (the reference), then the rest in name order. inpack[i]: the DLL's number in the pack, or -1.
    char names[MAXDLLS][64];
    int inpack[MAXDLLS], nd = 0;
    for (uint32_t i = 0; i < npf && nd < MAXDLLS; ++i) if (Wanted(pf[i].path)) { snprintf(names[nd], 64, "%s", pf[i].path); inpack[nd++] = (int)i; }
    if (!study) for (int i = 0, n0 = nd; i < n0 && nd < MAXDLLS; ++i) if (inpack[i] >= 0 && BusyTwin(names[i])) { snprintf(names[nd], 64, "%s@busy", names[i]); inpack[nd++] = inpack[i]; }
    WIN32_FIND_DATAA fd;
    HANDLE f = FindFirstFileA("dlls\\*", &fd);
    if (f != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || nd >= MAXDLLS) continue;
            bool dup = false;
            for (int i = 0; i < nd; ++i) dup = dup || !strcmp(names[i], fd.cFileName);
            if (!dup) { snprintf(names[nd], 64, "%s", fd.cFileName); inpack[nd++] = -1; }
        } while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    for (int i = 0; i < nd; ++i)
        for (int j = i + 1; j < nd; ++j)
            if (strcmp(names[j], names[i]) < 0) {
                char t[64]; strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t);
                const int q = inpack[i]; inpack[i] = inpack[j]; inpack[j] = q;
            }
    if (!nd) { printf("No DLL pack (%s) and no folders in dlls\\ next to the program.\n", PACK_NAME); return 1; }
    if (!study && normgen && !budget_set) {      // the generation's extra test DLLs get their own time: the same rounds per DLL as without them
        int extra = 0;
        for (int i = 0; i < nd; ++i) extra += !strncmp(names[i], "rdna2-", 6) || !strncmp(names[i], "rdna3-", 6);
        if (extra && nd > extra) budget = budget * nd / (double)(nd - extra);
    }
    InitializeCriticalSection(&prog_cs);      // (2026-11-14) the progress row
    if (HeaderStart())
        printf("FSR 4.1.1 timing kit (%s). This takes up to about %.0f minutes (faster cards use the time for more rounds).\n\n", KIT_VERSION, once ? budget / 2 : budget);
    else
        printf("FSR 4.1.1 timing kit (%s). This takes up to about %.0f minutes (faster cards use the time for more\nrounds); please leave the PC alone and close games, browsers and video while it runs.\nBest results: CPU and GPU in performance mode, not battery/power saving.\n\n", KIT_VERSION, once ? budget / 2 : budget);
    printf("The DLLs in this kit are for timing only, not for use in games. Builds for games:\n"
           "https://github.com/zgauthier2000/fsr4-shader-performance-overrides/releases\n\n");      // (2026-11-10) kit DLLs were found shipped for games
    // Rounds, every other one in reverse order: a DLL's runs then sit at mirrored places in the sequence, so a drift over the
    // run (the card warming up, something starting in the background) shows as a spread between them. After each round the
    // next one starts only if it fits in the time given (the last round's length is the estimate); a second round also runs
    // if the whole run then stays under 20 minutes. Slow cards get one or two rounds, fast ones up to MAXROUNDS.
    DeleteBlockRecords(); DeletePictureRecords();      // none left over from a run that was cut short
    const ULONGLONG t0 = GetTickCount64();
    ULONGLONG tr = t0;
    int rounds = night_run ? night_rounds : 0;      // (an all-nighter goes on from where it was)
    static bool failed[PACK_MAX + 64];      // DLLs that failed in the first round: not run again (since 2026-10-18.2)
    int nfailed = 0;
    const ULONGLONG night_seg = GetTickCount64(); int night_retry = 0;
    if (passes_flag) { pass_total = PassCount((const char(*)[64])names, nd); pass_done = 0; pass_t0 = GetTickCount64(); NightPasses((const char(*)[64])names, nd, inpack, base, raw, quick, night_os); pass_total = 0; if (getenv("FSR4TIME_PASSESONLY")) return 0; }
    MusicBegin(no_music);
    for (int k = 0;; ++k) {
        if (k == nd || (night_run && k == 0 && rounds > 0 && !nfailed && !night_retry)) {      // a round is complete (or an all-nighter resumed): another one?
            const bool resumed = k != nd;
            if (!resumed) ++rounds;
            k = 0;
            if (rounds == 1 || resumed) {
                FILE* rf = fopen(raw, "r"); char ln[512], key[300];
                for (int j = 0; j < nd && rf; ++j) {
                    snprintf(key, sizeof(key), "R|%s|FAILED|", names[j]); rewind(rf);
                    while (fgets(ln, sizeof(ln), rf)) if (!strncmp(ln, key, strlen(key))) { if (!failed[j]) { failed[j] = true; ++nfailed; } break; }      // skipped ones: counted already
                }
                if (rf) fclose(rf);
                if (nfailed) { printf("%d of %d DLLs failed in the first round; they are not run again\n", nfailed, nd); fflush(stdout); }
            }
            // (2026-12-04, user: "build the next kit program to run --passes automatically") the pack's channel can ask (pack.<os>.passes_auto 1) for one per-pass
            // round of its listed builds after the first round of a normal run, so testers need no option. Its time counts against the time given (fewer
            // re-timing rounds, same total), but not as the round's length. Not in an all-nighter (it has its own every round) or after --passes.
            if (rounds == 1 && !resumed && !night_run && !passes_flag && chan_passes_auto && nfailed < nd && !getenv("FSR4TIME_NOAUTOPASSES") && PassCount((const char(*)[64])names, nd) > 0) {
                const ULONGLONG ps = GetTickCount64(); pass_total = PassCount((const char(*)[64])names, nd); pass_done = 0; pass_t0 = ps;
                pass_est_ms = (double)(ps - t0) / (nd - nfailed > 0 ? nd - nfailed : 1); pass_after_ms = 0;
                printf("timing %d of the tests pass by pass (as asked by this test pack) ...\n", pass_total); fflush(stdout);
                NightPasses((const char(*)[64])names, nd, inpack, base, raw, quick, night_os); pass_total = 0;
                const ULONGLONG pd = GetTickCount64() - ps; pass_ms += pd; tr += pd;
                printf("per-pass timing took %.1f minutes\n", pd / 60000.0); fflush(stdout);
            }
            const double done = (double)(GetTickCount64() - t0) / 60000.0, last = (double)(GetTickCount64() - tr) / 60000.0;
            tr = GetTickCount64();
            if (resumed) night_retry = 1;
            if (night_run && !resumed) {
                double worst = 100;
                const bool steady = NightSteady(raw, &worst) && rounds >= (EnvInt("FSR4TIME_NIGHT_ROUNDS", 0) ? EnvInt("FSR4TIME_NIGHT_ROUNDS", 0) : NIGHT_MIN_ROUNDS), full = rounds >= (EnvInt("FSR4TIME_NIGHT_ROUNDS", 0) ? EnvInt("FSR4TIME_NIGHT_ROUNDS", 0) : NIGHT_ROUNDS);
                const bool over = nfailed >= nd || steady || full;
                const bool seg = rounds == 1 || GetTickCount64() - night_seg >= (ULONGLONG)EnvInt("FSR4TIME_NIGHT_SEG", NIGHT_SEG_S) * 1000u;
                NightSave(tests_version[0] ? tests_version : KIT_VERSION, hist_ven, hist_dev, rounds, night_id, over);
                if (!NightPasses((const char(*)[64])names, nd, inpack, base, raw, quick, night_os)) { night_exit = 10; break; }      // every round (user 2026-11-19: per-pass figures average over the night like the normal ones; was: once per all-nighter, NightHasPasses)
                printf("round %d done; least steady figure known to within %.2f%%%s\n", rounds, worst, over ? ": these tests are finished" : seg ? ": sending the figures so far" : ""); fflush(stdout);
                if (over) { night_exit = 0; break; }
                if (seg) { night_exit = 11; break; }
            }
            const bool more = night_run || (!once && nfailed < nd && rounds < MAXROUNDS && (done + last <= budget || (rounds == 1 && done + last <= 20.0)));
            if (!resumed && !night_run) printf("round %d took %.1f minutes (%.1f so far)%s\n", rounds, last, done, more ? "; one more round" : ""); fflush(stdout);
            if (!more) break;
        }
        const int i = rounds % 2 ? nd - 1 - k : k;
        if (failed[i]) continue;
        char what[128];
        snprintf(what, sizeof(what), "(round %d, DLL %d of %d)", rounds + 1, k + 1, nd);
        if (!night_run) {      // (2026-11-14) the progress estimate: a round's length from the rounds measured, in round 1 from the DLLs so far
            const double rlen = rounds >= 1 ? (double)(tr - t0 - pass_ms) / 60000.0 / rounds : k > 0 ? (double)(GetTickCount64() - t0) / 60000.0 / k * (nd - nfailed) : 0.0;
            int rp = 0; const ULONGLONG end = ProgPlan(t0, rlen, rounds, (double)k / nd, budget, once, nd - nfailed, &rp);
            char wh[96]; if (rp > 0) snprintf(wh, sizeof(wh), "round %d of %s%d, DLL %d of %d", rounds + 1, rp > rounds + 1 && !once ? "about " : "", rp, k + 1, nd); else snprintf(wh, sizeof(wh), "round %d, DLL %d of %d", rounds + 1, k + 1, nd);
            ProgSet(t0, end, rp > 0, wh, NULL);
            if (!hdr_thread && rp > 0) { char lf[64]; ProgLeft(lf, sizeof(lf)); snprintf(what, sizeof(what), "(round %d, DLL %d of %d; %s)", rounds + 1, k + 1, nd, lf); }
        }
        char fl[16];
        if (night_run && !NightGate(night_os)) { night_exit = 10; break; }
        const long long night_len = FileLen(raw); const ULONGLONG night_t = GetTickCount64();
        if (night_run) CpuBusyShare();
        const bool stopped_at_limit = RunDll(names[i], inpack[i], base, raw, quick, what);
        if (night_run && !stopped_at_limit && NightDisturbed(night_t) && night_dist < 3) {      // the figures of a disturbed run go; the same DLL again once the PC is idle
            FileCut(raw, night_len); ++night_dist; --k;
            printf("That run was disturbed, so its figures were dropped.\n"); fflush(stdout);
            continue;
        }
        night_dist = 0;
        if (stopped_at_limit && !failed[i]) { failed[i] = true; ++nfailed; }      // (2026-11-14) a DLL stopped at the limit is not run again, in any round (was: only after round 1)
        if (stopped_at_limit && FlavorOf(names[i], fl, sizeof(fl))) {
            // (2026-10-28) a DLL stopped at the time limit: the other DLLs of its flavor would most likely stop there too (one card ran ten into it, 30 minutes):
            // they are skipped and listed as not run
            FILE* rf = fopen(raw, "a"); int ns = 0; char f2[16];
            for (int j = 0; j < nd; ++j) if (j != i && !failed[j] && FlavorOf(names[j], f2, sizeof(f2)) && !strcmp(f2, fl)) {
                failed[j] = true; ++ns; ++nfailed;      // (2026-11-14) counted now, so the time-left estimate drops them at once
                if (rf) fprintf(rf, "R|%s|FAILED|skipped: %s, a DLL of the same kind (%s), did not finish within the time limit\n", names[j], names[i], fl);
            }
            if (rf) fclose(rf);
            if (ns) { printf("%d more DLL%s of the same kind (%s) %s skipped: %s did not finish in time\n", ns, ns > 1 ? "s" : "", fl, ns > 1 ? "are" : "is", names[i]); fflush(stdout); }
        }
    }
    // Re-timing: the time left after the rounds goes to DLLs whose runs disagreed by more than 3% at some size (in the reports of kit 2026-10-15.3,
    // repeats disagreed by a median of 5%, a tenth of them by over 50%): one more run each, the most unsteady first, while a run still fits in the
    // time given (a run's length estimated from the rounds); up to MAXRUNS runs per DLL.
    int retimed = 0;
    if (!once && !night_run && rounds >= 2) {
        const double per = (double)(GetTickCount64() - t0) / 60000.0 / (rounds * nd);
        bool room = true;
        for (int pass = 0; room && pass < MAXRUNS - MAXROUNDS; ++pass) {
            static struct Row rr[MAXROWS];
            const int n = Collect(raw, rr, MAXROWS, NULL, 0, NULL, 0);
            double sp[MAXDLLS]; int fewest[MAXDLLS], order[MAXDLLS], no = 0;
            for (int i = 0; i < nd; ++i) {
                sp[i] = 0; fewest[i] = MAXRUNS;
                for (int j = 0; j < n; ++j)
                    if (RowOf(&rr[j], names[i])) { if (Spread(&rr[j]) > sp[i]) sp[i] = Spread(&rr[j]); if (rr[j].n < fewest[i]) fewest[i] = rr[j].n; }
                if (sp[i] > 0.03 && fewest[i] < MAXRUNS) order[no++] = i;
            }
            for (int a = 0; a < no; ++a)
                for (int b = a + 1; b < no; ++b)
                    if (sp[order[b]] > sp[order[a]]) { const int t = order[a]; order[a] = order[b]; order[b] = t; }
            if (!no) break;
            for (int q = 0; q < no; ++q) {
                if ((double)(GetTickCount64() - t0) / 60000.0 + per * 1.2 > budget) { room = false; break; }
                char what[160];
                snprintf(what, sizeof(what), "(timed again: its runs differed by up to %.0f%%)", 100.0 * sp[order[q]]);
                ProgSet(t0, t0 + (ULONGLONG)((budget - 0.7 * per) * 60000.0) + 10000u, true, "timing the least steady DLLs again", NULL);      // (2026-11-14) the re-timing ends at the time given
                RunDll(names[order[q]], inpack[order[q]], base, raw, quick, what);
                ++retimed;
            }
        }
    }
    MusicEnd();
    DeleteFileA("amd_fidelityfx_upscaler_dx12.dll"); DeleteFileA("amd_fidelityfx_upscaler_vk.dll");
    DeleteBlockRecords(); DeletePictureRecords();
    HeaderEnd();

    // summary
    static struct Row rows[MAXROWS];
    char gpu[256] = "?";
    static char summary[1 << 18], fails[4096];
    int sn = 0;
    const int nr = Collect(raw, rows, MAXROWS, gpu, sizeof(gpu), fails, sizeof(fails));
    const int fl = (int)strlen(fails);
    char id[16];
    ReportId(id, sizeof(id), gpu);
    if (night_run && night_id[0]) snprintf(id, sizeof(id), "%s", night_id);
    SetThreadExecutionState(ES_CONTINUOUS);
    // RX 6000 cards (Navi 21 to 24): the percentages are against 1b (AMD's shaders with the dot products split), not AMD's own: under Windows
    // these cards show ghosting with AMD's original form, so 1b is the picture and the speed to compare with there
    unsigned ven = 0, dev = 0;
    const char* pc = strstr(gpu, "(PCI ");
    if (pc) sscanf(pc, "(PCI %x:%x", &ven, &dev);
    // since kit 2026-10-18.2 also the RDNA2 chips built into processors, which show the same ghosting (the Steam Deck's Windows reports: 1b
    // differs from AMD's shaders, every exact DLL equals 1b): Van Gogh 163F (Steam Deck LCD), Sephiroth 1435 (Steam Deck OLED), Rembrandt 1681
    // (Radeon 680M / 660M), Mendocino 1506 (610M), Raphael 164E (Ryzen 7000 desktop, 7045 laptops), Granite Ridge 13C0 (Ryzen 9000 desktop)
    const bool rx6000 = IsRdna2(ven, dev);
    const char* refname = NULL;
    for (int j = 0; j < nr && rx6000 && !refname; ++j) if (!strncmp(rows[j].name, "1b-", 3)) refname = rows[j].name;
    OSVERSIONINFOEXW vi = {.dwOSVersionInfoSize = sizeof(vi)};
    typedef LONG(WINAPI * RtlGetVersionFn)(OSVERSIONINFOEXW*);
    RtlGetVersionFn rgv = (RtlGetVersionFn)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
    if (rgv) rgv(&vi);
    char cpu[128] = "?";
    DWORD cl = sizeof(cpu);
    RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, NULL, cpu, &cl);
    const bool wine = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != NULL;
#define ADD(...) sn += snprintf(summary + sn, sizeof(summary) - sn, __VA_ARGS__)
    const bool night_test = EnvInt("FSR4TIME_NIGHT_TEST", 0) != 0;      // a line the report parser takes for no report
    if (night_test) ADD("TEST ");
    ADD("report %s, kit %s\nGPU: %s\nsystem: Windows %lu.%lu build %lu%s; CPU: %s\n", id, KIT_VERSION, gpu, vi.dwMajorVersion, vi.dwMinorVersion, vi.dwBuildNumber, wine ? " (Wine/Proton)" : "", cpu);
    if (night_run) ADD("all-nighter: %d rounds so far; the newest report with this ID replaces the earlier ones\n", rounds);
    if (tests_version[0]) ADD("tests: %s\n", tests_version);      // the pack, which can be newer than the program
    if (music_played) ADD("music: played during some runs (their timings were taken with it on)\n");      // (2026-11-06)
    if (getenv("FSR4_PROTON_NAME") && getenv("FSR4_PROTON_NAME")[0]) ADD("Proton: %s\n", getenv("FSR4_PROTON_NAME"));
    if (getenv("FSR4_LINUX_INFO") && getenv("FSR4_LINUX_INFO")[0]) ADD("Linux driver: %s\n", getenv("FSR4_LINUX_INFO"));      // (2026-11-10) run.sh: Mesa version, VKD3D_CONFIG / RADV_* settings      // (2026-11-02) the Linux kit's run.sh: which Proton ran this
    if (runtime_note[0]) ADD("%s\n", runtime_note);
    if (study) ADD("study: the RDNA%d study set (run-study.cmd / --study): each change of the exact DLL added alone and left out alone\n", study);
    ADD("upscaler time per frame, ms: mean (for a lossy DLL also: frame that runs the model / skipped frame); %% vs %s\n",
        refname ? "1b (an RDNA2 chip: AMD's shaders with the dot products split are the ones to compare with)" : "the first");
    ADD("rounds: %d (%.0f minutes; every other round in reverse order); each figure is the mean of a DLL's runs, and where they\nspread by more than 3%% the smallest and largest are given; \"UP\" = Ultra Performance (render size a third of the output)\n",
        rounds, (double)(GetTickCount64() - t0) / 60000.0);
    if (all_presets) ADD("all presets (--all-presets): \"Q\" = Quality (render size two thirds of the output), \"P\" = Performance (half of it); no tag = Balanced\n");
    if (rounds < 2) ADD("only one round: %s\n", once ? "--once" : "one round took too long on this card for a second one");
    if (retimed) ADD("timed again after the rounds: %d runs of DLLs whose runs differed by more than 3%%\n", retimed);
    for (int i = 0; i < nr; ++i) {
        const struct Row* w = &rows[i];
        const struct Row* ref = NULL;
        for (int j = 0; j < nr && !ref; ++j)
            if (refname && !strcmp(rows[j].name, refname) && !strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) ref = &rows[j];
        for (int j = 0; j < nr && !ref; ++j)
            if (!strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) ref = &rows[j];
        if (i == 0 || strcmp(rows[i - 1].name, w->name)) ADD("%s [%s]\n", w->name, w->ver);
        ADD("  %-12s %-6s %.3f", w->size, w->scene, Val(w));
        if (BothTimes(w->name)) ADD(" (%.3f / %.3f)", w->even, w->odd);      // (2026-11-02) measuring builds: both kinds of frame, always, jitter x >= 0 first
            else if (w->even > 1.03 * w->odd || w->odd > 1.03 * w->even) ADD(" (%.3f / %.3f)", w->even > w->odd ? w->even : w->odd, w->even > w->odd ? w->odd : w->even);      // (2026-11-18, user: "add always-print split to the next kit program build") was 1.25: lossy slots whose skipped frames save under 25% (RX 6000 Windows, sd1nL) printed no split; exact builds' two frame kinds differ < 1%
        if (ref && ref != w) {
            ADD("  %+.0f%%", 100.0 * Val(w) / Val(ref) - 100.0);
        }
        if (w->n > 1 && Spread(w) > 0.03) {
            double lo = w->runs[0], hi = w->runs[0];
            for (int q = 1; q < w->n; ++q) { if (w->runs[q] < lo) lo = w->runs[q]; if (w->runs[q] > hi) hi = w->runs[q]; }
            ADD("  [%d runs: %.3f to %.3f]", w->n, lo, hi);
        }
        if (w->n < rounds) ADD("  [%d of %d runs]", w->n, rounds);
        {
            // the picture's fingerprint (the run's last frame), and the first DLL above that produced the same one
            const struct Row* same = NULL;
            for (int j = 0; j < i && !same; ++j)
                if (!strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene) && !strcmp(rows[j].hash, w->hash)) same = &rows[j];
            ADD("  picture %s", w->hash);
            if (w->hashdiff) ADD(" (NOT the same picture in all its runs%s)", w->diff);
            if (same) ADD(" = %s", same->name);
            else if (ref && ref != w) ADD(" (differs from those above)");
            if (ref && ref != w && strcmp(w->hash, ref->hash)) {      // how far from the reference (since kit 2026-10-20)
                const int ri = !strncmp(ref->name, REFS[1], strlen(REFS[1]));
                if (w->pic[ri][0]) ADD(" [%s]", w->pic[ri]); else if (w->pic[0][0]) ADD(" [%s]", w->pic[0]);
            }
        }
        ADD("\n");
    }
    {      // (2026-11-10, user: frame-to-frame spread) how steady each DLL's frames are in the moving scene, Balanced sizes: the mean change from one frame to the next, ms
        bool any = false;
        for (int i = 0; i < nr && !any; ++i) any = rows[i].fn && !strcmp(rows[i].scene, "moving") && !strchr(rows[i].size, ' ');
        if (any) {
            ADD("steadiness, moving scene: mean change of the upscaler time from one frame to the next, ms (a lossy DLL that skips the network on every other\nframe alternates, so its change is large; one that refreshes tiles or runs every frame stays small)\n");
            for (int i = 0; i < nr; ++i) {
                if (i && !strcmp(rows[i - 1].name, rows[i].name)) continue;
                char l[512]; size_t ln = 0;
                for (int j = i; j < nr && !strcmp(rows[j].name, rows[i].name); ++j)
                    if (rows[j].fn && !strcmp(rows[j].scene, "moving") && !strchr(rows[j].size, ' '))
                        ln += snprintf(l + ln, sizeof(l) - ln, "  %s %.3f (99%%: %.3f)", rows[j].size, rows[j].sw / rows[j].fn, rows[j].p99 / rows[j].fn);
                if (ln) ADD("  %-28s%s\n", rows[i].name, l);
            }
        }
    }
    {      // drift check (lean kit): the reference's first and last run of the session; rounds alternate direction, so they sit at its start and end
        bool noisy = false, any = false; char dl[256] = ""; size_t dn = 0;
        for (int i = 0; i < nr; ++i) {
            const struct Row* w = &rows[i];
            if (strcmp(w->name, rows[0].name) || strcmp(w->scene, "moving") || w->n < 2) continue;
            const double d = 100.0 * (w->runs[w->n - 1] / w->runs[0] - 1.0); any = true; noisy = noisy || d > 3.0 || d < -3.0;
            dn += snprintf(dl + dn, sizeof(dl) - dn, "%s%s %+.1f%%", dn ? ", " : "", w->size, d);
        }
        if (any) ADD("drift check (%s, its first and its last run of this session, moving): %s%s\n", rows[0].name, dl,
                     noisy ? "  NOISY: this card's speed changed during the run (heat, power or clock limits, or something running in the background); the figures above are less reliable" : "");
        else ADD("drift check: only one round, not measured\n");
    }
    if (DriverRef()) {      // vs AMD's own FSR 4.1.2 for this graphics (lean kit)
        const char* dr = DriverRef(); bool hdr = false;
        for (int i = 0; i < nr; ++i) {
            const struct Row* w = &rows[i];
            if (strcmp(w->scene, "moving")) continue;
            const bool mine = ((!strncmp(w->name, "n-exact-", 8) || !strncmp(w->name, "n-lossy-", 8)) && FlavorIs(w->name + 8, own_fl)) || !strcmp(w->name, "lt6-test") || !strcmp(w->name, "lt14-test");      // our release Lite builds (2026-10-28: lt14 = the release lossy3)
            if (!mine) continue;
            const struct Row* b = NULL;
            for (int j = 0; j < nr && !b; ++j) if (!strcmp(rows[j].name, dr) && !strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) b = &rows[j];
            if (!b || Val(b) <= 0) continue;
            if (!hdr) { ADD("vs AMD's own FSR 4.1.2 for this graphics (%s = %s), moving, %% upscaler time per frame (negative = faster than AMD's):\n", dr,
                            gclass == 2 ? "its RX 6000 model" : gclass == 3 ? "its RX 7000 model" : "its model for built-in graphics, FSR 4.1.2 Lite"); hdr = true; }
            ADD("  %-24s %-10s %+.1f%%\n", w->name, w->size, 100.0 * Val(w) / Val(b) - 100.0);
        }
    }
    {      // (2026-10-28) AMD's own FSR 4.1.2 models against AMD's FSR 4.1.1 on this graphics
        const char* m412[3] = {"d-2-driver-rx6000", "d-3-driver-rx7000", "lt1-reference"};
        const char* what412[3] = {"FSR 4.1.2, AMD's RX 6000 model", "FSR 4.1.2, AMD's RX 7000 model", "FSR 4.1.2 Lite, AMD's smaller model (likely the one for built-in graphics)"};
        bool hdr = false;
        for (int m = 0; m < 3; ++m) for (int i = 0; i < nr; ++i) {
            const struct Row* w = &rows[i];
            if (strcmp(w->name, m412[m]) || strcmp(w->scene, "moving")) continue;
            const struct Row* b = NULL;
            for (int j = 0; j < nr && !b; ++j) if (!strcmp(rows[j].name, "1-amd-shaders") && !strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) b = &rows[j];
            if (!b || Val(b) <= 0 || Val(w) <= 0) continue;
            if (!hdr) { ADD("AMD's FSR 4.1.2 against AMD's FSR 4.1.1 (1-amd-shaders) on this graphics, moving, %% upscaler time per frame (negative = 4.1.2 faster);\n"
                            "  AMD's 4.1.2 shaders as run in this kit, not in AMD's own driver:\n"); hdr = true; }
            ADD("  %-24s %-10s %+.1f%%  (%s)\n", w->name, w->size, 100.0 * Val(w) / Val(b) - 100.0, what412[m]);
        }
    }
    {      // (2026-10-28) this project's builds on FSR 4.1.2 Lite against plain Lite
        bool hdr = false;
        for (int i = 0; i < nr; ++i) {
            const struct Row* w = &rows[i];
            if (strcmp(w->scene, "moving") || strncmp(w->name, "lt", 2) || !strcmp(w->name, "lt1-reference") || strchr(w->name, '@')) continue;
            const struct Row* b = NULL;
            for (int j = 0; j < nr && !b; ++j) if (!strcmp(rows[j].name, "lt1-reference") && !strcmp(rows[j].size, w->size) && !strcmp(rows[j].scene, w->scene)) b = &rows[j];
            if (!b || Val(b) <= 0 || Val(w) <= 0) continue;
            if (!hdr) { ADD("vs plain FSR 4.1.2 Lite (lt1-reference), moving, %% upscaler time per frame (negative = faster than plain Lite):\n"); hdr = true; }
            ADD("  %-24s %-10s %+.1f%%\n", w->name, w->size, 100.0 * Val(w) / Val(b) - 100.0);
        }
    }
    {      // (2026-10-28) the busy-GPU twins: each against lt14 in the same mode, with the plain runs beside them
        bool hdr = false;
        for (int i = 0; i < nr; ++i) {
            const struct Row* w = &rows[i];
            if (strcmp(w->scene, "moving") || !strstr(w->name, "@busy") || !strncmp(w->name, "lt14-test", 9)) continue;
            char plain[64]; snprintf(plain, sizeof(plain), "%.*s", (int)(strstr(w->name, "@busy") - w->name), w->name);
            const struct Row *b = NULL, *wp = NULL, *bp = NULL;
            for (int j = 0; j < nr; ++j) {
                const struct Row* r = &rows[j];
                if (strcmp(r->size, w->size) || strcmp(r->scene, w->scene)) continue;
                if (!strcmp(r->name, "lt14-test@busy")) b = r; else if (!strcmp(r->name, plain)) wp = r; else if (!strcmp(r->name, "lt14-test")) bp = r;
            }
            if (!b || Val(b) <= 0 || Val(w) <= 0) continue;
            if (!hdr) { ADD("busy GPU (caches flushed before every frame, as in a game) against lt14-test in the same mode, moving, %% upscaler time per frame:\n"); hdr = true; }
            if (wp && bp && Val(bp) > 0) ADD("  %-24s %-10s busy %+.1f%%   (alone %+.1f%%)\n", plain, w->size, 100.0 * Val(w) / Val(b) - 100.0, 100.0 * Val(wp) / Val(bp) - 100.0);
            else ADD("  %-24s %-10s busy %+.1f%%\n", plain, w->size, 100.0 * Val(w) / Val(b) - 100.0);
        }
    }
    if (fl) ADD("did not run:\n%s", fails);
    printf("\n=== summary\n%s", summary);
    if (!unattended) {
        char in[256];
        printf("\nOptional: if you have looked at OptiScaler's overlay in a game, what upscaler time (ms) did it show with AMD's file\nand with this project's? One line, for example:   3.8 2.9 Cyberpunk 2077, 4K Balanced\n(Enter to skip) > ");
        fflush(stdout);
        if (fgets(in, sizeof(in), stdin) && in[0] != '\n' && in[0] != '\r') { in[strcspn(in, "\r\n")] = 0; ADD("in a game (tester, AMD ms / ours ms / where): %.200s\n", in); }
    }
    FILE* o = fopen(results, "w");
    if (o) { fputs(summary, o); fclose(o); }
    const bool hist = nr > 0 && (night_run ? rounds >= 1 : !quick && !once);      // a full run with timings counts as having run these tests
    if (hist) HistoryAdd(study ? "study" : "normal", tests_version, hist_ven, hist_dev, id, 0, results);
    printf("\nSaved as %s\nReport ID: %s (also in the file; please mention it if you write about this run)\n", results, id);
    if (night_run) {      // agreed at the start of the all-nighter
        char gpuname[128], message[512], fname[80], rname[80];
        snprintf(gpuname, sizeof(gpuname), "%s", gpu); gpuname[strcspn(gpuname, "(")] = 0;
        while (gpuname[0] && gpuname[strlen(gpuname) - 1] == ' ') gpuname[strlen(gpuname) - 1] = 0;
        snprintf(message, sizeof(message), "%sTiming kit report %s: %s, kit %s, all-nighter, %d round%s. The summary and the per-run figures are attached.", night_test ? "TEST, not a result: " : "", id, gpuname, KIT_VERSION, rounds, rounds == 1 ? "" : "s");
        snprintf(fname, sizeof(fname), "%sresults-%s.txt", night_test ? "test-" : "", id); snprintf(rname, sizeof(rname), "%sresults-raw-%s.txt", night_test ? "test-" : "", id);
        char* rawtext = ReadText(raw);
        const bool sent = nr > 0 && NightSend(message, fname, summary, rawtext ? rname : NULL, rawtext);
        free(rawtext);
        if (sent && hist) HistoryAdd("normal", tests_version, hist_ven, hist_dev, id, 1, results);
        printf(nr == 0 ? "Nothing to send yet.\n" : sent ? "Sent. Thank you: your help is a valued part of this project.\n" : "Could not send it; it is saved above, and the next report carries these figures too.\n"); fflush(stdout);
        return night_exit;
    }
    if (!unattended) {
        char in[16];
        printf("\nSend this summary and the per-run figures (results-raw.txt in this folder), and nothing else, to the project's results channel? [Y/n] ");
        fflush(stdout);
        if (fgets(in, sizeof(in), stdin) && in[0] != 'n' && in[0] != 'N') {
            // optional: a name for the project's thank-you list; sent with the summary only if one is typed
            char name[128], clean[48]; int k = 0;
            printf("\nThank you for testing. Your help is a valued part of this project.\nIf you would like to be named on the project's thank-you page, type a name or nickname. It would be published there.\n(Optional. Enter to skip: then no name is sent) > ");
            fflush(stdout);
            if (fgets(name, sizeof(name), stdin))
                for (const char* c = name; *c && *c != '\r' && *c != '\n' && k < 40; ++c)
                    if ((unsigned char)*c >= 32 && !strchr("`*_~|<>@#\\\"", *c) && !(*c == ' ' && (k == 0 || clean[k - 1] == ' '))) clean[k++] = *c;
            while (k > 0 && clean[k - 1] == ' ') --k;
            clean[k] = 0;
            if (k) ADD("thank-you list (the tester asked to be named): %s\n", clean);
            // the message: one short line; the summary and results-raw.txt are the attached files. A run without any timings says so ("run stopped").
            char gpuname[128], message[512], fname[64], rname[64];
            snprintf(gpuname, sizeof(gpuname), "%s", gpu);
            gpuname[strcspn(gpuname, "(")] = 0;
            while (gpuname[0] && gpuname[strlen(gpuname) - 1] == ' ') gpuname[strlen(gpuname) - 1] = 0;
            if (nr) snprintf(message, sizeof(message), "Timing kit report %s: %s, kit %s%s, %d round%s%s. The summary and the per-run figures are attached.", id, gpuname, KIT_VERSION, study == 2 ? ", RDNA2 study" : study == 3 ? ", RDNA3 study" : "", rounds, rounds == 1 ? "" : "s",
                             fl ? "; some runs failed (listed at the end of the file)" : "");
            else snprintf(message, sizeof(message), "Timing kit report %s: run stopped, no DLL gave timings on %s (kit %s). The reasons are in the attached file.", id, gpuname, KIT_VERSION);
            snprintf(fname, sizeof(fname), "results-%s.txt", id); snprintf(rname, sizeof(rname), "results-raw-%s.txt", id);
            char* rawtext = ReadText(raw);      // missing (no DLL ran) or too large: the summary alone
            const bool sent = Send(message, fname, summary, rawtext ? rname : NULL, rawtext);
            free(rawtext);
            if (sent && hist) HistoryAdd(study ? "study" : "normal", tests_version, hist_ven, hist_dev, id, 1, results);
            printf(sent ? "Sent. Thank you: your help is a valued part of this project.\n" : "Could not send it. Please post the results file on the project's GitHub page or Discord instead.\n");
        }
        printf("\nPress Enter to close.");
        fflush(stdout);
        fgets(in, sizeof(in), stdin);
    }
    return 0;
}
