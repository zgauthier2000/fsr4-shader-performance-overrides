// beta2/capture.inc (2026-12-03).
// (12-04): Capture (the keys) now defaults to 0 / off; turn it on in the tab or with Capture=1.
// CyboCap 1.2's capture (GPL-2.0-or-later, ~/cybocap/src/cybocap.cpp, same author) inside the beta. Built ONLY with -DCYBOCAP (local test builds); public builds do not contain it.
// While recording, each upscale dispatch's inputs are copied (and packed losslessly on the GPU) into readback buffers on the game's own command list BEFORE the beta's
// passes run; with CaptureOutput = full / crop the output image is copied AFTER them (what was shown: own passes, skipped frames, or the exact DLL). A writer thread saves the
// files: <Folder>\clip_<time>\frame_NNN_<input>_<w>x<h>_f<DXGI format>.bin[.gp] + frame_NNN.txt + clip.txt, CyboCap's format; the output is input name "output".
// Settings: [capture] in cyboman-fsr4.ini (Capture, Key, LongKey, Seconds, LongSeconds, LongStopWhenFull, Writers, Slots, MaxMemoryMB, GpuPack, Folder, CaptureOutput, CropX, CropY,
// CropW, CropH); the tab's values win (OptiScaler.ini [Plugin.<name>]). Test hooks: CYBOCAP_AUTO=<n> starts a clip at dispatch n (CYBOCAP_AUTO_LONG=1 a long one), CYBOCAP_FRAMES.
#ifdef CYBOCAP
#include <condition_variable>
#include <cctype>
#include <deque>
namespace cap {
#include "gpupack_dxil.h"
static FILE* logf; static char base[MAX_PATH], clip[MAX_PATH], lastClip[MAX_PATH];
static std::atomic<bool> on{false}; static std::atomic<int> outMode{0}, cropX{50}, cropY{50}, cropW{25}, cropH{25}; static std::atomic<int> request{0};      // request: 1 short, 2 long (tab buttons)
static double shortSec = 2, longSec = 20; static bool longStopWhenFull = true, untilFull = false, gpuPack = true;
static int clipFrames = 120, writers = 1, autoStart = -1, slots = 128, slotsWant = 128, maxMB = 6144, recording = 0, recFrame = 0, dispatches = 0, lastFrames = 0;
struct Key { int vk = VK_F10; bool sh = false, ct = false, al = false; };
static Key kShort, kLong;
static std::mutex km; static char kShortTxt[32] = "F10", kLongTxt[32] = "Shift+F10";
static void logm(const char* fmt, ...) { if (!logf) return; va_list a; va_start(a, fmt); vfprintf(logf, fmt, a); va_end(a); fputc('\n', logf); fflush(logf); }
static const char* vkName(int vk) {
    static char b[16]; if (vk >= VK_F1 && vk <= VK_F24) { snprintf(b, sizeof b, "F%d", vk - VK_F1 + 1); return b; }
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) { b[0] = (char)vk; b[1] = 0; return b; }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { snprintf(b, sizeof b, "Num%d", vk - VK_NUMPAD0); return b; }
    switch (vk) { case VK_INSERT: return "Insert"; case VK_DELETE: return "Delete"; case VK_HOME: return "Home"; case VK_END: return "End"; case VK_PRIOR: return "PageUp"; case VK_NEXT: return "PageDown";
        case VK_PAUSE: return "Pause"; case VK_SCROLL: return "ScrollLock"; case VK_SNAPSHOT: return "PrintScreen"; case 0: return "none"; }
    snprintf(b, sizeof b, "VK%02X", vk); return b;
}
static void keyText(const Key& k, char* o, size_t n) { snprintf(o, n, "%s%s%s%s", k.ct ? "Ctrl+" : "", k.al ? "Alt+" : "", k.sh ? "Shift+" : "", vkName(k.vk)); }
static bool parseKey(const char* s, Key& k) {
    Key r; r.vk = 0; char t[64]; snprintf(t, sizeof t, "%s", s); char* save = nullptr;
    for (char* p = strtok_s(t, "+ ", &save); p; p = strtok_s(nullptr, "+ ", &save)) {
        if (!_stricmp(p, "shift")) r.sh = true; else if (!_stricmp(p, "ctrl") || !_stricmp(p, "control")) r.ct = true; else if (!_stricmp(p, "alt")) r.al = true;
        else if (!_stricmp(p, "none")) r.vk = 0;
        else { int v = 0; if ((p[0] == 'F' || p[0] == 'f') && p[1] >= '0' && p[1] <= '9') { int n = atoi(p + 1); if (n >= 1 && n <= 24) v = VK_F1 + n - 1; }
               else if (!p[1] && ((p[0] >= '0' && p[0] <= '9') || (toupper(p[0]) >= 'A' && toupper(p[0]) <= 'Z'))) v = toupper(p[0]);
               else if (!_strnicmp(p, "Num", 3) && p[3] >= '0' && p[3] <= '9' && !p[4]) v = VK_NUMPAD0 + p[3] - '0';
               else { static const struct { const char* n; int v; } T[] = {{"Insert", VK_INSERT}, {"Delete", VK_DELETE}, {"Home", VK_HOME}, {"End", VK_END}, {"PageUp", VK_PRIOR}, {"PageDown", VK_NEXT},
                          {"Pause", VK_PAUSE}, {"ScrollLock", VK_SCROLL}, {"PrintScreen", VK_SNAPSHOT}}; for (auto& e : T) if (!_stricmp(p, e.n)) v = e.v; }
               if (!v) return false; r.vk = v; } }
    k = r; return true;
}
static void setKey(bool lng, const Key& k) { std::lock_guard<std::mutex> l(km); (lng ? kLong : kShort) = k; keyText(k, lng ? kLongTxt : kShortTxt, sizeof kShortTxt); }
static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static bool held(const Key& k) { return k.vk && down(k.vk) && down(VK_SHIFT) == k.sh && down(VK_CONTROL) == k.ct && down(VK_MENU) == k.al; }

