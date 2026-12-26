#ifndef LIGHTMASK
#define LIGHTMASK 1
#endif
#ifndef UPSKIP
#define UPSKIP 2
#endif
#ifndef UPCLAMP
#define UPCLAMP 0
#endif
#ifndef FH412
#define FH412 1
#endif
#ifndef HIST10
#define XFMT (c->h10 ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT)
#endif
#ifdef HIST10
#define LQS(lite, s) ((lite) ? [](std::string x) { x.insert(x.size() - 5, "q"); return x; }(s) : std::string(s))
#else
#define LQS(lite, s) (s)
#endif
#ifdef HIST10
#define LQN(lite, a, b) ((lite) ? (b) : (a))
#else
#define LQN(lite, a, b) (a)
#endif
#ifdef HIST10
#define XFMT (c->lite ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT)
#endif
#ifndef HFMT
#define HFMT DXGI_FORMAT_R16G16B16A16_FLOAT
#endif
#ifndef XFMT
#define XFMT DXGI_FORMAT_R16G16B16A16_FLOAT
#endif
// SPDX-License-Identifier: GPL-2.0-or-later
// FSR 4 lossy BETA (render grid): AMD's own FSR 4.1.2 / 4.1.2 Lite network run on a smaller grid, with a full-size final pass of our own. LOSSY: this is not AMD's picture.
//
// BETA, NOT RECOMMENDED TO BUILD ON. Developers: please do not base other projects on this beta (code, shaders, weights, file layout, settings or names).
// Any of it may change or be removed without notice until it is out of beta. Wait for the stable release.
//
// Files: this DLL as amd_fidelityfx_upscaler_dx12.dll, next to it amd_fidelityfx_upscaler_dx12_exact.dll (4.1.2 model) and / or amd_fidelityfx_upscaler_dx12_lite.dll (Lite model):
// they run whatever this build does not handle. Settings: fsr4-lossy-beta.ini next to the DLL, or the OptiScaler tab.
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#include <windows.h>
#include <d3d12.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdarg>
#include <cmath>
#include <string>
#include <cstdlib>
#include <vector>
#include "beta2/fsr4preset.inc"
#include <map>
#include <dxgi1_6.h>
#include <thread>
#include <mutex>
#include <algorithm>
#include "ffx_api.h"
#include "ffx_upscale.h"
#include "dx12/ffx_api_dx12.h"
#include <atomic>
#include "optiscaler_plugin.h"
#ifndef ASI_NAME
#define ASI_NAME "cyboman-asi"
#endif
#define BETA_NOTE "BETA, not recommended to build on: anything here may change or be removed without notice until it is out of beta."
struct Real { HMODULE h; PfnFfxCreateContext create; PfnFfxDestroyContext destroy; PfnFfxConfigure configure; PfnFfxQuery query; PfnFfxDispatch dispatch; }; static Real reals[2];      // 0 = 4.1.2 exact, 1 = Lite exact
static HMODULE self; static std::atomic<int> gModel{1}; struct Asset { const char* n; const unsigned char *b, *e; }; extern "C" { extern const Asset nsassets[]; }
static FILE* logf_; static char dir[MAX_PATH]; static std::recursive_mutex mtx;
static void logm(const char* f, ...) { if (!logf_) return; va_list a; va_start(a, f); vfprintf(logf_, f, a); va_end(a); fputc('\n', logf_); fflush(logf_); }
static char inif[MAX_PATH]; static const char* iniSec = "cyboman-fsr4";
static float iniNum(const char* k, float d) { char v[32]; GetPrivateProfileStringA(iniSec, k, "", v, sizeof v, inif); return v[0] && _stricmp(v, "auto") ? (float)atof(v) : d; }
static char gFlav[16] = ""; static char gFlavWhy[96] = ""; static bool gFlavFile = false;
static const char* exactFlavor() {
    char v[24]; GetPrivateProfileStringA(iniSec, "ExactFlavor", "auto", v, sizeof v, inif);
    static const char* ok[4] = {"rx7000", "rx6000", "igpu-rdna3", "igpu-rdna2"};
    for (int i = 0; i < 4; i++) if (!_stricmp(v, ok[i])) { strcpy(gFlav, ok[i]); strcpy(gFlavWhy, "ExactFlavor in the ini"); return gFlav; }
    unsigned ven = 0, dev = 0; wchar_t nm[128] = L"";
    typedef HRESULT (WINAPI *CF)(REFIID, void**); HMODULE dx = LoadLibraryA("dxgi.dll"); CF cf = dx ? (CF)GetProcAddress(dx, "CreateDXGIFactory1") : nullptr; IDXGIFactory1* f = nullptr;
    if (cf && SUCCEEDED(cf(__uuidof(IDXGIFactory1), (void**)&f))) { IDXGIAdapter1* a = nullptr; IDXGIFactory6* f6 = nullptr; HRESULT h = E_FAIL;
        if (SUCCEEDED(f->QueryInterface(__uuidof(IDXGIFactory6), (void**)&f6))) { h = f6->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, __uuidof(IDXGIAdapter1), (void**)&a); f6->Release(); }
        if (FAILED(h) || !a) { a = nullptr; h = f->EnumAdapters1(0, &a); }
        if (SUCCEEDED(h) && a) { DXGI_ADAPTER_DESC1 ds; if (SUCCEEDED(a->GetDesc1(&ds))) { ven = ds.VendorId; dev = ds.DeviceId; wcsncpy(nm, ds.Description, 127); } a->Release(); } f->Release(); }
    const char* fl = "igpu-rdna3"; const char* w = "other GPU";
    if (ven == 0x1002) {
        if ((dev >= 0x73A0 && dev <= 0x73FF) || (dev >= 0x7420 && dev <= 0x743F)) { fl = "rx6000"; w = "RX 6000 desktop GPU"; }
        else if (dev >= 0x7440 && dev <= 0x749F) { fl = "rx7000"; w = "RX 7000 desktop GPU"; }
        else if (dev == 0x163F || dev == 0x1435 || dev == 0x1681 || dev == 0x164E || dev == 0x1506 || dev == 0x13C0) { fl = "igpu-rdna2"; w = "RDNA 2 graphics in the processor"; }
        else if (dev == 0x15BF || dev == 0x15C8 || dev == 0x1900 || dev == 0x1901 || dev == 0x150E || dev == 0x1586 || dev == 0x1114) { w = "RDNA 3 graphics in the processor"; }
        else if (dev >= 0x7550 && dev <= 0x75BF) w = "RX 9000 GPU";
        else w = "other AMD GPU";
    }
    strcpy(gFlav, fl); snprintf(gFlavWhy, sizeof gFlavWhy, "automatic: %s, %04x:%04x", w, ven, dev); logm("GPU: %ls (%04x:%04x)", nm, ven, dev); return gFlav;
}
static char gAsiDir[MAX_PATH] = "";
static void asiSubDir() { char p[MAX_PATH] = ""; GetModuleFileNameA(self, p, MAX_PATH); size_t L = strlen(p); if (!(L > 4 && !_stricmp(p + L - 4, ".asi"))) return; snprintf(gAsiDir, MAX_PATH, "%s", dir);
  const char* od = getenv("FSR4BETA_DIR"); if (od && *od) return; static const char* fn[3] = { "cyboman-fsr4.ini", "amd_fidelityfx_upscaler_dx12_exact.dll", "amd_fidelityfx_upscaler_dx12_lite.dll" };
  for (int i = 0; i < 3; i++) { char q[MAX_PATH]; snprintf(q, MAX_PATH, "%scyboman\\%s", dir, fn[i]); if (GetFileAttributesA(q) != INVALID_FILE_ATTRIBUTES) { if (strlen(dir) + 9 < MAX_PATH) strcat(dir, "cyboman\\"); return; } } }
