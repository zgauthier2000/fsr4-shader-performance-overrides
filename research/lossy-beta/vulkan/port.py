#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""port.py <beta source.cpp> <out.cpp>: the few places where the host itself must differ on Vulkan (#ifdef VKB). Every edit must match exactly once, or this stops."""
import sys
s = open(sys.argv[1]).read()
def rep(a, b, n=1):
    global s
    if s.count(a) != n: sys.exit(f'{s.count(a)} matches (want {n}): {a[:90]}')
    s = s.replace(a, b)
rep('#include "dx12/ffx_api_dx12.h"\n', '#ifdef VKB\n#include "vk12.h"\n#else\n#include "dx12/ffx_api_dx12.h"\n#endif\n')
# the log through plain file calls (a host may not offer the C runtime's fopen)
rep('static FILE* logf_;', '#ifdef VKB\nstatic HANDLE cylog = INVALID_HANDLE_VALUE;\n#endif\nstatic FILE* logf_;')
rep('static void logm(const char* f, ...) {', 'static void logm(const char* f, ...) {\n#ifdef VKB\n    if (cylog == INVALID_HANDLE_VALUE) return; char b[1500]; va_list v; va_start(v, f); int n = vsnprintf(b, sizeof b - 2, f, v); va_end(v); if (n < 0) return; if (n > (int)sizeof b - 3) n = (int)sizeof b - 3; b[n++] = 10; DWORD w; WriteFile(cylog, b, (DWORD)n, &w, nullptr); return;\n#endif\n   ')
rep('logf_ = fopen(r, "w");', '\n#ifdef VKB\n    cylog = CreateFileA(r, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);\n#else\n    logf_ = fopen(r, "w");\n#endif\n   ')
# the game's command list and images
rep('    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList; ID3D12Device* dev = c->dev;', '#ifdef VKB\n    VList l_(c->dev, d->commandList, c->heap, c->cb, (uint32_t)(c->n % RING)); VList* l = &l_;\n#define GR(x) l->ext(x)\n#else\n    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList;\n#define GR(x) (ID3D12Resource*)(x).resource\n#endif\n    ID3D12Device* dev = c->dev;')
rep('ID3D12Resource *col = (ID3D12Resource*)d->color.resource, *dep = (ID3D12Resource*)d->depth.resource, *mv = (ID3D12Resource*)d->motionVectors.resource, *exr = (ID3D12Resource*)d->exposure.resource, *out = (ID3D12Resource*)d->output.resource;', 'ID3D12Resource *col = GR(d->color), *dep = GR(d->depth), *mv = GR(d->motionVectors), *exr = GR(d->exposure), *out = GR(d->output);')
rep('    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList; ID3D12Resource* out = (ID3D12Resource*)d->output.resource; uint32_t ri', '#ifdef VKB\n    VList l_(c->dev, d->commandList, c->heap, c->cb, (uint32_t)(c->n % RING)); VList* l = &l_;\n#else\n    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList;\n#endif\n    ID3D12Resource* out = GR(d->output); uint32_t ri')
# root signature
i = s.index('static bool rootsig_(ID3D12Device* d, bool srv, int cbReg, ID3D12RootSignature** o) {\n'); j = s.index('\n}\n', i) + 3
s = s[:i] + '#ifdef VKB\nstatic bool rootsig_(ID3D12Device*, bool srv, int cbReg, ID3D12RootSignature** o) { VRoot* r = new VRoot; r->srv = srv; r->cb = cbReg; *o = r; return true; }\n#else\n' + s[i:j] + '#endif\n' + s[j:]
rep('d.pRootSignature = rs; d.CS.pShaderBytecode', '\n#ifndef VKB\n    d.pRootSignature = rs;\n#endif\n    d.CS.pShaderBytecode')
# which exact build: one Vulkan exact DLL per model so far
i = s.index('static const char* exactFlavor() {\n'); j = s.index('\n}\n', i) + 3
s = s[:i] + '#ifdef VKB\nstatic const char* exactFlavor() { strcpy(gFlav, "rx7000"); strcpy(gFlavWhy, "the Vulkan build has one"); return gFlav; }\n#else\n' + s[i:j] + '#endif\n' + s[j:]
rep('amd_fidelityfx_upscaler_dx12_%s.dll", dir, rn[i]', 'amd_fidelityfx_upscaler_" GAPI "_%s.dll", dir, rn[i]'); rep('amd_fidelityfx_upscaler_dx12_exact_%s.dll", dir, fl', 'amd_fidelityfx_upscaler_" GAPI "_exact_%s.dll", dir, fl')
rep('#include <atomic>\n', '#include <atomic>\n#ifdef VKB\n#define GAPI "vk"\n#else\n#define GAPI "dx12"\n#endif\n')
i = s.index('static bool amdPre(ID3D12Device* d) {'); j = s.index('return r; }\n', i) + len('return r; }\n')
s = s[:i] + '#ifdef VKB\nstatic bool amdPre(ID3D12Device* d) { if (gApDev != d) { gApDev = d; gVen = d->vendor; gDevId = d->devId; gWine = onWine(); logm("system: Vulkan%s, GPU %s (%04x:%04x), waves %u-%u", gWine ? " under Wine" : "", d->name, gVen, gDevId, d->wmin, d->wmax); } return false; }\n#else\n' + s[i:j] + '#endif\n' + s[j:]
# context creation: Vulkan backend description (both types), the SDK 2.4 API version description, version names
rep('uint64_t unk = 0;\n    for (ffxApiHeader* h = d; h; h = h->pNext) {', '''uint64_t unk = 0;
#ifdef VKB
    const ffxCreateContextDescUpscaleVersion* av = nullptr;
#define OURS(n) (!strncmp((n), "4.", 2) || strstr((n), "cyboman"))
#else
#define OURS(n) strstr((n), "cyboman")
#endif
    for (ffxApiHeader* h = d; h; h = h->pNext) {
#ifdef VKB
        if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK || h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK_DEPRECATED) { bd = (const ffxCreateBackendVKDesc*)h; dev = vdev(bd->deviceContext); continue; }
        if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE_VERSION) { av = (const ffxCreateContextDescUpscaleVersion*)h; continue; }
#endif
       ''')
