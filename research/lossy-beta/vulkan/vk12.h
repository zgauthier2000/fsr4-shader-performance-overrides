// SPDX-License-Identifier: GPL-2.0-or-later
// vk12.h: the small part of D3D12 the Cyboman host uses, on Vulkan. The host source stays the same for DX12 and Vulkan: after this header its ID3D12* names are the
// classes below. Shader pieces are SPIR-V (conv.py): set 0, t# -> #, u# -> 128+#, b# -> 256+#, s# -> 320+#; entry "main" or "main_w<N>" (required wave size N).
// Internal images stay in GENERAL. The game's images keep the layout their FFX state means (as AMD's Vulkan backend) and are returned to it.
#pragma once
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <cstring>
#include <cstdint>
#define VK_NO_PROTOTYPES
#include "ffx_api.h"
#include "ffx_upscale.h"
#include "vk/ffx_api_vk.h"
static void logm(const char* f, ...);
extern "C" { __declspec(dllimport) void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties*); __declspec(dllimport) void VKAPI_CALL vkGetPhysicalDeviceProperties2(VkPhysicalDevice, VkPhysicalDeviceProperties2*); }
#define VKF(X) X(vkCreateImage) X(vkDestroyImage) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetImageMemoryRequirements) X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) \
  X(vkBindImageMemory) X(vkBindBufferMemory) X(vkMapMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) X(vkCreateShaderModule) X(vkDestroyShaderModule) \
  X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) X(vkCreateComputePipelines) X(vkDestroyPipeline) X(vkCreateDescriptorPool) \
  X(vkDestroyDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdDispatch) X(vkCmdPipelineBarrier) \
  X(vkCmdCopyBuffer) X(vkCmdCopyBufferToImage) X(vkCmdClearColorImage) X(vkCmdFillBuffer)

struct VObj { std::atomic<long> rc{1}; virtual ~VObj() {} ULONG AddRef() { return (ULONG)++rc; } ULONG Release() { long n = --rc; if (!n) delete this; return (ULONG)n; } };
struct VDevice; struct VRes;
struct VBarrier { D3D12_RESOURCE_BARRIER_TYPE Type; D3D12_RESOURCE_BARRIER_FLAGS Flags; struct { VRes* pResource; UINT Subresource; D3D12_RESOURCE_STATES StateBefore, StateAfter; } Transition; struct { VRes* pResource; } UAV; };
struct VCopyLoc { VRes* pResource; D3D12_TEXTURE_COPY_TYPE Type; D3D12_PLACED_SUBRESOURCE_FOOTPRINT PlacedFootprint; UINT SubresourceIndex; };
static VkFormat vfmt(DXGI_FORMAT f) { switch (f) { case DXGI_FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT; case DXGI_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case DXGI_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM; case DXGI_FORMAT_R10G10B10A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32; case DXGI_FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
    case DXGI_FORMAT_R32_UINT: return VK_FORMAT_R32_UINT; case DXGI_FORMAT_R8_UNORM: return VK_FORMAT_R8_UNORM; default: return VK_FORMAT_UNDEFINED; } }