static bool loadNow = true;
static void init() {
    static bool base = false, loaded = false; if (loaded) return; if (!base) { base = true; GetModuleFileNameA(self, dir, MAX_PATH); char* s = strrchr(dir, '\\'); if (s) s[1] = 0; { const char* od = getenv("FSR4BETA_DIR"); if (od && *od && strlen(od) < MAX_PATH - 2) { strcpy(dir, od); size_t L = strlen(dir); if (dir[L - 1] != '\\') { dir[L] = '\\'; dir[L + 1] = 0; } } } asiSubDir();
#ifdef TESTDIR
    strcpy(dir, TESTDIR);
#endif
    char r[MAX_PATH]; snprintf(inif, MAX_PATH, "%scyboman-fsr4.ini", dir); if (GetFileAttributesA(inif) == INVALID_FILE_ATTRIBUTES) { char o[MAX_PATH]; snprintf(o, MAX_PATH, "%sfsr4-lossy-beta.ini", dir); if (GetFileAttributesA(o) != INVALID_FILE_ATTRIBUTES) { strcpy(inif, o); iniSec = "fsr4-lossy-beta"; } } static const char* rn[2] = {"exact", "lite"};
    snprintf(r, MAX_PATH, "%scyboman-fsr4.log", dir); logf_ = fopen(r, "w"); logm("Cyboman FSR 4 " VNAME); logm("settings file: %s", inif); logm(BETA_NOTE);
    char v[16]; GetPrivateProfileStringA(iniSec, "Model", "lite", v, sizeof v, inif); gModel = !_stricmp(v, "4.1.2") || !_stricmp(v, "full") || !_stricmp(v, "4.1.2 full") || !_stricmp(v, "4.1.1") ? 0 : 1;
    }
    if (!loadNow) return; loaded = true; { char r[MAX_PATH]; static const char* rn[2] = {"exact", "lite"};
    for (int i = 0; i < 2; i++) { snprintf(r, MAX_PATH, "%samd_fidelityfx_upscaler_dx12_%s.dll", dir, rn[i]); if (i == 0) { const char* fl = exactFlavor(); char rf[MAX_PATH]; snprintf(rf, MAX_PATH, "%samd_fidelityfx_upscaler_dx12_exact_%s.dll", dir, fl); gFlavFile = GetFileAttributesA(rf) != INVALID_FILE_ATTRIBUTES; if (gFlavFile) strcpy(r, rf); logm("exact flavor %s (%s): %s", fl, gFlavWhy, gFlavFile ? "its own file" : "no file for it, using amd_fidelityfx_upscaler_dx12_exact.dll"); } Real& q = reals[i]; q.h = LoadLibraryA(r); DWORD le = q.h ? 0 : GetLastError(); if (q.h) { q.create = (PfnFfxCreateContext)GetProcAddress(q.h, "ffxCreateContext"); q.destroy = (PfnFfxDestroyContext)GetProcAddress(q.h, "ffxDestroyContext"); q.configure = (PfnFfxConfigure)GetProcAddress(q.h, "ffxConfigure"); q.query = (PfnFfxQuery)GetProcAddress(q.h, "ffxQuery"); q.dispatch = (PfnFfxDispatch)GetProcAddress(q.h, "ffxDispatch"); }
        if (!(q.create && q.destroy && q.configure && q.query && q.dispatch)) q = Real{}; if (q.create) logm("%s DLL: ok", rn[i]); else logm("%s DLL: %s (error %lu%s)", rn[i], le == 126 ? "could not be loaded: the file or a Windows runtime it needs is missing" : "not usable", le, le == 126 ? "; the Microsoft Visual C++ Redistributable may be needed" : ""); }
    }
}
static Real* pick(int m) { return reals[m].create ? &reals[m] : reals[1 - m].create ? &reals[1 - m] : nullptr; }
static std::atomic<float> gKu{-1.f}; static std::atomic<int> gSkip{-1}; static std::atomic<float> gGrid{0.f}; static std::atomic<unsigned> gNetW{0}, gNetH{0}, gOutW{0}; static std::atomic<float> gDivNow{0.f}; static std::atomic<unsigned> gSt{0}; static std::atomic<bool> gSharp{false}; static std::atomic<float> gKuNow{0.f}; static std::atomic<bool> gOwn{true}, gCanSkip{false}; static std::atomic<unsigned> gFull{0}, gSkipped{0}, gFallback{0}; static std::atomic<int> gLite{-1}; static char gOther[160]; static std::atomic<const char*> gWhy{""};
static std::vector<char> rdfile(const char* n) { for (const Asset* a = nsassets; a->n; a++) if (!strcmp(a->n, n)) return std::vector<char>((const char*)a->b, (const char*)a->e); return {}; }
#define REL(p) if (p) { (p)->Release(); (p) = nullptr; }
enum { RING = 8, DPER = 31 * 9 };
struct Ctx {
    ID3D12Device* dev = nullptr; Real* re = nullptr; ffxContext real = nullptr; ffxCreateContextDescUpscale ud = {}; ffxCreateBackendDX12Desc be = {}; ffxOverrideVersion ov = {}; bool hasOv = false, hasAlloc = false, ownSince = false; ffxAllocationCallbacks alloc = {}; std::vector<std::vector<char>> cfg; uint64_t vid = 0; int hits = 0, built = 0; DWORD t0 = 0; bool pre = false, preLite = false; uint32_t flags = 0; bool bad = false, ready = false, needReset = true, realReset = false; uint32_t frame = 0; int cur = 0; uint32_t OW = 0, OH = 0, RW = 0, RH = 0, GW = 0, GH = 0; bool up = false, lite = false, f2 = false; float div = 3.f; bool pt = false, autoL = false, autoR = false, h10 = false, uma = false; float div1440 = 3.f; float div1080 = 2.75f; float ku = 1.f, kuBase = 1.f; int skip = 0, fgx = 8, fgy = 8, hgx = 8, hgy = 8; uint64_t n = 0;
    ID3D12RootSignature *rsP = nullptr, *rsC = nullptr, *rsT = nullptr, *rsN = nullptr; ID3D12PipelineState *psPre = nullptr, *psP[2][13] = {}, *psD[10] = {}, *psRC[2] = {}, *psC[13] = {}, *psL[4] = {}, *psLC[5] = {}, *psHL = nullptr, *psLU[4] = {}, *psHLU = nullptr, *psH[2] = {}, *psF[2] = {}, *psA1 = nullptr, *psA2 = nullptr, *psT = nullptr, *psFT = nullptr, *psSPD = nullptr, *psPreU = nullptr, *psFK = nullptr, *psFKT = nullptr, *psFW = nullptr, *psOV = nullptr, *psUM = nullptr; int fskip = 0; uint32_t since = 0, lRW = 0, lRH = 0;
    ID3D12Resource *scr = nullptr, *wts[2] = {}, *wup = nullptr, *cb = nullptr, *hist[2] = {}, *hd16[2] = {}, *umask = nullptr, *feat[2] = {}, *heads = nullptr, *tmp = nullptr, *tmt = nullptr, *exp1 = nullptr, *ex2[2] = {}, *blk = nullptr, *e1up = nullptr, *mip5 = nullptr, *cnt = nullptr, *mvr = nullptr; ID3D12PipelineState* psMVD = nullptr; ID3D12PipelineState* psMVJ = nullptr; DXGI_FORMAT MVF = DXGI_FORMAT_UNKNOWN; float pjx = 0.f, pjy = 0.f; bool hasPJ = false; uint32_t VW = 0, VH = 0; bool spd = false; uint32_t MW = 0, MH = 0; ID3D12DescriptorHeap* heap = nullptr; uint8_t* cbp = nullptr; bool uploaded = false; UINT inc = 0; std::vector<std::pair<uint64_t, ID3D12Object*>> grave;
    void bury(ID3D12Object* o) { if (o) grave.push_back({n + RING, o}); }
    void sweep(bool all) { for (size_t i = 0; i < grave.size();) { if (all || grave[i].first < n) { grave[i].second->Release(); grave.erase(grave.begin() + i); } else i++; } }
};
static std::map<void*, Ctx*> ctxs;
static HRESULT buf(ID3D12Device* d, UINT64 size, D3D12_HEAP_TYPE t, D3D12_RESOURCE_FLAGS f, D3D12_RESOURCE_STATES st, ID3D12Resource** o) { D3D12_HEAP_PROPERTIES hp = {}; hp.Type = t; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; r.Width = size; r.Height = 1; r.DepthOrArraySize = 1; r.MipLevels = 1; r.SampleDesc.Count = 1; r.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; r.Flags = f; return d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, st, nullptr, __uuidof(ID3D12Resource), (void**)o); }
static HRESULT tex(ID3D12Device* d, DXGI_FORMAT f, UINT w, UINT h, ID3D12Resource** o) { D3D12_HEAP_PROPERTIES hp = {}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC r = {}; r.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; r.Width = w; r.Height = h; r.DepthOrArraySize = 1; r.MipLevels = 1; r.Format = f; r.SampleDesc.Count = 1; r.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; return d->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, __uuidof(ID3D12Resource), (void**)o); }
static bool rootsig_(ID3D12Device* d, bool srv, int cbReg, ID3D12RootSignature** o);
static ID3D12Device* gCacheDev = nullptr; static std::map<std::string, ID3D12DeviceChild*> gCache; static std::recursive_mutex gCacheM;      // one reference each, held by the cache
static void cacheFor(ID3D12Device* d) { std::lock_guard<std::recursive_mutex> k(gCacheM); if (gCacheDev == d) return; if (gCacheDev) logm("new device: %zu cached pipelines dropped", gCache.size()); for (auto& e : gCache) e.second->Release(); gCache.clear(); gCacheDev = d; }
static bool rootsig(ID3D12Device* d, bool srv, int cbReg, ID3D12RootSignature** o) { cacheFor(d); char key[48]; snprintf(key, sizeof key, "rs:%d:%d", (int)srv, cbReg); { std::lock_guard<std::recursive_mutex> k(gCacheM); auto i = gCache.find(key); if (i != gCache.end()) { *o = (ID3D12RootSignature*)i->second; (*o)->AddRef(); return true; } } if (!rootsig_(d, srv, cbReg, o)) return false; std::lock_guard<std::recursive_mutex> k(gCacheM); auto i = gCache.find(key); if (i != gCache.end()) { (*o)->Release(); *o = (ID3D12RootSignature*)i->second; (*o)->AddRef(); return true; } (*o)->AddRef(); gCache[key] = *o; return true; }
static bool rootsig_(ID3D12Device* d, bool srv, int cbReg, ID3D12RootSignature** o) {
    D3D12_DESCRIPTOR_RANGE ru = {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 12, 0, 0, 0}, rs = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 19, 0, 0, 0}; D3D12_ROOT_PARAMETER p[3] = {}; int n = 0;
    p[n].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[n].DescriptorTable.NumDescriptorRanges = 1; p[n].DescriptorTable.pDescriptorRanges = &ru; n++;
    if (srv) { p[n].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[n].DescriptorTable.NumDescriptorRanges = 1; p[n].DescriptorTable.pDescriptorRanges = &rs; n++; }
    if (cbReg >= 0) { p[n].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[n].Descriptor.ShaderRegister = cbReg; n++; }
    D3D12_STATIC_SAMPLER_DESC s = {}; s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s.MaxLOD = D3D12_FLOAT32_MAX; s.MaxAnisotropy = 16; s.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; s.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
    D3D12_ROOT_SIGNATURE_DESC rd = {(UINT)n, p, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE}; ID3DBlob *b = nullptr, *e = nullptr; HMODULE m = GetModuleHandleA("d3d12.dll"); auto ser = (PFN_D3D12_SERIALIZE_ROOT_SIGNATURE)GetProcAddress(m, "D3D12SerializeRootSignature"); if (!ser) return false;
    HRESULT h = ser(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e); if (FAILED(h)) return false; h = d->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), __uuidof(ID3D12RootSignature), (void**)o); b->Release(); return SUCCEEDED(h);
}
static bool pso_(Ctx* c, ID3D12RootSignature* rs, const char* file, ID3D12PipelineState** o);
static std::string nlName(const Ctx* c, const char* f) {      // NL 12-04
    std::string s(f); if (!(c->flags & 256u)) return s; static const char* L[] = {"F_d5.dxil", "F_ptd.dxil", "F_fast.dxil", "F.dxil", "Fk_d5.dxil", "Fk_ptd.dxil", "T.dxil"};
    for (const char* x : L) if (s == x) { s.insert(s.size() - 5, "_nl"); return s; }
    if ((s == "rcas_in.dxil" || s == "rcas_ae.dxil") && !rdfile("rcas_nl.dxil").empty()) return "rcas_nl.dxil";      // AMD's RCAS for non-linear color (no exposure, no inverse)
    if (s.rfind("ourpre_0x", 0) == 0) s.erase(0, 3); if (s.rfind("pre_0x", 0) == 0 && s.find('q') == std::string::npos) { char b[32]; snprintf(b, sizeof b, "pre_0x%lx.dxil", strtoul(s.c_str() + 4, nullptr, 16) | 0x100ul); return b; }
    return s; }
static bool pso(Ctx* c, ID3D12RootSignature* rs, const char* file0, ID3D12PipelineState** o) { std::string nf = nlName(c, file0); if (c->flags & 2) { static const char* dm[] = {"F_d5", "F_ptd", "F_fast", "F", "Fk_d5", "Fk_ptd", "F_d5_nl", "F_ptd_nl", "F_fast_nl", "F_nl", "Fk_d5_nl", "Fk_ptd_nl"}; for (auto n : dm) if (nf == std::string(n) + ".dxil") { std::string t = std::string(n) + "_dm.dxil"; if (!rdfile(t.c_str()).empty()) nf = t; break; } } const char* file = nf.c_str(); cacheFor(c->dev); char key[160]; snprintf(key, sizeof key, "ps:%p:%s", (void*)rs, file); { std::lock_guard<std::recursive_mutex> k(gCacheM); auto i = gCache.find(key); if (i != gCache.end()) { *o = (ID3D12PipelineState*)i->second; (*o)->AddRef(); c->hits++; return true; } } if (!pso_(c, rs, file, o)) return false; std::lock_guard<std::recursive_mutex> k(gCacheM); auto i = gCache.find(key); if (i != gCache.end()) { (*o)->Release(); *o = (ID3D12PipelineState*)i->second; (*o)->AddRef(); c->built++; return true; } (*o)->AddRef(); gCache[key] = *o; c->built++; return true; }
static bool pso_(Ctx* c, ID3D12RootSignature* rs, const char* file, ID3D12PipelineState** o) { auto v = rdfile(file); if (v.empty()) { logm("missing shader %s", file); return false; } D3D12_COMPUTE_PIPELINE_STATE_DESC d = {}; d.pRootSignature = rs; d.CS.pShaderBytecode = v.data(); d.CS.BytecodeLength = v.size(); HRESULT h = c->dev->CreateComputePipelineState(&d, __uuidof(ID3D12PipelineState), (void**)o); if (FAILED(h)) logm("pipeline %s failed %08lx", file, (long)h); return SUCCEEDED(h); }
static bool amdPre(ID3D12Device* d);
static std::atomic<bool> gOverlay{false}; static std::atomic<bool> gFastHist{true}; static std::atomic<bool> gUmaG{false}; static std::atomic<int> gRules{0}; static bool ovOn(const ffxDispatchDescUpscale* d); static void ovFill(uint8_t* cb, Ctx* c, const ffxDispatchDescUpscale* d, uint32_t ow, uint32_t oh, const char* why, bool sk, uint32_t* W, uint32_t* H);
static bool setup(Ctx* c) {      // device-lifetime objects
    if (c->ready) return true; if (c->bad) return false; c->bad = true; ID3D12Device* d = c->dev; c->t0 = GetTickCount(); c->lite = c->pre ? c->preLite : gModel == 1; { D3D12_FEATURE_DATA_ARCHITECTURE1 ar = {}; c->uma = SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &ar, sizeof ar)) && ar.UMA; gUmaG = c->uma; } c->f2 = !rdfile("f2.txt").empty(); c->pt = !rdfile("pt.txt").empty(); c->autoL = c->lite && !c->pt && rdfile("ffile.txt").empty() && rdfile("div.txt").empty() && rdfile("f2.txt").empty() && rdfile("noauto.txt").empty(); c->autoR = !c->lite && !c->pt && rdfile("ffile.txt").empty() && rdfile("div.txt").empty() && rdfile("f2.txt").empty() && rdfile("noauto.txt").empty() && !rdfile("F_d5.dxil").empty() && !rdfile("F_ptd.dxil").empty() && !rdfile("T.dxil").empty() && !rdfile("ourpre_0x0.dxil").empty() && !rdfile("ourpre_0x8.dxil").empty() && !rdfile("ourpre_0x20.dxil").empty() && !rdfile("ourpre_0x28.dxil").empty(); if (rdfile("d1440.txt").size()) c->div1440 = 2.75f; { auto t = rdfile("d1080.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); float f = (float)atof(s.c_str()); if (f >= 2.f && f <= 4.f) c->div1080 = f; } } { auto t = rdfile("ku.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); float f = (float)atof(s.c_str()); if (f >= 0.5f && f <= 2.f) c->ku = f; } else c->ku = 1.2f; c->kuBase = c->ku; if (!c->pre) gLite = c->lite ? 1 : 0; { auto t = rdfile("grid.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); float f = (float)atof(s.c_str()); if (f >= 2.f && f <= 4.f && gGrid.load() == 0.f) gGrid = f; } } } { auto t = rdfile("skip.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); c->skip = atoi(s.c_str()); } } c->spd = rdfile("aeold.txt").empty() && !rdfile("SPD.dxil").empty(); { auto t = rdfile("fskip.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); c->fskip = atoi(s.c_str()); if (c->fskip < 2 || c->fskip > 16) c->fskip = 0; } int gs = gSkip.load(); if (gs >= 0) c->fskip = gs; else gSkip = c->fskip; } char fn[64], hn[64] = "H_lite.dxil"; strcpy(fn, c->autoL || c->autoR ? LQN(c->lite, "F_d5.dxil", "F_d5q.dxil") : "F.dxil"); { auto t = rdfile("ffile.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); sscanf(s.c_str(), "%60s %d %d", fn, &c->fgx, &c->fgy); } t = rdfile("hfile.txt"); if (!t.empty()) { std::string s((const char*)t.data(), t.size()); sscanf(s.c_str(), "%60s %d %d", hn, &c->hgx, &c->hgy); } } { auto dv = rdfile("div.txt"); if (!dv.empty()) { std::string s((const char*)dv.data(), dv.size()); float f = (float)atof(s.c_str()); if (f >= 1.5f && f <= 6.f) c->div = f; } }
    if (!rootsig(d, true, 1, &c->rsP) || !rootsig(d, false, 0, &c->rsC) || !rootsig(d, true, 0, &c->rsT) || !rootsig(d, true, -1, &c->rsN)) { logm("root signature failed"); return false; }
    if (!pso(c, c->rsP, LQS(c->lite, std::string(((c->autoL && !amdPre(d)) || c->autoR || !rdfile("ourpre.txt").empty()) ? "our" : "").append((c->flags & 32) ? ((c->flags & 8) ? "pre_0x28.dxil" : "pre_0x20.dxil") : ((c->flags & 8) ? "pre_0x8.dxil" : "pre_0x0.dxil"))).c_str(), &c->psPre) || (c->spd ? !pso(c, c->rsT, "SPD.dxil", &c->psSPD) : (!pso(c, c->rsP, "AE1.dxil", &c->psA1) || !pso(c, c->rsP, "AE2.dxil", &c->psA2))) || ((c->pt || c->autoL || c->autoR) && !pso(c, c->rsP, "T.dxil", &c->psT)) || ((c->flags & 2) && !pso(c, c->rsP, "MVD.dxil", &c->psMVD)) || ((c->flags & 4) && !(c->flags & 2) && !pso(c, c->rsP, "MVJ.dxil", &c->psMVJ)) || ((c->autoL || c->autoR) && !pso(c, c->rsP, LQN(c->lite, "F_ptd.dxil", "F_ptdq.dxil"), &c->psFT)) || !pso(c, c->rsP, "H_up.dxil", &c->psH[1]) || !pso(c, c->rsP, "H_reg.dxil", &c->psH[0]) || !pso(c, c->rsP, "F_fast.dxil", &c->psF[1]) || !pso(c, c->rsP, c->f2 ? "F2.dxil" : fn, &c->psF[0])) return false;
    if (c->lite) { for (int k = 1; k <= 3; k++) { char f[32]; snprintf(f, 32, "l%d.dxil", k); if (!pso(c, c->rsT, f, &c->psL[k])) return false; } for (int k = 0; k < 5; k++) { char f[32]; snprintf(f, 32, "lc%d.dxil", k); if (!pso(c, c->rsC, f, &c->psLC[k])) return false; } if (!(pso(c, c->rsP, hn, &c->psHL) && (!c->lite || rdfile("l1u.dxil").empty() || (pso(c, c->rsT, "l1u.dxil", &c->psLU[1]) && pso(c, c->rsT, "l2u.dxil", &c->psLU[2]) && pso(c, c->rsT, "l3u.dxil", &c->psLU[3]) && pso(c, c->rsP, "H_lite_up.dxil", &c->psHLU))))) return false; }
    for (int u = 0; u < (c->lite ? 0 : 2); u++) for (int k = 1; k <= 12; k++) { char f[32]; snprintf(f, 32, u ? "p%d.dxil" : "r%d.dxil", k); bool n = k == 3 || k == 6 || k == 7 || k == 8; if (!pso(c, n ? c->rsN : c->rsT, f, &c->psP[u][k])) return false; }
    if (!c->lite) { D3D12_FEATURE_DATA_D3D12_OPTIONS1 w = {}; if (SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &w, sizeof w)) && w.WaveOps && w.WaveLaneCountMin <= 64 && w.WaveLaneCountMax >= 64) for (int k = 6; k <= 9; k++) { char f[32]; snprintf(f, 32, "d%d.dxil", k); if (!rdfile(f).empty() && !pso(c, k == 9 ? c->rsT : c->rsN, f, &c->psD[k])) c->psD[k] = nullptr; } }
    for (int k = 0; k < (c->lite ? 0 : 13); k++) { char f[32]; snprintf(f, 32, "c%d.dxil", k); if (!pso(c, c->rsC, f, &c->psC[k])) return false; }
    if (!c->pre) {
    auto w = rdfile(c->lite ? (rdfile("weights_lite_up.bin").empty() ? "weights_lite.bin" : "weights_lite_up.bin") : "weights.bin"), wr = rdfile(c->lite ? "weights_lite.bin" : "weights_reg.bin"); if (w.size() != 131072 || wr.size() != 131072) { logm("weights.bin missing"); return false; }
    if (FAILED(buf(d, 99820992, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, &c->scr)) || FAILED(buf(d, 131072, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, &c->wts[1])) || FAILED(buf(d, 131072, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST, &c->wts[0])) || FAILED(buf(d, 2 * 131072 + 1024, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, &c->wup)) || FAILED(buf(d, RING * 6 * 512, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ, &c->cb))) { logm("buffers failed: out of video memory"); return false; }
    void* m; c->wup->Map(0, nullptr, &m); memcpy(m, w.data(), 131072); memcpy((char*)m + 131072, wr.data(), 131072); float one = 1.0f; memcpy((char*)m + 2 * 131072, &one, 4); c->wup->Unmap(0, nullptr); c->cb->Map(0, nullptr, (void**)&c->cbp);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = RING * DPER; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE; if (FAILED(d->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void**)&c->heap))) return false; c->inc = d->GetDescriptorHandleIncrementSize(hd.Type);
    if (FAILED(tex(d, DXGI_FORMAT_R32_FLOAT, 1, 1, &c->exp1)) || FAILED(tex(d, DXGI_FORMAT_R32_FLOAT, 2, 1, &c->ex2[0])) || FAILED(tex(d, DXGI_FORMAT_R32_FLOAT, 2, 1, &c->ex2[1])) || FAILED(tex(d, DXGI_FORMAT_R32_FLOAT, 64, 64, &c->blk)) || (c->spd && FAILED(tex(d, DXGI_FORMAT_R32_UINT, 1, 1, &c->cnt)))) return false;
    }
    if (!rdfile("FW_d5.dxil").empty() && !rdfile(c->lite || c->autoR ? "Fk_d5.dxil" : "Fk.dxil").empty()) { gCanSkip = true; if (!pso(c, c->rsP, c->lite || c->autoR ? LQN(c->lite, "Fk_d5.dxil", "Fk_d5q.dxil") : "Fk.dxil", &c->psFK) || !pso(c, c->rsP, "FW_d5.dxil", &c->psFW) || ((c->pt || c->autoL || c->autoR) && !pso(c, c->rsP, LQN(c->lite, "Fk_ptd.dxil", "Fk_ptdq.dxil"), &c->psFKT))) return false; }
    if (!rdfile("rcas_ae.dxil").empty() && (!pso(c, c->rsT, LQN(c->lite, "rcas_in.dxil", "rcas_inq.dxil"), &c->psRC[0]) || !pso(c, c->rsT, LQN(c->lite, "rcas_ae.dxil", "rcas_aeq.dxil"), &c->psRC[1]))) return false;      // AMD's sharpening pass (input exposure / auto exposure)
    if (!rdfile("OV.dxil").empty() && !pso(c, c->rsT, "OV.dxil", &c->psOV)) c->psOV = nullptr;