rep(' else if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12) { bd = (const ffxCreateBackendDX12Desc*)h; dev = bd->device; }', '\n#ifndef VKB\n        else if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12) { bd = (const ffxCreateBackendDX12Desc*)h; dev = bd->device; }\n#endif\n       ')
rep('q.device = dev; q.outputCount = &n;', '\n#ifdef VKB\n        q.device = (void*)&bd->deviceContext;\n#else\n        q.device = dev;\n#endif\n        q.outputCount = &n;')
rep('if (!vid && nm[i] && strstr(nm[i], "cyboman")) vid = ids[i];', 'if (!vid && nm[i] && OURS(nm[i])) vid = ids[i];')
rep('ours = nm[i] && strstr(nm[i], "cyboman");', 'ours = nm[i] && OURS(nm[i]);')
rep('if (!ours || !u || !bd || unk) {', 'if (!ours || !u || !bd || !dev || unk) {')
rep('x->be = *bd;', 'x->be = *bd;\n#ifdef VKB\n    if (av) { x->av = *av; x->hasAv = true; }\n#endif\n   ')
rep('ffxOverrideVersion ov = {}; bool hasOv = false,', 'ffxOverrideVersion ov = {};\n#ifdef VKB\n    ffxCreateContextDescUpscaleVersion av = {}; bool hasAv = false;\n#endif\n    bool hasOv = false,')
rep('if (x->hasOv) { ov.header.pNext = nullptr; be.header.pNext = &ov.header; }', 'if (x->hasOv) { ov.header.pNext = nullptr; be.header.pNext = &ov.header; }\n#ifdef VKB\n    ffxCreateContextDescUpscaleVersion av = x->av; if (x->hasAv) { av.header.pNext = be.header.pNext; be.header.pNext = &av.header; }\n#endif\n   ')
if 'strstr(q->versionNames[i], "cyboman")' in s:
    a = 'if (q->versionNames[i] && strstr(q->versionNames[i], "cyboman"))'; rep(a, 'if (q->versionNames[i] && RENAME(q->versionNames[i]))'); rep('if (q->versionName && strstr(q->versionName, "cyboman"))', 'if (q->versionName && RENAME(q->versionName))')
    rep('static ffxReturnCode_t rename(', '#ifdef VKB\n#define RENAME(n) (!strncmp((n), "4.", 2))\n#else\n#define RENAME(n) strstr((n), "cyboman")\n#endif\nstatic ffxReturnCode_t rename(')