static VkFormat extFmt(const FfxApiResourceDescription& d) {      // the image behind an FFX resource: depth images come as R32_FLOAT / R16_UNORM plus a usage bit
    const bool dep = d.usage & FFX_API_RESOURCE_USAGE_DEPTHTARGET, st = d.usage & FFX_API_RESOURCE_USAGE_STENCILTARGET;
    switch (d.format) { case FFX_API_SURFACE_FORMAT_R32_FLOAT: return dep ? (st ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT) : VK_FORMAT_R32_SFLOAT; case FFX_API_SURFACE_FORMAT_R16_UNORM: return dep ? VK_FORMAT_D16_UNORM : VK_FORMAT_R16_UNORM;
        case FFX_API_SURFACE_FORMAT_R32_UINT: return dep ? VK_FORMAT_D24_UNORM_S8_UINT : VK_FORMAT_R32_UINT; case FFX_API_SURFACE_FORMAT_R32G32B32A32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
        case FFX_API_SURFACE_FORMAT_R16G16B16A16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT; case FFX_API_SURFACE_FORMAT_R32G32_FLOAT: return VK_FORMAT_R32G32_SFLOAT; case FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
        case FFX_API_SURFACE_FORMAT_R8G8B8A8_SRGB: return VK_FORMAT_R8G8B8A8_SRGB; case FFX_API_SURFACE_FORMAT_B8G8R8A8_UNORM: return VK_FORMAT_B8G8R8A8_UNORM; case FFX_API_SURFACE_FORMAT_B8G8R8A8_SRGB: return VK_FORMAT_B8G8R8A8_SRGB;
        case FFX_API_SURFACE_FORMAT_R11G11B10_FLOAT: return VK_FORMAT_B10G11R11_UFLOAT_PACK32; case FFX_API_SURFACE_FORMAT_R10G10B10A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32; case FFX_API_SURFACE_FORMAT_R16G16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
        case FFX_API_SURFACE_FORMAT_R16_FLOAT: return VK_FORMAT_R16_SFLOAT; case FFX_API_SURFACE_FORMAT_R8G8_UNORM: return VK_FORMAT_R8G8_UNORM; case FFX_API_SURFACE_FORMAT_R8_UNORM: return VK_FORMAT_R8_UNORM;
        case FFX_API_SURFACE_FORMAT_R9G9B9E5_SHAREDEXP: return VK_FORMAT_E5B9G9R9_UFLOAT_PACK32; default: return VK_FORMAT_UNDEFINED; } }
static bool isDepth(VkFormat f) { return f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D32_SFLOAT_S8_UINT || f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D24_UNORM_S8_UINT; }
static VkImageLayout extLayout(uint32_t s) { if (s & (FFX_API_RESOURCE_STATE_COMMON | FFX_API_RESOURCE_STATE_UNORDERED_ACCESS)) return VK_IMAGE_LAYOUT_GENERAL; if (s & FFX_API_RESOURCE_STATE_COPY_SRC) return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    if (s & FFX_API_RESOURCE_STATE_COPY_DEST) return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; if (s & (FFX_API_RESOURCE_STATE_COMPUTE_READ | FFX_API_RESOURCE_STATE_PIXEL_READ)) return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    if (s & FFX_API_RESOURCE_STATE_RENDER_TARGET) return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; return VK_IMAGE_LAYOUT_GENERAL; }

struct VRes : VObj {
    VDevice* dev; VkImage img = VK_NULL_HANDLE; VkBuffer buf = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; D3D12_RESOURCE_DESC desc = {}; VkFormat fmt = VK_FORMAT_UNDEFINED; bool ext = false; VkImageLayout home = VK_IMAGE_LAYOUT_GENERAL, cur = VK_IMAGE_LAYOUT_GENERAL; void* mapped = nullptr;
    std::map<uint64_t, VkImageView> views; explicit VRes(VDevice* d) : dev(d) {} ~VRes() override;
    D3D12_RESOURCE_DESC GetDesc() const { return desc; } HRESULT Map(UINT, const void*, void** o) { *o = mapped; return mapped ? S_OK : E_FAIL; } void Unmap(UINT, const void*) {}
    UINT64 GetGPUVirtualAddress() const { return (UINT64)(uintptr_t)mapped; }      // only for the constant ring: an address inside the mapped buffer
    VkImageView view(VkFormat f, bool uav); };
struct VEntry { VRes* r; VkFormat f; bool uav; uint64_t range; };
struct VRoot : VObj { bool srv; int cb; };
struct VPso : VObj { VDevice* dev; VkPipeline p = VK_NULL_HANDLE; VkPipelineLayout pl = VK_NULL_HANDLE; VkDescriptorSetLayout sl = VK_NULL_HANDLE; std::vector<std::pair<uint32_t, VkDescriptorType>> b; ~VPso() override; };
struct VHeap : VObj { VDevice* dev; std::vector<VEntry> e; struct Slot { std::vector<VkDescriptorPool> pools; size_t used = 0; std::vector<VRes*> ext; }; std::vector<Slot> slots; Slot* s = nullptr; ~VHeap() override;
    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandleForHeapStart() { D3D12_CPU_DESCRIPTOR_HANDLE h; h.ptr = (SIZE_T)e.data(); return h; } D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandleForHeapStart() { D3D12_GPU_DESCRIPTOR_HANDLE h; h.ptr = (UINT64)e.data(); return h; }
    void begin(uint32_t ring); VkDescriptorSet alloc(VkDescriptorSetLayout l); };

