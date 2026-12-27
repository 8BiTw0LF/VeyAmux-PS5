// Abyssal Garden (github.com/Noniv/abyssal-garden, MIT, (c) 2026 Maksymilian Dendura), main.js - the renderer, camera and swimming: the scene
// VeyAmux for Linux tests frame generation with, here in the title's own Vulkan. The world and the shaders are the same (tools/abyssal.sh).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "webgpu_vk.h"

namespace abyssal {

// what the player is doing right now (filled by the demo source from keyboard, mouse and controller)
struct Controls {
    double forward = 0, right = 0, up = 0;   // -1..1 each (keys W/S, D/A, E/Q; left stick; triggers)
    bool fast = false;                       // Shift, left stick click
    double lookX = 0, lookY = 0;             // mouse movement since the last frame (pixels)
    double stickX = 0, stickY = 0;           // right stick, -1..1 (turn speed)
    int pose = -1;                           // jump to viewpoint 0..5
};

class Scene {
public:
    Scene();
    ~Scene();
    // Builds everything (seconds; on any thread, when lockQueues() was called). progress(text, 0..1) is called between the stages.
    bool init(const GpuSetup& gpu, int width, int height, const std::function<void(const char*, double)>& progress, std::string& error);
    // Moves on by dt seconds and draws one frame, submitted before it returns; the picture lies ready for sampling (RGBA8). flight: where the
    // camera is on its flight, in seconds; below 0 the controls steer it from where it is. VK_NULL_HANDLE: the chip refused (error()).
    VkImage frame(double dt, double flight, const Controls& in);
    void camera(double& x, double& y, double& z) const;     // for the sound
    int width() const;
    int height() const;
    const std::string& error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace abyssal
