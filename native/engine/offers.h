#pragma once
// What DirectX 12 (dx12.cpp) and OpenGL (gl.cpp) answer when the game asks a card what it can do (vk_device.h). Both do all that the
// game uses; how is their own affair.
#include <vulkan/vulkan.h>

namespace vk {

inline void offer(VkPhysicalDeviceFeatures& f) {
  f.independentBlend = f.shaderStorageImageExtendedFormats = f.multiDrawIndirect = f.drawIndirectFirstInstance = VK_TRUE;
}

inline void offer(VkPhysicalDeviceFeatures2& f) {
  offer(f.features);
  for (auto* x = (VkBaseOutStructure*)f.pNext; x; x = x->pNext) {
    if (x->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES) {
      auto& v = *(VkPhysicalDeviceVulkan13Features*)x;
      v.dynamicRendering = v.synchronization2 = v.shaderDemoteToHelperInvocation = VK_TRUE;
    }
    if (x->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES) {
      auto& v = *(VkPhysicalDeviceVulkan12Features*)x;
      v.bufferDeviceAddress = v.scalarBlockLayout = v.hostQueryReset = v.timelineSemaphore = VK_TRUE;
    }
  }
}

}  // namespace vk
