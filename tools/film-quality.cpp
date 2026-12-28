// The frame generation films get (app/between, finer, with MihawkGen's network and the guard), measured on a PC as it runs in VeyAmux: of a clip
// only every other picture is given, and the one made between two of them is compared with the real one.
//   tools/film-quality.sh CLIP.rgba WIDTH HEIGHT [PICTURES] [OUT.ppm]      FG_FINE=0: at a quarter; FG_NET=0: without the network; FG_CALM=0: without anti-flicker
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include "../app/between.h"
#include "VulkanInitializers.hpp"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
int main(int argc, char **argv) {
    if (argc < 5) return 2;
    const std::string root = argv[1]; const uint32_t W = uint32_t(std::atoi(argv[3])), H = uint32_t(std::atoi(argv[4])); const int most = argc > 5 ? std::atoi(argv[5]) : 10; const auto off = [](const char *n) { const char *v = std::getenv(n); return v && *v == '0'; };
    if (volkInitialize() != VK_SUCCESS) return 1;
    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO }; app.apiVersion = VK_API_VERSION_1_3; VkInstanceCreateInfo ii{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO }; ii.pApplicationInfo = &app; VkInstance in; if (vkCreateInstance(&ii, nullptr, &in) != VK_SUCCESS) return 1;
    volkLoadInstance(in); uint32_t n = 1; VkPhysicalDevice gpu; vkEnumeratePhysicalDevices(in, &n, &gpu); vks::VulkanDevice dev(gpu); VkPhysicalDeviceFeatures f{}; f.shaderStorageImageWriteWithoutFormat = f.shaderStorageImageReadWithoutFormat = f.shaderStorageImageExtendedFormats = VK_TRUE;
    VkPhysicalDeviceVulkan13Features x{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES }; x.dynamicRendering = x.synchronization2 = VK_TRUE; if (dev.createLogicalDevice(f, {}, &x, false) != VK_SUCCESS) return 1;
    volkLoadDevice(dev.logicalDevice); VkQueue queue; vkGetDeviceQueue(dev.logicalDevice, dev.queueFamilyIndices.graphics, 0, &queue); vey::Gpu g; g.open(&dev, queue);
    vey::Between between; std::string error; if (!between.open(&dev, root + "/shaders/glsl/veyamux/fg-", W, H, 2, error, !off("FG_FINE"), off("FG_NET") ? "" : root + "/title/assets/network.fgw")) { std::puts(error.c_str()); return 1; }
    if (!error.empty()) std::puts(error.c_str());
    vey::Picture out, given[3], calmed[3]; g.make(out, W, H, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); vks::Buffer back; const size_t bytes = size_t(W) * H * 4;
    dev.createBuffer(VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &back, bytes); back.map();
    for (vey::Picture &p : calmed) g.make(p, W, H, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT); const bool calm = !off("FG_CALM") && !off("FG_FINE");
    std::ifstream clip(argv[2], std::ios::binary); std::vector<uint8_t> a(bytes), r(bytes), b(bytes); if (!clip.read(reinterpret_cast<char *>(a.data()), std::streamsize(bytes))) return 1;
    g.upload(given[0], a.data(), W, H, 4); double sum = 0, count = 0, sumMove = 0, moved = 0; int made = 0;
    while (made < most && clip.read(reinterpret_cast<char *>(r.data()), std::streamsize(bytes)) && clip.read(reinterpret_cast<char *>(b.data()), std::streamsize(bytes))) {
        ++made; g.destroy(given[made % 3]); g.upload(given[made % 3], b.data(), W, H, 4); const VkCommandBuffer cmd = dev.createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
        vey::Gpu::to(cmd, out, VK_IMAGE_LAYOUT_GENERAL, true); const vey::Between::Calm c3{ given[(made - 1) % 3].view, given[made > 1 ? (made + 1) % 3 : 0].view, made > 1, &calmed[made % 3] };
        between.record(cmd, uint32_t(made & 1), made, calm && made > 1 ? calmed[(made - 1) % 3].view : given[(made - 1) % 3].view, given[made % 3].view, .5f, out.view, calm ? &c3 : nullptr); vey::Gpu::to(cmd, out, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy c{}; c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; c.imageExtent = { W, H, 1 }; vkCmdCopyImageToBuffer(cmd, out.image, out.layout, back.buffer, 1, &c); dev.flushCommandBuffer(cmd, queue);
        const uint8_t *o = static_cast<const uint8_t *>(back.mapped);
        if (made == most / 2 && argc > 6) { FILE *p = std::fopen(argv[6], "wb"); std::fprintf(p, "P6\n%u %u\n255\n", W, H); for (size_t i = 0; i < bytes; i += 4) std::fwrite(o + i, 1, 3, p); std::fclose(p); }
        for (size_t i = 0; i < bytes; i += 4) { double e = 0; int da = 0, db = 0; for (size_t k = i; k < i + 3; ++k) { const double d = double(o[k]) - r[k]; e += d * d; da = std::max(da, std::abs(a[k] - r[k])); db = std::max(db, std::abs(b[k] - r[k])); } sum += e; count += 3; if (da > 6 && db > 6) { sumMove += e; moved += 3; } }
        a.swap(b);
    }
    const auto db = [](double s, double k) { return s > 0 ? 10 * std::log10(255. * 255. / (s / k)) : 99.; }; std::printf("%d pictures: %.2f dB, moving parts %.2f dB\n", made, db(sum, count), db(sumMove, moved)); std::fflush(stdout); std::_Exit(0);
}
