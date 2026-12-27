// Abyssal Garden as the PS5 draws it (app/abyssal), on this PC: abyssal_test SHADERS OUT.ppm WIDTH HEIGHT FRAMES [flight]
// It has to be the picture VeyAmux for Linux draws (veyamux-abyssal-test there). SPDX-License-Identifier: GPL-3.0-or-later
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "../app/abyssal/AbyssalScene.h"
static VKAPI_ATTR VkBool32 VKAPI_CALL told(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *d, void *n) { if (++*static_cast<int *>(n) <= 6) std::fprintf(stderr, "%s\n", d->pMessage); return VK_FALSE; }
int main(int argc, char **argv) {
    if (argc < 6) return 2;
    const uint32_t W = uint32_t(atoi(argv[3])), H = uint32_t(atoi(argv[4])); const int frames = atoi(argv[5]); int complaints = 0;
    if (volkInitialize() != VK_SUCCESS) return 1;
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; app.apiVersion = VK_API_VERSION_1_3; const char *layer = "VK_LAYER_KHRONOS_validation", *ext = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    uint32_t n = 0; vkEnumerateInstanceLayerProperties(&n, nullptr); std::vector<VkLayerProperties> layers(n); vkEnumerateInstanceLayerProperties(&n, layers.data()); bool checked = false; for (const auto &l : layers) checked |= !std::strcmp(l.layerName, layer);
    VkDebugUtilsMessengerCreateInfoEXT dm{ VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT }; dm.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT; dm.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; dm.pfnUserCallback = told; dm.pUserData = &complaints;
    VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ii.pApplicationInfo = &app; if (checked) { ii.enabledLayerCount = 1; ii.ppEnabledLayerNames = &layer; ii.enabledExtensionCount = 1; ii.ppEnabledExtensionNames = &ext; ii.pNext = &dm; }
    VkInstance in; if (vkCreateInstance(&ii, nullptr, &in) != VK_SUCCESS) return 1;
    volkLoadInstance(in); VkDebugUtilsMessengerEXT messenger; if (checked) vkCreateDebugUtilsMessengerEXT(in, &dm, nullptr, &messenger);
    n = 1; VkPhysicalDevice gpu; vkEnumeratePhysicalDevices(in, &n, &gpu); const float one = 1; VkDeviceQueueCreateInfo q{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO }; q.queueCount = 1; q.pQueuePriorities = &one;
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES }; f13.dynamicRendering = VK_TRUE; VkPhysicalDeviceFeatures f{}; f.samplerAnisotropy = VK_TRUE;
    VkDeviceCreateInfo di{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f13 }; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &q; di.pEnabledFeatures = &f; VkDevice dev; if (vkCreateDevice(gpu, &di, nullptr, &dev) != VK_SUCCESS) return 1;
    volkLoadDevice(dev); VkQueue queue; vkGetDeviceQueue(dev, 0, 0, &queue); abyssal::lockQueues(); const auto now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    { abyssal::Scene scene; std::string error; const double t = now(); VkImage picture = VK_NULL_HANDLE;
      if (!scene.init({ gpu, dev, queue, 0, true, argv[1] }, int(W), int(H), [&](const char *what, double k) { std::printf("%5.1f s  %3.0f %%  %s\n", now() - t, k * 100, what); }, error)) { std::printf("FAIL %s\n", error.c_str()); return 1; }
      for (int i = 0; i < frames; ++i) picture = scene.frame(1.0 / 60, argc > 6 ? atof(argv[6]) + i / 60. : -1, {});
      if (!picture) { std::printf("FAIL %s\n", scene.error().c_str()); return 1; }
      // read the picture back
      VkBufferCreateInfo b{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO }; b.size = VkDeviceSize(W) * H * 4; b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT; VkBuffer to; vkCreateBuffer(dev, &b, nullptr, &to); VkMemoryRequirements r; vkGetBufferMemoryRequirements(dev, to, &r); VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
      VkMemoryAllocateInfo a{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO }; a.allocationSize = r.size; for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) if (r.memoryTypeBits >> i & 1 && mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) a.memoryTypeIndex = i;
      VkDeviceMemory m; vkAllocateMemory(dev, &a, nullptr, &m); vkBindBufferMemory(dev, to, m, 0); void *px; vkMapMemory(dev, m, 0, VK_WHOLE_SIZE, 0, &px); VkCommandPoolCreateInfo pc{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO }; VkCommandPool pool; vkCreateCommandPool(dev, &pc, nullptr, &pool);
      VkCommandBufferAllocateInfo ca{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO }; ca.commandPool = pool; ca.commandBufferCount = 1; VkCommandBuffer c; vkAllocateCommandBuffers(dev, &ca, &c); VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO }; vkBeginCommandBuffer(c, &bi);
      VkImageMemoryBarrier ib{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER }; ib.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT; ib.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL; ib.image = picture; ib.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
      vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib); VkBufferImageCopy rg{}; rg.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; rg.imageExtent = { W, H, 1 }; vkCmdCopyImageToBuffer(c, picture, ib.newLayout, to, 1, &rg);
      std::swap(ib.oldLayout, ib.newLayout); vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib); vkEndCommandBuffer(c); VkSubmitInfo s{ VK_STRUCTURE_TYPE_SUBMIT_INFO }; s.commandBufferCount = 1; s.pCommandBuffers = &c; vkQueueSubmit(queue, 1, &s, VK_NULL_HANDLE); vkQueueWaitIdle(queue);
      FILE *o = std::fopen(argv[2], "wb"); std::fprintf(o, "P6\n%u %u\n255\n", W, H); for (size_t i = 0; i < size_t(W) * H; ++i) std::fwrite(static_cast<char *>(px) + i * 4, 1, 3, o); std::fclose(o);
      vkDestroyCommandPool(dev, pool, nullptr); vkDestroyBuffer(dev, to, nullptr); vkFreeMemory(dev, m, nullptr); }
    vkDestroyDevice(dev, nullptr); std::printf("%s the scene is drawn; the validation layer %s\n", complaints ? "FAIL" : "ok  ", !checked ? "is not here" : complaints ? "complains" : "has nothing to say"); return complaints != 0;
}
