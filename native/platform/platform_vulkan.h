// Vulkan surface seam for the platform layer. Include after <vulkan/vulkan.h>.
#pragma once
#include "platform.h"

namespace platform {

inline const char* vulkanSurfaceExtension() {
#ifdef _WIN32
  return VK_KHR_WIN32_SURFACE_EXTENSION_NAME;
#elif defined(__APPLE__)
  return "VK_EXT_metal_surface";
#elif defined(__linux__)
  return VK_KHR_XLIB_SURFACE_EXTENSION_NAME;
#else
  return VK_KHR_SURFACE_EXTENSION_NAME;
#endif
}

// MoltenVK needs portability enumeration. Windows and Linux do not.
inline bool vulkanPortabilityEnumeration() {
#ifdef __APPLE__
  return true;
#else
  return false;
#endif
}

inline bool vulkanNeedsPortabilitySubset() {
#ifdef __APPLE__
  return true;
#else
  return false;
#endif
}

inline VkResult createVulkanSurface(VkInstance instance, NativeInstance nativeInstance, NativeWindow nativeWindow,
                                    VkSurfaceKHR* out) {
#ifdef _WIN32
  VkWin32SurfaceCreateInfoKHR info{ VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
  info.hinstance = nativeInstance;
  info.hwnd = nativeWindow;
  return vkCreateWin32SurfaceKHR(instance, &info, nullptr, out);
#elif defined(__APPLE__)
  auto create = reinterpret_cast<PFN_vkCreateMetalSurfaceEXT>(vkGetInstanceProcAddr(instance, "vkCreateMetalSurfaceEXT"));
  if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;
  VkMetalSurfaceCreateInfoEXT info{ VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT };
  info.pLayer = reinterpret_cast<decltype(info.pLayer)>(nativeWindow.display);
  return create(instance, &info, nullptr, out);
#else
  VkXlibSurfaceCreateInfoKHR info{ VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR };
  info.dpy = reinterpret_cast<Display*>(nativeWindow.display);
  info.window = static_cast<::Window>(nativeWindow.window);
  return vkCreateXlibSurfaceKHR(instance, &info, nullptr, out);
#endif
}

}  // namespace platform
