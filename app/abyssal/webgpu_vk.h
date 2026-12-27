// The part of WebGPU's C interface (external/webgpu/webgpu.h) that Abyssal Garden uses, on the Vulkan device the title already has: the
// scene's own code stays as it is in VeyAmux for Linux, where wgpu-native does this. The shaders come as SPIR-V (tools/abyssal.sh).
// Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <mutex>
#include <string>

#include <vulkan/vulkan.h>

#include "../../external/webgpu/webgpu.h"

namespace abyssal {
struct GpuSetup { VkPhysicalDevice physical = VK_NULL_HANDLE; VkDevice device = VK_NULL_HANDLE; VkQueue queue = VK_NULL_HANDLE; uint32_t family = 0; bool anisotropy = false; std::string shaders; };   // shaders: what the .spv files begin with, folder and all
WGPUDevice gpuOpen(const GpuSetup &setup, std::string *error);      // error: what went wrong last
void gpuClose(WGPUDevice device);                                   // everything made with it goes too
void gpuWait(WGPUDevice device);                                    // until all that was submitted is finished
VkImage gpuImage(WGPUTexture texture);                              // between submissions its layout is SHADER_READ_ONLY_OPTIMAL
// The world is built on a thread of its own while the program draws: a queue may only be used by one at a time. After this every submission,
// presentation and wait of the title takes this lock.
std::recursive_mutex &queueLock();
void lockQueues();
}