# the exact builds natively (exact.inc)
rep('const bool off = !gOwn;', '\n#ifdef VKB\n            const bool off = !gOwn && !(u->upscaleSize.width > 3840 || u->upscaleSize.height > 2160);      // above 4K the exact passes do not reach: the lossy ones run\n#else\n            const bool off = !gOwn;\n#endif\n           ')
rep('enum { RING = 8, DPER = 31 * 9 };', '#ifdef VKB\nstruct XSet { VPso *pre = nullptr, *post[2] = {}, *p[2][13] = {}, *c[13] = {}; bool ready = false, bad = false; };      // the exact builds of one size class (exact.inc)\n#endif\nenum { RING = 8, DPER = 31 * 9 };')
rep('ID3D12PipelineState* psMVD = nullptr;', '\n#ifdef VKB\n    XSet xs[2]; bool x = false; float ppre = 0.f;\n#endif\n    ID3D12PipelineState* psMVD = nullptr;')
rep('    c->h10 = (c->lite || FH412) && gFastHist.load();', '#ifdef VKB\n    if (c->x) { gw = (ow + 1) / 2; gh = (oh + 1) / 2; c->pt = false; up = (float)ow >= 2.99f * rw; }\n#endif\n    c->h10 = (c->lite || FH412) && gFastHist.load();\n#ifdef VKB\n    if (c->x) c->h10 = false;\n#endif\n   ')
i = s.index('    if (!c->uploaded) {\n'); j = s.index('c->uploaded = true; }\n', i) + len('c->uploaded = true; }\n'); up = s[i:j]; s = s[:i] + '    uploadOnce(c, l, bv);\n' + s[j:]
rep('static bool record(Ctx* c, const ffxDispatchDescUpscale* d, uint32_t ow, uint32_t oh) {\n', 'static void uploadOnce(Ctx* c, ID3D12GraphicsCommandList* l, BV& bv) {\n' + up + '}\n#ifdef VKB\n#include "exact.inc"\n#endif\nstatic bool record(Ctx* c, const ffxDispatchDescUpscale* d, uint32_t ow, uint32_t oh) {\n#ifdef VKB\n    if (c->x) { c->x = false; c->needReset = true; }\n#endif\n')
rep('static Real* pick(int m) { return reals[m].create ? &reals[m] : reals[1 - m].create ? &reals[1 - m] : nullptr; }', '#ifdef VKB\nextern Real natReal_; static Real* pick(int m);\n#else\nstatic Real* pick(int m) { return reals[m].create ? &reals[m] : reals[1 - m].create ? &reals[1 - m] : nullptr; }\n#endif')
rep('extern Real natReal_; ', '')
rep('static std::map<ffxContext, Real*> owner;', '#ifdef VKB\nstatic Real* pick(int) { return &natReal; }      // this DLL answers for itself\n#endif\nstatic std::map<ffxContext, Real*> owner;')
rep('            gFallback++; x->needReset = true; ffxReturnCode_t r = realUp(x);', '#ifdef VKB\n            if (exactOk(x, u, ow, oh) && recordX(x, u, ow, oh)) { precompileOther(x); static int lx = 0; if (lx++ < 3) logm("frame %u: exact passes (%s), render %ux%u -> %ux%u%s", x->frame, off ? "Mode=exact" : gWhy.load(), u->renderSize.width, u->renderSize.height, ow, oh, u->reset ? " reset" : ""); if (!off) gFallback++; ovAfter(x, u, off ? "Mode: Exact" : gWhy.load()); return FFX_API_RETURN_OK; }\n#endif\n            gFallback++; x->needReset = true; ffxReturnCode_t r = realUp(x);')
rep('Ctx* x = i->second; x->sweep(true);', 'Ctx* x = i->second; x->sweep(true);\n#ifdef VKB\n        relX(x);\n#endif\n       ')
rep('once = true; gOverlay = iniNum("Overlay", 0.f) > 0.f;', 'once = true;\n#ifdef VKB\n    { char v[16]; GetPrivateProfileStringA(iniSec, "Mode", "lossy", v, sizeof v, inif); gOwn = _stricmp(v, "exact") != 0; }\n#endif\n    gOverlay = iniNum("Overlay", 0.f) > 0.f;')
rep('if (!loadNow) return; loaded = true; {', 'if (!loadNow) return; loaded = true;\n#ifdef VKB\n    return;\n#endif\n    {')
# the built-in menu (menu.inc)
rep('else gNeedRestart = true;', '\n#ifndef VKB      // the Vulkan build changes the model while the game runs\n        else gNeedRestart = true;\n#endif\n       ')
rep('int p = gFsr4PresetSeen; if (p >= 0) {', 'int p = gFsr4PresetSeen; if (p >= 0 && OPTIHOST) {')
rep('static bool gTab = false;', '#ifdef VKB\n#define OPTIHOST gTab\n#else\n#define OPTIHOST true\n#endif\nstatic bool gTab = false;')
rep('XSet xs[2]; bool x = false; float ppre = 0.f;', 'XSet xs[2]; bool x = false; float ppre = 0.f; VPso* psMenu = nullptr; VRes* menuBuf = nullptr; bool menuBad = false;')
rep('static const OptiPluginApi* gApi; static OptiPlugin* gPlug;', '')
rep('extern "C" {\nBOOL WINAPI DllMain', 'static const OptiPluginApi* gApi; static OptiPlugin* gPlug;\n#ifdef VKB\n#include "menu.inc"\n#endif\nextern "C" {\nBOOL WINAPI DllMain')
rep('Ctx* x = i->second;\n        if (d && d->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) {', 'Ctx* x = i->second;\n#ifdef VKB\n        if (d && d->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) { x = modelSwitch(i); gClock.begin(x->dev, ((const ffxDispatchDescUpscale*)d)->commandList); }\n#define DONE(x, u) (gClock.end((u)->commandList), menuDraw(x, u))\n#else\n#define DONE(x, u) (void)0\n#endif\n        if (d && d->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) {')
rep('if (record(x, u, ow, oh)) { precompileOther(x);', 'if (record(x, u, ow, oh)) { DONE(x, u); precompileOther(x);')
rep('ovAfter(x, u, off ? "Mode: Exact" : gWhy.load()); return FFX_API_RETURN_OK; }\n#endif', 'ovAfter(x, u, off ? "Mode: Exact" : gWhy.load()); DONE(x, u); return FFX_API_RETURN_OK; }\n#endif')
rep('        relX(x);\n#endif\n', '        relX(x); REL(x->psMenu) REL(x->menuBuf) reapCtx(true);\n#endif\n')
rep('gOwn = _stricmp(v, "exact") != 0; }', 'gOwn = _stricmp(v, "exact") != 0; menuIni(); }')
rep('static bool gTab = false;', '#ifdef VKB\nstatic void menuIni();\n#endif\nstatic bool gTab = false;')
rep('OptiProvider_Ffx, asiProc', '\n#ifdef VKB\n        OptiProvider_FfxVk\n#else\n        OptiProvider_Ffx\n#endif\n        , asiProc')
rep('    a->Section("Status");', '    a->Section("Status");\n#ifdef VKB\n    if (gGpuMs > 0.f) { char t[80]; snprintf(t, sizeof t, "GPU time of the upscaler: %.2f ms (recent average)", (double)gGpuMs.load()); a->Text(t); }\n#endif\n   ')
open(sys.argv[2], 'w').write(s)
