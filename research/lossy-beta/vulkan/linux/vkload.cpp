// SPDX-License-Identifier: GPL-2.0-or-later
// vkload.cpp: the two instance functions the host calls by name, from the Vulkan loader the program already uses (so the library itself needs no Vulkan library to load)
#include <dlfcn.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
static void* sym(const char* n) { static void* l = [] { void* h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL); return h ? h : dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL); }(); return l ? dlsym(l, n) : nullptr; }
extern "C" {
void VKAPI_CALL vkGetPhysicalDeviceMemoryProperties(VkPhysicalDevice p, VkPhysicalDeviceMemoryProperties* o) { static auto f = (PFN_vkGetPhysicalDeviceMemoryProperties)sym("vkGetPhysicalDeviceMemoryProperties"); if (f) f(p, o); else *o = {}; }
void VKAPI_CALL vkGetPhysicalDeviceProperties2(VkPhysicalDevice p, VkPhysicalDeviceProperties2* o) { static auto f = (PFN_vkGetPhysicalDeviceProperties2)sym("vkGetPhysicalDeviceProperties2"); if (f) f(p, o); }
}
