/*
 * VeyAmux for the PlayStation 5 - the program: its pages, the pad, the moving backgrounds and the frame generation demo.
 *
 * The foundation (base/, ps5/, from Mihawk's PS5 Vulkan Template, MIT) opens the display and the pad; app/ holds what does
 * not need the console: drawing, music, the games list, texts. Everything also runs on a PC without a console
 * (tools/shots.sh), which is how the pages are checked before they reach one.
 *
 * Copyright (C) 2026 8BiTw0LF. SPDX-License-Identifier: GPL-3.0-or-later
 */
// (app/app.h comes from ps5/src/prelude.h: this file is compiled inside a namespace)
#ifndef PS5_APP_ROOT
#define PS5_APP_ROOT "/app0"
#endif

using namespace vey;

class VulkanExample : public VulkanExampleBase {
    static constexpr uint32_t kQuads = 8192, kCovers = 48, kSets = ThemeCount;   // the backgrounds
#if defined(PS5_HOST_REFERENCE)
    static constexpr uint32_t kBackW = 1920, kBackH = 1080, kDemoW = 1280, kDemoH = 720, kSceneW = 640, kSceneH = 360;
#else
    static constexpr uint32_t kBackW = 2560, kBackH = 1440, kDemoW = 3840, kDemoH = 2160, kSceneW = 1920, kSceneH = 1080;
#endif
    struct SceneUniforms { float matrix[16]; float opacity, time, aspect, unused; };

    App app_;
    Gpu gpu_;
    Music music_;
    bool sound_ = false;
    // pictures
    Picture atlas_, logos_, covers_, back_, dark_, art_[ThemeCount][6];
    Picture real_[3], made_;
    VkSampler smooth_ = VK_NULL_HANDLE, tiled_ = VK_NULL_HANDLE;
    // drawing
    VkDescriptorSetLayout sceneLayout_ = VK_NULL_HANDLE, uiLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout scenePipeLayout_ = VK_NULL_HANDLE, uiPipeLayout_ = VK_NULL_HANDLE;
    VkPipeline scenePipe_[kSets] = {}, uiPipe_ = VK_NULL_HANDLE, deepPipe_ = VK_NULL_HANDLE, hdrPipe_ = VK_NULL_HANDLE;
    // an HDR screen: everything is drawn on canvas_ first, where there is room above white, and goes to the screen from there (hdr.frag)
    Picture canvas_; std::array<VkDescriptorSet, maxConcurrentFrames> hdrSet_{}; bool hdrAble_ = false, hdr_ = false, hdrSure_ = false; int hdrFor_ = -1; double hdrFrom_ = 0;
    struct Light { float white = 0, above = 1, deep = 0, spare = 0; } light_;
    std::array<std::array<VkDescriptorSet, kSets>, maxConcurrentFrames> sceneSet_{};
    std::array<VkDescriptorSet, maxConcurrentFrames> uiSet_{};
    std::array<vks::Buffer, maxConcurrentFrames> uniforms_, quads_, coverStaging_;
    std::string coverId_[kCovers]; uint64_t coverUsed_[kCovers] = {};
    uint64_t frame_ = 0;
    // the demo
    Between gen_;
    std::unique_ptr<abyssal::Scene> scene_;             // Abyssal Garden; its world is built on a thread the first time
    std::thread builder_; std::string sceneError_; bool sceneAsked_ = false, swimming_ = false; double flight_ = 0; std::atomic<bool> leaving_{ false };
    abyssal::Synth synth_; std::atomic<float> sceneLoud_{ 0 };     // the sound of the sea, while the scene is shown
    bool demoOpen_ = false;
    int64_t demoStep_ = 0, demoReal_ = -1, demoCount_ = 0;      // demoCount_: every picture there has been
    int demoMade_ = -1;
    double demoRate_ = 60;
    VkQueryPool timer_ = VK_NULL_HANDLE;
    // a retro game: its newest picture as the core made it, and the last three enlarged by a whole number
    RetroPlayer::Frame game_;
    Picture small_, large_[3], between_;
    std::array<vks::Buffer, maxConcurrentFrames> gameStaging_;
    Between gameGen_;
    Film film_;
    bool gameGenTried_ = false;
    int64_t gameCount_ = 0;
    Cut cut_;
    bool gameCut_ = true;                               // the newest picture starts a new scene
    uint32_t enlarged_ = 1;
    Crt crt_; Picture *crtShown_ = nullptr; int crtLook_ = 0;
    std::array<bool, maxConcurrentFrames> timed_{};

public:
    VulkanExample() : VulkanExampleBase() {
        title = "VeyAmux";
        apiVersion = VK_API_VERSION_1_3;
        useDynamicRendering = true; requiresStencil = true;
        deviceCreatepNextChain = &baseDynamicRenderingFeatures;
        settings.overlay = false;
        ps5.ownOverlay = true;
        // the log begins before anything can go wrong; each line is on the disk when the next thing starts
#if defined(PS5_HOST_REFERENCE)
        logTo(Library::pickHome(PS5_APP_ROOT, PS5_APP_ROOT "/data/veyamux") + "/veyamux.log");
#else
        logTo(Library::pickHome("/app0") + "/veyamux.log");
#endif
        logLine("VeyAmux %s, built %s %s", VEYAMUX_VERSION, __DATE__, __TIME__);
    }
    ~VulkanExample() override {
        if (sound_) audio_stop();
        leaving_ = true; if (builder_.joinable()) builder_.join();
        if (!device) return;
        scene_.reset();
        app_.retro.close(); app_.player.close(); app_.moon.leave(); app_.live.close(); film_.close(); crt_.close();
        gameGen_.close();
        for (Picture *p : { &small_, &large_[0], &large_[1], &large_[2], &between_ }) gpu_.destroy(*p);
        for (vks::Buffer &b : gameStaging_) b.destroy();
        gen_.close();
        vkDestroyQueryPool(device, timer_, nullptr);
        for (Picture *p : { &atlas_, &logos_, &covers_, &back_, &dark_, &real_[0], &real_[1], &real_[2], &made_ }) gpu_.destroy(*p);
        for (auto &theme : art_) for (Picture &p : theme) gpu_.destroy(p);
        for (VkPipeline p : scenePipe_) vkDestroyPipeline(device, p, nullptr);
        for (VkPipeline p : { uiPipe_, deepPipe_, hdrPipe_ }) vkDestroyPipeline(device, p, nullptr);
        gpu_.destroy(canvas_);
        vkDestroyPipelineLayout(device, scenePipeLayout_, nullptr); vkDestroyPipelineLayout(device, uiPipeLayout_, nullptr);
        vkDestroyDescriptorSetLayout(device, sceneLayout_, nullptr); vkDestroyDescriptorSetLayout(device, uiLayout_, nullptr);
        vkDestroySampler(device, smooth_, nullptr); vkDestroySampler(device, tiled_, nullptr);
        for (auto *list : { &uniforms_, &quads_, &coverStaging_ }) for (vks::Buffer &b : *list) b.destroy();
    }