struct VDevice : VObj {
    VkDevice d; VkPhysicalDevice ph; PFN_vkGetDeviceProcAddr gdpa; bool ok = true; VkPhysicalDeviceMemoryProperties mp = {}; uint32_t vendor = 0, devId = 0, wmin = 0, wmax = 0; char name[256] = ""; bool uma = false; float tsPeriod = 1.f; VkSampler smp = VK_NULL_HANDLE; VRes *nil[2] = {}; std::vector<VRes*> fresh;
#define X(n) PFN_##n n##_ = nullptr;
    VKF(X)
#undef X
    VDevice(VkDevice a, VkPhysicalDevice b, PFN_vkGetDeviceProcAddr g) : d(a), ph(b), gdpa(g) {
#define X(n) n##_ = (PFN_##n)g(a, #n); if (!n##_) { ok = false; logm("Vulkan function missing: %s", #n); }
        VKF(X)
#undef X
        vkGetPhysicalDeviceMemoryProperties(ph, &mp); VkPhysicalDeviceSubgroupSizeControlProperties sg = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_PROPERTIES}; VkPhysicalDeviceProperties2 p = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &sg}; vkGetPhysicalDeviceProperties2(ph, &p);
        tsPeriod = p.properties.limits.timestampPeriod; vendor = p.properties.vendorID; devId = p.properties.deviceID; snprintf(name, sizeof name, "%s", p.properties.deviceName); uma = p.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU; wmin = sg.minSubgroupSize; wmax = sg.maxSubgroupSize; if (!ok) return;
        VkSamplerCreateInfo s = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; s.magFilter = s.minFilter = VK_FILTER_LINEAR; s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; s.maxLod = VK_LOD_CLAMP_NONE; if (vkCreateSampler_(d, &s, nullptr, &smp)) ok = false;
        for (auto& n : nil) if (!(n = image(DXGI_FORMAT_R32_FLOAT, 1, 1))) ok = false; }
    bool memory(VRes* r, const VkMemoryRequirements& q, VkMemoryPropertyFlags want) { for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if ((q.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags & want) == want) {
            VkMemoryDedicatedAllocateInfo de = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO}; de.image = r->img; de.buffer = r->buf; VkMemoryAllocateInfo a = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &de, q.size, i}; if (!vkAllocateMemory_(d, &a, nullptr, &r->mem)) return true; } return false; }
    VRes* image(DXGI_FORMAT f, uint32_t w, uint32_t h) { VRes* r = new VRes(this); r->fmt = vfmt(f); r->desc.Format = f; r->desc.Width = w; r->desc.Height = h; r->desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; r->cur = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImageCreateInfo c = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; c.imageType = VK_IMAGE_TYPE_2D; c.format = r->fmt; c.extent = {w, h, 1}; c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT; c.tiling = VK_IMAGE_TILING_OPTIMAL; c.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VkMemoryRequirements q; if (r->fmt == VK_FORMAT_UNDEFINED || vkCreateImage_(d, &c, nullptr, &r->img)) { r->Release(); return nullptr; } vkGetImageMemoryRequirements_(d, r->img, &q); if (!memory(r, q, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) || vkBindImageMemory_(d, r->img, r->mem, 0)) { r->Release(); return nullptr; } fresh.push_back(r); return r; }
    HRESULT CreateCommittedResource(const D3D12_HEAP_PROPERTIES* hp, D3D12_HEAP_FLAGS, const D3D12_RESOURCE_DESC* rd, D3D12_RESOURCE_STATES, const void*, int, void** o) { *o = nullptr; if (rd->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) { *o = image(rd->Format, (uint32_t)rd->Width, rd->Height); return *o ? S_OK : E_OUTOFMEMORY; }
        VRes* r = new VRes(this); r->desc = *rd; VkBufferCreateInfo c = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; c.size = rd->Width; c.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT; const bool up = hp->Type == D3D12_HEAP_TYPE_UPLOAD; VkMemoryRequirements q;
        if (vkCreateBuffer_(d, &c, nullptr, &r->buf)) { r->Release(); return E_OUTOFMEMORY; } vkGetBufferMemoryRequirements_(d, r->buf, &q); if (!memory(r, q, up ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) || vkBindBufferMemory_(d, r->buf, r->mem, 0) || (up && vkMapMemory_(d, r->mem, 0, VK_WHOLE_SIZE, 0, &r->mapped))) { r->Release(); return E_OUTOFMEMORY; }
        if (!up) fresh.push_back(r); *o = r; return S_OK; }
    HRESULT CheckFeatureSupport(D3D12_FEATURE f, void* p, UINT) { if (f == D3D12_FEATURE_ARCHITECTURE1) { ((D3D12_FEATURE_DATA_ARCHITECTURE1*)p)->UMA = uma; return S_OK; } if (f == D3D12_FEATURE_D3D12_OPTIONS1) { auto o = (D3D12_FEATURE_DATA_D3D12_OPTIONS1*)p; o->WaveOps = TRUE; o->WaveLaneCountMin = wmin; o->WaveLaneCountMax = wmax; return S_OK; } return E_NOTIMPL; }
    HRESULT CreateDescriptorHeap(const D3D12_DESCRIPTOR_HEAP_DESC* h, int, void** o) { VHeap* v = new VHeap; v->dev = this; v->e.assign(h->NumDescriptors, VEntry{}); v->slots.resize(8); *o = v; return S_OK; }
    UINT GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE) { return sizeof(VEntry); }
    void CreateUnorderedAccessView(VRes* r, void*, const D3D12_UNORDERED_ACCESS_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { *(VEntry*)h.ptr = {r, r && r->ext ? r->fmt : vfmt(v->Format), true, VK_WHOLE_SIZE}; }
    void CreateShaderResourceView(VRes* r, const D3D12_SHADER_RESOURCE_VIEW_DESC* v, D3D12_CPU_DESCRIPTOR_HANDLE h) { *(VEntry*)h.ptr = {r, r && r->ext ? r->fmt : vfmt(v->Format), false, VK_WHOLE_SIZE}; }
    HRESULT CreateComputePipelineState(const D3D12_COMPUTE_PIPELINE_STATE_DESC* pd, int, void** o);
    void init(VkCommandBuffer cb); };