#ifdef UMASK
    if (!pso(c, c->rsP, "UM.dxil", &c->psUM)) return false;
#endif
      // beta 2 overlay text (optional)
    if (c->autoR && !pso(c, c->rsP, (c->flags & 32) ? ((c->flags & 8) ? "pre_0x28.dxil" : "pre_0x20.dxil") : ((c->flags & 8) ? "pre_0x8.dxil" : "pre_0x0.dxil"), &c->psPreU)) return false;
    c->bad = false; c->ready = true; logm("pipelines ready in %lu ms (%d compiled, %d reused): model %s, flags 0x%x, split passes %s, settings: grid %.2f width %.2f skip %d (0 / negative = auto)", GetTickCount() - c->t0, c->built, c->hits, c->lite ? "lite" : "4.1.2 full", c->flags, c->psD[7] ? "yes" : "no", (double)gGrid.load(), (double)gKu.load(), gSkip.load()); if (c->lite && gModel == 1 && gSkip.load() > 0) logm("note: frame skip with Lite saves little time (3-20%% on an RX 7800 XT) and adds dark specks; a coarser grid with frame skip off is the better trade"); return true;
}
static bool sizes(Ctx* c, uint32_t ow, uint32_t oh, uint32_t rw, uint32_t rh) {
    if (c->autoR) c->pt = ow <= 2560; if (c->autoL) { c->pt = ow <= 2560; c->div = ow <= 1920 ? c->div1080 : ow <= 2560 ? c->div1440 : 3.f; } if ((c->autoL || c->autoR) && gGrid.load() >= 2.f) c->div = gGrid.load(); else if (c->autoR) c->div = 3.f; if ((c->autoL || c->autoR) && c->uma && !(gGrid.load() >= 2.f)) c->div = 3.5f; bool natv = ow == rw && oh == rh; if (natv && !(gGrid.load() >= 2.f)) c->div = 2.5f; if (natv) c->pt = false; bool up = (float)ow >= 2.986f * rw; uint32_t gw = up ? rw : (ow + 1) / 3, gh = up ? rh : (oh + 1) / 3; if (!up && c->div != 3.f && (ow <= 2560 || gGrid.load() >= 2.f || natv)) { gw = (uint32_t)lroundf(ow / c->div / 4.f) * 4; gh = (uint32_t)lroundf(oh / c->div / 4.f) * 4; }
    bool bigC = !up && (gw > 1916 || gh > 1080); if (!up && (gw > 1916 || gh > 1080)) { float dd = std::max((float)ow / 1916.f, (float)oh / 1080.f); gw = (uint32_t)(ow / dd / 4.f) * 4; gh = (uint32_t)(oh / dd / 4.f) * 4; }      // above 4K: coarser grid until it fits the buffers
    c->h10 = (c->lite || FH412) && gFastHist.load(); gDivNow = up ? 0.f : (float)ow / (float)gw; gSt = (up ? 1u : 0u) | (natv ? 2u : 0u) | (c->pt ? 4u : 0u) | (bigC ? 8u : 0u) | (c->h10 ? 16u : 0u) | (c->uma ? 32u : 0u) | ((gRules.load() == 2 || (gRules.load() == 0 && c->uma)) ? 64u : 0u); gNetW = gw; gNetH = gh; gOutW = ow; if (c->hist[0] && c->hist[0]->GetDesc().Format == XFMT && c->OW == ow && c->OH == oh && c->RW == rw && c->RH == rh && c->up == up && c->GW == gw && c->GH == gh) return true; fsr4PresetProbe(ow, rw, natv, up);
    bool gridSame = c->hist[0] && c->OW == ow && c->OH == oh && c->GW == gw && c->GH == gh && c->up == up;
    bool outSame = c->hist[0] && c->hist[0]->GetDesc().Format == XFMT && c->OW == ow && c->OH == oh, hadAny = c->hist[0] != nullptr; if (!gridSame) for (auto& r : {c->feat[0], c->feat[1], c->heads, c->tmp}) c->bury(r); if (!outSame) {
#ifdef DIAG16
 c->bury(c->hd16[0]); c->bury(c->hd16[1]); c->hd16[0] = c->hd16[1] = nullptr;
#endif
 c->bury(c->hist[0]); c->bury(c->umask); c->umask = nullptr; c->bury(c->hist[1]); c->bury(c->tmt); c->tmt = nullptr; c->hist[0] = c->hist[1] = nullptr; } if (!gridSame) c->feat[0] = c->feat[1] = c->heads = c->tmp = nullptr;
    bool ok = true; if (!outSame) for (int i = 0; i < 2; i++) ok &= SUCCEEDED(tex(c->dev, XFMT, ow, oh, &c->hist[i]));
#ifdef UMASK
 if (!c->umask) ok &= SUCCEEDED(tex(c->dev, DXGI_FORMAT_R8_UNORM, (ow + 1) / 2, (oh + 1) / 2, &c->umask));
#endif

#ifdef DIAG16
 if (!outSame) for (int i = 0; i < 2; i++) ok &= SUCCEEDED(tex(c->dev, DXGI_FORMAT_R16G16B16A16_FLOAT, ow, oh, &c->hd16[i]));
#endif
 { uint32_t tw = std::max(ow * 2 / 3, rw) + 2, th = std::max(oh * 2 / 3, rh) + 2; bool small = outSame && c->tmt && (c->tmt->GetDesc().Width < tw || c->tmt->GetDesc().Height < th); if (small) { c->bury(c->tmt); c->tmt = nullptr; } if ((!outSame || small || !c->tmt) && c->pt) ok &= SUCCEEDED(tex(c->dev, DXGI_FORMAT_R16G16B16A16_FLOAT, tw, th, &c->tmt)); }
    if (!gridSame) { for (int i = 0; i < 2; i++) ok &= SUCCEEDED(tex(c->dev, DXGI_FORMAT_R8G8B8A8_UNORM, 2 * gw, 2 * gh, &c->feat[i])); ok &= SUCCEEDED(tex(c->dev, HFMT, 2 * gw, 2 * gh, &c->heads)) && SUCCEEDED(tex(c->dev, DXGI_FORMAT_R16G16B16A16_FLOAT, 2 * gw, 2 * gh, &c->tmp)); }
    if (!ok) { logm("sizes: output %ux%u network %ux%u: out of video memory, the exact DLL runs", ow, oh, gw, gh); c->OW = c->OH = c->GW = c->GH = 0; c->needReset = true; gWhy = "out of video memory"; return false; }
    c->OW = ow; c->OH = oh; c->RW = rw; c->RH = rh; c->GW = gw; c->GH = gh; c->up = up; if (!gridSame) c->needReset = true; logm("sizes: output %ux%u render %ux%u network %ux%u %s%s %s", ow, oh, rw, rh, gw, gh, up ? "UP weights" : "regular weights", hadAny ? " (changed)" : "", ok ? "ok" : "FAILED"); return ok;
}
static DXGI_FORMAT srvfmt(DXGI_FORMAT f) {
    switch (f) { case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_D32_FLOAT: return DXGI_FORMAT_R32_FLOAT; case DXGI_FORMAT_R24G8_TYPELESS: case DXGI_FORMAT_D24_UNORM_S8_UINT: return DXGI_FORMAT_R24_UNORM_X8_TYPELESS; case DXGI_FORMAT_R32G8X24_TYPELESS: case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; case DXGI_FORMAT_R16_TYPELESS: case DXGI_FORMAT_D16_UNORM: return DXGI_FORMAT_R16_UNORM;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS: return DXGI_FORMAT_R16G16B16A16_FLOAT; case DXGI_FORMAT_R32G32B32A32_TYPELESS: return DXGI_FORMAT_R32G32B32A32_FLOAT; case DXGI_FORMAT_R16G16_TYPELESS: return DXGI_FORMAT_R16G16_FLOAT; case DXGI_FORMAT_R32G32_TYPELESS: return DXGI_FORMAT_R32G32_FLOAT; case DXGI_FORMAT_R10G10B10A2_TYPELESS: return DXGI_FORMAT_R10G10B10A2_UNORM; case DXGI_FORMAT_R8G8B8A8_TYPELESS: return DXGI_FORMAT_R8G8B8A8_UNORM; default: return f; }
}
static D3D12_RESOURCE_STATES dxstate(uint32_t s) { D3D12_RESOURCE_STATES r = D3D12_RESOURCE_STATE_COMMON; if (s & FFX_API_RESOURCE_STATE_UNORDERED_ACCESS) r |= D3D12_RESOURCE_STATE_UNORDERED_ACCESS; if (s & FFX_API_RESOURCE_STATE_COMPUTE_READ) r |= D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; if (s & FFX_API_RESOURCE_STATE_PIXEL_READ) r |= D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; if (s & FFX_API_RESOURCE_STATE_COPY_SRC) r |= D3D12_RESOURCE_STATE_COPY_SOURCE; if (s & FFX_API_RESOURCE_STATE_COPY_DEST) r |= D3D12_RESOURCE_STATE_COPY_DEST; if (s & FFX_API_RESOURCE_STATE_INDIRECT_ARGUMENT) r |= D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT; if (s & FFX_API_RESOURCE_STATE_RENDER_TARGET) r |= D3D12_RESOURCE_STATE_RENDER_TARGET; return r; }
typedef std::vector<D3D12_RESOURCE_BARRIER> BV;
static void tr(BV& b, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES z) { if (a == z || !r) return; D3D12_RESOURCE_BARRIER x = {}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a; x.Transition.StateAfter = z; b.push_back(x); }
static void uav(BV& b, ID3D12Resource* r) { D3D12_RESOURCE_BARRIER x = {}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; x.UAV.pResource = r; b.push_back(x); }
static void flush(ID3D12GraphicsCommandList* l, BV& b) { if (!b.empty()) l->ResourceBarrier((UINT)b.size(), b.data()); b.clear(); }
static const D3D12_RESOURCE_STATES SR = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, UA = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
static bool no(const char* w) { if (gWhy.exchange(w) != w && *w) logm("exact DLL runs: %s", w); return false; }
static bool eligible(Ctx* c, const ffxDispatchDescUpscale* d, uint32_t& ow, uint32_t& oh) {
    ow = d->upscaleSize.width; oh = d->upscaleSize.height; if (!ow || !oh) return false; uint32_t rw = d->renderSize.width, rh = d->renderSize.height; if (!rw || !rh) return false;
    static const bool liteUp = !rdfile("l1u.dxil").empty(); if (c->lite && !liteUp && (float)ow >= 2.986f * rw) return no("Ultra Performance with the Lite model");
    bool natv = ow == rw && oh == rh; 
#ifndef ANYR
    if (natv && !(c->ready ? c->lite : (c->pre ? c->preLite : gModel == 1))) return no("native AA with the 4.1.2 Full model (Lite only so far)"); if (natv) { int sk = gSkip.load(); if (sk < 0) sk = c->fskip; if (sk < 2) return no("native AA without frame skip (exact Lite is as fast there)"); } if (!natv && ((float)ow < 1.499f * rw || (float)oh < 1.499f * rh)) return no("render size between native and two thirds of the output");
#endif
    if (ow > 5760 || oh > 3240) return no("output above 5760x3240"); if ((float)ow >= 2.986f * rw && (rw > 1916 || rh > 1080)) return no("Ultra Performance render above 1916x1080");
    if (c->bad) return no("setup failed (out of video memory?), see cyboman-fsr4.log"); static const bool nlOk = !rdfile("F_d5_nl.dxil").empty(); if ((c->flags & 6) == 6) return no("display-resolution motion vectors with jitter cancellation"); if (c->flags & ~(1u | (rdfile("MVD.dxil").empty() ? 0u : 2u) | (rdfile("MVJ.dxil").empty() ? 0u : 4u) | 8u | 16u | 32u | 64u | 128u | 512u | (nlOk ? 256u : 0u))) return no("a game setting this build does not know"); static const bool nlRc = !rdfile("rcas_nl.dxil").empty(); if ((c->flags & 256u) && d->enableSharpening && !nlRc) return no("sharpening with non-linear color"); if (d->flags & ~1u) return no("non-linear color input (sRGB / PQ)"); if (!d->color.resource || !d->depth.resource || !d->motionVectors.resource || !d->output.resource || !d->commandList) return no("missing input"); gWhy = ""; return true;
}
static bool record(Ctx* c, const ffxDispatchDescUpscale* d, uint32_t ow, uint32_t oh) {
    if (!setup(c) || !sizes(c, ow, oh, d->renderSize.width, d->renderSize.height)) return false;
    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList; ID3D12Device* dev = c->dev; uint32_t ri = (uint32_t)(c->n % RING), rw = c->RW, rh = c->RH, gw = c->GW, gh = c->GH, iw = 2 * gw, ih = 2 * gh; int a = c->cur, b = 1 - c->cur; BV bv;
    bool reset = d->reset || c->needReset; if (reset) c->since = 0; { float w = gKu.load(); bool wide = (c->autoL || c->autoR) && (c->div > 3.01f || (ow <= 1920 && c->div >= 2.95f && c->lite)); c->ku = (w >= 0.5f && w <= 2.f) ? w : (c->kuBase != 1.f && wide) ? std::max(c->kuBase, 1.35f) : c->kuBase; gKuNow = c->ku; int gs = gSkip.load(); if (gs >= 0) c->fskip = gs; } bool sk = c->fskip && c->psFK && !reset && c->lRW == c->RW && c->lRH == c->RH && (UPSKIP || !c->up) && !c->f2 && c->since % c->fskip == (uint32_t)c->fskip - 1 && (UPSKIP || !(ow > 2 * c->RW && oh > 2 * c->RH)); c->since++; (sk ? gSkipped : gFull)++; c->lRW = c->RW; c->lRH = c->RH; ID3D12Resource *col = (ID3D12Resource*)d->color.resource, *dep = (ID3D12Resource*)d->depth.resource, *mv = (ID3D12Resource*)d->motionVectors.resource, *exr = (ID3D12Resource*)d->exposure.resource, *out = (ID3D12Resource*)d->output.resource; D3D12_RESOURCE_STATES sc = dxstate(d->color.state), sd = dxstate(d->depth.state), sm = dxstate(d->motionVectors.state), sx = dxstate(d->exposure.state), so = dxstate(d->output.state);
    if (!c->uploaded) {
        l->CopyBufferRegion(c->wts[1], 0, c->wup, 0, 131072); l->CopyBufferRegion(c->wts[0], 0, c->wup, 131072, 131072); D3D12_TEXTURE_COPY_LOCATION dl = {}, sl = {}; dl.pResource = c->exp1; dl.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; sl.pResource = c->wup; sl.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; sl.PlacedFootprint.Offset = 2 * 131072; sl.PlacedFootprint.Footprint = {DXGI_FORMAT_R32_FLOAT, 1, 1, 1, 256};
        tr(bv, c->exp1, UA, D3D12_RESOURCE_STATE_COPY_DEST); flush(l, bv); l->CopyTextureRegion(&dl, 0, 0, 0, &sl, nullptr); tr(bv, c->exp1, D3D12_RESOURCE_STATE_COPY_DEST, SR); tr(bv, c->wts[0], D3D12_RESOURCE_STATE_COPY_DEST, SR); tr(bv, c->wts[1], D3D12_RESOURCE_STATE_COPY_DEST, SR); flush(l, bv); c->uploaded = true; }
    // constants: 0 = frame (F), 1 = prepass at the 2 x render virtual output, 2 = size table
    uint8_t* cbp = c->cbp + ri * 6 * 512; D3D12_GPU_VIRTUAL_ADDRESS cba = c->cb->GetGPUVirtualAddress() + ri * 6 * 512; float pre = d->preExposure > 0 ? d->preExposure : 1.0f;
    for (int q = 0; q < 2; q++) { float* f = (float*)(cbp + q * 512); uint32_t* u = (uint32_t*)f; memset(f, 0, 256); float w = (float)(q ? iw : ow), h = (float)(q ? ih : oh);
        f[0] = 1.f / w; f[1] = 1.f / h; f[2] = w / rw; f[3] = h / rh; f[4] = (float)rw / w; f[5] = (float)rh / h; f[6] = d->jitterOffset.x; f[7] = d->jitterOffset.y; f[8] = d->motionVectorScale.x / rw; f[9] = d->motionVectorScale.y / rh; f[10] = w; f[11] = h; f[12] = w; f[13] = h; u[16] = (uint32_t)w; u[17] = (uint32_t)h; u[18] = reset ? 1 : 0; u[19] = rw; u[20] = rh; f[21] = pre; f[22] = pre; u[23] = 0; if (!q && c->h10) f[23] = 0.00034f; if (!q) { int rs = gRules.load(); f[31] = (float)((rs == 2 || (rs == 0 && c->uma)) ? LIGHTMASK : 7); } f[32] = (c->flags & 8) ? 1.f : 0.f; if (!q && (c->flags & 4)) { const float sx = d->motionVectorScale.x, sy = d->motionVectorScale.y; f[14] = (c->hasPJ && sx != 0.f) ? (c->pjx - d->jitterOffset.x) / sx : 0.f; f[15] = (c->hasPJ && sy != 0.f) ? (c->pjy - d->jitterOffset.y) / sy : 0.f; } f[33] = (c->flags & 32) ? 1.f : 0.f; f[24] = (c->up && !(UPSKIP == 2 && sk) && !UPCLAMP) ? 0.f : 0.08f; static const std::vector<float> gt = [] { auto v = rdfile("gate.txt"); std::vector<float> r(5, 0.f); r[3] = -1.f; if (!v.empty()) { std::string s(v.data(), v.size()); sscanf(s.c_str(), "%f %f %f %f %f", &r[0], &r[1], &r[2], &r[3], &r[4]); } return r; }(); if (gt[3] >= 0.f && !c->up) f[24] = gt[3] + 1e-6f; f[25] = gt[0]; f[26] = gt[1]; f[27] = gt[2]; f[28] = gt[4]; f[29] = q ? (float)iw / (float)ow : 0.f; float kq = (!q && !c->up) ? c->ku : 1.f; f[34] = (float)iw / rw * kq; f[35] = (float)ih / rh * kq; }
    { uint32_t* u = (uint32_t*)(cbp + 2 * 512); memset(u, 0, 256); static const int lv[14] = {1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 2, 2, 1, 1}; uint32_t w[4] = {0, gw, (gw + 1) / 2, ((gw + 1) / 2 + 1) / 2}, h[4] = {0, gh, (gh + 1) / 2, ((gh + 1) / 2 + 1) / 2}; for (int i = 0; i < 14; i++) { u[4 * i] = w[lv[i]]; u[4 * i + 1] = h[lv[i]]; } }
    bool spd = c->spd && (c->flags & 32); c->pjx = d->jitterOffset.x; c->pjy = d->jitterOffset.y; c->hasPJ = true; bool mvj = (c->flags & 4) && !(c->flags & 2) && c->psMVJ; bool dmv = ((c->flags & 2) && c->psMVD) || mvj; const DXGI_FORMAT MF = DXGI_FORMAT_R16G16_FLOAT /* 12-05 jc16: corrected motion half precision like the game motion (J3 failed with R32G32) */; if (dmv && (c->VW != rw || c->VH != rh || !c->mvr || c->MVF != MF)) { if (c->mvr) c->bury(c->mvr); c->mvr = nullptr; if (FAILED(tex(dev, MF, rw, rh, &c->mvr))) { c->mvr = nullptr; gWhy = "out of video memory"; return false; } c->VW = rw; c->VH = rh; c->MVF = MF; }
    if (spd) { if (c->MW != rw || c->MH != rh || !c->mip5) { if (c->mip5) c->bury(c->mip5); c->mip5 = nullptr; if (FAILED(tex(dev, DXGI_FORMAT_R32_FLOAT, 64, 64, &c->mip5))) { c->mip5 = nullptr; gWhy = "out of video memory"; return false; } c->MW = rw; c->MH = rh; }      // a new (zeroed) image when the render size changes: no stale blocks
        uint32_t* u = (uint32_t*)(cbp + 3 * 512); float* f = (float*)u; memset(u, 0, 256); uint32_t big = std::max(rw, rh), mips = 0; while (big >> (mips + 1)) mips++; u[0] = mips; u[1] = ((rw + 63) / 64) * ((rh + 63) / 64); f[4] = 1.f / rw; f[5] = 1.f / rh; f[6] = pre; }
    // descriptors: 4 sets of (12 UAV, 19 SRV): 0 prepass, 1 network, 2 heads, 3 final
    UINT base = ri * DPER; D3D12_CPU_DESCRIPTOR_HANDLE ch = c->heap->GetCPUDescriptorHandleForHeapStart(); D3D12_GPU_DESCRIPTOR_HANDLE gph = c->heap->GetGPUDescriptorHandleForHeapStart();
    auto C = [&](int set, int i) { D3D12_CPU_DESCRIPTOR_HANDLE h = ch; h.ptr += (SIZE_T)(base + set * 31 + i) * c->inc; return h; }; auto G = [&](int set, int i) { D3D12_GPU_DESCRIPTOR_HANDLE h = gph; h.ptr += (UINT64)(base + set * 31 + i) * c->inc; return h; };
    auto U = [&](int set, int reg, ID3D12Resource* r, DXGI_FORMAT f) { D3D12_UNORDERED_ACCESS_VIEW_DESC v = {}; v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; v.Format = f; dev->CreateUnorderedAccessView(r, nullptr, &v, C(set, reg)); }; auto S = [&](int set, int reg, ID3D12Resource* r, DXGI_FORMAT f) { D3D12_SHADER_RESOURCE_VIEW_DESC v = {}; v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; v.Format = f; v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; v.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(r, &v, C(set, 12 + reg)); };
    auto SB = [&](int set) { D3D12_UNORDERED_ACCESS_VIEW_DESC v = {}; v.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; v.Format = DXGI_FORMAT_R32_TYPELESS; v.Buffer.NumElements = 99820992 / 4; v.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW; dev->CreateUnorderedAccessView(c->scr, nullptr, &v, C(set, 11)); D3D12_SHADER_RESOURCE_VIEW_DESC w = {}; w.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; w.Format = DXGI_FORMAT_R32_TYPELESS; w.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; w.Buffer.NumElements = 131072 / 4; w.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW; dev->CreateShaderResourceView(c->wts[c->up ? 1 : 0], &w, C(set, 12 + 18)); };
    for (int s = 0; s < 9; s++) { for (int i = 0; i < 12; i++) U(s, i, nullptr, DXGI_FORMAT_R32_FLOAT); for (int i = 0; i < 19; i++) S(s, i, nullptr, DXGI_FORMAT_R32_FLOAT); SB(s); }
    const DXGI_FORMAT H4 = DXGI_FORMAT_R16G16B16A16_FLOAT, R8 = DXGI_FORMAT_R8G8B8A8_UNORM, F1 = DXGI_FORMAT_R32_FLOAT; DXGI_FORMAT fc = srvfmt(col->GetDesc().Format), fd = srvfmt(dep->GetDesc().Format), fm = srvfmt(mv->GetDesc().Format); DXGI_FORMAT fo = srvfmt(out->GetDesc().Format);
    for (int s : {0, 3}) { S(s, 0, c->hist[a], XFMT); S(s, 1, dmv ? c->mvr : mv, dmv ? MF : fm); S(s, 2, dep, fd); S(s, 3, col, fc); S(s, 6, exr ? exr : c->exp1, exr ? srvfmt(exr->GetDesc().Format) : F1); S(s, 17, spd ? c->ex2[0] : (c->flags & 32) ? c->ex2[b] : c->ex2[a], F1); } S(7, 6, exr ? exr : c->exp1, exr ? srvfmt(exr->GetDesc().Format) : F1); S(7, 17, spd ? c->ex2[0] : (c->flags & 32) ? c->ex2[b] : c->ex2[a], F1); S(7, 18, c->hist[b], XFMT); bool fa_ = ow > 2 * rw && oh > 2 * rh, ptOn = c->pt && !fa_; if (ptOn) { S(3, 3, c->tmt, H4); S(6, 3, col, fc); S(6, 6, exr ? exr : c->exp1, exr ? srvfmt(exr->GetDesc().Format) : F1); S(6, 17, spd ? c->ex2[0] : (c->flags & 32) ? c->ex2[b] : c->ex2[a], F1); U(6, 0, c->tmt, H4); } if (spd) { S(4, 0, col, fc); U(4, 0, c->cnt, DXGI_FORMAT_R32_UINT); U(4, 1, c->mip5, F1); U(4, 2, c->ex2[0], F1); } else { S(4, 3, col, fc); U(4, 0, c->blk, F1); } S(5, 0, c->blk, F1); S(5, 17, c->ex2[a], F1); U(5, 9, c->ex2[b], F1); S(0, 4, c->feat[a], R8); U(0, 3, c->tmp, H4); if (sk) U(0, 6, c->feat[b], R8); S(3, 9, c->heads, HFMT); U(3, 1, c->hist[b], XFMT);
#ifdef UMASK
 if (c->umask) { U(3, 10, c->umask, DXGI_FORMAT_R8_UNORM); S(3, 10, c->umask, DXGI_FORMAT_R8_UNORM); }
#endif

#ifdef DIAG16
 S(0, 0, c->hd16[a], H4); U(3, 10, c->hd16[b], H4);
#endif
 if (dmv) { U(8, 0, c->mvr, MF); S(8, 1, mv, fm); if (!mvj) S(3, 5, mv, fm); } U(3, 2, out, fo); U(7, 11, out, fo); U(3, 9, c->ex2[b], F1); U(2, 1, c->heads, HFMT); U(2, 6, c->feat[b], R8);
    // barriers in: inputs to SRV, our textures
    tr(bv, col, sc, SR); tr(bv, dep, sd, SR); tr(bv, mv, sm, SR); if (exr) tr(bv, exr, sx, SR); tr(bv, out, so, UA); tr(bv, c->hist[a], UA, SR);
#ifdef DIAG16
 tr(bv, c->hd16[a], UA, SR);
#endif
 tr(bv, c->feat[a], UA, SR); if (!spd) tr(bv, c->ex2[a], UA, SR); uav(bv, c->scr); flush(l, bv);
    ID3D12DescriptorHeap* hs[] = {c->heap}; l->SetDescriptorHeaps(1, hs);
    auto bind = [&](ID3D12RootSignature* rs, ID3D12PipelineState* p, int set, bool srv, int cbi) { l->SetComputeRootSignature(rs); l->SetPipelineState(p); l->SetComputeRootDescriptorTable(0, G(set, 0)); int n = 1; if (srv) l->SetComputeRootDescriptorTable(n++, G(set, 12)); if (cbi >= 0) l->SetComputeRootConstantBufferView(n, cba + cbi * 512); };
    auto g64 = [](uint32_t v) { return (v + 63) / 64; };
    bool ae = (c->flags & 32) != 0; if (dmv) { bind(c->rsP, mvj ? c->psMVJ : c->psMVD, 8, true, 0); l->Dispatch((rw + 7) / 8, (rh + 7) / 8, 1); tr(bv, c->mvr, UA, SR); flush(l, bv); }
    if (spd) { bind(c->rsT, c->psSPD, 4, true, 3); l->Dispatch((rw + 63) / 64, (rh + 63) / 64, 1); tr(bv, c->ex2[0], UA, SR); flush(l, bv); }
    else if (ae) { bind(c->rsP, c->psA1, 4, true, 0); l->Dispatch((rw + 63) / 64, (rh + 63) / 64, 1); tr(bv, c->blk, UA, SR); flush(l, bv); bind(c->rsP, c->psA2, 5, true, 0); l->Dispatch(1, 1, 1); tr(bv, c->ex2[b], UA, SR); tr(bv, c->blk, SR, UA); flush(l, bv); }
    if (ptOn) { bind(c->rsP, c->psT, 6, true, 0); l->Dispatch((rw + 7) / 8, (rh + 7) / 8, 1); }
    if (sk) { bind(c->rsP, c->psFW, 0, true, 1); l->Dispatch((iw + 7) / 8, (ih + 7) / 8, 1); } else { bind(c->rsP, c->up && c->psPreU ? c->psPreU : c->psPre, 0, true, 1); if (!(c->skip & 1)) l->Dispatch((iw + 15) / 16, (ih + 15) / 16, 1); }
    static const int pl[13] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3, 2, 2, 1}, cl[13] = {1, 1, 1, 2, 2, 2, 3, 3, 3, 2, 2, 1, 1}; uint32_t W[4] = {0, gw, (gw + 1) / 2, ((gw + 1) / 2 + 1) / 2}, HH[4] = {0, gh, (gh + 1) / 2, ((gh + 1) / 2 + 1) / 2}; static const uint32_t mx[4] = {0, 1921, 961, 481}, my[4] = {0, 1081, 541, 271};
    if (sk) {} else if (c->lite) {
        auto clr = [&](int i, int v) { uint32_t ex = std::min(mx[v] - W[v], 5u), ey = std::min(my[v] - HH[v], 1u), w1 = W[v] + 1 + ex, tot = w1 + HH[v] + HH[v] * ex + w1 * ey; bind(c->rsC, c->psLC[i], 1, false, 2); if (!(c->skip & 16)) l->Dispatch((tot + 31) / 32, 1, 1); };
        auto ub = [&]() { uav(bv, c->scr); flush(l, bv); };
        if (W[1] % 64) ub(); clr(0, 1); ub(); bind(c->rsT, (c->up && c->psLU[1] ? c->psLU[1] : c->psL[1]), 1, true, 2); if (!(c->skip & 2)) l->Dispatch((W[1] + 31) / 32, (HH[1] + 3) / 4, 1); if (W[1] % 64) ub(); clr(1, 1); ub();
        bind(c->rsT, (c->up && c->psLU[2] ? c->psLU[2] : c->psL[2]), 1, true, 2); if (!(c->skip & 4)) l->Dispatch(g64(W[2]), HH[2], 1); if (W[2] % 64) ub(); clr(2, 1); clr(3, 2); ub();
        bind(c->rsT, (c->up && c->psLU[3] ? c->psLU[3] : c->psL[3]), 1, true, 2); if (!(c->skip & 8)) l->Dispatch(g64(W[2]), HH[2], 1); if (W[2] % 64) ub(); clr(4, 1); ub();
    } else
    for (int k = 0; k <= 12; k++) {
        if (k) { bool n = k == 3 || k == 6 || k == 7 || k == 8; bool dv = k >= 6 && k <= 9 && c->psD[k] && (k == 6 || g64(W[3]) * HH[3] < 600); bind(n ? c->rsN : c->rsT, dv ? c->psD[k] : c->psP[c->up ? 1 : 0][k], 1, true, n ? -1 : 2); l->Dispatch(g64(W[pl[k]]), HH[pl[k]], 1); }
        if (W[cl[k]] % 64 || (k && W[pl[k]] % 64)) { uav(bv, c->scr); flush(l, bv); }
        int v = cl[k]; uint32_t ex = std::min(mx[v] - W[v], 5u), ey = std::min(my[v] - HH[v], 1u), w1 = W[v] + 1 + ex, tot = w1 + HH[v] + HH[v] * ex + w1 * ey; bind(c->rsC, c->psC[k], 1, false, 2); l->Dispatch((tot + 31) / 32, 1, 1); uav(bv, c->scr); flush(l, bv);
    }
    if (!sk) { bind(c->rsP, c->lite ? (c->up && c->psHLU ? c->psHLU : c->psHL) : c->psH[c->up ? 1 : 0], 2, true, 1); if (!(c->skip & 32)) l->Dispatch((gw + c->hgx - 1) / c->hgx, (gh + c->hgy - 1) / c->hgy, 1); } tr(bv, c->heads, UA, SR); if (ptOn) tr(bv, c->tmt, UA, SR); flush(l, bv);
    { bool fa = ow > 2 * rw && oh > 2 * rh;
#ifdef UMASK
 if (c->psUM && c->umask && (!fa || (UPSKIP && sk)) && !c->f2) { bind(c->rsP, c->psUM, 3, true, 0); l->Dispatch(((ow + 1) / 2 + 7) / 8, ((oh + 1) / 2 + 7) / 8, 1); tr(bv, c->umask, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); flush(l, bv); }
#endif
 if ((!fa || (UPSKIP && sk)) && !c->f2) { bind(c->rsP, sk ? (ptOn && c->psFKT ? c->psFKT : c->psFK) : (c->autoL || c->autoR) && ptOn ? c->psFT : c->psF[0], 3, true, 0); if (!(c->skip & 64)) l->Dispatch((ow + c->fgx - 1) / c->fgx, (oh + c->fgy - 1) / c->fgy, 1); } else { uint32_t q = fa ? 7 : 15; bind(c->rsP, c->psF[fa ? 1 : 0], 3, true, 0); l->Dispatch((ow + q) / (q + 1), (oh + q) / (q + 1), 1); } }
    gSharp = d->enableSharpening; if (d->enableSharpening) {      // AMD's sharpening on our tone-mapped history picture; it overwrites the output
        float sh = d->sharpness < 0.f ? 0.f : d->sharpness > 1.f ? 1.f : d->sharpness; float con = (float)exp2(2.0 * (double)sh - 2.0); float* f = (float*)(cbp + 4 * 512); memset(f, 0, 256); f[0] = con; f[4] = pre; bool rae = (c->flags & 32) != 0;
        uav(bv, out); tr(bv, c->hist[b], UA, SR); flush(l, bv); bind(c->rsT, c->psRC[rae ? 1 : 0], 7, true, 4); l->Dispatch((ow + 15) / 16, (oh + 15) / 16, 1); tr(bv, c->hist[b], SR, UA); }
    if (c->psOV && ovOn(d)) { uint32_t W, H; ovFill(cbp + 5 * 512, c, d, ow, oh, nullptr, sk, &W, &H); uav(bv, out); flush(l, bv); bind(c->rsT, c->psOV, 7, true, 5); l->Dispatch((W + 7) / 8, (H + 7) / 8, 1); }
    uav(bv, out);