static char iniPath[MAX_PATH];
static void ensureLog() {      // (12-04) folder + log made on first use; capture work runs only while the log is open
    if (logf) return; CreateDirectoryA(base, NULL); char lp[MAX_PATH]; snprintf(lp, MAX_PATH, "%s\\cybocap.log", base); logf = fopen(lp, "a");
    logm("CyboCap 1.2 capture inside the beta " VNAME "; ini %s [capture]; keys %s / %s; %.1f s / up to %.1f s; output %s; slots %d, max %d MB, writers %d, GpuPack %d; capture %s",
         iniPath, kShortTxt, kLongTxt, shortSec, longSec, outMode == 1 ? "full" : outMode == 2 ? "crop" : "off", slotsWant, maxMB, writers, (int)gpuPack, on ? "on" : "off");
}
static void init(const char* dir, const char* ini, const OptiPluginApi* api, OptiPlugin* plug) {
    static int level = 0; int want = api && plug ? 2 : 1; if (level >= want) return; level = want;      // ini first; again with the tab's saved values once OptiScaler hands them over
    auto str = [&](const char* k, const char* def, char* o, size_t n) { GetPrivateProfileStringA("capture", k, def, o, (DWORD)n, ini); if (api && plug) { char t[MAX_PATH]; if (api->GetString(plug, k, t, sizeof t, o)) snprintf(o, n, "%s", t); } };
    auto num = [&](const char* k, double def) { char b[64], d[32]; snprintf(d, sizeof d, "%g", def); str(k, d, b, sizeof b); return b[0] ? atof(b) : def; };
    on = num("Capture", 0) != 0; shortSec = num("Seconds", 2); longSec = num("LongSeconds", 20); longStopWhenFull = num("LongStopWhenFull", 1) != 0; gpuPack = num("GpuPack", 1) != 0;
    writers = (int)num("Writers", 1); slotsWant = (int)num("Slots", 128); maxMB = (int)num("MaxMemoryMB", 6144); writers = std::max(1, std::min(4, writers)); slotsWant = std::max(2, std::min(128, slotsWant));
    char v[MAX_PATH]; str("CaptureOutput", "off", v, sizeof v); outMode = !_stricmp(v, "full") ? 1 : !_stricmp(v, "crop") ? 2 : 0;
    if (getenv("CYBOCAP_OUTPUT")) { const char* e = getenv("CYBOCAP_OUTPUT"); outMode = !_stricmp(e, "full") ? 1 : !_stricmp(e, "crop") ? 2 : 0; }
    cropX = (int)num("CropX", 50); cropY = (int)num("CropY", 50); cropW = (int)num("CropW", 25); cropH = (int)num("CropH", 25);
    Key k; str("Key", "F10", v, sizeof v); if (!parseKey(v, k)) { Key d; k = d; } setKey(false, k);
    str("LongKey", "Shift+F10", v, sizeof v); if (!parseKey(v, k)) { k = Key(); k.sh = true; } setKey(true, k);
    str("Folder", "", v, sizeof v); if (v[0]) snprintf(base, MAX_PATH, "%s", v); else snprintf(base, MAX_PATH, "%sclips", dir);
    if (getenv("CYBOCAP_DIR")) snprintf(base, MAX_PATH, "%s", getenv("CYBOCAP_DIR")); if (getenv("CYBOCAP_AUTO")) autoStart = atoi(getenv("CYBOCAP_AUTO"));
    snprintf(iniPath, MAX_PATH, "%s", ini);
    if (on || autoStart >= 0) ensureLog();      // (12-04) the clips folder and cybocap.log appear only once capture is used (keys on, a Record button, a test auto-start)
}
static D3D12_RESOURCE_STATES dxstate(uint32_t s) {
    D3D12_RESOURCE_STATES r = D3D12_RESOURCE_STATE_COMMON;
    if (s & FFX_API_RESOURCE_STATE_UNORDERED_ACCESS) r |= D3D12_RESOURCE_STATE_UNORDERED_ACCESS; if (s & FFX_API_RESOURCE_STATE_COMPUTE_READ) r |= D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    if (s & FFX_API_RESOURCE_STATE_PIXEL_READ) r |= D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; if (s & FFX_API_RESOURCE_STATE_COPY_SRC) r |= D3D12_RESOURCE_STATE_COPY_SOURCE;
    if (s & FFX_API_RESOURCE_STATE_COPY_DEST) r |= D3D12_RESOURCE_STATE_COPY_DEST; if (s & FFX_API_RESOURCE_STATE_INDIRECT_ARGUMENT) r |= D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
    if (s & FFX_API_RESOURCE_STATE_RENDER_TARGET) r |= D3D12_RESOURCE_STATE_RENDER_TARGET; if (s & FFX_API_RESOURCE_STATE_DEPTH_ATTACHMENT) r |= D3D12_RESOURCE_STATE_DEPTH_WRITE;
    return r;
}
enum { NI = 7, OUTI = 6 };
static const char* NAMES[NI] = {"color", "depth", "motion", "exposure", "reactive", "tc", "output"};
struct Img { ID3D12Resource* rb = nullptr; UINT64 rbSize = 0; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp = {}; UINT rows = 0; UINT64 rowSize = 0; bool used = false; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN; bool gp = false; UINT64 gpWords = 0; };
struct Slot { Img img[NI]; ID3D12Resource* cUp = nullptr; ID3D12Resource* cRb = nullptr; int frame = -1; volatile long state = 0; char params[4096]; int pn = 0; char dir[MAX_PATH]; };
static Slot ring[128];
static ID3D12Resource* buffer(ID3D12Device* dev, UINT64 size, D3D12_HEAP_TYPE heap, D3D12_RESOURCE_STATES st, bool uav = false) {
    D3D12_HEAP_PROPERTIES hp = {}; hp.Type = heap; D3D12_RESOURCE_DESC rd = {}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = size; rd.Height = 1;
    rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; if (uav) rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; ID3D12Resource* r = nullptr;
    if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, st, nullptr, __uuidof(ID3D12Resource), (void**)&r))) return nullptr;
    return r;
}
static int gpCode(int i, DXGI_FORMAT f) {        // the packing shader's FMT for input i, or -1 = stored raw (color, depth, motion and the output are packed)
    if (!gpuPack || (i > 2 && i != OUTI)) return -1;
    switch ((int)f) { case 26: return 0; case 44: case 45: case 46: return 1; case 16: return 2; case 39: case 40: case 41: return 3; case 10: return 4; case 34: return 5; default: return -1; }
}
static UINT64 gpCapacity(int code, UINT W, UINT H) {
    UINT64 tiles = (UINT64)((W + 7) / 8) * ((H + 7) / 8); UINT bits = code == 2 || code == 4 ? 64 : 32; UINT nc = code == 0 ? 3 : code == 4 ? 4 : (code == 3 ? 1 : 2);
    return 8 + tiles * (1 + 2 + 2 * bits + nc);
}
static bool ensureRb(ID3D12Device* dev, Img& m, const D3D12_RESOURCE_DESC& rd, UINT64* totalOut, int i) {      // rd: the image, or the crop's size for the output
    UINT64 total = 0; dev->GetCopyableFootprints(&rd, 0, 1, 0, &m.fp, &m.rows, &m.rowSize, &total);
    int code = i >= 0 ? gpCode(i, rd.Format) : -1; m.gp = code >= 0; m.gpWords = m.gp ? gpCapacity(code, (UINT)rd.Width, rd.Height) : 0; if (m.gp) total = m.gpWords * 4;
    if (totalOut) *totalOut = total;
    if (!m.rb || m.rbSize < total) { if (m.rb) m.rb->Release(); m.rb = buffer(dev, total, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST); m.rbSize = m.rb ? total : 0; }
    return m.rb != nullptr;
}
struct GpSet { ID3D12Resource* gin = nullptr; ID3D12Resource* gout = nullptr; UINT64 ginSize = 0, goutSize = 0; };
static struct { ID3D12RootSignature* rs = nullptr; ID3D12PipelineState* pso = nullptr; bool tried = false, ok = false; GpSet set[NI][3]; ID3D12Resource* init[NI] = {}; UINT initW[NI] = {}, initH[NI] = {}; int initCode[NI] = {-1, -1, -1, -1, -1, -1, -1}; } gp;
static bool gpInit(ID3D12Device* dev) {
    if (gp.tried) return gp.ok; gp.tried = true;
    D3D12_ROOT_PARAMETER rp[3] = {}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[0].Constants.ShaderRegister = 0; rp[0].Constants.Num32BitValues = 6;
    rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV; rp[1].Descriptor.ShaderRegister = 0; rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV; rp[2].Descriptor.ShaderRegister = 0;
    for (auto& r : rp) r.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rsd = {}; rsd.NumParameters = 3; rsd.pParameters = rp; ID3DBlob* blob = nullptr; ID3DBlob* err = nullptr;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &err)) || FAILED(dev->CreateRootSignature(0, blob->GetBufferPointer(), blob->GetBufferSize(), __uuidof(ID3D12RootSignature), (void**)&gp.rs))) {
        logm("GpuPack: root signature failed: images stored raw"); if (blob) blob->Release(); if (err) err->Release(); return false; }
    blob->Release(); D3D12_COMPUTE_PIPELINE_STATE_DESC pd = {}; pd.pRootSignature = gp.rs; pd.CS.pShaderBytecode = g_gpupack; pd.CS.BytecodeLength = sizeof g_gpupack;
    if (FAILED(dev->CreateComputePipelineState(&pd, __uuidof(ID3D12PipelineState), (void**)&gp.pso))) { logm("GpuPack: compute pipeline failed: images stored raw"); return false; }
    gp.ok = true; logm("GpuPack: ready"); return true;
}
static bool gpEnsure(ID3D12Device* dev, int i, int set, UINT64 ginSize, UINT64 goutSize, int code, UINT W, UINT H) {
    GpSet& g = gp.set[i][set];
    if (!g.gin || g.ginSize < ginSize) { if (g.gin) g.gin->Release(); g.gin = buffer(dev, ginSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST); g.ginSize = g.gin ? ginSize : 0; }
    if (!g.gout || g.goutSize < goutSize) { if (g.gout) g.gout->Release(); g.gout = buffer(dev, goutSize, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST, true); g.goutSize = g.gout ? goutSize : 0; }
    if (!gp.init[i] || gp.initW[i] != W || gp.initH[i] != H || gp.initCode[i] != code) {
        if (!gp.init[i]) gp.init[i] = buffer(dev, 256, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
        uint32_t* w = nullptr; D3D12_RANGE r0 = {0, 0};
        if (gp.init[i] && SUCCEEDED(gp.init[i]->Map(0, &r0, (void**)&w))) { UINT tx = (W + 7) / 8, ty = (H + 7) / 8; w[0] = 8 + tx * ty; w[1] = 0x50475943u; w[2] = 1; w[3] = W; w[4] = H; w[5] = (uint32_t)code; w[6] = tx; w[7] = ty;
            gp.init[i]->Unmap(0, nullptr); gp.initW[i] = W; gp.initH[i] = H; gp.initCode[i] = code; }
    }
    return g.gin && g.gout && gp.init[i];
}
static DWORD waitMs = 0; static std::deque<int> q; static std::mutex qm; static std::condition_variable qc; static int inflight = 0;
static void writeSlot(Slot& s) {
    thread_local std::vector<uint8_t> stage; char fn[MAX_PATH];
    for (int i = 0; i < NI; i++) {
        Img& m = s.img[i]; if (!m.used) continue; uint8_t* p = nullptr; D3D12_RANGE r = {0, (SIZE_T)m.rbSize};
        if (FAILED(m.rb->Map(0, &r, (void**)&p))) { logm("frame %d %s: map failed", s.frame, NAMES[i]); continue; }
        snprintf(fn, MAX_PATH, "%s\\frame_%03d_%s_%ux%u_f%d.bin%s", s.dir, s.frame, NAMES[i], m.fp.Footprint.Width, m.rows, (int)m.fmt, m.gp ? ".gp" : "");
        size_t bytes; const uint8_t* src;
        if (m.gp) { uint32_t used = *(uint32_t*)p; if (used < 8 || used > m.gpWords) { logm("frame %d %s: packed size %u out of range: skipped", s.frame, NAMES[i], used); D3D12_RANGE w0 = {0, 0}; m.rb->Unmap(0, &w0); continue; }
                    bytes = (size_t)used * 4; if (stage.size() < bytes) stage.resize(bytes); memcpy(stage.data(), p, bytes); }
        else { bytes = (size_t)m.rowSize * m.rows; if (stage.size() < bytes) stage.resize(bytes);
               if (m.fp.Footprint.RowPitch == m.rowSize) memcpy(stage.data(), p + m.fp.Offset, bytes); else for (UINT y = 0; y < m.rows; y++) memcpy(stage.data() + (size_t)y * m.rowSize, p + m.fp.Offset + (UINT64)y * m.fp.Footprint.RowPitch, (size_t)m.rowSize); }
        { D3D12_RANGE w0 = {0, 0}; m.rb->Unmap(0, &w0); } src = stage.data();
        HANDLE h = CreateFileA(fn, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) { size_t off = 0; while (off < bytes) { DWORD w = 0, chunk = (DWORD)std::min<size_t>(bytes - off, (size_t)1 << 30); if (!WriteFile(h, src + off, chunk, &w, NULL) || !w) { logm("write failed %s", fn); break; } off += w; } CloseHandle(h); }
        else logm("cannot write %s", fn);
    }
    snprintf(fn, MAX_PATH, "%s\\frame_%03d.txt", s.dir, s.frame); FILE* f = fopen(fn, "w"); if (f) { fputs(s.params, f); fclose(f); }
}
static void writer() { for (;;) { int i; bool idle; { std::unique_lock<std::mutex> l(qm); qc.wait(l, [] { return !q.empty(); }); i = q.front(); q.pop_front(); inflight++; }
    writeSlot(ring[i]); { std::lock_guard<std::mutex> l(qm); inflight--; idle = q.empty() && inflight == 0; } InterlockedExchange(&ring[i].state, 0); if (idle && !recording) logm("all queued files written (last frame %d)", ring[i].frame); } }
static void handOver(int i) { static bool started = false; if (!started) { started = true; for (int t = 0; t < writers; t++) std::thread(writer).detach(); }
    InterlockedExchange(&ring[i].state, 2); { std::lock_guard<std::mutex> l(qm); q.push_back(i); } qc.notify_one(); }
static bool gpuDone(Slot& s) { uint32_t* c = nullptr; D3D12_RANGE rr = {0, 4}; bool ok = false; if (SUCCEEDED(s.cRb->Map(0, &rr, (void**)&c))) { ok = *c == (uint32_t)s.frame + 1; D3D12_RANGE w0 = {0, 0}; s.cRb->Unmap(0, &w0); } return ok; }
static bool flush(int i, bool wait) {
    Slot& s = ring[i]; DWORD t0 = GetTickCount();
    for (;;) { if (s.state == 0) return true; if (s.state == 1 && gpuDone(s)) handOver(i); if (!wait) return s.state == 0;
        if (s.state == 1 && GetTickCount() - t0 > 3000) { logm("frame %d: canary not reached in 3 s, data skipped", s.frame); InterlockedExchange(&s.state, 0); return true; } Sleep(1); }
}
static void cropBox(UINT W, UINT H, D3D12_BOX& b) {      // the output crop in pixels: center CropX / CropY %, size CropW / CropH % of the output
    UINT w = std::max(8u, std::min(W, (UINT)(W * std::max(1, std::min(100, cropW.load())) / 100))), h = std::max(8u, std::min(H, (UINT)(H * std::max(1, std::min(100, cropH.load())) / 100)));
    int cx = (int)(W * std::max(0, std::min(100, cropX.load())) / 100), cy = (int)(H * std::max(0, std::min(100, cropY.load())) / 100);
    int x0 = std::max(0, std::min((int)(W - w), cx - (int)w / 2)), y0 = std::max(0, std::min((int)(H - h), cy - (int)h / 2));
    b.left = x0; b.top = y0; b.right = x0 + w; b.bottom = y0 + h; b.front = 0; b.back = 1;
}
static ID3D12Device* devOf(const FfxApiResource& r) { ID3D12Device* d = nullptr; if (r.resource) ((ID3D12Resource*)r.resource)->GetDevice(__uuidof(ID3D12Device), (void**)&d); return d; }
// one image into slot s: copy (whole, or the box), pack on the GPU when possible, into the readback buffer
static bool copyImg(ID3D12GraphicsCommandList* cl, ID3D12Device* dev, Slot& s, int i, const FfxApiResource& in, const D3D12_BOX* box) {
    Img& m = s.img[i]; m.used = false; ID3D12Resource* r = (ID3D12Resource*)in.resource; if (!r) return false;
    D3D12_RESOURCE_DESC rd; r->GetDesc(&rd); if (box) { rd.Width = box->right - box->left; rd.Height = box->bottom - box->top; } UINT64 total = 0;
    if (!ensureRb(dev, m, rd, &total, i)) { logm("frame %d %s: readback buffer of %llu bytes failed", recFrame, NAMES[i], (unsigned long long)total); return false; }
    int code = m.gp ? gpCode(i, rd.Format) : -1; int set = recFrame % 3; UINT64 ginSize = (UINT64)m.fp.Footprint.RowPitch * m.rows;
    if (code >= 0 && !(gpInit(dev) && gpEnsure(dev, i, set, ginSize, m.gpWords * 4, code, (UINT)rd.Width, rd.Height))) { code = -1; m.gp = false; ensureRb(dev, m, rd, &total, -1); }
    D3D12_RESOURCE_STATES st = dxstate(in.state); bool tr = !(st & D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_RESOURCE_BARRIER b = {}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = r; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = st; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; if (tr) cl->ResourceBarrier(1, &b);
    D3D12_TEXTURE_COPY_LOCATION src = {}, dst = {}; src.pResource = r; src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; src.SubresourceIndex = 0;
    GpSet* g = code >= 0 ? &gp.set[i][set] : nullptr; dst.pResource = g ? g->gin : m.rb; dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dst.PlacedFootprint = m.fp; if (g) dst.PlacedFootprint.Offset = 0;
    cl->CopyTextureRegion(&dst, 0, 0, 0, &src, box);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = st; if (tr) cl->ResourceBarrier(1, &b);
    if (g) {
        cl->CopyBufferRegion(g->gout, 0, gp.init[i], 0, 32);
        D3D12_RESOURCE_BARRIER bb[2] = {}; for (auto& x : bb) { x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; }
        bb[0].Transition.pResource = g->gin; bb[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; bb[0].Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        bb[1].Transition.pResource = g->gout; bb[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; bb[1].Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; cl->ResourceBarrier(2, bb);
        UINT W = (UINT)rd.Width, H = rd.Height, tx = (W + 7) / 8, tiles = tx * ((H + 7) / 8); uint32_t k[6] = {W, H, (uint32_t)code, (uint32_t)m.fp.Footprint.RowPitch, tx, 8u};
        cl->SetComputeRootSignature(gp.rs); cl->SetPipelineState(gp.pso); cl->SetComputeRoot32BitConstants(0, 6, k, 0);
        cl->SetComputeRootShaderResourceView(1, g->gin->GetGPUVirtualAddress()); cl->SetComputeRootUnorderedAccessView(2, g->gout->GetGPUVirtualAddress());
        cl->Dispatch(tiles < 65535u ? tiles : 65535u, (tiles + 65534u) / 65535u, 1);
        bb[0].Transition.StateBefore = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE; bb[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        bb[1].Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS; bb[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; cl->ResourceBarrier(2, bb);
        cl->CopyBufferRegion(m.rb, 0, g->gout, 0, m.gpWords * 4);
        bb[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; bb[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST; cl->ResourceBarrier(1, &bb[1]);
    }
    m.used = true; m.fmt = rd.Format;
    s.pn += snprintf(s.params + s.pn, sizeof s.params - s.pn, "%s %llux%u format %d state %u copied_rows %u row_bytes %llu%s", NAMES[i], (unsigned long long)rd.Width, rd.Height, (int)rd.Format, in.state, m.rows, (unsigned long long)m.rowSize, m.gp ? " gpupack 1" : "");
    if (box) s.pn += snprintf(s.params + s.pn, sizeof s.params - s.pn, " crop %u %u", box->left, box->top);
    s.pn += snprintf(s.params + s.pn, sizeof s.params - s.pn, "\n");
    return true;
}
static char lastCreate[256]; static int startDelay = 0;
static void prealloc(const ffxDispatchDescUpscale* d) {      // all slots before the clip starts; the slot count is cut so the ring stays under MaxMemoryMB
    const FfxApiResource* in[NI] = {&d->color, &d->depth, &d->motionVectors, &d->exposure, &d->reactive, &d->transparencyAndComposition, &d->output};
    ID3D12Device* dev = devOf(d->color); if (!dev) dev = devOf(d->output); if (!dev) return; DWORD t0 = GetTickCount(); int ok = 0;
    UINT64 per = 0; Img probe[NI];
    for (int i = 0; i < NI; i++) if (in[i]->resource && (i != OUTI || outMode)) { D3D12_RESOURCE_DESC rd; ((ID3D12Resource*)in[i]->resource)->GetDesc(&rd); if (i == OUTI && outMode == 2) { D3D12_BOX b; cropBox((UINT)rd.Width, rd.Height, b); rd.Width = b.right - b.left; rd.Height = b.bottom - b.top; }
        UINT64 t = 0; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 rs; dev->GetCopyableFootprints(&rd, 0, 1, 0, &fp, &rows, &rs, &t); int code = gpCode(i, rd.Format); per += code >= 0 ? gpCapacity(code, (UINT)rd.Width, rd.Height) * 4 : t; }
    slots = slotsWant; if (per && (UINT64)slots * per > (UINT64)maxMB << 20) slots = std::max(2, (int)(((UINT64)maxMB << 20) / per));
    for (int k = 0; k < slots; k++) {
        Slot& s = ring[k]; flush(k, true); bool all = true;
        for (int i = 0; i < NI; i++) if (in[i]->resource && (i != OUTI || outMode)) { D3D12_RESOURCE_DESC rd; ((ID3D12Resource*)in[i]->resource)->GetDesc(&rd);
            if (i == OUTI && outMode == 2) { D3D12_BOX b; cropBox((UINT)rd.Width, rd.Height, b); rd.Width = b.right - b.left; rd.Height = b.bottom - b.top; } all &= ensureRb(dev, s.img[i], rd, nullptr, i); }
        if (!s.cUp) { s.cUp = buffer(dev, 256, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ); s.cRb = buffer(dev, 256, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST); }
        ok += all && s.cRb;
    }
    if (gpuPack) gpInit(dev); DWORD pt = GetTickCount() - t0; dev->Release();
    logm("prealloc: %d of %d slots ready in %lu ms (%.1f MB per frame before packing limits; ring cap %d MB)", ok, slots, (unsigned long)pt, per / 1048576.0, maxMB); startDelay = pt > 50 ? 4 : 0;
}
static int cur = -1;      // the slot being filled this dispatch (inputs now, output after the beta's passes), or -1
static void captureInputs(const ffxDispatchDescUpscale* d) {
    ID3D12GraphicsCommandList* cl = (ID3D12GraphicsCommandList*)d->commandList; if (!cl) return;
    int si = recFrame % slots; Slot& s = ring[si]; DWORD tw = GetTickCount(); flush(si, true); waitMs += GetTickCount() - tw;
    const FfxApiResource* in[6] = {&d->color, &d->depth, &d->motionVectors, &d->exposure, &d->reactive, &d->transparencyAndComposition};
    ID3D12Device* dev = devOf(d->color); if (!dev) return; s.pn = snprintf(s.params, sizeof s.params, "frame %d dispatch %d\n", recFrame, dispatches);
    for (int i = 0; i < NI; i++) s.img[i].used = false;
    for (int i = 0; i < 6; i++) copyImg(cl, dev, s, i, *in[i], nullptr);
    dev->Release(); cur = si;
}
static void finish(const ffxDispatchDescUpscale* d, const char* shown) {      // after the beta's passes: the output (if set), the canary, the parameters
    if (cur < 0) return; Slot& s = ring[cur]; cur = -1; ID3D12GraphicsCommandList* cl = (ID3D12GraphicsCommandList*)d->commandList; ID3D12Device* dev = devOf(d->color); if (!cl || !dev) { if (dev) dev->Release(); return; }
    if (outMode && d->output.resource) { D3D12_RESOURCE_DESC rd; ((ID3D12Resource*)d->output.resource)->GetDesc(&rd); D3D12_BOX b; if (outMode == 2) cropBox((UINT)rd.Width, rd.Height, b); copyImg(cl, dev, s, OUTI, d->output, outMode == 2 ? &b : nullptr); }
    if (!s.cUp) { s.cUp = buffer(dev, 256, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ); s.cRb = buffer(dev, 256, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST); }
    uint32_t* c = nullptr; D3D12_RANGE r0 = {0, 0}; if (s.cRb && SUCCEEDED(s.cRb->Map(0, &r0, (void**)&c))) { *c = 0; s.cRb->Unmap(0, nullptr); }
    if (s.cUp && SUCCEEDED(s.cUp->Map(0, &r0, (void**)&c))) { *c = (uint32_t)recFrame + 1; s.cUp->Unmap(0, nullptr); }
    cl->CopyBufferRegion(s.cRb, 0, s.cUp, 0, 4); dev->Release();
    s.pn += snprintf(s.params + s.pn, sizeof s.params - s.pn,
        "jitter %.9g %.9g\nmotionVectorScale %.9g %.9g\nrenderSize %u %u\nupscaleSize %u %u\nenableSharpening %d sharpness %.9g\nframeTimeDelta %.9g\npreExposure %.9g\n"
        "reset %d\ncameraNear %.9g cameraFar %.9g fovV %.9g viewSpaceToMeters %.9g\nflags %u\nshown %s\n",
        d->jitterOffset.x, d->jitterOffset.y, d->motionVectorScale.x, d->motionVectorScale.y, d->renderSize.width, d->renderSize.height, d->upscaleSize.width, d->upscaleSize.height,
        (int)d->enableSharpening, d->sharpness, d->frameTimeDelta, d->preExposure, (int)d->reset, d->cameraNear, d->cameraFar, d->cameraFovAngleVertical, d->viewSpaceToMetersFactor, d->flags, shown ? shown : "?");
    s.frame = recFrame; snprintf(s.dir, MAX_PATH, "%s", clip); InterlockedExchange(&s.state, 1); recFrame++;
}
// every upscale dispatch, before the beta's passes: keys, start / stop, inputs of a recorded frame
static void before(const ffxDispatchDescUpscale* d) {
    cur = -1; if (!logf) return; dispatches++;
    static bool pS = false, pL = false; Key ks, kl; { std::lock_guard<std::mutex> l(km); ks = kShort; kl = kLong; }
    bool hs = on && held(ks), hl = on && held(kl); bool keyS = hs && !pS, keyL = hl && !pL; pS = hs; pL = hl;
    int rq = request.exchange(0); if (rq == 1) keyS = true; else if (rq == 2) keyL = true;
    static int autoStop = getenv("CYBOCAP_AUTO_STOP") ? atoi(getenv("CYBOCAP_AUTO_STOP")) : -1; if (dispatches == autoStop) keyS = true;
    bool key = keyS || keyL;
    if (recording && key) { if (recFrame < clipFrames) { logm("stopped by key at frame %d (of up to %d)", recFrame, clipFrames); clipFrames = recFrame; startDelay = 0; } key = false; }
    bool busy = false; if (!recording && key) { std::lock_guard<std::mutex> l(qm); busy = !q.empty(); for (int i = 0; i < 128 && !busy; i++) busy = ring[i].state != 0; }
    if (busy) { logm("key ignored: the last clip is still being written (dispatch %d)", dispatches); key = false; }
    if (!recording && (key || dispatches == autoStart)) {
        SYSTEMTIME t; GetLocalTime(&t); snprintf(clip, MAX_PATH, "%s\\clip_%04d%02d%02d_%02d%02d%02d", base, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        double ft = d->frameTimeDelta > 1 && d->frameTimeDelta < 200 ? d->frameTimeDelta : 1000.0 / 60; bool lng = keyL || (!key && getenv("CYBOCAP_AUTO_LONG")); untilFull = lng && longStopWhenFull;
        clipFrames = getenv("CYBOCAP_FRAMES") ? atoi(getenv("CYBOCAP_FRAMES")) : (int)((lng ? longSec : shortSec) * 1000 / ft + 0.5); if (clipFrames < 1) clipFrames = 1;
        CreateDirectoryA(clip, NULL);
        { char fn[MAX_PATH], exe[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH); const char* b = strrchr(exe, '\\'); snprintf(fn, MAX_PATH, "%s\\clip.txt", clip);
          FILE* cf = fopen(fn, "w"); if (cf) { fprintf(cf, "%sgame %s\nCyboCap 1.2 in " VNAME "\noutput %s\n", lastCreate, b ? b + 1 : exe, outMode == 1 ? "full" : outMode == 2 ? "crop" : "off"); fclose(cf); } }
        prealloc(d); recording = 1; recFrame = 0; waitMs = 0; logm("recording %d frames into %s (dispatch %d)", clipFrames, clip, dispatches);
    }
    if (recording && startDelay > 0) { if (--startDelay == 0) logm("recording starts now (dispatch %d), after the allocation pause", dispatches); }
    else if (recording && recFrame < clipFrames) {
        bool freeSlot = !untilFull || flush(recFrame % slots, false);
        if (!freeSlot) { logm("readback ring full at frame %d: long clip ends here so the game does not wait", recFrame); clipFrames = recFrame; } else captureInputs(d);
    }
    for (int i = 0; i < slots; i++) flush(i, false);
    if (recording && recFrame >= clipFrames && cur < 0) { bool all = true; for (int i = 0; i < slots; i++) all &= ring[i].state != 1;
        if (all) { recording = 0; lastFrames = clipFrames; snprintf(lastClip, MAX_PATH, "%s", clip); logm("clip done: %s (%d frames, game waited %lu ms for free slots)", clip, clipFrames, (unsigned long)waitMs); } }
}
static void noteCreate(const ffxCreateContextDescUpscale* u) { snprintf(lastCreate, sizeof lastCreate, "flags 0x%x maxRender %ux%u maxUpscale %ux%u\n", u->flags, u->maxRenderSize.width, u->maxRenderSize.height, u->maxUpscaleSize.width, u->maxUpscaleSize.height); }
struct Guard { const ffxDispatchDescUpscale* d; const char* shown; unsigned sk0; ~Guard() { finish(d, shown ? shown : gSkipped.load() != sk0 ? "own passes, skipped frame" : "own passes, full frame"); } };

// tab: the Capture section
static int waitKey = 0; static bool waitDown[256];
static void drawTab(const OptiPluginApi* a, OptiPlugin* plug, void (*tip)(const OptiPluginApi*, const char*)) {
    // (12-04): OptiScaler's plugin API has no
    // collapsing header, so a Show / Hide button (remembered as CaptureShown, default hidden); opens by itself while a clip records or is still being written.
    static int shownSt = -1; if (shownSt < 0) shownSt = a->GetBool(plug, "CaptureShown", false) ? 1 : 0;
    int queued0; { std::lock_guard<std::mutex> l(qm); queued0 = (int)q.size() + inflight; }
    a->Section("Developer tool: CyboCap capture");
    const bool busy = recording || queued0 > 0 || waitKey;
    if (!busy) { if (a->Button(shownSt ? "Hide##capshow" : "Show##capshow")) { shownSt = !shownSt; a->SetBool(plug, "CaptureShown", shownSt != 0); } a->SameLine(); }
    a->TextDisabled("For testing and bug reports: records the upscaler's inputs. Not needed to play.");
    if (!shownSt && !busy) { if (on) { char kt[96]; { std::lock_guard<std::mutex> l(km); snprintf(kt, sizeof kt, "Capture keys are on: %s (short), %s (long)", kShortTxt, kLongTxt); } a->TextColored(1.f, 0.75f, 0.2f, 1.f, kt); } return; }
    bool o = on; if (a->Checkbox("Capture keys on", &o)) { on = o; a->SetBool(plug, "Capture", o); if (o) ensureLog(); }
    tip(a, "Records the game's inputs to the upscaler (color, depth, motion vectors and the rest) for a few seconds, for testing. Clips can be large (tens of MB per frame) and contain the game's picture: they stay with you unless you choose to send them.");
    char ks[32], kl[32]; { std::lock_guard<std::mutex> l(km); snprintf(ks, sizeof ks, "%s", kShortTxt); snprintf(kl, sizeof kl, "%s", kLongTxt); }
    char t[160];
    for (int w = 1; w <= 2; w++) {
        if (waitKey == w) { snprintf(t, sizeof t, "%s clip: press a key (Esc cancels)", w == 1 ? "Short" : "Long"); a->TextColored(1.f, 0.75f, 0.2f, 1.f, t);
            for (int vk = 8; vk < 256; vk++) { bool dn = down(vk);
                if (dn && !waitDown[vk] && vk != VK_LBUTTON && vk != VK_RBUTTON && vk != VK_MBUTTON && vk != VK_SHIFT && vk != VK_CONTROL && vk != VK_MENU && (vk < VK_LSHIFT || vk > VK_RMENU) && vk != VK_LWIN && vk != VK_RWIN) {
                    if (vk != VK_ESCAPE) { Key k; k.vk = vk; k.sh = down(VK_SHIFT); k.ct = down(VK_CONTROL); k.al = down(VK_MENU); setKey(w == 2, k); char kt[32]; keyText(k, kt, sizeof kt); a->SetString(plug, w == 2 ? "LongKey" : "Key", kt); logm("key for %s clips: %s", w == 2 ? "long" : "short", kt); }
                    waitKey = 0; break; }
                waitDown[vk] = dn; } }
        else { snprintf(t, sizeof t, "%s clip: %s (%s)", w == 1 ? "Short" : "Long", w == 1 ? ks : kl, w == 1 ? "a few seconds" : "until the disk would fall behind"); a->Text(t); a->SameLine();
            if (a->Button(w == 1 ? "Change##capk1" : "Change##capk2")) { waitKey = w; for (int vk = 0; vk < 256; vk++) waitDown[vk] = down(vk); }
            tip(a, "Pick another key (with Shift / Ctrl / Alt if you like) when this one is used by the game or another mod. Pressing the key during a clip ends it early."); }
    }
    const char* om[3] = {"Off", "Full", "Crop"}; int m = outMode, ms = m;
    if (a->Combo("Save the output image", &ms, om, 3, nullptr) && ms != m && !recording) { outMode = ms; a->SetString(plug, "CaptureOutput", ms == 1 ? "full" : ms == 2 ? "crop" : "off"); }
    tip(a, "Also saves the upscaled picture each frame, as shown (skipped frames included), losslessly. Full roughly doubles the clip's size and memory and shortens long clips; Crop saves only a rectangle of it.");
    if (outMode == 2) { int v;
        v = cropX; if (a->SliderInt("Crop center X (%)", &v, 0, 100, nullptr)) { cropX = v; a->SetInt(plug, "CropX", v); }
        v = cropY; if (a->SliderInt("Crop center Y (%)", &v, 0, 100, nullptr)) { cropY = v; a->SetInt(plug, "CropY", v); }
        v = cropW; if (a->SliderInt("Crop width (%)", &v, 5, 100, nullptr)) { cropW = v; a->SetInt(plug, "CropW", v); }
        v = cropH; if (a->SliderInt("Crop height (%)", &v, 5, 100, nullptr)) { cropH = v; a->SetInt(plug, "CropH", v); } }
    if (a->Button("Record short clip")) { ensureLog(); request = 1; } a->SameLine(); if (a->Button("Record long clip")) { ensureLog(); request = 2; }
    int queued; { std::lock_guard<std::mutex> l(qm); queued = (int)q.size() + inflight; }
    if (recording) snprintf(t, sizeof t, "Recording: frame %d of up to %d", recFrame, clipFrames); else if (queued) snprintf(t, sizeof t, "Writing: %d frames still to save", queued);
    else if (lastClip[0]) { const char* b = strrchr(lastClip, '\\'); snprintf(t, sizeof t, "Last clip: %s (%d frames)", b ? b + 1 : lastClip, lastFrames); } else snprintf(t, sizeof t, "No clip recorded yet");
    a->Text(t); snprintf(t, sizeof t, "Folder: %s", base); a->TextDisabled(t);
}
}
#endif