static VDevice* vdev(const VkDeviceContext& x) { static std::map<VkDevice, VDevice*> m; static std::mutex k; std::lock_guard<std::mutex> g(k); auto i = m.find(x.vkDevice); if (i != m.end() && i->second->gdpa == x.vkDeviceProcAddr && i->second->ph == x.vkPhysicalDevice) return i->second; if (!x.vkDevice || !x.vkPhysicalDevice || !x.vkDeviceProcAddr) return nullptr;
    VDevice* v = new VDevice(x.vkDevice, x.vkPhysicalDevice, x.vkDeviceProcAddr); if (!v->ok) return nullptr; return m[x.vkDevice] = v; }

inline VRes::~VRes() { for (size_t i = 0; i < dev->fresh.size(); i++) if (dev->fresh[i] == this) { dev->fresh.erase(dev->fresh.begin() + i); break; } for (auto& v : views) dev->vkDestroyImageView_(dev->d, v.second, nullptr); if (ext) return; if (img) dev->vkDestroyImage_(dev->d, img, nullptr); if (buf) dev->vkDestroyBuffer_(dev->d, buf, nullptr); if (mem) dev->vkFreeMemory_(dev->d, mem, nullptr); }
inline VkImageView VRes::view(VkFormat f, bool uav) { uint64_t k = (uint64_t)f << 1 | uav; auto i = views.find(k); if (i != views.end()) return i->second; VkImageViewUsageCreateInfo u = {VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, nullptr, (VkImageUsageFlags)(uav ? VK_IMAGE_USAGE_STORAGE_BIT : VK_IMAGE_USAGE_SAMPLED_BIT)};
    VkImageViewCreateInfo c = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &u}; c.image = img; c.viewType = VK_IMAGE_VIEW_TYPE_2D; c.format = f; c.subresourceRange = {(VkImageAspectFlags)(isDepth(f) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, 1, 0, 1}; VkImageView v = VK_NULL_HANDLE; if (dev->vkCreateImageView_(dev->d, &c, nullptr, &v)) logm("image view failed (format %d)", (int)f); return views[k] = v; }