#ifdef UMASK
 if (c->psUM && c->umask && (!(ow > 2 * rw && oh > 2 * rh) || (UPSKIP && sk)) && !c->f2) tr(bv, c->umask, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
#endif
 tr(bv, c->heads, SR, UA); if (ptOn) tr(bv, c->tmt, SR, UA); tr(bv, c->hist[a], SR, UA);
#ifdef DIAG16
 tr(bv, c->hd16[a], SR, UA);
#endif
 tr(bv, c->feat[a], SR, UA); if (spd) tr(bv, c->ex2[0], SR, UA); else { tr(bv, c->ex2[a], SR, UA); if (ae) tr(bv, c->ex2[b], SR, UA); } tr(bv, col, SR, sc); tr(bv, dep, SR, sd); tr(bv, mv, SR, sm); if (dmv) tr(bv, c->mvr, SR, UA); if (exr) tr(bv, exr, SR, sx); tr(bv, out, UA, so); flush(l, bv);
    c->cur = b; c->n++; c->needReset = false; c->sweep(false); return true;
}
static std::map<ffxContext, Real*> owner; static Real* ownerOf(ffxContext* c) { if (c) { auto i = owner.find(*c); if (i != owner.end()) return i->second; } return pick(gModel); }
static bool gTab = false;      // the OptiScaler tab owns the settings (else the ini)
static void settings() { if (gTab) return; static bool once = false; if (once) return; once = true; gOverlay = iniNum("Overlay", 0.f) > 0.f; gFastHist = iniNum("FastHistory", 1.f) > 0.f; { int r = (int)iniNum("SkipRules", 0.f); gRules = (r >= 0 && r <= 2) ? r : 0; } float w = iniNum("Width", 0.f), g = iniNum("Grid", 0.f); int n = (int)iniNum("Skip", 0.f); gKu = (w >= 1.f && w <= 1.6f) ? w : -1.f; gGrid = (g >= 2.25f && g <= 5.f) ? g : 0.f; gSkip = (n == 2 || n == 3 || n == 4) ? n : 0; logm("ini: model %s grid %.2f width %.2f skip %d", gModel == 1 ? "lite" : "4.1.2 full", (double)gGrid.load(), (double)gKu.load(), gSkip.load()); if (gModel == 1 && gSkip.load() > 0) logm("note: frame skip with Lite saves little time (3-20%% on an RX 7800 XT) and adds dark specks; a coarser grid with frame skip off is the better trade"); }
#include "beta2/capture.inc"
extern "C" {
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) { if (why == DLL_PROCESS_ATTACH) self = h; return TRUE; }
// beta 2: the exact DLL's own context is created only when a frame first needs it (it holds ~140 MB at 1080p, ~380 MB at 4K)
static ffxReturnCode_t realUp(Ctx* x) {
    if (x->real) return FFX_API_RETURN_OK; ffxCreateBackendDX12Desc be = x->be; ffxCreateContextDescUpscale u = x->ud; ffxOverrideVersion ov = x->ov; be.header.pNext = nullptr; u.header.pNext = &be.header; if (x->hasOv) { ov.header.pNext = nullptr; be.header.pNext = &ov.header; }
    DWORD t0 = GetTickCount(); ffxReturnCode_t rc = x->re->create(&x->real, &u.header, x->hasAlloc ? &x->alloc : nullptr); if (rc != FFX_API_RETURN_OK) { x->real = nullptr; logm("exact DLL context: create failed %d", (int)rc); return rc; }
    for (auto& b : x->cfg) { ((ffxApiHeader*)b.data())->pNext = nullptr; x->re->configure(&x->real, (ffxConfigureDescHeader*)b.data()); }
    x->realReset = true; logm("exact DLL context created on first need (%lu ms, %zu settings replayed)", GetTickCount() - t0, x->cfg.size()); return FFX_API_RETURN_OK; }