    void getEnabledFeatures() override {                // for frame generation, and the test's scene
        for (const auto f : { &VkPhysicalDeviceFeatures::shaderStorageImageWriteWithoutFormat, &VkPhysicalDeviceFeatures::shaderStorageImageReadWithoutFormat, &VkPhysicalDeviceFeatures::shaderStorageImageExtendedFormats, &VkPhysicalDeviceFeatures::samplerAnisotropy }) enabledFeatures.*f = deviceFeatures.*f;
    }

    void getEnabledExtensions() override {
#if !defined(PS5_HOST_REFERENCE)
        if (vulkanDevice->extensionSupported(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME)) { enabledDeviceExtensions.push_back(VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME); swapChain.wantDeep = true; }
#endif
    }

    void prepare() override {
        logLine("start: %s, screen %u x %u", deviceProperties.deviceName, width, height);
        VulkanExampleBase::prepare();
        gpu_.open(vulkanDevice, queue);
        const std::string a = getAssetPath();
        if (!app_.ui.load(a + "ui.bin") || !gpu_.load(atlas_, a + "ui.png", 1, 4) ||
            !gpu_.loadLayers(logos_, { a + "logo-vice.png", a + "logo-code.png", a + "logo-inferno.png", a + "logo-retro.png" }))
            vks::tools::exitFatal("The title's folder is not complete: assets/ is missing files", -1);
        static const char *const files[ThemeCount][6] = {
            { "vice-street.jpg", "vice-signs.jpg", "vice-palms0.jpg", "vice-palms1.jpg", "vice-cover.jpg", "noise.png" },
            { "code-glyphs.png" }, { "inferno-light.jpg", "noise.png" }, { "retro-plate.jpg", "retro-light.jpg" } };
        for (int t = 0; t < ThemeCount; ++t) for (int i = 0; i < 6; ++i)
            if (files[t][i] && !gpu_.load(art_[t][i], a + files[t][i], 4, std::string(files[t][i]) == "noise.png" ? 6 : 1)) logLine("missing picture: %s", files[t][i]);
        const std::vector<uint8_t> black(4 * 4 * 4, 0);
        gpu_.upload(dark_, black.data(), 4, 4, 4);
        gpu_.make(back_, kBackW, kBackH, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        gpu_.make(covers_, Games::kPicture, Games::kPicture, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, kCovers, 1, true);
        VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
        Gpu::to(cmd, covers_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, true); Gpu::to(cmd, back_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, true);
        vulkanDevice->flushCommandBuffer(cmd, queue);
        logLine("start: pictures ready");
        makeSamplers(); makeLayouts(); makePipelines();
        logLine("start: shaders ready");

        app_.settingsPath = PS5_APP_ROOT "/settings.txt";
        app_.games.helper = PS5_APP_ROOT "/veyamuxd.elf";
        if (FILE *f = std::fopen(PS5_APP_ROOT "/version.txt", "r")) {
            long long made = 0; char day[32] = "", kind[16] = "";
            if (std::fscanf(f, "%*s %lld %15s", &made, kind) >= 1 && made > 0) { const time_t when = time_t(made); std::tm at{}; if (localtime_r(&when, &at)) std::strftime(day, sizeof(day), " (%d.%m %H:%M)", &at); }
            if (!app_.testsChosen && std::string(kind) == "test") app_.set.tests = true;
            std::fclose(f); if (day[0]) app_.built = std::string(VEYAMUX_VERSION) + day;
        }
        logLine("made: %s", app_.built.c_str());
        // what the helper saw in the console's games, so that this one file has everything
        if (FILE *f = std::fopen("/data/veyamux/games.log", "r")) {
            std::deque<std::string> last; char line[640];
            while (std::fgets(line, sizeof(line), f)) { last.emplace_back(line); if (last.size() > 600) last.pop_front(); }
            std::fclose(f); for (const std::string &l : last) logLine("[games] %s", l.c_str());
        }
        app_.updater.installer = PS5_APP_ROOT "/VeyAmux-Installer.elf";
        app_.test = ps5.frameBudget > 0;
        app_.load();
        app_.library.titleRoot = PS5_APP_ROOT; net::start(PS5_APP_ROOT "/assets/cacert.pem"); film_.open(vulkanDevice, getShadersPath() + "veyamux/", maxConcurrentFrames, getAssetPath() + "network.fgw");
        crt_.open(vulkanDevice, getShadersPath() + "veyamux/crt-", maxConcurrentFrames); app_.player.room = app_.live.room = &film_; app_.moon.rumble = pad_player_vibrate; app_.moon.triggers = [](int p, const uint8_t *c) { pad_player_triggers(p, c); };
#if defined(PS5_HOST_REFERENCE)
        app_.dataFolder = PS5_APP_ROOT "/data/veyamux";
#endif
        app_.ra.open(app_.dataFolder + "/achievements");
#if defined(PS5_HOST_REFERENCE)
        app_.library.roots = { PS5_APP_ROOT "/data/veyamux", PS5_APP_ROOT "/usb0/veyamux" };
#endif
        app_.begin();
        app_.retro.vulkan = [] { return reinterpret_cast<void *>(vkGetInstanceProcAddr); };
        app_.retro.rumble = [](float strong, float weak) { pad_vibrate(strong, weak); };
#if defined(PS5_HOST_REFERENCE)
        if (std::getenv("VEYAMUX_HZ")) demoRate_ = std::atoi(std::getenv("VEYAMUX_HZ"));
#endif
        const std::string m[Music::kStyles] = { a + "nexus3.ogg", a + "nexus3-code.ogg", a + "nexus3-inferno.ogg", a + "nexus3-retro.ogg" };
        if (!app_.test && music_.load(m)) { applySettings(); sound_ = audio_start([](int16_t *f, int n, int channels, void *u) {
            auto *self = static_cast<VulkanExample *>(u);
            static int16_t game[2 * 1024]; if (n > 1024) return;
            const auto add = [&](int i, int k, int v) { int16_t &x = f[channels * i + k]; x = int16_t(std::clamp(int(x) + v, -32768, 32767)); };      // (stereo goes to the two in front)
            self->music_.fill(game, n); for (int i = 0; i < 2 * n; ++i) add(i / 2, i & 1, game[i]);
            self->app_.retro.audio(game, n); for (int i = 0; i < 2 * n; ++i) add(i / 2, i & 1, game[i]);
            self->app_.player.audio(f, n, channels, self->headphones_); self->app_.live.audio(f, n, channels, self->headphones_);
            static float loud = 0; const float want = self->sceneLoud_;
            if (loud > .001f || want > 0) { self->synth_.render(game, n); for (int i = 0; i < n; ++i) { loud += (want - loud) * .0002f; for (int k = 0; k < 2; ++k) add(i, k, int(float(game[2 * i + k]) * loud)); } } }, this); }
        applySettings();
        logLine("start: sound %s", sound_ ? "ready" : "off");
        abyssal::lockQueues();
        prepared = true;
    }

    void render() override {
        if (!prepared) return;
        screen();
        prepareFrame();
        const float dt = std::min(frameTimer, 0.1f);
        readTimer();
        input();
        app_.refresh = demoRate_;
        app_.update(dt);
        if (app_.changed) { app_.changed = false; applySettings(); }
        if (app_.quit) quit = true;
        headphones_ = app_.set.speakers == 2;
        if (const int speakers = app_.set.speakers == 1 && ((app_.page == Page::Film && app_.player.surround()) || (app_.page == Page::Live && app_.live.surround())) ? 8 : 2; speakers != speakers_) { speakers_ = speakers; audio_channels(speakers); }
        measureRefresh();
        record();
        submitFrame();
        if (++frame_ == 1) logLine("start: first picture shown");
    }

private:
    std::atomic<bool> headphones_{ false }; int speakers_ = 2;
    void applySettings() {
        music_.setStyle(app_.set.theme); music_.setPlaying(app_.set.music && app_.page != Page::Demo && app_.page != Page::Play && app_.page != Page::Film && app_.page != Page::Live); music_.setVolume(0.04f + 0.056f * float(app_.set.volume));
        const Theme &t = kThemes[app_.set.theme];
        pad_light_bar(t.light[0], t.light[1], t.light[2]);
    }

    void input() {
        const struct pad &p = ps5_pad();
        uint32_t held = p.held, pressed = p.pressed;
        if (app_.test) {                                // test-run.txt: "press veyamux <frame> <button>"
            static const std::pair<const char *, uint32_t> names[] = { { "left", PAD_LEFT }, { "right", PAD_RIGHT }, { "up", PAD_UP }, { "down", PAD_DOWN }, { "cross", PAD_CROSS }, { "circle", PAD_CIRCLE },
                { "square", PAD_SQUARE }, { "triangle", PAD_TRIANGLE }, { "options", PAD_OPTIONS }, { "l1", PAD_L1 }, { "r1", PAD_R1 }, { "touch", PAD_TOUCH_PAD }, { "menu", PAD_L3 | PAD_R3 }, { "r3", PAD_R3 } };
            held = pressed = 0;
            for (const Ps5Press &s : ps5Presses) if (s.frame == ps5.framesDrawn) for (const auto &n : names) if (s.action == n.first) pressed |= n.second;
        } else if (app_.page == Page::Demo) {           // the sticks swim
            const auto far = [](float v) { return std::fabs(v) < .15f ? 0.f : v; };
            const float swim[5] = { -far(p.left_y), far(p.left_x), (p.r2 > .1f ? p.r2 : 0.f) - (p.l2 > .1f ? p.l2 : 0.f), far(p.right_x), far(p.right_y) };
            std::copy(swim, swim + 5, app_.demo.swim); app_.demo.fast = (p.held & PAD_L3) != 0;
        } else {                                        // the stick steers too
            if (p.left_x < -0.6f) held |= PAD_LEFT;
            if (p.left_x > 0.6f) held |= PAD_RIGHT;
            if (p.left_y < -0.6f) held |= PAD_UP;
            if (p.left_y > 0.6f) held |= PAD_DOWN;
        }
        if (app_.page == Page::Play) { play(app_.test ? pressed : held); return; }
        if (app_.page == Page::Live) {
            LivePad pads[4]; for (int i = 0; i < 4; ++i) { struct pad q{}; if (i) { if (!pad_player(i, &q)) continue; } else { q = p; q.held = app_.test ? pressed : app_.menuOpen() ? held : p.held; } pads[i] = { q.held & ~uint32_t(PAD_INTERCEPTED), q.left_x, q.left_y, q.right_x, q.right_y, q.l2, q.r2, true };
                struct pad_feel f; if (pad_player_feel(i, &f)) { std::copy(f.pull, f.pull + 3, pads[i].pull); std::copy(f.turn, f.turn + 3, pads[i].turn); pads[i].touches = f.touches; for (int k = 0; k < f.touches; ++k) pads[i].touch[k] = { f.touch[k].x, f.touch[k].y, f.touch[k].id }; } }
            app_.liveControl(pads, 4, std::min(frameTimer, 0.1f)); return;
        }
        app_.input(held, pressed);
    }

    // the controllers for a retro game, in libretro's order (B Y Select Start up down left right A X L R L2 R2 L3 R3)
    static RetroPad retroPad(const struct pad &p) {
        static const uint32_t order[16] = { PAD_CROSS, PAD_SQUARE, 0, PAD_OPTIONS, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_CIRCLE, PAD_TRIANGLE, PAD_L1, PAD_R1, 0, 0, PAD_L3, PAD_R3 };
        RetroPad r; r.lx = p.left_x; r.ly = p.left_y; r.rx = p.right_x; r.ry = p.right_y;
        for (int i = 0; i < 16; ++i) if (order[i] && (p.held & order[i])) r.buttons |= 1u << i;
        if (p.l2 > 0.3f) r.buttons |= 1u << 12;
        if (p.r2 > 0.3f) r.buttons |= 1u << 13;
        return r;
    }
    void play(uint32_t held) {
        RetroPad pads[4];
        struct pad first = ps5_pad();
        if (app_.test) first.held = held;
        pads[0] = retroPad(first);
        for (int i = 1; i < 4; ++i) { struct pad p{}; if (pad_player(i, &p)) pads[i] = retroPad(p); }
        app_.play(pads, 4, app_.menuOpen() ? held : first.held, std::min(frameTimer, 0.1f));
        app_.retro.refresh(demoRate_);
    }

    // the display's rate from the frames that came through: 60 or 120, taken over when it has held for a second
    double interval_ = 0; int steady_ = 0; double candidate_ = 0;
    void measureRefresh() {
        if (app_.test) return;
        interval_ = interval_ == 0 ? frameTimer : interval_ * 0.95 + double(frameTimer) * 0.05;
        const double r = interval_ < 1.0 / 90 ? 120 : 60;
        steady_ = r == candidate_ ? steady_ + 1 : 0; candidate_ = r;
        if (steady_ > 60 && r != demoRate_) { demoRate_ = r; demoReal_ = -1; }
    }

    void makeSamplers() {
        VkSamplerCreateInfo s{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        s.magFilter = s.minFilter = VK_FILTER_LINEAR; s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.maxLod = 16;
        s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK_CHECK_RESULT(vkCreateSampler(device, &s, nullptr, &smooth_));
        s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        VK_CHECK_RESULT(vkCreateSampler(device, &s, nullptr, &tiled_));
    }

    void write(VkDescriptorSet set, uint32_t binding, const Picture &p, VkSampler sampler) {
        const VkDescriptorImageInfo i{ sampler, p.view ? p.view : dark_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = set; w.dstBinding = binding; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &i;
        vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
    }

    void makeLayouts() {
        const auto layout = [&](VkDescriptorType first, VkShaderStageFlags stages, VkDescriptorSetLayout *out, VkPipelineLayout *pipe) {
            std::vector<VkDescriptorSetLayoutBinding> b{ { 0, first, 1, stages, nullptr } };
            for (uint32_t i = 1; i <= 6; ++i) b.push_back({ i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr });
            const VkDescriptorSetLayoutCreateInfo ci = vks::initializers::descriptorSetLayoutCreateInfo(b);
            VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &ci, nullptr, out));
            VkPipelineLayoutCreateInfo pi = vks::initializers::pipelineLayoutCreateInfo(out, 1); const VkPushConstantRange light{ VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Light) };
            if (first == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) { pi.pushConstantRangeCount = 1; pi.pPushConstantRanges = &light; }
            VK_CHECK_RESULT(vkCreatePipelineLayout(device, &pi, nullptr, pipe));
        };
        layout(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, &sceneLayout_, &scenePipeLayout_);
        layout(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, &uiLayout_, &uiPipeLayout_);
        const uint32_t sets = maxConcurrentFrames * (kSets + 2);
        const std::vector<VkDescriptorPoolSize> sizes{ { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, sets }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sets }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sets * 6 } };
        const VkDescriptorPoolCreateInfo pool = vks::initializers::descriptorPoolCreateInfo(sizes, sets);
        VK_CHECK_RESULT(vkCreateDescriptorPool(device, &pool, nullptr, &descriptorPool));
        const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t f = 0; f < maxConcurrentFrames; ++f) {
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host, &uniforms_[f], 256 * kSets)); VK_CHECK_RESULT(uniforms_[f].map());
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, &quads_[f], sizeof(Quad) * kQuads)); VK_CHECK_RESULT(quads_[f].map());
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, host, &coverStaging_[f], VkDeviceSize(Games::kPicture) * Games::kPicture * 4)); VK_CHECK_RESULT(coverStaging_[f].map());
            for (uint32_t s = 0; s < kSets; ++s) {
                const VkDescriptorSetAllocateInfo ai = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &sceneLayout_, 1);
                VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &sceneSet_[f][s]));
                VkDescriptorBufferInfo b{ uniforms_[f].buffer, 256 * s, sizeof(SceneUniforms) };
                const VkWriteDescriptorSet w = vks::initializers::writeDescriptorSet(sceneSet_[f][s], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &b);
                vkUpdateDescriptorSets(device, 1, &w, 0, nullptr);
                for (uint32_t i = 0; i < 6; ++i) write(sceneSet_[f][s], i + 1, s < ThemeCount ? art_[s][i] : dark_, s < ThemeCount && art_[s][i].levels > 1 ? tiled_ : smooth_);
            }
            const VkDescriptorSetAllocateInfo ai = vks::initializers::descriptorSetAllocateInfo(descriptorPool, &uiLayout_, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &uiSet_[f])); VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &hdrSet_[f]));
            VkDescriptorBufferInfo b{ quads_[f].buffer, 0, VK_WHOLE_SIZE };
            for (VkDescriptorSet s : { uiSet_[f], hdrSet_[f] }) { const VkWriteDescriptorSet w = vks::initializers::writeDescriptorSet(s, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 0, &b); vkUpdateDescriptorSets(device, 1, &w, 0, nullptr); }
            for (uint32_t i = 1; i <= 6; ++i) write(hdrSet_[f], i, dark_, smooth_);
            write(uiSet_[f], 1, atlas_, smooth_); write(uiSet_[f], 2, back_, smooth_); write(uiSet_[f], 3, covers_, smooth_);
            write(uiSet_[f], 4, logos_, smooth_); write(uiSet_[f], 5, dark_, smooth_); write(uiSet_[f], 6, dark_, smooth_);
        }
    }

    VkPipeline pipeline(const char *vert, const char *frag, VkPipelineLayout layout, VkFormat color, bool blend, bool depth) {
        const std::string dir = getShadersPath() + "veyamux/";
        const std::array<VkPipelineShaderStageCreateInfo, 2> stages{ loadShader(dir + vert + ".spv", VK_SHADER_STAGE_VERTEX_BIT), loadShader(dir + frag + ".spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO }; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO }; vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO }; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1;
        VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO }; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        VkPipelineColorBlendAttachmentState ba{}; ba.colorWriteMask = 0xf; ba.blendEnable = blend;
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO }; cb.attachmentCount = 1; cb.pAttachments = &ba;
        const VkDynamicState dyn[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO }; dy.dynamicStateCount = 2; dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo ri{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO }; ri.colorAttachmentCount = 1; ri.pColorAttachmentFormats = &color;
        if (depth) ri.depthAttachmentFormat = ri.stencilAttachmentFormat = depthFormat;
        VkGraphicsPipelineCreateInfo ci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri };
        ci.stageCount = 2; ci.pStages = stages.data(); ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vp; ci.pRasterizationState = &rs;
        ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &cb; ci.pDynamicState = &dy; ci.layout = layout;
        VkPipeline p = VK_NULL_HANDLE;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &ci, nullptr, &p));
        return p;
    }
    void makePipelines() {
        static const char *const scenes[kSets] = { "bg_vice.frag", "bg_code.frag", "bg_inferno.frag", "bg_retro.frag" };
        for (uint32_t i = 0; i < kSets; ++i) scenePipe_[i] = pipeline("full.vert", scenes[i], scenePipeLayout_, VK_FORMAT_R8G8B8A8_UNORM, false, false);
        uiPipe_ = pipeline("ui.vert", "ui.frag", uiPipeLayout_, swapChain.colorFormat, true, true);
#if defined(PS5_HOST_REFERENCE)
        hdrAble_ = std::getenv("VEYAMUX_HDR") != nullptr;            // (its pictures are 8 bits here: only to look at what is sent)
#else
        hdrAble_ = !swapChain.deepViews.empty();
#endif
        if (!hdrAble_) return;
        deepPipe_ = pipeline("ui.vert", "ui.frag", uiPipeLayout_, VK_FORMAT_R16G16B16A16_SFLOAT, true, false);
        hdrPipe_ = pipeline("full.vert", "hdr.frag", uiPipeLayout_, swapChain.deepViews.empty() ? swapChain.colorFormat : VulkanSwapChain::deepFormat, false, true);
    }

    void scene(VkCommandBuffer cmd, uint32_t which, Picture &target, float time) {
        SceneUniforms u{}; u.opacity = 1; u.time = time; u.aspect = float(target.width) / float(target.height);
        std::memcpy(static_cast<char *>(uniforms_[currentBuffer].mapped) + 256 * which, &u, sizeof(u));
        Gpu::begin(cmd, target);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipe_[which]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, scenePipeLayout_, 0, 1, &sceneSet_[currentBuffer][which], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        Gpu::to(cmd, target, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    // ---- the games' pictures: the ones on screen have a layer each, the one unseen longest gives way
    void updateCovers(VkCommandBuffer cmd) {
        app_.coverLayer.clear();
        for (const std::string &id : app_.coversWanted) {
            app_.games.want(id);
            for (uint32_t i = 0; i < kCovers; ++i) if (coverId_[i] == id) { coverUsed_[i] = frame_ + 1; app_.coverLayer[id] = int(i); }
        }
        Games::Picture p;
        if (!app_.games.take(p)) return;                // (one a frame)
        uint32_t oldest = 0;
        for (uint32_t i = 1; i < kCovers; ++i) if (coverUsed_[i] < coverUsed_[oldest]) oldest = i;
        if (!coverId_[oldest].empty()) app_.games.forget(coverId_[oldest]);
        coverId_[oldest] = p.id; coverUsed_[oldest] = frame_ + 1;
        std::memcpy(coverStaging_[currentBuffer].mapped, p.rgba.data(), p.rgba.size());
        Gpu::to(cmd, covers_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy r{}; r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, oldest, 1 }; r.imageExtent = { covers_.width, covers_.height, 1 };
        vkCmdCopyBufferToImage(cmd, coverStaging_[currentBuffer].buffer, covers_.image, covers_.layout, 1, &r);
        Gpu::to(cmd, covers_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }

    // ---- the demo: a game at 30 or 60 fps, and the frames VeyAmux puts between its frames
    bool openDemo() {
        if (demoOpen_) return gen_.ready();
        demoOpen_ = true;
        const VkImageUsageFlags use = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
        for (Picture *p : { &real_[0], &real_[1], &real_[2], &made_ }) if (!gpu_.make(*p, kDemoW, kDemoH, VK_FORMAT_R8G8B8A8_UNORM, use)) return false;
        std::string error;
        if (!gen_.open(vulkanDevice, getShadersPath() + "veyamux/fg-", kDemoW, kDemoH, maxConcurrentFrames, error)) { say("frame generation: %s", error.c_str()); return false; }
        const VkQueryPoolCreateInfo q{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2 * maxConcurrentFrames, 0 };
        if (vkCreateQueryPool(device, &q, nullptr, &timer_) != VK_SUCCESS) timer_ = VK_NULL_HANDLE;
        say("frame generation: %u x %u", kDemoW, kDemoH);
        return true;
    }
    void readTimer() {
        if (!timer_ || !timed_[currentBuffer]) return;
        uint64_t t[2] = {};
        timed_[currentBuffer] = false;
        if (vkGetQueryPoolResults(device, timer_, currentBuffer * 2, 2, sizeof(t), t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS || t[1] <= t[0]) return;
        const float ms = float(double(t[1] - t[0]) * double(deviceProperties.limits.timestampPeriod) / 1e6);
        app_.demo.ms = app_.demo.ms <= 0 ? ms : app_.demo.ms * 0.95f + ms * 0.05f;
    }
    bool openScene() {
        Demo &d = app_.demo;
        if (sceneAsked_) { if (d.built >= 0) return true; if (builder_.joinable()) { builder_.join(); logLine("the demo's scene: %s", sceneError_.c_str()); } return false; }
        sceneAsked_ = true; scene_ = std::make_unique<abyssal::Scene>();
        abyssal::GpuSetup g; g.physical = physicalDevice; g.device = device; g.queue = queue; g.family = vulkanDevice->queueFamilyIndices.graphics; g.anisotropy = vulkanDevice->enabledFeatures.samplerAnisotropy == VK_TRUE; g.shaders = getShadersPath() + "veyamux/abyssal-";
        builder_ = std::thread([this, g, &d] {
            const auto from = std::chrono::steady_clock::now();
            bool ok = false; try { ok = scene_->init(g, int(kSceneW), int(kSceneH), [&](const char *what, double k) { struct Stop {}; if (leaving_) throw Stop{}; logLine("the demo's scene: %s", what); d.built = std::min(99, int(k * 100)); }, sceneError_); } catch (...) { sceneError_ = "stopped"; }     // (VeyAmux is closing, or there is no memory for it)
            logLine("the demo's scene: %s after %.1f s", ok ? "ready" : "failed", std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count());
            d.built = ok ? 100 : -1;
        });
        if (app_.test && !std::getenv("VEYAMUX_NOWAIT")) builder_.join();     // (pictures of the page itself)
        return true;
    }
    void demo(VkCommandBuffer cmd) {
        Demo &d = app_.demo;
        d.ok = openDemo() && openScene();
        if (!d.ok || d.built < 100) return;
        if (d.restart) { d.restart = false; demoReal_ = -1; }
        const int rate = d.rate, refresh = int(demoRate_);
        const double speed = d.slow ? 0.25 : 1.0;
        const auto draw = [&](int64_t n) {
            abyssal::Controls in; const float *const s = d.swim; for (int i = 0; i < 5; ++i) swimming_ |= s[i] != 0;
            in.forward = double(s[0]); in.right = double(s[1]); in.up = double(s[2]); in.stickX = double(s[3]); in.stickY = double(s[4]); in.fast = d.fast;
            const double step = speed / rate; flight_ += step;
            const VkImage drawn = scene_->frame(step, swimming_ ? -1 : flight_, in);
            double x, y, z; scene_->camera(x, y, z); synth_.setCamera(x, y, z);
            if (!drawn) { logLine("the demo's scene: %s", scene_->error().c_str()); return; }
            Picture &to = real_[n % 3]; Picture from; from.image = drawn; from.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            Gpu::to(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); Gpu::to(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true);
            VkImageBlit b{}; b.srcSubresource = b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; b.srcOffsets[1] = { int32_t(kSceneW), int32_t(kSceneH), 1 }; b.dstOffsets[1] = { int32_t(kDemoW), int32_t(kDemoH), 1 };
            vkCmdBlitImage(cmd, from.image, from.layout, to.image, to.layout, 1, &b, VK_FILTER_LINEAR);
            Gpu::to(cmd, from, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); Gpu::to(cmd, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        };
        if (demoReal_ < 0) { demoCount_ += 2; demoStep_ = 0; demoReal_ = 1; demoMade_ = -1;   // two frames to begin with (each needs uniforms of its own: one now, one next time)
            draw(1); real_[0].layout == VK_IMAGE_LAYOUT_UNDEFINED ? Gpu::to(cmd, real_[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, true) : (void)0;
            for (Picture *p : { &real_[2], &made_ }) if (p->layout == VK_IMAGE_LAYOUT_UNDEFINED) Gpu::to(cmd, *p, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, true);
        }
        // this refresh shows real frame n (the newest), or lies `part` of the way to it from n - 1. The generated ones come first,
        // from the refresh n is drawn at (pacing.h): 2x is half a frame behind the game
        ++demoStep_;
        const int out = d.look ? rate /* (an old screen: no pictures in between) */ : outputRate(d.wanted, rate, refresh); const Moment m = moment(demoStep_, rate, refresh, out); const int64_t n = m.newest; const int k = m.part;
        if (n != demoReal_) { ++demoCount_; draw(n); demoReal_ = n; demoMade_ = -1; }
        Picture *plain = &real_[n % 3], *shown = plain;
        if (k > 0 && n > 1) {
            if (demoMade_ != k) {
                demoMade_ = k;
                Gpu::to(cmd, made_, VK_IMAGE_LAYOUT_GENERAL, true);
                if (timer_) { vkCmdResetQueryPool(cmd, timer_, currentBuffer * 2, 2); vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, timer_, currentBuffer * 2); }
                gen_.record(cmd, currentBuffer, demoCount_, real_[(n - 1) % 3].view, real_[n % 3].view, m.t, made_.view);
                if (timer_) { vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, timer_, currentBuffer * 2 + 1); timed_[currentBuffer] = true; }
                Gpu::to(cmd, made_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
            shown = &made_;
        }
        if (d.look) if (Picture *p = crt_.draw(cmd, currentBuffer, d.look, *plain, width, height)) shown = p;
        d.shown = out; crtShown_ = nullptr;
        write(uiSet_[currentBuffer], 5, *plain, smooth_); write(uiSet_[currentBuffer], 6, *shown, smooth_);
    }

    // ---- a retro game's picture. A 60 fps game on a 120 Hz screen gets a generated picture before every real one
    void closeGamePictures() {
        if (!small_.image) return;
        vkDeviceWaitIdle(device);
        gameGen_.close(); gameGenTried_ = false;
        for (Picture *p : { &small_, &large_[0], &large_[1], &large_[2], &between_ }) gpu_.destroy(*p);
    }
    bool openGamePictures(uint32_t w, uint32_t h) {
        if (small_.image && small_.width == w && small_.height == h) return true;
        closeGamePictures();
        enlarged_ = std::clamp(1100u / std::max(h, 1u), 1u, 8u); while (enlarged_ > 1 && w * enlarged_ > 3840) --enlarged_;
        const VkImageUsageFlags use = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        bool ok = gpu_.make(small_, w, h, VK_FORMAT_R8G8B8A8_UNORM, use | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        for (Picture &p : large_) ok = ok && gpu_.make(p, w * enlarged_, h * enlarged_, VK_FORMAT_R8G8B8A8_UNORM, use | VK_IMAGE_USAGE_STORAGE_BIT);
        ok = ok && gpu_.make(between_, w * enlarged_, h * enlarged_, VK_FORMAT_R8G8B8A8_UNORM, use | VK_IMAGE_USAGE_STORAGE_BIT);
        gameCount_ = 0;
        if (!ok) closeGamePictures();
        return ok;
    }
    bool gameGenerator() {
        if (gameGenTried_) return gameGen_.ready();
        gameGenTried_ = true;
        std::string error;
        if (!gameGen_.open(vulkanDevice, getShadersPath() + "veyamux/fg-", large_[0].width, large_[0].height, maxConcurrentFrames, error)) logLine("frame generation for the game: %s", error.c_str());
        return gameGen_.ready();
    }
    void gamePicture(VkCommandBuffer cmd) {
        const RetroPlayer::State state = app_.retro.state();
        if (state != RetroPlayer::State::Running) { app_.playPicture = false; if (state != RetroPlayer::State::Failed) game_.number = 0; return; }
        const bool fresh = app_.retro.take(game_, !app_.menuOpen());
        if (fresh && game_.w > 0 && openGamePictures(uint32_t(game_.w), uint32_t(game_.h))) {
            vks::Buffer &staging = gameStaging_[currentBuffer];
            if (staging.size < game_.rgba.size()) {
                staging.destroy(); staging = {};
                VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &staging, game_.rgba.size()));
                VK_CHECK_RESULT(staging.map());
            }
            std::memcpy(staging.mapped, game_.rgba.data(), game_.rgba.size());
            Gpu::to(cmd, small_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true);
            VkBufferImageCopy r{}; r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 }; r.imageExtent = { small_.width, small_.height, 1 };
            vkCmdCopyBufferToImage(cmd, staging.buffer, small_.image, small_.layout, 1, &r);
            Gpu::to(cmd, small_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            Picture &to = large_[++gameCount_ % 3]; bool soft = false;
            if (app_.set.sgsr && !app_.set.crt) { Gpu::to(cmd, small_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); soft = crt_.enlarge(cmd, currentBuffer, small_, to); if (!soft) Gpu::to(cmd, small_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); }
            if (!soft) {
            Gpu::to(cmd, to, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, true);
            VkImageBlit b{}; b.srcSubresource = b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            b.srcOffsets[1] = { int32_t(small_.width), int32_t(small_.height), 1 }; b.dstOffsets[1] = { int32_t(to.width), int32_t(to.height), 1 };
            vkCmdBlitImage(cmd, small_.image, small_.layout, to.image, to.layout, 1, &b, VK_FILTER_NEAREST);
            Gpu::to(cmd, to, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
            gameCut_ = cut_.see(game_.rgba.data(), game_.w, game_.h) || gameCount_ < 2;
            app_.playAspect = game_.aspect; app_.playLines = game_.h; app_.playPicture = true;
        }
        if (!app_.playPicture || gameCount_ < 1) return;
        Picture *shown = &large_[gameCount_ % 3];
        // the refresh a new picture arrives at shows the one half way to it, the next refresh the picture itself. Between two
        // scenes there is nothing half way (it would be a mix of both): the new one is shown at once
        if (fresh && app_.set.smoothGames && !app_.set.crt && !gameCut_ && !app_.menuOpen() && demoRate_ > 1.9 * app_.retro.fps() && gameGenerator()) {
            Gpu::to(cmd, between_, VK_IMAGE_LAYOUT_GENERAL, true);
            gameGen_.record(cmd, currentBuffer, gameCount_, large_[(gameCount_ - 1) % 3].view, shown->view, 0.5f, between_.view);
            Gpu::to(cmd, between_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            shown = &between_;
        } else if (app_.set.crt) {                      // (drawn anew only when there is something new)
            float x, y, w, h; app_.playRect(x, y, w, h); const uint32_t sw = uint32_t(w * float(width) / 1920 + .5f), sh = uint32_t(h * float(height) / 1080 + .5f);
            if (fresh || crtLook_ != app_.set.crt || !crtShown_) { if (small_.layout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) Gpu::to(cmd, small_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); crtShown_ = crt_.draw(cmd, currentBuffer, app_.set.crt, small_, sw, sh); crtLook_ = app_.set.crt; }
            if (crtShown_) shown = crtShown_;
        }
        write(uiSet_[currentBuffer], 6, *shown, smooth_);
    }

    // ---- a film: the clock goes in whole refreshes, so that the pictures come evenly
    void film(VkCommandBuffer cmd) {
        if (app_.filmStarted) { app_.filmStarted = false; app_.filmPicture = false; film_.begin(); }
        const double refresh = demoRate_, dt = app_.test ? 1 / refresh : std::max(1., std::round(std::min(double(frameTimer), .25) * refresh)) / refresh; Player::Moment m;
        if (!app_.player.moment(dt, m, refresh)) return;
        if (app_.player.paused()) m.to = nullptr;
        Picture *p = film_.draw(cmd, currentBuffer, m, app_.set.smooth, refresh, true); app_.filmPicture = p != nullptr; app_.filmGenerating = film_.generating(); if (!p) return;
        app_.filmAspect = float(std::clamp(app_.player.info().aspect, .3, 5.)); write(uiSet_[currentBuffer], 6, *p, smooth_);
    }

    // ---- a game on a PC: every picture as soon as it is there
    int generated_ = 0;                                // (refreshes since the last picture in between: said on the screen for a while longer)
    void live(VkCommandBuffer cmd) {
        if (app_.filmStarted) { app_.filmStarted = false; app_.filmPicture = false; generated_ = 1000; film_.begin(); }
        Player::Moment m; if (!app_.live.moment(demoRate_, app_.set.smooth, m)) return;
        Picture *p = film_.draw(cmd, currentBuffer, m, app_.set.smooth, demoRate_); generated_ = film_.generating() ? 0 : std::min(generated_ + 1, 1000); app_.filmPicture = p != nullptr; app_.filmGenerating = generated_ < 60; if (!p) return;
        app_.filmAspect = film_.aspect(); write(uiSet_[currentBuffer], 6, *p, smooth_);
    }

    // The screen in HDR or not, as the settings say. "Automatic": it stays only when the television really gets HDR.
    void screen() {
        if (!hdrAble_ || (!app_.test && frame_ < 30)) return;             // (the console changes over at a picture: there must have been some)
        if (app_.set.hdr != hdrFor_) {                 // (at the start, and when it is chosen anew)
            // (the last time it was tried VeyAmux did not live to see it: without it then, until it is chosen again)
            if (hdrFor_ < 0 && !std::remove((app_.dataFolder + "/hdr-tried").c_str()) && app_.set.hdr) { logLine("screen: HDR went wrong the last time, so it is off"); app_.set.hdr = 0; app_.save(); }
            hdrFor_ = app_.set.hdr; bool want = hdrFor_ > 0;
            if (want && !canvas_.image) {
                if (gpu_.make(canvas_, width, height, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT)) for (VkDescriptorSet s : hdrSet_) write(s, 1, canvas_, smooth_);
                else { logLine("screen: no room for HDR"); want = false; }
            }
            turn(want);
        }
        if (!hdr_ || hdrSure_) return;
        const double now = app_.time - hdrFrom_; if (now < .5) return;
        const int range = Screen::range(); if (range != 2 && now < 10) return;
        hdrSure_ = true; tried(false); logLine("screen: the television gets %s", range == 2 ? "HDR" : range ? "ordinary colour" : "something the console does not tell");
        if (range == 1 && hdrFor_ == 1) turn(false);
    }
    void tried(bool now) {
        const std::string file = app_.dataFolder + "/hdr-tried"; if (app_.test) return;
        if (now) { if (FILE *f = std::fopen(file.c_str(), "w")) std::fclose(f); } else std::remove(file.c_str());
    }
    void turn(bool on) {
        if (on == hdr_) return;
        tried(on); vkDeviceWaitIdle(device); if (!Screen::hdr(on)) { tried(false); app_.hdrClosed = Screen::closed(); return; }
        hdr_ = on; hdrSure_ = false; hdrFrom_ = app_.time; film_.hdr = app_.hdrShown = on; app_.changed = true;
    }

    void record() {
        VkCommandBuffer cmd = drawCmdBuffers[currentBuffer];
        const VkCommandBufferBeginInfo begin = vks::initializers::commandBufferBeginInfo();
        VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &begin));
        updateCovers(cmd);
        if (app_.page != Page::Demo) swimming_ = false;
        sceneLoud_ = app_.page == Page::Demo && app_.demo.built == 100 && app_.set.music ? 1.f : 0.f;
        if (app_.page == Page::Demo) demo(cmd);
        else if (app_.page == Page::Film) film(cmd);
        else if (app_.page == Page::Live) live(cmd);
        else if (app_.page == Page::Play && app_.retro.state() != RetroPlayer::State::Failed) gamePicture(cmd);
        else if (app_.set.moving || app_.backdropStale) { scene(cmd, uint32_t(app_.set.theme), back_, app_.time); app_.backdropStale = false; }
        app_.draw();
        const std::vector<Quad> &list = app_.ui.quads();
        const uint32_t count = uint32_t(std::min<size_t>(list.size(), kQuads));
        std::memcpy(quads_[currentBuffer].mapped, list.data(), count * sizeof(Quad));
        const bool film = app_.page == Page::Film || app_.page == Page::Live;
        light_ = {}; if (hdr_) light_ = { float(app_.set.white), app_.set.shine ? std::clamp(650.f / float(app_.set.white), 1.5f, 4.f) : 1.f, film && film_.deep() ? 1.f : 0.f, 0 };
        if (hdr_) Gpu::begin(cmd, canvas_, true); else beginDynamicRendering(cmd);
        const VkViewport viewport{ 0, 0, float(width), float(height), 0, 1 }; const VkRect2D scissor{ { 0, 0 }, { width, height } };
        vkCmdSetViewport(cmd, 0, 1, &viewport); vkCmdSetScissor(cmd, 0, 1, &scissor);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, hdr_ ? deepPipe_ : uiPipe_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, uiPipeLayout_, 0, 1, &uiSet_[currentBuffer], 0, nullptr);
        vkCmdPushConstants(cmd, uiPipeLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(light_), &light_);
        if (count) vkCmdDraw(cmd, 6, count, 0, 0);
        if (hdr_) {
            vkCmdEndRendering(cmd); Gpu::to(cmd, canvas_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            beginDynamicRendering(cmd, !swapChain.deepViews.empty()); vkCmdSetViewport(cmd, 0, 1, &viewport); vkCmdSetScissor(cmd, 0, 1, &scissor);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, hdrPipe_); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, uiPipeLayout_, 0, 1, &hdrSet_[currentBuffer], 0, nullptr);
            vkCmdPushConstants(cmd, uiPipeLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(light_), &light_); vkCmdDraw(cmd, 3, 1, 0, 0);
        }
        endDynamicRendering(cmd);
        VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
    }
};

VULKAN_EXAMPLE_MAIN()