inline VPso::~VPso() { if (p) dev->vkDestroyPipeline_(dev->d, p, nullptr); if (pl) dev->vkDestroyPipelineLayout_(dev->d, pl, nullptr); if (sl) dev->vkDestroyDescriptorSetLayout_(dev->d, sl, nullptr); }
inline VHeap::~VHeap() { for (auto& x : slots) { for (auto p : x.pools) dev->vkDestroyDescriptorPool_(dev->d, p, nullptr); for (auto r : x.ext) r->Release(); } }
inline void VHeap::begin(uint32_t ring) { s = &slots[ring % slots.size()]; for (auto r : s->ext) r->Release(); s->ext.clear(); for (auto p : s->pools) dev->vkResetDescriptorPool_(dev->d, p, 0); s->used = 0; }
inline VkDescriptorSet VHeap::alloc(VkDescriptorSetLayout l) { const size_t N = 64; size_t q = s->used / N; if (q >= s->pools.size()) { VkDescriptorPoolSize z[4] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1024}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 768}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 256}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 128}}; std::vector<VkDescriptorPoolSize> zs(z, z + 4); zs.push_back({VK_DESCRIPTOR_TYPE_SAMPLER, 64});
        VkDescriptorPoolCreateInfo c = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, (uint32_t)N, (uint32_t)zs.size(), zs.data()}; VkDescriptorPool p; if (dev->vkCreateDescriptorPool_(dev->d, &c, nullptr, &p)) return VK_NULL_HANDLE; s->pools.push_back(p); }
    VkDescriptorSetAllocateInfo a = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, s->pools[q], 1, &l}; VkDescriptorSet r = VK_NULL_HANDLE; if (dev->vkAllocateDescriptorSets_(dev->d, &a, &r)) return VK_NULL_HANDLE; s->used++; return r; }
inline void VDevice::init(VkCommandBuffer cb) {      // D3D12 committed resources start as zeros: new images go to GENERAL and are cleared, new buffers filled
    if (fresh.empty()) return; std::vector<VkImageMemoryBarrier> b; for (auto r : fresh) if (r->img) { VkImageMemoryBarrier x = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}; x.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; x.newLayout = VK_IMAGE_LAYOUT_GENERAL; x.srcQueueFamilyIndex = x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; x.image = r->img; x.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; b.push_back(x); r->cur = VK_IMAGE_LAYOUT_GENERAL; }
    vkCmdPipelineBarrier_(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, (uint32_t)b.size(), b.data()); VkClearColorValue z = {}; VkImageSubresourceRange rg = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    for (auto r : fresh) if (r->img) vkCmdClearColorImage_(cb, r->img, VK_IMAGE_LAYOUT_GENERAL, &z, 1, &rg); else vkCmdFillBuffer_(cb, r->buf, 0, VK_WHOLE_SIZE, 0);
    VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT}; vkCmdPipelineBarrier_(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr); fresh.clear(); }