static const char* vnameRep() { static const char* v = [] { const char* e = getenv("FSR4BETA_VNAME"); return (e && *e) ? e : VNAME; }(); return v; }
static ffxReturnCode_t rename(ffxQueryDescHeader* d, ffxReturnCode_t rc) {
    if (rc != FFX_API_RETURN_OK || !d) return rc;
    if (d->type == FFX_API_QUERY_DESC_TYPE_GET_VERSIONS) { auto q = (ffxQueryDescGetVersions*)d; if (q->createDescType == FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE && q->versionNames && q->outputCount) for (uint64_t i = 0; i < *q->outputCount; i++) if (q->versionNames[i] && strstr(q->versionNames[i], "cyboman")) q->versionNames[i] = vnameRep(); }
    if (d->type == FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION) { auto q = (ffxQueryGetProviderVersion*)d; if (q->versionName && strstr(q->versionName, "cyboman")) q->versionName = vnameRep(); } return rc; }
static void relCtx(Ctx* x) { x->sweep(true); ID3D12Object* all[] = {x->scr, x->wts[0], x->wts[1], x->wup, x->cb, x->hist[0], x->hist[1], x->umask, x->feat[0], x->feat[1], x->heads, x->tmp, x->tmt, x->exp1, x->ex2[0], x->ex2[1], x->heap, x->rsP, x->rsC, x->rsT, x->rsN, x->psPre, x->psH[0], x->psH[1], x->psF[0], x->psF[1], x->psA1, x->psA2, x->blk, x->psHL, x->psHLU, x->psT, x->psFT, x->psFK, x->psFKT, x->psFW, x->psPreU, x->psSPD, x->mip5, x->cnt, x->mvr, x->psMVD, x->psMVJ}; for (auto o : all) if (o) o->Release(); for (int k = 0; k < 13; k++) { if (k < 4) { REL(x->psL[k]) REL(x->psLU[k]) } if (k < 5) REL(x->psLC[k]) if (k < 10) REL(x->psD[k]) if (k < 2) REL(x->psRC[k]) REL(x->psP[0][k]) REL(x->psP[1][k]) REL(x->psC[k]) } }
static ID3D12Device* gPreDev = nullptr;
static void precompileOther(Ctx* x) {      // once per device: the other model's pipelines, compiled on a background thread into the session cache
    if (gPreDev == x->dev || getenv("FSR4BETA_NOPRE")) return; gPreDev = x->dev; ID3D12Device* d = x->dev; d->AddRef(); bool lite = !x->lite; uint32_t fl = x->flags;
    std::thread([d, lite, fl]() { Ctx* t = new Ctx; t->dev = d; t->pre = true; t->preLite = lite; t->flags = fl; bool ok = setup(t); logm("background: %s pipelines %s (%d compiled, %d already there)", lite ? "Lite" : "4.1.2 Full", ok ? "ready" : "failed", t->built, t->hits); relCtx(t); delete t; d->Release(); }).detach(); }
static bool onWine() { HMODULE h = GetModuleHandleA("ntdll.dll"); return h && GetProcAddress(h, "wine_get_version"); }
static ID3D12Device* gApDev = nullptr; static bool gAp = false; static unsigned gVen = 0, gDevId = 0; static bool gWine = false;
static bool amdPre(ID3D12Device* d) {      // AMD's Lite prepass: RX 6000 desktop on Windows (not Wine / Proton)
    std::lock_guard<std::recursive_mutex> k(gCacheM); if (gApDev == d) return gAp; gApDev = d; unsigned ven = 0, dev = 0; bool wine = onWine();
    typedef HRESULT (WINAPI *CF)(REFIID, void**); HMODULE dx = LoadLibraryA("dxgi.dll"); CF cf = dx ? (CF)GetProcAddress(dx, "CreateDXGIFactory1") : nullptr; IDXGIFactory4* f = nullptr;
    if (cf && SUCCEEDED(cf(__uuidof(IDXGIFactory4), (void**)&f))) { IDXGIAdapter1* a = nullptr; if (SUCCEEDED(f->EnumAdapterByLuid(d->GetAdapterLuid(), __uuidof(IDXGIAdapter1), (void**)&a))) { DXGI_ADAPTER_DESC1 ds; if (SUCCEEDED(a->GetDesc1(&ds))) { ven = ds.VendorId; dev = ds.DeviceId; } a->Release(); } f->Release(); }
    bool r = !wine && ven == 0x1002 && dev >= 0x73A0 && dev <= 0x743F; const char* e = getenv("FSR4BETA_AMDPRE"); if (e && *e) r = *e == '1';
    gAp = r; gVen = ven; gDevId = dev; gWine = wine; logm("system: %s, GPU %04x:%04x -> Lite prepass: %s%s", wine ? "Wine / Proton" : "Windows", ven, dev, r ? "AMD's (RX 6000 on Windows)" : "ours", (e && *e) ? " (forced by FSR4BETA_AMDPRE)" : ""); return r; }
static bool ovWater() { static const bool w = [] { const char* e = getenv("MLSR-WATERMARK"); return e && *e && *e != '0'; }(); return w; }
static bool ovOn(const ffxDispatchDescUpscale* d) { return gOverlay || ovWater() || (d->flags & 1u); }
static void ovFill(uint8_t* cb, Ctx* c, const ffxDispatchDescUpscale* d, uint32_t ow, uint32_t oh, const char* why, bool sk, uint32_t* W, uint32_t* H) {      // why = nullptr: own passes ran
    char L[8][64] = {}; int n = 0; uint32_t redL = 0; amdPre(c->dev);
    snprintf(L[n++], 64, "Cyboman FSR 4  %s", VNAME);
    if (!why) { snprintf(L[n++], 64, "%s  grid /%.2f (%ux%u)  width %.2f", c->lite ? "Lite" : "4.1.2 Full", (double)c->div, c->GW, c->GH, (double)c->ku);
        if (c->fskip) snprintf(L[n++], 64, "frame skip 1 in %d: %s", c->fskip, sk ? "SKIPPED frame" : "full frame"); else snprintf(L[n++], 64, "frame skip off"); }
    else { snprintf(L[n++], 64, "exact DLL running: %s", *why ? why : "(no reason given)"); if (strcmp(why, "Mode: Exact")) redL = (uint32_t)n; }
    snprintf(L[n++], 64, "render %ux%u -> output %ux%u", d->renderSize.width, d->renderSize.height, ow, oh);
    snprintf(L[n++], 64, "%s  GPU %04x:%04x%s", gWine ? "Wine / Proton" : "Windows", gVen, gDevId, why ? "" : c->lite ? (gAp ? "  Lite prepass: AMD's" : "  Lite prepass: ours") : "");
    if (d->flags & 1u) snprintf(L[n++], 64, "game debug view: this text instead of AMD's view");
    uint32_t cols = 0; for (int i = 0; i < n; i++) cols = std::max(cols, (uint32_t)strlen(L[i])); cols = std::min(cols, 62u);
    uint32_t sc = oh >= 2000 ? 2 : 1; *W = (cols * 8 + 6) * sc; *H = ((uint32_t)n * 16 + 6) * sc; if (*W > ow) *W = ow; if (*H > oh) *H = oh;
    memset(cb, 0, 512); uint32_t* u = (uint32_t*)cb; u[0] = 16 * sc < ow - *W ? 16 * sc : 0; u[1] = oh > *H + 16 * sc ? oh - *H - 16 * sc : 0; u[2] = sc | (cols << 8) | ((uint32_t)n << 16) | (redL << 24); float br = 1.0f; memcpy(&u[3], &br, 4);
    for (int i = 0; i < n; i++) { size_t len = strlen(L[i]); for (uint32_t j = 0; j < cols; j++) cb[16 + i * cols + j] = j < len ? (uint8_t)L[i][j] : ' '; } }
static void ovAfter(Ctx* c, const ffxDispatchDescUpscale* d, const char* why) {      // the overlay on a frame the exact DLL upscaled
    if (!ovOn(d) || !d->output.resource || !d->commandList || !setup(c) || !c->psOV || !c->heap || !c->cbp) return; uint32_t ow = d->upscaleSize.width, oh = d->upscaleSize.height; if (!ow || !oh) return;
    ID3D12GraphicsCommandList* l = (ID3D12GraphicsCommandList*)d->commandList; ID3D12Resource* out = (ID3D12Resource*)d->output.resource; uint32_t ri = (uint32_t)(c->n % RING); UINT base = ri * DPER;
    D3D12_CPU_DESCRIPTOR_HANDLE ch = c->heap->GetCPUDescriptorHandleForHeapStart(); ch.ptr += (SIZE_T)(base + 7 * 31 + 11) * c->inc; D3D12_GPU_DESCRIPTOR_HANDLE gu = c->heap->GetGPUDescriptorHandleForHeapStart(); gu.ptr += (UINT64)(base + 7 * 31) * c->inc; D3D12_GPU_DESCRIPTOR_HANDLE gs = gu; gs.ptr += 12ull * c->inc;
    D3D12_UNORDERED_ACCESS_VIEW_DESC v = {}; v.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; v.Format = srvfmt(out->GetDesc().Format); c->dev->CreateUnorderedAccessView(out, nullptr, &v, ch);
    uint32_t W, H; ovFill(c->cbp + ri * 6 * 512 + 5 * 512, c, d, ow, oh, why ? why : "", false, &W, &H);
    BV bv; D3D12_RESOURCE_STATES so = dxstate(d->output.state), ua = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; tr(bv, out, so, ua); uav(bv, out); flush(l, bv);
    ID3D12DescriptorHeap* hs[] = {c->heap}; l->SetDescriptorHeaps(1, hs); l->SetComputeRootSignature(c->rsT); l->SetPipelineState(c->psOV); l->SetComputeRootDescriptorTable(0, gu); l->SetComputeRootDescriptorTable(1, gs);
    l->SetComputeRootConstantBufferView(2, c->cb->GetGPUVirtualAddress() + ri * 6 * 512 + 5 * 512); l->Dispatch((W + 7) / 8, (H + 7) / 8, 1); uav(bv, out); tr(bv, out, ua, so); flush(l, bv); c->n++; }