inline HRESULT VDevice::CreateComputePipelineState(const D3D12_COMPUTE_PIPELINE_STATE_DESC* pd, int, void** o) {
    *o = nullptr; const uint32_t* w = (const uint32_t*)pd->CS.pShaderBytecode; const size_t n = pd->CS.BytecodeLength / 4; if (n < 5 || w[0] != 0x07230203) return E_INVALIDARG; std::map<uint32_t, uint32_t> bind, cls, img; std::map<uint32_t, std::pair<uint32_t, uint32_t>> ptr; std::map<uint32_t, VkDescriptorType> out; std::string entry;
    for (size_t i = 5; i < n;) { const uint32_t op = w[i] & 0xffff, len = w[i] >> 16; if (!len || i + len > n) return E_INVALIDARG; const uint32_t* a = w + i; if (op == 15) entry = (const char*)(a + 3); else if (op == 71 && a[2] == 33) bind[a[1]] = a[3]; else if (op == 25) img[a[1]] = a[7]; else if (op == 26) img[a[1]] = 99; else if (op == 32) ptr[a[1]] = {a[2], a[3]};
        else if (op == 59 && bind.count(a[2])) { auto p = ptr[a[1]]; VkDescriptorType t = p.first == 12 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : p.first == 2 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : img[p.second] == 99 ? VK_DESCRIPTOR_TYPE_SAMPLER : img[p.second] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; out[bind[a[2]]] = t; } i += len; }
    VPso* r = new VPso; r->dev = this; std::vector<VkDescriptorSetLayoutBinding> lb; for (auto& x : out) { VkDescriptorSetLayoutBinding y = {x.first, x.second, 1, VK_SHADER_STAGE_COMPUTE_BIT, x.second == VK_DESCRIPTOR_TYPE_SAMPLER ? &smp : nullptr}; lb.push_back(y); if (x.second != VK_DESCRIPTOR_TYPE_SAMPLER) r->b.push_back({x.first, x.second}); }
    VkDescriptorSetLayoutCreateInfo lc = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, (uint32_t)lb.size(), lb.data()}; VkShaderModuleCreateInfo mc = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, n * 4, w}; VkShaderModule m = VK_NULL_HANDLE; VkResult e = vkCreateDescriptorSetLayout_(d, &lc, nullptr, &r->sl);
    if (!e) { VkPipelineLayoutCreateInfo pc = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &r->sl}; e = vkCreatePipelineLayout_(d, &pc, nullptr, &r->pl); } if (!e) e = vkCreateShaderModule_(d, &mc, nullptr, &m);
    if (!e) { VkPipelineShaderStageRequiredSubgroupSizeCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO}; size_t q = entry.find("_w"); if (q != std::string::npos) rs.requiredSubgroupSize = (uint32_t)atoi(entry.c_str() + q + 2);
        VkComputePipelineCreateInfo c = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; c.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, rs.requiredSubgroupSize ? &rs : nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, entry.c_str(), nullptr}; c.layout = r->pl; e = vkCreateComputePipelines_(d, VK_NULL_HANDLE, 1, &c, nullptr, &r->p); }
    if (m) vkDestroyShaderModule_(d, m, nullptr); if (e) { logm("vkCreateComputePipelines: %d", (int)e); r->Release(); return E_FAIL; } *o = r; return S_OK; }

struct VList {      // records into the game's command buffer; one lives on the stack per upscaled frame
    VDevice* dev; VkCommandBuffer cb; VHeap* heap; VPso* pso = nullptr; VRoot* root = nullptr; VEntry* tab[2] = {}; UINT64 cba = 0; VRes* cbuf; bool bad = false;
    VList(VDevice* d, void* c, VHeap* h, VRes* consts, uint32_t ring) : dev(d), cb((VkCommandBuffer)c), heap(h), cbuf(consts) { heap->begin(ring); dev->init(cb); }
    VList* operator->() { return this; } operator VList*() { return this; }
    VRes* ext(const FfxApiResource& f) { if (!f.resource) return nullptr; VRes* r = new VRes(dev); r->ext = true; r->img = (VkImage)f.resource; r->fmt = extFmt(f.description); r->home = r->cur = extLayout(f.state); r->desc.Width = f.description.width; r->desc.Height = f.description.height; heap->s->ext.push_back(r); return r; }
    void SetDescriptorHeaps(UINT, VHeap* const*) {} void SetComputeRootSignature(VRoot* r) { root = r; tab[0] = tab[1] = nullptr; cba = 0; } void SetPipelineState(VPso* p) { pso = p; }
    void SetComputeRootDescriptorTable(UINT i, D3D12_GPU_DESCRIPTOR_HANDLE h) { tab[i] = (VEntry*)h.ptr; } void SetComputeRootConstantBufferView(UINT, UINT64 a) { cba = a; }
    void ResourceBarrier(UINT n, const VBarrier* b); void CopyBufferRegion(VRes* d, UINT64 o, VRes* s, UINT64 so, UINT64 n) { dev->init(cb); VkBufferCopy c = {so, o, n}; dev->vkCmdCopyBuffer_(cb, s->buf, d->buf, 1, &c); }
    void CopyTextureRegion(const VCopyLoc* d, UINT, UINT, UINT, const VCopyLoc* s, const void*) { dev->init(cb); VkBufferImageCopy c = {}; c.bufferOffset = s->PlacedFootprint.Offset; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageExtent = {s->PlacedFootprint.Footprint.Width, s->PlacedFootprint.Footprint.Height, 1}; dev->vkCmdCopyBufferToImage_(cb, s->pResource->buf, d->pResource->img, VK_IMAGE_LAYOUT_GENERAL, 1, &c); }
    void Dispatch(UINT x, UINT y, UINT z) { dev->init(cb); VkDescriptorSet s = heap->alloc(pso->sl); if (!s) { if (!bad) logm("descriptor set allocation failed"); bad = true; return; } const size_t n = pso->b.size(); std::vector<VkWriteDescriptorSet> w(n); std::vector<VkDescriptorImageInfo> ii(n); std::vector<VkDescriptorBufferInfo> bi(n);
        for (size_t i = 0; i < n; i++) { const uint32_t b = pso->b[i].first; const VkDescriptorType t = pso->b[i].second; w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s, b, 0, 1, t, &ii[i], &bi[i], nullptr}; if (b >= 256) { bi[i] = {cbuf->buf, cba - (UINT64)(uintptr_t)cbuf->mapped, 512}; continue; }
            const bool u = b >= 128; VEntry* e = tab[u ? 0 : 1]; e = e ? e + (u ? b - 128 : b) : nullptr; VRes* r = e ? e->r : nullptr; if (t == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) { bi[i] = {r ? r->buf : VK_NULL_HANDLE, 0, VK_WHOLE_SIZE}; continue; }
            if (!r) ii[i] = {VK_NULL_HANDLE, dev->nil[u]->view(VK_FORMAT_R32_SFLOAT, u), VK_IMAGE_LAYOUT_GENERAL}; else ii[i] = {VK_NULL_HANDLE, r->view(e->f, u), r->cur}; }
        dev->vkUpdateDescriptorSets_(dev->d, (uint32_t)n, w.data(), 0, nullptr); dev->vkCmdBindPipeline_(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pso->p); dev->vkCmdBindDescriptorSets_(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pso->pl, 0, 1, &s, 0, nullptr); dev->vkCmdDispatch_(cb, x, y, z); } };