static uint64_t ourBytes(Ctx* c) { uint64_t o = (uint64_t)c->OW * c->OH, g = 4ull * c->GW * c->GH; return 99820992ull + 2 * o * 8 + (c->pt ? (o * 4 / 9) * 8 : 0) + 2 * g * 4 + 2 * g * 8 + 3 * 131072; }
__declspec(dllexport) ffxReturnCode_t ffxCreateContext(ffxContext* c, ffxCreateContextDescHeader* d, const ffxAllocationCallbacks* m) {
    std::lock_guard<std::recursive_mutex> g(mtx); init(); settings(); Real* re = pick(gModel); if (!re) { logm("no exact DLL next to the beta DLL: nothing to run on"); return FFX_API_RETURN_ERROR; } if (!c || !d) return FFX_API_RETURN_ERROR_PARAMETER;
    ID3D12Device* dev = nullptr; const ffxCreateContextDescUpscale* u = nullptr; const ffxCreateBackendDX12Desc* bd = nullptr; const ffxOverrideVersion* ov = nullptr; uint64_t unk = 0;
    for (ffxApiHeader* h = d; h; h = h->pNext) { if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE) u = (const ffxCreateContextDescUpscale*)h; else if (h->type == FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_DX12) { bd = (const ffxCreateBackendDX12Desc*)h; dev = bd->device; } else if (h->type == FFX_API_DESC_TYPE_OVERRIDE_VERSION) ov = (const ffxOverrideVersion*)h; else unk = h->type; }
    bool ours = true; uint64_t vid = 0; if (dev) { uint64_t n = 0; ffxQueryDescGetVersions q = {}; q.header.type = FFX_API_QUERY_DESC_TYPE_GET_VERSIONS; q.createDescType = FFX_API_CREATE_CONTEXT_DESC_TYPE_UPSCALE; q.device = dev; q.outputCount = &n; if (re->query(nullptr, &q.header) == FFX_API_RETURN_OK && n && n < 64) { std::vector<uint64_t> ids(n); std::vector<const char*> nm(n); q.versionIds = ids.data(); q.versionNames = nm.data(); if (re->query(nullptr, &q.header) == FFX_API_RETURN_OK) for (uint64_t i = 0; i < n; i++) { if (!vid && nm[i] && strstr(nm[i], "cyboman")) vid = ids[i]; } if (ov) for (uint64_t i = 0; i < n; i++) if (ids[i] == ov->versionId) { ours = nm[i] && strstr(nm[i], "cyboman"); if (!ours) { snprintf(gOther, sizeof gOther, "FSR %s is picked in OptiScaler's FFX Upscaler list", nm[i] ? nm[i] : "?"); logm("%s: the beta passes everything through", gOther); } } } }
    if (ours) gOther[0] = 0;
    if (!ours || !u || !bd || unk) { if (unk && ours) logm("context: unknown create description 0x%llx: the exact DLL's context is made at once", (unsigned long long)unk); ffxReturnCode_t rc = re->create(c, d, m); if (rc == FFX_API_RETURN_OK) owner[*c] = re; return rc; }
    Ctx* x = new Ctx; x->dev = dev; x->re = re; x->flags = u->flags; x->ud = *u; x->be = *bd; if (ov) { x->ov = *ov; x->hasOv = true; } x->vid = ov ? ov->versionId : vid; if (m) { x->alloc = *m; x->hasAlloc = true; }
    *c = (ffxContext)x; ctxs[*c] = x; owner[*c] = re;
#ifdef CYBOCAP
    cap::noteCreate(u);
#endif
    logm("context: flags 0x%x max render %ux%u max output %ux%u (the exact DLL's context waits until a frame needs it)", u->flags, u->maxRenderSize.width, u->maxRenderSize.height, u->maxUpscaleSize.width, u->maxUpscaleSize.height); return FFX_API_RETURN_OK; }
__declspec(dllexport) ffxReturnCode_t ffxDestroyContext(ffxContext* c, const ffxAllocationCallbacks* m) {
    std::lock_guard<std::recursive_mutex> g(mtx); init(); auto i = c ? ctxs.find(*c) : ctxs.end(); if (i != ctxs.end()) { Ctx* x = i->second; x->sweep(true); ID3D12Object* all[] = {x->scr, x->wts[0], x->wts[1], x->wup, x->cb, x->hist[0], x->hist[1], x->umask, x->feat[0], x->feat[1], x->heads, x->tmp, x->tmt, x->exp1, x->ex2[0], x->ex2[1], x->heap, x->rsP, x->rsC, x->rsT, x->rsN, x->psPre, x->psH[0], x->psH[1], x->psF[0], x->psF[1], x->psA1, x->psA2, x->blk, x->psHL, x->psHLU, x->psT, x->psFT, x->psFK, x->psFKT, x->psFW, x->psPreU, x->psSPD, x->mip5, x->cnt, x->mvr, x->psMVD, x->psMVJ}; for (auto o : all) if (o) o->Release(); for (int k = 0; k < 13; k++) { if (k < 4) { REL(x->psL[k]) REL(x->psLU[k]) } if (k < 5) REL(x->psLC[k]) if (k < 10) REL(x->psD[k]) if (k < 2) REL(x->psRC[k]) REL(x->psP[0][k]) REL(x->psP[1][k]) REL(x->psC[k]) }
        ffxContext rc_ = x->real; Real* re = x->re; delete x; ctxs.erase(i); owner.erase(*c); logm("context destroyed"); return rc_ ? re->destroy(&rc_, m) : FFX_API_RETURN_OK; }
    Real* re = ownerOf(c); if (c) owner.erase(*c); return re ? re->destroy(c, m) : FFX_API_RETURN_ERROR; }
__declspec(dllexport) ffxReturnCode_t ffxConfigure(ffxContext* c, const ffxConfigureDescHeader* d) {
    std::lock_guard<std::recursive_mutex> g(mtx); init(); auto i = c ? ctxs.find(*c) : ctxs.end();
    if (i != ctxs.end()) { Ctx* x = i->second; if (x->real) return x->re->configure(&x->real, d); size_t n = !d ? 0 : d->type == FFX_API_CONFIGURE_DESC_TYPE_UPSCALE_KEYVALUE ? sizeof(ffxConfigureDescUpscaleKeyValue) : d->type == FFX_API_CONFIGURE_DESC_TYPE_GLOBALDEBUG1 ? sizeof(ffxConfigureDescGlobalDebug1) : d->type == FFX_API_CONFIGURE_DESC_TYPE_GLOBALDEBUG ? sizeof(ffxConfigureDescGlobalDebug) : 0;
        if (!n || d->pNext) { ffxReturnCode_t r = realUp(x); return r == FFX_API_RETURN_OK ? x->re->configure(&x->real, d) : r; } x->cfg.emplace_back((const char*)d, (const char*)d + n); return FFX_API_RETURN_OK; }
    Real* re = ownerOf(c); return re ? re->configure(c, d) : FFX_API_RETURN_ERROR; }
__declspec(dllexport) ffxReturnCode_t ffxQuery(ffxContext* c, ffxQueryDescHeader* d) {
    std::lock_guard<std::recursive_mutex> g(mtx); init(); auto i = c ? ctxs.find(*c) : ctxs.end();
    if (i != ctxs.end()) { Ctx* x = i->second; if (!x->real) { if (d && d->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GPU_MEMORY_USAGE) { auto q = (ffxQueryDescUpscaleGetGPUMemoryUsage*)d; if (!q->gpuMemoryUsageUpscaler) return FFX_API_RETURN_ERROR_PARAMETER; q->gpuMemoryUsageUpscaler->totalUsageInBytes = ourBytes(x); q->gpuMemoryUsageUpscaler->aliasableUsageInBytes = 0; return FFX_API_RETURN_OK; }
            if (d && d->type == FFX_API_QUERY_DESC_TYPE_GET_PROVIDER_VERSION) { auto q = (ffxQueryGetProviderVersion*)d; q->versionId = x->vid; q->versionName = vnameRep(); return FFX_API_RETURN_OK; }
            const bool free_ = d && (d->type == FFX_API_QUERY_DESC_TYPE_GET_VERSIONS || d->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETUPSCALERATIOFROMQUALITYMODE || d->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETRENDERRESOLUTIONFROMQUALITYMODE || d->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTERPHASECOUNT || d->type == FFX_API_QUERY_DESC_TYPE_UPSCALE_GETJITTEROFFSET);      // AMD's code answers these without a context
            if (free_) return rename(d, x->re->query(nullptr, d)); ffxReturnCode_t r = realUp(x); if (r != FFX_API_RETURN_OK) return r; }
        return rename(d, x->re->query(&x->real, d)); }
    Real* re = ownerOf(c); if (!re) return FFX_API_RETURN_ERROR; return rename(d, re->query(c, d)); }
__declspec(dllexport) ffxReturnCode_t ffxDispatch(ffxContext* c, const ffxDispatchDescHeader* d) {
    std::lock_guard<std::recursive_mutex> g(mtx); init(); Real* re = ownerOf(c); if (!re) return FFX_API_RETURN_ERROR; auto i = c ? ctxs.find(*c) : ctxs.end();
    if (i != ctxs.end()) { Ctx* x = i->second;
        if (d && d->type == FFX_API_DISPATCH_DESC_TYPE_UPSCALE) { const ffxDispatchDescUpscale* u = (const ffxDispatchDescUpscale*)d; uint32_t ow, oh; x->frame++; const bool off = !gOwn;
#ifdef CYBOCAP
            cap::init(dir, inif, nullptr, nullptr); cap::before(u); cap::Guard cg{u, nullptr, gSkipped.load()};
#endif

            if (!off && eligible(x, u, ow, oh)) { if (record(x, u, ow, oh)) { precompileOther(x); x->ownSince = true; static int logged = 0; if (logged++ < 3) logm("frame %u: own passes, render %ux%u -> %ux%u%s", x->frame, u->renderSize.width, u->renderSize.height, ow, oh, u->reset ? " reset" : ""); return FFX_API_RETURN_OK; } }
            
#ifdef CYBOCAP
            cg.shown = "exact DLL";
#endif
            gFallback++; x->needReset = true; ffxReturnCode_t r = realUp(x); if (r != FFX_API_RETURN_OK) return r;
            ffxReturnCode_t rr; if (x->realReset || x->ownSince) { x->realReset = false; x->ownSince = false; ffxDispatchDescUpscale t = *u; t.reset = true; rr = x->re->dispatch(&x->real, (ffxDispatchDescHeader*)&t); } else rr = x->re->dispatch(&x->real, d);
            if (rr == FFX_API_RETURN_OK) ovAfter(x, u, off ? "Mode: Exact" : gWhy.load()); return rr; }
        ffxReturnCode_t r = realUp(x); return r == FFX_API_RETURN_OK ? x->re->dispatch(&x->real, d) : r; }
    return re->dispatch(c, d); }
}

// OptiScaler tab (custom/<name>/ffx dlls may export OptiPluginInit; the header is MIT, plugin_sdk of OptiScaler)
static const OptiPluginApi* gApi; static OptiPlugin* gPlug; static bool gAsi = false;
static char gDup[260] = "";
static bool dupHas(const char* a, const char* b) { char p[MAX_PATH]; snprintf(p, MAX_PATH, "%s%s", a, b); return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES; }
static void dupCheck() { static bool done = false; if (done || !dir[0]) return; done = true; char exe[MAX_PATH] = ""; GetModuleFileNameA(nullptr, exe, MAX_PATH); char* e = strrchr(exe, '\\'); if (e) e[1] = 0;
  if (gAsi) { if (dupHas(exe, "custom\\cyboman") || dupHas(gAsiDir[0] ? gAsiDir : dir, "..\\custom\\cyboman")) snprintf(gDup, sizeof gDup, "Two installs of the beta: this ASI plugin AND the custom\\cyboman folder. Keep one (remove the folder or cyboman.asi), then restart the game."); }
  else if (dupHas(exe, "plugins\\cyboman.asi") || dupHas(dir, "..\\..\\..\\plugins\\cyboman.asi") || dupHas(dir, "plugins\\cyboman.asi")) snprintf(gDup, sizeof gDup, "Two installs of the beta: these files AND plugins\\cyboman.asi. Keep one (remove cyboman.asi or these files), then restart the game.");
  if (gDup[0]) logm("WARNING: %s", gDup); }
static void* asiProc(void*, const char* n) { return n ? (void*)GetProcAddress(self, n) : nullptr; }
static bool gNeedRestart = false; static const int kSkipN[4] = {0, 4, 3, 2}; static const float kGrid[10] = {0.f, 2.25f, 2.5f, 2.75f, 3.f, 3.25f, 3.5f, 4.f, 4.5f, 5.f};
static void setGrid(float g) { gGrid = g; gApi->SetFloat(gPlug, "Grid", g); } static void setWidth(float w) { gKu = w; gApi->SetFloat(gPlug, "Width", w < 0.f ? 0.f : w); }
static void tipW(const OptiPluginApi* a, const char* t) { std::string o; size_t col = 0, last = std::string::npos;
    for (const char* q = t; *q; q++) { o += *q; if (*q == '\n') { col = 0; last = std::string::npos; continue; } if (*q == ' ') last = o.size() - 1; col++;
        if (col > 80 && last != std::string::npos) { o[last] = '\n'; col = o.size() - 1 - last; last = std::string::npos; } }
    a->ItemTooltip(o.c_str()); }
#include "beta2/summary.inc"