inline void VList::ResourceBarrier(UINT n, const VBarrier* b) { dev->init(cb); bool outer = false; std::vector<VkImageMemoryBarrier> im; const VkAccessFlags A = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    for (UINT i = 0; i < n; i++) { if (b[i].Type != D3D12_RESOURCE_BARRIER_TYPE_TRANSITION) continue; VRes* r = b[i].Transition.pResource; if (!r->ext) continue; outer = true; const D3D12_RESOURCE_STATES z = b[i].Transition.StateAfter; VkImageLayout to = r->home;
        if (z == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) to = VK_IMAGE_LAYOUT_GENERAL; else if (z == D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE) to = r->home == VK_IMAGE_LAYOUT_GENERAL ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; if (to == r->cur) continue;
        VkImageMemoryBarrier x = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, r->cur, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, r->img, {(VkImageAspectFlags)(!isDepth(r->fmt) ? VK_IMAGE_ASPECT_COLOR_BIT : r->fmt == VK_FORMAT_D32_SFLOAT || r->fmt == VK_FORMAT_D16_UNORM ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT), 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS}}; im.push_back(x); r->cur = to; }
    VkMemoryBarrier m = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, A, A | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_UNIFORM_READ_BIT}; if (outer) { m.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; m.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT; } const VkPipelineStageFlags S = outer ? VK_PIPELINE_STAGE_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
    dev->vkCmdPipelineBarrier_(cb, S, S, 0, 1, &m, 0, nullptr, (uint32_t)im.size(), im.data()); }
#undef __uuidof
#define __uuidof(x) 0
#define ID3D12Object VObj
#define ID3D12DeviceChild VObj
#define ID3D12Device VDevice
#define ID3D12Resource VRes
#define ID3D12RootSignature VRoot
#define ID3D12PipelineState VPso
#define ID3D12DescriptorHeap VHeap
#define ID3D12GraphicsCommandList VList
#define D3D12_RESOURCE_BARRIER VBarrier
#define D3D12_TEXTURE_COPY_LOCATION VCopyLoc
#define ffxCreateBackendDX12Desc ffxCreateBackendVKDesc