static void drawTab(void*) {
    const OptiPluginApi* a = gApi; if (!a) return; const char* items[4] = {"None", "Skip 1 in 4", "Skip 1 in 3", "Skip every other frame"}; const bool dis[4] = {false, !gCanSkip, !gCanSkip, !gCanSkip};
    const char* grids[10] = {"Auto (tested)", "output / 2.25 (finest)", "output / 2.5", "output / 2.75", "output / 3", "output / 3.25", "output / 3.5", "output / 4 (softer)", "output / 4.5 (softer)", "output / 5 (coarsest, softest)"};
    a->Section("Cyboman FSR 4 (beta)"); dupCheck(); if (gDup[0]) a->TextColored(1.f, 0.2f, 0.2f, 1.f, gDup); if (gOwn && !*gWhy.load() && !gOther[0]) a->TextColored(1.f, 0.75f, 0.2f, 1.f, "Lossy: this is not AMD's picture. Beta: please report problems."); else if (gOwn && *gWhy.load() && !gOther[0]) { char q[200]; snprintf(q, sizeof q, "Exact DLL running instead of the beta, because: %s", gWhy.load()); a->TextColored(1.f, 0.2f, 0.2f, 1.f, q); } else a->TextDisabled("Exact: our exact DLL, same picture as AMD's, faster than AMD's own DLL. Beta: please report problems.");    { const char* rn[3] = {"Auto (Light on integrated GPUs)", "Full", "Light"}; int rc = gRules.load(), rsel = rc; if (a->Combo("Skipped-frame rules", &rsel, rn, 3, nullptr) && rsel != rc && rsel >= 0 && rsel < 3) { gRules = rsel; a->SetInt(gPlug, "SkipRules", rsel); } tipW(a, "The picture rules that run on skipped frames (ghost fix, particle rule) cost time on every skipped frame, relatively more on small GPUs. Full: both. Light: only the ghost fix. Auto: Light on integrated GPUs (laptops, handhelds), Full elsewhere. Only matters with frame skip on."); } { bool fh = gFastHist; if (a->Checkbox("Fast history", &fh)) { gFastHist = fh; a->SetBool(gPlug, "FastHistory", fh); } tipW(a, "Keeps the history picture in 10 bits instead of 16, so less memory traffic. On an RX 7800 XT: Lite about 6% faster at 1440p and 4K, 4.1.2 Full about 4.5%; both about 1% or less at 1080p. Meant for integrated GPUs (not measured on one yet). Slightly less accurate: about 0.03 dB on average on the test clips, up to about 0.15 dB in very dark scenes and 0.25 to 0.37 dB there with sharpening on."); } { bool ov = gOverlay; if (a->Checkbox("Overlay text (what the beta is running)", &ov)) { gOverlay = ov; a->SetBool(gPlug, "Overlay", ov); } tipW(a, "A small box in the bottom-left corner: version, model, grid, filter width, frame skip (marks skipped frames), render and output size, system and GPU, and why the exact DLL runs when it does."); }
    const char* models[2] = {"FSR 4.1.2 Lite", "FSR 4.1.2 Full"}; const bool md[2] = {reals[1].h || reals[0].h ? !reals[1].create : false, reals[1].h || reals[0].h ? !reals[0].create : false}; int mc = gModel == 1 ? 0 : 1, ms = mc; if (a->Combo("Model", &ms, models, 2, md) && ms != mc && ms >= 0 && ms < 2) { gModel = ms == 0 ? 1 : 0; a->SetInt(gPlug, "Model", gModel); if (OPTI_API_HAS(a, ReInitUpscalers)) a->ReInitUpscalers(gPlug); else gNeedRestart = true; } tipW(a, "Lite is faster; 4.1.2 Full is AMD's larger network.");
    if (gNeedRestart) a->TextColored(1.f, 0.75f, 0.2f, 1.f, "Restart the game to change the model.");
    { const char* modes[2] = {"Lossy (faster)", "Exact (AMD's picture, faster)"}; int mo = gOwn ? 0 : 1, msel = mo; if (a->Combo("Mode", &msel, modes, 2, nullptr) && msel != mo && msel >= 0 && msel < 2) { gOwn = msel == 0; a->SetBool(gPlug, "Own", msel == 0); } tipW(a, "Lossy: our faster upscaling (the settings below). Exact: our exact FSR 4 DLL for the model above (from the dll-2026-11-22 release): the picture is identical to AMD's, and it runs faster than AMD's own DLL. On an RX 7800 XT under Linux: 4.1.2 Full 14% less time at 1080p, 34-36% at 1440p and 4K; 4.1.2 Lite about 7%. Gains on Windows are smaller. The settings below then do nothing."); }
    int cur = 0; for (int i = 0; i < 4; i++) if (gSkip == kSkipN[i]) cur = i; int sel = cur; if (a->Combo("Frame skip", &sel, items, 4, dis) && sel != cur && sel >= 0 && sel < 4) { gSkip = kSkipN[sel]; a->SetInt(gPlug, "Skip", kSkipN[sel]); }
    tipW(a, "Skipped frames reuse the network's last decisions. On the test clips 1 in 4 missed the dark-speck bar by 4%, 1 in 3 by more, and every other frame scored below the released lossy build.");
    if (gModel == 1 && gSkip > 0) { a->TextColored(1.f, 0.75f, 0.2f, 1.f, "Frame skip with Lite: small speed gain, more dark specks (hover)"); tipW(a, "With Lite, frame skip saves little time: on an RX 7800 XT, 15-20% at the automatic grid and 3-5% at output / 5, because every skipped frame still runs the full-size final pass. At the same speed, a coarser grid with frame skip off was about as accurate on game clips and showed about 2.5 times fewer dark specks. Suggested instead: frame skip off and a coarser network grid. Not tested on integrated GPUs."); }
    int gc = 0; for (int i = 1; i < 10; i++) if (fabsf(gGrid - kGrid[i]) < 0.01f) gc = i; int gs = gc; if (a->Combo("Network grid", &gs, grids, 10, nullptr) && gs != gc && gs >= 0 && gs < 10) setGrid(kGrid[gs]);
    tipW(a, "A finer grid (smaller number) is slower and closer to AMD's picture; a coarser one is faster and softer. At 1080p and below, output / 2.25 costs about as much as the exact DLL. Automatic: output / 2.75 at 1080p and below, / 3 above; / 3.5 on integrated GPUs. / 4 and coarser are faster but clearly softer, with more specks (not tuned). Changing it resets the history for one frame. Not used at Ultra Performance."); if (gModel == 1 && gGrid > 0.1f && gGrid < 2.6f) { a->TextColored(1.f, 0.75f, 0.2f, 1.f, "Lite at a fine grid: sharper than AMD's Lite, but flat areas flicker more (hover)"); tipW(a, "Lite at output / 2.25: in our synthetic test scenes more accurate than AMD's own Lite (the exact DLL) at about the same speed (4K: 1.76 against 1.82 ms on an RX 7800 XT), but flat or softly textured areas flicker about twice as much while the camera pans (about a tenth of an 8-bit brightness step per frame; / 2.5 about 1.7 times). Game clips cannot show which picture is closer to the real scene, so this rests on synthetic scenes. Off unless you choose it."); }
    bool wa = gKu < 0.5f; if (a->Checkbox("Filter width: automatic", &wa)) setWidth(wa ? -1.f : (gKuNow >= 1.f ? gKuNow.load() : 1.2f));
    a->Disabled(gKu < 0.5f); float w = gKu < 0.5f ? gKuNow.load() : gKu.load(); if (a->SliderFloat("Filter width", &w, 1.0f, 1.6f, "%.2f") && gKu >= 0.5f && w >= 1.0f && w <= 1.6f) setWidth(w); a->Disabled(false);
    tipW(a, "Higher is crisper, with more specks. Automatic uses the tested values: 1.2 at output / 2.75 and / 3, 1.35 on coarser grids and for Lite at output / 3 at 1080p and below. Not used at Ultra Performance.");
    if (gModel == 1) { if (a->Button("Sharper")) { setGrid(2.25f); setWidth(-1.f); } tipW(a, "Lite only: network grid output / 2.25. In our synthetic test scenes more accurate than AMD's own Lite at about the same speed, but flat or softly textured areas flicker about twice as much while the camera pans. See the note under Network grid."); a->SameLine(); } if (a->Button("Quality")) { setGrid(2.5f); setWidth(-1.f); } a->SameLine(); if (a->Button("Default")) { setGrid(0.f); setWidth(-1.f); } a->SameLine(); if (a->Button("Speed")) { setGrid(5.f); setWidth(-1.f); } a->SameLine(); if (a->Button("Save as default")) a->SaveSettings(gPlug);
    a->Section("Status"); { const char* w = gWhy.load(); const char* mn = gModel == 1 ? "Lite" : "4.1.2 Full"; if (!gOwn) { char q[96]; snprintf(q, sizeof q, "Now running: exact %s (AMD's picture, faster than AMD's DLL)", mn); a->Text(q); } else if (gOther[0]) a->TextColored(1.f, 0.75f, 0.2f, 1.f, gOther); else if (*w) { char q[160]; snprintf(q, sizeof q, "Now running: exact %s, because: %s", mn, w); a->TextColored(1.f, 0.2f, 0.2f, 1.f, q); } else { char q[96]; snprintf(q, sizeof q, "Now running: lossy, %s", mn); a->Text(q); } } char s[160]; snprintf(s, sizeof s, "%s | network %ux%u | width %.2f%s | skip %s", gLite == 1 ? "Lite" : gLite == 0 ? "4.1.2 Full" : "not started", gNetW.load(), gNetH.load(), (double)gKuNow.load(), gKu < 0.5f ? " (auto)" : "", gSkip == 0 ? "off" : gSkip == 4 ? "1 in 4" : gSkip == 3 ? "1 in 3" : gSkip == 2 ? "every other" : "?"); a->Text(s); { int p = gFsr4PresetSeen; if (p >= 0) { char q[200]; snprintf(q, sizeof q, "OptiScaler's FSR4 Preset: %d (not used: the beta picks its weights from the game's quality mode)", p); a->TextDisabled(q); } }
    snprintf(s, sizeof s, "frames: %u full, %u skipped, %u by the exact DLL", gFull.load(), gSkipped.load(), gFallback.load()); a->TextDisabled(s); if (gFlav[0]) { char e[200]; if (gFlavFile) snprintf(e, sizeof e, "exact 4.1.2 Full DLL: %s build (%s)", gFlav, gFlavWhy); else snprintf(e, sizeof e, "exact 4.1.2 Full DLL: amd_fidelityfx_upscaler_dx12_exact.dll (no %s build next to the beta)", gFlav); a->TextDisabled(e); } drawSummary(a);
#ifdef CYBOCAP
    cap::drawTab(a, gPlug, tipW);
#endif
}
extern "C" __declspec(dllexport) bool OptiPluginInit(const OptiPluginApi* api, OptiPlugin* plugin) {
    if (!api || !plugin) return false; gApi = api; gPlug = plugin; { std::lock_guard<std::recursive_mutex> g(mtx); if (!dir[0]) { GetModuleFileNameA(self, dir, MAX_PATH); char* s = strrchr(dir, '\\'); if (s) s[1] = 0; const char* od = getenv("FSR4BETA_DIR"); if (od && *od && strlen(od) < MAX_PATH - 2) { strcpy(dir, od); size_t L = strlen(dir); if (dir[L - 1] != '\\') { dir[L] = '\\'; dir[L + 1] = 0; } } } }
    { char p[MAX_PATH] = ""; GetModuleFileNameA(self, p, MAX_PATH); size_t L = strlen(p); gAsi = L > 4 && !_stricmp(p + L - 4, ".asi"); }
    if (gAsi) { loadNow = false; init(); loadNow = true; logm("loaded as an ASI plugin: exact DLLs on first use"); if (!OPTI_API_HAS(api, RegisterProvider) || !api->RegisterProvider(plugin, ASI_NAME, OptiProvider_Ffx, asiProc, nullptr)) { logm("this OptiScaler cannot register upscalers from plugins (needs a newer OptiScaler v10)"); return false; } logm("registered as the upscaler %s", ASI_NAME); dupCheck(); } else init();
    gTab = true; gCanSkip = true; { int m = api->GetInt(plugin, "Model", gModel); gModel = m == 0 ? 0 : 1; }
    float w = api->GetFloat(plugin, "Width", iniNum("Width", 0.f)), g = api->GetFloat(plugin, "Grid", iniNum("Grid", 0.f)); int n = api->GetInt(plugin, "Skip", (int)iniNum("Skip", 0.f));
    gKu = (w >= 0.5f && w <= 2.f) ? w : -1.f; gGrid = (g >= 2.f && g <= 5.f) ? g : 0.f; gSkip = (n == 0 || (n >= 2 && n <= 16)) ? n : 0; gOwn = api->GetBool(plugin, "Own", true); gOverlay = api->GetBool(plugin, "Overlay", iniNum("Overlay", 0.f) > 0.f); gFastHist = api->GetBool(plugin, "FastHistory", iniNum("FastHistory", 1.f) > 0.f); { int r = api->GetInt(plugin, "SkipRules", (int)iniNum("SkipRules", 0.f)); gRules = (r >= 0 && r <= 2) ? r : 0; }
#ifdef CYBOCAP
    cap::init(dir, inif, api, plugin);
#endif
    return api->RegisterTab(plugin, "Cyboman", "Cyboman FSR 4: exact and lossy builds, 4.1.2 Lite and 4.1.2 Full", drawTab, nullptr); }
