#include "retro.h"

#include <algorithm>
#include <chrono>
#include <csetjmp>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <iterator>
#include <map>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../external/libretro/libretro.h"
#include "core3d.h"
#include "rewind.h"
#include "../ps5/src/platform.h"
#include "stb_image.h"

#if defined(__PROSPERO__) || defined(VEY_ELF_LOADER)   // (the second: tests/core_run.cpp)
extern "C" { void *ps5_core_dlopen(const char *, int); void *ps5_core_dlsym(void *, const char *); int ps5_core_dlclose(void *); char *ps5_core_dlerror(); void ps5_core_forget(void *); void ps5_core_threads_start(); }
#else
#include <dlfcn.h>
#define ps5_core_dlopen(p, f) dlopen(p, RTLD_NOW | RTLD_LOCAL)
#define ps5_core_dlsym dlsym
#define ps5_core_dlclose dlclose
#define ps5_core_dlerror dlerror
#define ps5_core_forget(h) (void)(h)
#define ps5_core_threads_start() (void)0
#endif

namespace vey {

// ---- the log
namespace { std::mutex logM; std::string logPath; }
void logTo(const std::string &path) {
    std::lock_guard l(logM);
    logPath = path;
    std::rename(path.c_str(), (path + ".old").c_str());   // (the run before: it may be the one that went wrong)
    if (FILE *f = std::fopen(path.c_str(), "w")) { std::fclose(f); chmod(path.c_str(), 0666); }
}
void logLine(const char *format, ...) {
    char text[1200];
    va_list a; va_start(a, format); std::vsnprintf(text, sizeof(text), format, a); va_end(a);
    size_t n = std::strlen(text); while (n && (text[n - 1] == '\n' || text[n - 1] == '\r')) text[--n] = 0;
    ::say("%s", text);
    std::lock_guard l(logM);
    if (logPath.empty()) return;
    if (FILE *f = std::fopen(logPath.c_str(), "a")) { std::fprintf(f, "%s\n", text); std::fclose(f); }   // (closed each time: a crash loses nothing)
}

// ---- the core. libretro has no user pointer: one core runs at a time, and its callbacks find it here
struct RetroCore {
    void *so = nullptr;
    void (*init)() = nullptr, (*deinit)() = nullptr, (*reset)() = nullptr, (*run)() = nullptr, (*unloadGame)() = nullptr;
    unsigned (*apiVersion)() = nullptr;
    void (*systemInfo)(retro_system_info *) = nullptr;
    void (*avInfo)(retro_system_av_info *) = nullptr;
    void (*setEnvironment)(retro_environment_t) = nullptr;
    void (*setVideo)(retro_video_refresh_t) = nullptr;
    void (*setSample)(retro_audio_sample_t) = nullptr;
    void (*setBatch)(retro_audio_sample_batch_t) = nullptr;
    void (*setPoll)(retro_input_poll_t) = nullptr;
    void (*setInput)(retro_input_state_t) = nullptr;
    void (*setDevice)(unsigned, unsigned) = nullptr;
    size_t (*stateSize)() = nullptr;
    bool (*serialize)(void *, size_t) = nullptr;
    bool (*unserialize)(const void *, size_t) = nullptr;
    bool (*loadGame)(const retro_game_info *) = nullptr;
    void *(*memory)(unsigned) = nullptr;
    size_t (*memorySize)(unsigned) = nullptr;

    // what the core told
    RetroPlayer *owner = nullptr;
    retro_pixel_format format = RETRO_PIXEL_FORMAT_0RGB1555;
    unsigned rotation = 0;
    retro_game_geometry geometry{};
    std::map<std::string, std::string> options; std::vector<std::pair<std::string, std::string>> choices; bool changed = false;
    std::string systemDir, saveDir, path, answer;
    std::vector<uint8_t> rom; std::string romPath, romDir, romName, romExtension;
    retro_game_info_ext extended{};
    bool wants3d = false, shutdown = false, bitmasks = false, analog = false;
    retro_set_eject_state_t eject = nullptr; retro_get_image_index_t discIndex = nullptr; retro_set_image_index_t setDisc = nullptr; retro_get_num_images_t discCount = nullptr;
    int discIn = 0;
    float strong = 0, weak = 0;
    Core3d gpu; bool draws3d = false; retro_hw_render_callback hw{}; const retro_hw_render_context_negotiation_interface_vulkan *negotiation = nullptr;
    retro_frame_time_callback frameTime{}; retro_audio_callback audioCall{};
    std::vector<retro_memory_descriptor> pieces; retro_memory_map map{}; bool silent = false, mute = false;       // silent: this picture is only run again to catch up

    bool load(const std::string &file, std::string &error) {
        path = file;
        so = ps5_core_dlopen(file.c_str(), 2);
        if (!so) { const char *e = ps5_core_dlerror(); error = e ? e : "the core could not be loaded"; return false; }
        bool ok = true;
        const auto get = [&](auto &f, const char *name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(ps5_core_dlsym(so, name));
            if (!f && ok) { ok = false; error = std::string("the core has no ") + name; } };
        get(init, "retro_init"); get(deinit, "retro_deinit"); get(reset, "retro_reset"); get(run, "retro_run"); get(unloadGame, "retro_unload_game"); get(apiVersion, "retro_api_version");
        get(systemInfo, "retro_get_system_info"); get(avInfo, "retro_get_system_av_info"); get(setEnvironment, "retro_set_environment"); get(setVideo, "retro_set_video_refresh");
        get(setSample, "retro_set_audio_sample"); get(setBatch, "retro_set_audio_sample_batch"); get(setPoll, "retro_set_input_poll"); get(setInput, "retro_set_input_state");
        get(setDevice, "retro_set_controller_port_device"); get(stateSize, "retro_serialize_size"); get(serialize, "retro_serialize"); get(unserialize, "retro_unserialize");
        get(loadGame, "retro_load_game"); get(memory, "retro_get_memory_data"); get(memorySize, "retro_get_memory_size");
        if (ok && apiVersion() != RETRO_API_VERSION) { ok = false; error = "the core is made for another libretro version"; }
        if (!ok) unload();
        return ok;
    }
    void unload() { if (so) ps5_core_dlclose(so); so = nullptr; }

    void option(const char *key, const char *value, const std::string &all) {
        if (!key || !value) return;
        if (!options.count(key)) options[key] = value;
        choices.push_back({ key, all });
    }
    void definitions(const retro_core_option_definition *d) {
        for (; d && d->key; ++d) { std::string all; for (const auto &v : d->values) { if (!v.value) break; all += (all.empty() ? "" : " | ") + std::string(v.value); } option(d->key, d->default_value ? d->default_value : d->values[0].value, all); }
    }
    void definitions(const retro_core_option_v2_definition *d) {
        for (; d && d->key; ++d) { std::string all; for (const auto &v : d->values) { if (!v.value) break; all += (all.empty() ? "" : " | ") + std::string(v.value); } option(d->key, d->default_value ? d->default_value : d->values[0].value, all); }
    }

    static bool environment(unsigned command, void *data);
    static void video(const void *data, unsigned w, unsigned h, size_t pitch);
    static void sample(int16_t l, int16_t r) { const int16_t s[2] = { l, r }; batch(s, 1); }
    static size_t batch(const int16_t *data, size_t frames);
    static void poll() {}
    static int16_t input(unsigned port, unsigned device, unsigned index, unsigned id);
    static bool rumble(unsigned port, retro_rumble_effect effect, uint16_t strength);
    static void log(retro_log_level level, const char *format, ...);
};

namespace {
RetroCore *core = nullptr;
std::vector<uint8_t> readFile(const std::string &path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return {};
    std::vector<uint8_t> d(size_t(std::max<std::streamoff>(0, f.tellg())));
    f.seekg(0);
    if (!d.empty() && !f.read(reinterpret_cast<char *>(d.data()), std::streamsize(d.size()))) d.clear();
    return d;
}
// (into a new file first: a save is never left half written)
bool writeFile(const std::string &path, const void *data, size_t size) {
    const std::string part = path + ".new";
    FILE *f = std::fopen(part.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(data, 1, size, f) == size;
    if (std::fclose(f) != 0 || !ok) { std::remove(part.c_str()); return false; }
    chmod(part.c_str(), 0666);
    return std::rename(part.c_str(), path.c_str()) == 0;
}
std::string lower(std::string s) { for (char &c : s) c = char(std::tolower(uint8_t(c))); return s; }
std::string extension(const std::string &path) { const size_t d = path.find_last_of("./"); return d == std::string::npos || path[d] == '/' ? "" : lower(path.substr(d + 1)); }
bool inList(const std::string &list, const std::string &word) { return !word.empty() && ("|" + lower(list) + "|").find("|" + word + "|") != std::string::npos; }
// a core's settings that fit a console with a pad better than its own
const std::pair<const char *, const char *> kBetter[] = {
    { "melonds_touch_mode", "Joystick" }, { "pcsx_rearmed_drc", "disabled" }, { "beetle_psx_cpu_dynarec", "disabled" }, { "beetle_saturn_region", "Auto Detect" },
    { "vice_virtual_keyboard_transparency", "25%" }, { "mgba_skip_bios", "ON" },
    // (drawn at 4 times the size and halved: smooth edges, and a picture small enough to copy each time)
    { "mupen64plus-rdp-plugin", "parallel" }, { "mupen64plus-rsp-plugin", "parallel" }, { "mupen64plus-parallel-rdp-upscaling", "4x" }, { "mupen64plus-parallel-rdp-downscaling", "1/2" },
    { "reicast_internal_resolution", "1280x960" }, { "ppsspp_internal_resolution", "1920x1088" }, { "ppsspp_mulitsample_level", "Disabled" } };
}

void RetroCore::log(retro_log_level level, const char *format, ...) {
    if (level < RETRO_LOG_WARN) return;                // (the log is opened and closed for every line: only what matters)
    static thread_local int lines = 0;
    if (++lines > 400) return;
    char text[1024];
    va_list a; va_start(a, format); std::vsnprintf(text, sizeof(text), format, a); va_end(a);
    logLine("[core] %s", text);
}
bool RetroCore::rumble(unsigned port, retro_rumble_effect effect, uint16_t strength) {
    if (!core || port) return false;
    (effect == RETRO_RUMBLE_STRONG ? core->strong : core->weak) = float(strength) / 65535;
    if (core->owner && core->owner->rumble) core->owner->rumble(core->strong, core->weak);
    return true;
}

bool RetroCore::environment(unsigned command, void *data) {
    RetroCore &c = *core;
    const auto &out = [&](auto v) { if (data) *static_cast<decltype(v) *>(data) = v; return data != nullptr; };
    switch (command) {
    case RETRO_ENVIRONMENT_SET_ROTATION: if (!data) return false; c.rotation = *static_cast<unsigned *>(data) & 3; return true;
    case RETRO_ENVIRONMENT_GET_OVERSCAN: return out(false);
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: return out(true);
    case RETRO_ENVIRONMENT_SET_MESSAGE: if (const auto *m = static_cast<retro_message *>(data); m && m->msg) logLine("[core] %s", m->msg); return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE_EXT: if (const auto *m = static_cast<retro_message_ext *>(data); m && m->msg) logLine("[core] %s", m->msg); return true;
    case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION: return out(1u);
    case RETRO_ENVIRONMENT_SHUTDOWN: c.shutdown = true; return true;
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL: return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY: return out(c.systemDir.c_str());
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: return out(c.saveDir.c_str());
    case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH: return out(c.path.c_str());
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
        if (!data) return false;
        const auto f = *static_cast<retro_pixel_format *>(data);
        if (f != RETRO_PIXEL_FORMAT_0RGB1555 && f != RETRO_PIXEL_FORMAT_XRGB8888 && f != RETRO_PIXEL_FORMAT_RGB565) return false;
        c.format = f; return true; }
    case RETRO_ENVIRONMENT_SET_HW_RENDER: {
        auto *h = static_cast<retro_hw_render_callback *>(data);
        if (!h || h->context_type != RETRO_HW_CONTEXT_VULKAN || !c.owner || !c.owner->vulkan) { c.wants3d = true; return false; }
        h->get_current_framebuffer = nullptr; h->get_proc_address = nullptr;
        c.hw = *h; c.draws3d = true; c.wants3d = false;
        return true; }
    case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER: return c.owner && c.owner->vulkan && out(unsigned(RETRO_HW_CONTEXT_VULKAN));
    case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE: {
        const auto *n = static_cast<const retro_hw_render_context_negotiation_interface_vulkan *>(data);
        if (!n || n->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) return false;
        c.negotiation = n; return true; }
    case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT: {
        auto *n = static_cast<retro_hw_render_context_negotiation_interface *>(data);
        if (!n || n->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN) return false;
        n->interface_version = 1; return true; }
    case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE: return c.gpu.isOpen() && out(c.gpu.interface());
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:      // (a game that uses the left stick itself must not get it as buttons too)
        for (const auto *d = static_cast<retro_input_descriptor *>(data); d && d->description; ++d)
            if (d->port == 0 && (d->device & RETRO_DEVICE_MASK) == RETRO_DEVICE_ANALOG && d->index == RETRO_DEVICE_INDEX_ANALOG_LEFT) c.analog = true;
        return true;
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO: case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
    case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS: case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY: case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
        return true;
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:            // (where the game's memory lies: achievements look at it)
        if (const auto *m = static_cast<const retro_memory_map *>(data); m && m->descriptors) { c.pieces.assign(m->descriptors, m->descriptors + m->num_descriptors); c.map.descriptors = c.pieces.data(); c.map.num_descriptors = unsigned(c.pieces.size()); }
        return true;
    case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: return true;
    case RETRO_ENVIRONMENT_SET_FRAME_TIME_CALLBACK: if (!data) return false; c.frameTime = *static_cast<retro_frame_time_callback *>(data); return true;
    case RETRO_ENVIRONMENT_SET_AUDIO_CALLBACK: if (!data) return false; c.audioCall = *static_cast<retro_audio_callback *>(data); return true;
    case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: return out(1u);
    case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE: case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE: {
        // (the longer structure begins with the shorter one's fields; none: a cartridge)
        const auto *d = static_cast<retro_disk_control_callback *>(data);
        c.eject = d ? d->set_eject_state : nullptr; c.discIndex = d ? d->get_image_index : nullptr; c.setDisc = d ? d->set_image_index : nullptr; c.discCount = d ? d->get_num_images : nullptr;
        return true; }
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: c.bitmasks = true; return true;
    case RETRO_ENVIRONMENT_GET_INPUT_MAX_USERS: return out(4u);
    case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES: return out(uint64_t(1u << RETRO_DEVICE_JOYPAD | 1u << RETRO_DEVICE_ANALOG));
    case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: if (!data) return false; static_cast<retro_log_callback *>(data)->log = log; return true;
    case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE: if (!data) return false; static_cast<retro_rumble_interface *>(data)->set_rumble_state = rumble; return true;
    case RETRO_ENVIRONMENT_GET_LANGUAGE: return out(unsigned(RETRO_LANGUAGE_ENGLISH));
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE: return out(3);
    case RETRO_ENVIRONMENT_GET_FASTFORWARDING: return out(false);
    case RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE: return out(60.0f);
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: { const bool was = c.changed; c.changed = false; return out(was); }
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: return out(2u);
    case RETRO_ENVIRONMENT_SET_VARIABLES:              // "Description; default|other|..."
        for (const auto *v = static_cast<retro_variable *>(data); v && v->key; ++v) {
            if (!v->value) continue;
            std::string s = v->value; const size_t p = s.find("; "); if (p != std::string::npos) s = s.substr(p + 2);
            c.option(v->key, s.substr(0, s.find('|')).c_str(), s);
        }
        return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: c.definitions(static_cast<retro_core_option_definition *>(data)); return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: if (data) c.definitions(static_cast<retro_core_options_intl *>(data)->us); return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: if (data) c.definitions(static_cast<retro_core_options_v2 *>(data)->definitions); return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: if (data && static_cast<retro_core_options_v2_intl *>(data)->us) c.definitions(static_cast<retro_core_options_v2_intl *>(data)->us->definitions); return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
        auto *v = static_cast<retro_variable *>(data);
        if (!v || !v->key) return false;
        const auto i = c.options.find(v->key);
        v->value = i == c.options.end() ? nullptr : i->second.c_str();
        return v->value != nullptr; }
    case RETRO_ENVIRONMENT_SET_VARIABLE: if (const auto *v = static_cast<retro_variable *>(data); v && v->key && v->value) { c.options[v->key] = v->value; c.changed = true; } return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY: if (!data) return false; c.geometry = *static_cast<retro_game_geometry *>(data); return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
        if (!data) return false;
        const auto *a = static_cast<retro_system_av_info *>(data);
        c.geometry = a->geometry;
        if (c.owner) {
            if (a->timing.fps > 1) c.owner->fps_ = a->timing.fps;
            std::lock_guard l(c.owner->soundM_);
            if (a->timing.sample_rate > 1000) c.owner->rate_ = a->timing.sample_rate;
        }
        return true; }
    case RETRO_ENVIRONMENT_GET_GAME_INFO_EXT: if (!data || c.romPath.empty()) return false; *static_cast<const retro_game_info_ext **>(data) = &c.extended; return true;
    default: return false;
    }
}

void RetroCore::video(const void *data, unsigned w, unsigned h, size_t pitch) {
    if (!core || !core->owner || !data || !w || !h || core->silent) return;
    if (data != RETRO_HW_FRAME_BUFFER_VALID) core->owner->picture(data, w, h, pitch);
    else if (core->gpu.isOpen() && !core->gpu.finish(w, h, [](const uint8_t *p, unsigned pw, unsigned ph, size_t pp) { core->owner->picture(p, pw, ph, pp, true); })) core->shutdown = true;
}
size_t RetroCore::batch(const int16_t *data, size_t frames) { if (core && core->owner && !core->silent && !core->mute) core->owner->sound(data, frames); return frames; }

int16_t RetroCore::input(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (!core || !core->owner || port > 3) return 0;
    const RetroPad &p = core->owner->now_[port];
    uint32_t b = p.buttons;
    if (core->owner->game_.stick && !core->analog)
        b |= (p.ly < -0.5f ? 1u << RETRO_DEVICE_ID_JOYPAD_UP : 0) | (p.ly > 0.5f ? 1u << RETRO_DEVICE_ID_JOYPAD_DOWN : 0) | (p.lx < -0.5f ? 1u << RETRO_DEVICE_ID_JOYPAD_LEFT : 0) | (p.lx > 0.5f ? 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT : 0);
    switch (device & RETRO_DEVICE_MASK) {
    case RETRO_DEVICE_JOYPAD: return id == RETRO_DEVICE_ID_JOYPAD_MASK ? int16_t(b & 0xffff) : id < 16 ? int16_t(b >> id & 1) : 0;
    case RETRO_DEVICE_ANALOG:
        if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON) return id < 16 && (b >> id & 1) ? 0x7fff : 0;
        return int16_t(32767 * (index == RETRO_DEVICE_INDEX_ANALOG_LEFT ? (id == RETRO_DEVICE_ID_ANALOG_X ? p.lx : p.ly) : (id == RETRO_DEVICE_ID_ANALOG_X ? p.rx : p.ry)));
    default: return 0;
    }
}

// ---- pictures: always 8 bits a colour from here on, turned the right way up
void RetroPlayer::picture(const void *data, unsigned w, unsigned h, size_t pitch, bool rgba) {
    if (w > 4096 || h > 4096) return;
    const unsigned turn = core->rotation;              // quarter turns against the clock
    const bool side = turn & 1;
    std::lock_guard l(frameM_);
    frame_.w = int(side ? h : w); frame_.h = int(side ? w : h);
    frame_.rgba.resize(size_t(w) * h * 4);
    auto *out = reinterpret_cast<uint32_t *>(frame_.rgba.data());
    const auto format = core->format;
    for (unsigned y = 0; y < h; ++y) {
        const auto *row = static_cast<const uint8_t *>(data) + size_t(y) * pitch;
        // where this row's first pixel goes, and the step to the next
        ptrdiff_t at = ptrdiff_t(y) * w, step = 1;
        if (turn == 1) { at = ptrdiff_t(w - 1) * h + y; step = -ptrdiff_t(h); }
        else if (turn == 2) { at = ptrdiff_t(h - 1 - y) * w + (w - 1); step = -1; }
        else if (turn == 3) { at = ptrdiff_t(h - 1 - y); step = ptrdiff_t(h); }
        uint32_t *o = out + at;
        if (rgba) {
            const auto *s = reinterpret_cast<const uint32_t *>(row);
            for (unsigned x = 0; x < w; ++x, o += step) *o = 0xff000000u | s[x];
        } else if (format == RETRO_PIXEL_FORMAT_XRGB8888) {
            const auto *s = reinterpret_cast<const uint32_t *>(row);
            for (unsigned x = 0; x < w; ++x, o += step) { const uint32_t p = s[x]; *o = 0xff000000u | (p & 0xff) << 16 | (p & 0xff00) | (p >> 16 & 0xff); }
        } else if (format == RETRO_PIXEL_FORMAT_RGB565) {
            const auto *s = reinterpret_cast<const uint16_t *>(row);
            for (unsigned x = 0; x < w; ++x, o += step) { const uint32_t p = s[x], r = p >> 11 & 31, g = p >> 5 & 63, b = p & 31; *o = 0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2); }
        } else {
            const auto *s = reinterpret_cast<const uint16_t *>(row);
            for (unsigned x = 0; x < w; ++x, o += step) { const uint32_t p = s[x], r = p >> 10 & 31, g = p >> 5 & 31, b = p & 31; *o = 0xff000000u | (b << 3 | b >> 2) << 16 | (g << 3 | g >> 2) << 8 | (r << 3 | r >> 2); }
        }
    }
    float aspect = core->geometry.aspect_ratio > 0.1f ? core->geometry.aspect_ratio : float(w) / float(h);
    if (side) aspect = 1 / aspect;
    frame_.aspect = std::clamp(aspect, 0.2f, 5.f);
    ++frame_.number;
}
bool RetroPlayer::take(Frame &out, bool wait) {
    std::unique_lock l(frameM_);
    if (wait && asked_ && ms_ < 4 && frame_.number == out.number) frameCv_.wait_for(l, std::chrono::milliseconds(6), [&] { return frame_.number != out.number || !asked_; });
    if (frame_.number == out.number || frame_.rgba.empty()) return false;
    out = frame_;
    return true;
}

// ---- saved states: each has its picture beside it, with the time in its name, so that a new one is never taken for the old
namespace {
std::string slotName(int slot) { return slot > 0 ? "state" + std::to_string(slot + 1) : "state"; }
std::vector<std::string> shotsOf(const std::string &state) {
    std::vector<std::string> out; const size_t cut = state.rfind('/'); const std::string dir = state.substr(0, cut), start = state.substr(cut + 1) + ".";
    if (DIR *d = opendir(dir.c_str())) { while (const dirent *e = readdir(d)) { const std::string n = e->d_name; if (n.size() > start.size() + 4 && n.compare(0, start.size(), start) == 0 && n.compare(n.size() - 4, 4, ".bmp") == 0) out.push_back(dir + "/" + n); } closedir(d); }
    return out;
}
}
void RetroPlayer::shot(const std::string &state) {
    std::vector<uint8_t> file; { std::lock_guard l(frameM_); const Frame &f = frame_; if (f.w < 1 || f.h < 1 || f.rgba.size() < size_t(f.w) * size_t(f.h) * 4) return;
        const int h = 240, w = std::clamp(int(float(h) * f.aspect + .5f), 80, 480), row = (w * 3 + 3) & ~3; const uint32_t size = 54 + uint32_t(row * h);
        file.assign(size, 0); const auto put = [&](size_t at, uint32_t v) { std::memcpy(&file[at], &v, 4); }; file[0] = 'B'; file[1] = 'M'; put(2, size); put(10, 54); put(14, 40); put(18, uint32_t(w)); put(22, uint32_t(h)); file[26] = 1; file[28] = 24;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { const uint8_t *const p = &f.rgba[(size_t(y * f.h / h) * size_t(f.w) + size_t(x * f.w / w)) * 4]; uint8_t *const o = &file[54 + size_t(h - 1 - y) * size_t(row) + size_t(x) * 3]; o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; } }
    for (const std::string &old : shotsOf(state)) unlink(old.c_str());
    writeFile(state + "." + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count()) + ".bmp", file.data(), file.size());
}
std::vector<RetroPlayer::Slot> RetroPlayer::slots() const {
    std::vector<Slot> out(size_t{ kSlots }); for (int i = 0; i < kSlots; ++i) { Slot &s = out[size_t(i)]; const std::string f = statePath(game_, slotName(i).c_str()); struct stat st{}; if (stat(f.c_str(), &st) != 0 || !st.st_size) continue; s.used = true; s.when = static_cast<long long>(st.st_mtime); const auto p = shotsOf(f); if (!p.empty()) s.picture = p[0]; }
    return out;
}

// ---- sound
void RetroPlayer::sound(const int16_t *data, size_t frames) {
    std::lock_guard l(soundM_);
    const size_t room = ring_.size() / 2;
    if (!room) return;
    for (size_t i = 0; i < frames; ++i) {
        if (count_ == room) { head_ = (head_ + 1) % room; --count_; }     // (too much: the oldest goes)
        const size_t at = (head_ + count_++) % room;
        ring_[at * 2] = data[i * 2]; ring_[at * 2 + 1] = data[i * 2 + 1];
    }
}
void RetroPlayer::audio(int16_t *out, int frames) {
    std::memset(out, 0, size_t(frames) * 4);
    if (state_ != State::Running || paused_) return;
    std::lock_guard l(soundM_);
    const size_t room = ring_.size() / 2;
    const double target = rate_ * 0.050;                // 50 ms ahead
    if (!primed_) { if (double(count_) < target) return; primed_ = true; }
    // a little faster or slower as there is more or less waiting: at most 1 %, which nobody hears
    const double step = rate_ / 48000 * speed_ * (1 + std::clamp((double(count_) - target) / target, -1.0, 1.0) * 0.01);
    const auto s = [&](size_t i, int c) { return double(ring_[((head_ + i) % room) * 2 + size_t(c)]); };
    for (int f = 0; f < frames; ++f) {
        if (count_ < 4) { primed_ = false; return; }
        for (int c = 0; c < 2; ++c) {                  // through four samples (Catmull-Rom)
            const double a = s(0, c), b = s(1, c), d = s(2, c), e = s(3, c), t = at_;
            const double v = b + 0.5 * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a)));
            out[f * 2 + c] = int16_t(std::clamp(v, -32768.0, 32767.0));
        }
        at_ += step;
        while (at_ >= 1 && count_ > 3) { at_ -= 1; head_ = (head_ + 1) % room; --count_; }
        if (at_ >= 1) at_ = 0;
    }
}

// ---- the thread
std::string RetroPlayer::stem(const std::string &path) { const size_t s = path.rfind('/'); std::string n = s == std::string::npos ? path : path.substr(s + 1); const size_t d = n.rfind('.'); if (d != std::string::npos && d > 0) n.resize(d); return n; }
std::string RetroPlayer::statePath(const RetroGame &g, const char *kind) {
    std::string c = stem(g.core); if (const size_t p = c.rfind("_libretro"); p != std::string::npos) c.resize(p);
    return g.stateDir + "/" + stem(g.rom) + "." + c + "." + kind;
}
void RetroPlayer::say(const Text &text, const std::string &extra) { std::lock_guard l(m_); if (notes_.size() < 8) notes_.push_back({ &text, extra }); }
std::string RetroPlayer::error() { std::lock_guard l(m_); return error_; }
RetroPlayer::Note RetroPlayer::message() { std::lock_guard l(m_); if (notes_.empty()) return {}; Note n = notes_.front(); notes_.pop_front(); return n; }
std::string RetroPlayer::coreName() { std::lock_guard l(m_); return name_; }
void RetroPlayer::pads(const RetroPad *p, int count) { std::lock_guard l(m_); for (int i = 0; i < std::min(count, 4); ++i) pads_[i] = p[i]; }
void RetroPlayer::pause(bool on) {
    on = on && !net_.active(); paused_ = on;           // (two who play together: neither stops the other)
    if (on && rumble) rumble(0, 0);
    cv_.notify_all();
}
void RetroPlayer::command(std::function<void()> f) { { std::lock_guard l(m_); jobs_.push_back(std::move(f)); } cv_.notify_all(); }

void RetroPlayer::open(const RetroGame &game) {
    close();
    game_ = game; quit_ = false; paused_ = false; back_ = false; due_ = 0; pending_ = 0; asked_ = false; ms_ = 100; discs_ = 0; disc_ = 0; fps_ = 60;
    { std::lock_guard l(m_); error_.clear(); notes_.clear(); name_.clear(); jobs_.clear(); for (RetroPad &p : pads_) p = {}; }
    { std::lock_guard l(frameM_); frame_ = {}; }
    { std::lock_guard l(soundM_); ring_.assign(48000 * 2, 0); head_ = count_ = 0; at_ = 0; rate_ = 48000; primed_ = false; }
    state_ = State::Loading;
    ps5_core_threads_start();
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 8u << 20);
    started_ = pthread_create(&thread_, &a, entry, this) == 0;
    pthread_attr_destroy(&a);
    if (!started_) { std::lock_guard l(m_); error_ = "no thread for the core"; state_ = State::Failed; }
}
void RetroPlayer::close() {
    if (started_) { quit_ = true; cv_.notify_all(); pthread_join(thread_, nullptr); started_ = false; }
    state_ = State::Off;
}
// A core that calls exit() or abort() ends its game, not VeyAmux: its thread jumps back here, and the core is left as it is.
namespace { jmp_buf leave; std::atomic<bool> canLeave{ false }; pthread_t leaveThread; }
extern "C" void vey_core_leave(const char *how) {
    logLine("the core called %s", how);
    if (canLeave && pthread_equal(pthread_self(), leaveThread)) longjmp(leave, 1);
}
void *RetroPlayer::entry(void *self) {
    auto *p = static_cast<RetroPlayer *>(self);
    leaveThread = pthread_self(); canLeave = true;
    if (setjmp(leave) == 0) p->run();
    else {
        if (core) ps5_core_forget(core->so);
        core = nullptr;
        { std::lock_guard l(p->m_); p->error_ = "ended"; }
        p->state_ = State::Failed;
    }
    canLeave = false;
    return nullptr;
}

void RetroPlayer::refresh(double hz) {
    if (state_ != State::Running || paused_) return;
    { std::lock_guard l(m_);
      const double fps = fps_;
      // a game within 2 % of 60 fps follows the screen, one picture for every refresh (or every other at 120 Hz)
      const double pace = std::abs(fps - 60) < 1.2 ? 60 : fps;
      { std::lock_guard s(soundM_); speed_ = pace / fps; }
      due_ = std::min(due_ + pace / hz, 2.0);  }
    cv_.notify_all();
}

bool RetroPlayer::start(std::string &error) {
    RetroCore &c = *core;
    c.owner = this; c.systemDir = game_.systemDir; c.saveDir = game_.saveDir;
    if (!c.load(game_.core, error)) return false;
    for (const auto &b : kBetter) c.options[b.first] = b.second;
    std::string base = stem(game_.core);
    // the core's settings as a text file people can change; what it lists wins over the core's own
    const std::string optionFile = game_.optionsDir + "/" + base + ".txt";
    { std::ifstream f(optionFile);
      for (std::string l; std::getline(f, l);) { const size_t e = l.find(" = "); if (l.empty() || l[0] == '#' || e == std::string::npos) continue; std::string v = l.substr(e + 3); while (!v.empty() && (v.back() == '\r' || v.back() == ' ')) v.pop_back(); c.options[l.substr(0, e)] = v; } }
    c.setEnvironment(RetroCore::environment);
    retro_system_info si{}; c.systemInfo(&si);
    { std::lock_guard l(m_); name_ = std::string(si.library_name ? si.library_name : base) + " " + (si.library_version ? si.library_version : ""); }
    logLine("core: %s, files %s%s", coreName().c_str(), si.valid_extensions ? si.valid_extensions : "", si.need_fullpath ? ", from disk" : "");
    const std::string can = si.valid_extensions ? si.valid_extensions : "";
    // a .zip is opened here unless the core reads it itself (arcade games are .zip files)
    std::string file = game_.rom, name = file;
    if (extension(file) == "zip" && !inList(can, "zip")) {
        if (!unzip(game_.rom, can, name, c.rom)) { error = "nothing in the .zip that this core can play"; return false; }
        if (si.need_fullpath) {
            file = game_.tempDir + "/" + stem(game_.rom) + "." + extension(name);
            if (!writeFile(file, c.rom.data(), c.rom.size())) { error = "the .zip could not be unpacked"; return false; }
            c.rom.clear();
        }
    } else if (file == game_.core) {                    // (a game in itself: 2048)
        file.clear();
    } else if (!si.need_fullpath) {
        c.rom = readFile(file);
        if (c.rom.empty()) { error = "the game's file could not be read"; return false; }
    }
    c.init();
    c.setVideo(RetroCore::video); c.setSample(RetroCore::sample); c.setBatch(RetroCore::batch); c.setPoll(RetroCore::poll); c.setInput(RetroCore::input);
    c.romPath = file; c.romDir = file.substr(0, file.rfind('/')); c.romName = stem(game_.rom); c.romExtension = extension(name);
    c.extended = {}; c.extended.full_path = c.romPath.c_str(); c.extended.dir = c.romDir.c_str(); c.extended.name = c.romName.c_str(); c.extended.ext = c.romExtension.c_str();
    c.extended.data = c.rom.empty() ? nullptr : c.rom.data(); c.extended.size = c.rom.size(); c.extended.persistent_data = true;
    retro_game_info gi{}; gi.path = c.romPath.c_str(); gi.data = c.extended.data; gi.size = c.rom.size();
    if (!c.loadGame(file.empty() ? nullptr : &gi)) { error = c.wants3d ? "3d" : "the core could not start the game (a missing BIOS file, or a file it does not know)"; return false; }
    if (!c.choices.empty()) if (FILE *f = std::fopen(optionFile.c_str(), "w")) {
        std::fprintf(f, "# The settings of %s. Change what is after \" = \" to one of the values above it; the next start uses it.\n", coreName().c_str());
        for (const auto &o : c.choices) std::fprintf(f, "\n# %s\n%s = %s\n", o.second.c_str(), o.first.c_str(), c.options[o.first].c_str());
        std::fclose(f); chmod(optionFile.c_str(), 0666);
    }
    if (c.draws3d) {
        if (!c.gpu.open(reinterpret_cast<PFN_vkGetInstanceProcAddr>(vulkan()), c.negotiation, error)) { c.unloadGame(); return false; }
        if (c.hw.context_reset) c.hw.context_reset();
    }
    retro_system_av_info av{}; c.avInfo(&av);
    c.geometry = av.geometry;
    fps_ = av.timing.fps > 1 ? av.timing.fps : 60;
    { std::lock_guard l(soundM_); rate_ = av.timing.sample_rate > 1000 ? av.timing.sample_rate : 48000; }
    for (unsigned p = 0; p < 2; ++p) c.setDevice(p, RETRO_DEVICE_JOYPAD);
    const std::vector<uint8_t> save = readFile(game_.saveDir + "/" + stem(game_.rom) + ".srm");
    if (void *m = c.memory(RETRO_MEMORY_SAVE_RAM); m && !save.empty()) std::memcpy(m, save.data(), std::min(save.size(), c.memorySize(RETRO_MEMORY_SAVE_RAM)));
    logLine("game: %ux%u, %.3f fps, sound %.0f Hz", av.geometry.base_width, av.geometry.base_height, av.timing.fps, av.timing.sample_rate);
    return true;
}

void RetroPlayer::run() {
    RetroCore c; core = &c;
    std::string error;
    logLine("starting %s with %s", game_.rom.c_str(), game_.core.c_str());
    bool ready = false;
    try { ready = start(error); } catch (const std::exception &e) { error = std::string("the core gave up: ") + e.what(); } catch (...) { error = "the core gave up"; }
    if (!ready) {
        // (not closed: several cores fall over when they are asked to tidy up after a game they could not load)
        if (c.so) ps5_core_forget(c.so);
        core = nullptr;
        logLine("not started: %s", error.c_str());
        { std::lock_guard l(m_); error_ = error; }
        state_ = State::Failed;
        return;
    }
    auto writeSave = [&, last = std::vector<uint8_t>()]() mutable {
        const void *m = c.memory(RETRO_MEMORY_SAVE_RAM); const size_t n = c.memorySize(RETRO_MEMORY_SAVE_RAM);
        if (!m || !n || (last.size() == n && std::memcmp(last.data(), m, n) == 0)) return;
        const bool first = last.empty();
        last.assign(static_cast<const uint8_t *>(m), static_cast<const uint8_t *>(m) + n);
        if (first && std::all_of(last.begin(), last.end(), [&](uint8_t b) { return b == last[0]; })) return;   // (nothing saved yet)
        if (!writeFile(game_.saveDir + "/" + stem(game_.rom) + ".srm", m, n)) logLine("the save could not be written");
    };
    const auto writeState = [&](const char *kind) {
        const size_t n = c.stateSize();
        std::vector<uint8_t> s(n);
        return n && c.serialize(s.data(), n) && writeFile(statePath(game_, kind), s.data(), n);
    };
    const auto readState = [&](const char *kind) { const std::vector<uint8_t> s = readFile(statePath(game_, kind)); return !s.empty() && c.unserialize(s.data(), s.size()); };
    if (c.audioCall.set_state) c.audioCall.set_state(true);
    { Achievements::Game g; g.user = game_.raUser; g.token = game_.raToken; g.system = game_.system; if (c.rom.empty()) g.path = c.romPath; else { g.data = c.rom.data(); g.size = c.rom.size(); }
      g.map = c.pieces.empty() ? nullptr : &c.map; g.memory = [](unsigned id) { return core->memory(id); }; g.memorySize = [](unsigned id) { return core->memorySize(id); }; g.say = [this](const Text &t, const std::string &x) { say(t, x); }; cheevos_.start(g); }
    Netplay::Hooks hooks; hooks.core = coreName(); hooks.fps = fps_;
    { std::vector<uint8_t> head; if (!c.rom.empty()) { hooks.romSize = c.rom.size(); head.assign(c.rom.begin(), c.rom.begin() + std::ptrdiff_t(std::min<size_t>(c.rom.size(), 4u << 20))); }
      else if (std::ifstream f(c.romPath, std::ios::binary | std::ios::ate); f) { hooks.romSize = uint64_t(f.tellg()); head.resize(std::min<size_t>(hooks.romSize, 4u << 20)); f.seekg(0); f.read(reinterpret_cast<char *>(head.data()), std::streamsize(head.size())); }
      hooks.romCrc = Netplay::crc32(head.data(), head.size()); }
    bool guest = false;                                // it is the host's game from here: nothing of it is kept over one's own
    hooks.serialize = [&](std::vector<uint8_t> &o) { o.resize(c.stateSize()); return !o.empty() && c.serialize(o.data(), o.size()); };
    hooks.unserialize = [&](const std::vector<uint8_t> &i) { guest = true; return c.unserialize(i.data(), i.size()); };
    const auto controllers = [&](const NetInput &in) { for (int p = 0; p < 4; ++p) { now_[p] = {}; if (p < 2) { now_[p].buttons = in.buttons[p]; float *const a[4] = { &now_[p].lx, &now_[p].ly, &now_[p].rx, &now_[p].ry }; for (int k = 0; k < 4; ++k) *a[k] = float(in.axes[p][k]) / 32767; } } };
    hooks.runSilent = [&](const NetInput &in) { controllers(in); c.silent = true; c.run(); c.silent = false; };
    hooks.abort = [&] { return quit_.load(); }; hooks.say = [this](const Text &t, const std::string &x) { say(t, x); };
    state_ = State::Running;
    uint64_t frames = 0; Rewind past; std::vector<uint8_t> state; bool went = false, keeps = game_.rewind; float cost = 0;
    while (!quit_ && !c.shutdown) {
        std::vector<std::function<void()>> jobs;
        bool go = false, idle = false;
        { std::unique_lock l(m_);
          idle = !cv_.wait_for(l, std::chrono::milliseconds(200), [&] { return quit_ || !jobs_.empty() || pending_ != 0 || (due_ >= 1 - 1e-6 && !paused_); });
          jobs.swap(jobs_);
          if (due_ >= 1 - 1e-6 && !paused_) { due_ -= 1; if (due_ < 0) due_ = 0; go = true; }
          for (int i = 0; i < 4; ++i) now_[i] = pads_[i]; }
        for (auto &j : jobs) j();
        if (const int k = pending_.exchange(0); k && frames) {   // (also while the menu is open)
            if (net_.playing()) say(tr::netNotNow);
            else {
                const std::string name = slotName(k >> 2), file = statePath(game_, name.c_str());
                if (k & 1) { const bool ok = writeState(name.c_str()); if (ok) { cheevos_.saved(file); shot(file); } say(ok ? tr::saved : tr::failed); }
                if (k & 2) { const bool ok = readState(name.c_str()); if (ok) { cheevos_.loaded(file); past.clear(); } say(ok ? tr::loaded : tr::failed); }
            }
        }
        if (idle && !quit_) cheevos_.idle();
        if (!go || quit_) continue;
        if (c.discIn > 0 && --c.discIn == 0 && c.eject) c.eject(false);
        if (c.frameTime.callback) c.frameTime.callback(retro_usec_t(1e6 / fps_));
        bool together = false;
        if (net_.active()) {                           // every controller here is this side's player
            RetroPad mine; for (const RetroPad &p : now_) { mine.buttons |= p.buttons; for (float RetroPad::*a : { &RetroPad::lx, &RetroPad::ly, &RetroPad::rx, &RetroPad::ry }) if (std::fabs(p.*a) > std::fabs(mine.*a)) mine.*a = p.*a; }
            const int16_t axes[4] = { int16_t(mine.lx * 32767), int16_t(mine.ly * 32767), int16_t(mine.rx * 32767), int16_t(mine.ry * 32767) }; NetInput in;
            together = net_.step(hooks, mine.buttons, axes, in); if (quit_) break;
            if (together) controllers(in);
        }
        // going back: two pictures for each that is shown, without their sound. What was reached in the achievements begins anew after it
        const bool back = back_ && keeps && keepBack_ && !net_.active() && past.any();
        if (back) { if (!past.back(state) || !c.unserialize(state.data(), state.size())) { past.clear(); continue; } went = true; c.mute = true; }
        else { if (went) { went = false; cheevos_.loaded(""); } if (!keepBack_ && past.any()) past.clear(); }
        const auto began = std::chrono::steady_clock::now();
        try { c.run(); } catch (const std::exception &e) { logLine("the core gave up: %s", e.what()); c.shutdown = true; } catch (...) { logLine("the core gave up"); c.shutdown = true; }
        ms_ = ms_ * 0.9f + 0.1f * std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - began).count();
        { std::lock_guard l(frameM_); asked_ = false; } frameCv_.notify_all();
        if (c.audioCall.callback) c.audioCall.callback();
        c.mute = false; if (!back) cheevos_.frame();
        if (together) net_.after(hooks);
        if (keeps && keepBack_ && !back && frames > 1 && frames % 2 == 0 && !net_.active()) {
            const auto from = std::chrono::steady_clock::now(); state.resize(c.stateSize()); if (state.empty() || state.size() > Rewind::kState || !c.serialize(state.data(), state.size())) { keeps = false; past.clear(); logLine("no way back in this game: a state of it takes %zu KiB", state.size() >> 10); } else past.keep(state);
            cost += .05f * (std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - from).count() - cost); if (cost > 4) { keeps = false; past.clear(); logLine("no way back in this game: %.1f ms for each state", double(cost)); }
        }
        // where the game was left is read after its first picture: some cores are not ready before
        if (++frames == 1) { if (game_.resume && readState("auto")) logLine("going on where it was left"); if (c.discCount) { discs_ = int(c.discCount()); disc_ = c.discIndex ? int(c.discIndex()) : 0; } }
        if (frames % 600 == 0 && !guest) writeSave();            // (every ten seconds, if anything changed)
    }
    net_.stop(); if (!guest) writeSave();
    if (frames > 60 && !c.shutdown && !guest) writeState("auto");
    cheevos_.stop(); if (rumble) rumble(0, 0);
    if (c.gpu.isOpen() && c.hw.context_destroy) c.hw.context_destroy();
    c.unloadGame(); c.deinit(); c.gpu.close(); c.unload();
    core = nullptr;
    logLine("the game was closed after %llu pictures", static_cast<unsigned long long>(frames));
    if (!quit_) { { std::lock_guard l(m_); error_ = "ended"; } state_ = State::Failed; }
}

void RetroPlayer::saveState(int slot) { { std::lock_guard l(m_); pending_ = 1 | std::clamp(slot, 0, kSlots - 1) << 2; } cv_.notify_all(); }
void RetroPlayer::loadState(int slot) { { std::lock_guard l(m_); pending_ = 2 | std::clamp(slot, 0, kSlots - 1) << 2; } cv_.notify_all(); }
void RetroPlayer::reset() { command([this] { if (net_.playing()) { say(tr::netNotNow); return; } core->reset(); cheevos_.reset(); }); }
void RetroPlayer::host(int port) { command([this, port] { std::string e; if (!net_.host(port, e)) { say(tr::netClosed, " (" + e + ")"); logLine("netplay: no port: %s", e.c_str()); } }); paused_ = false; }
void RetroPlayer::join(const std::string &a, int port) { command([this, a, port] { std::string e; if (!net_.join(a, port, e)) say(tr::netNoHost, " (" + e + ")"); }); paused_ = false; }
void RetroPlayer::netStop() { command([this] { net_.stop(); }); }
void RetroPlayer::nextDisc() {
    command([this] {
        RetroCore &c = *core; if (net_.playing()) { say(tr::netNotNow); return; }
        if (!c.eject || !c.setDisc || !c.discCount || c.discCount() < 2) return;
        c.eject(true); disc_ = (disc_ + 1) % int(c.discCount()); c.setDisc(unsigned(int(disc_))); c.discIn = 60;   // (a second with the lid open)
    });
}

// ---- .zip
bool unzip(const std::string &zip, const std::string &extensions, std::string &name, std::vector<uint8_t> &data) {
    std::ifstream f(zip, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const uint64_t size = uint64_t(f.tellg()), tail = std::min<uint64_t>(size, 65557);
    std::vector<uint8_t> t(tail); f.seekg(std::streamoff(size - tail));
    if (tail < 22 || !f.read(reinterpret_cast<char *>(t.data()), std::streamsize(tail))) return false;
    const auto u16 = [](const uint8_t *p) { return uint32_t(p[0] | p[1] << 8); }; const auto u32 = [&](const uint8_t *p) { return u16(p) | u16(p + 2) << 16; };
    int64_t e = int64_t(tail) - 22;
    while (e >= 0 && u32(&t[size_t(e)]) != 0x06054b50) --e;
    if (e < 0) return false;
    const uint32_t entries = u16(&t[size_t(e) + 10]), dirSize = u32(&t[size_t(e) + 12]), dirAt = u32(&t[size_t(e) + 16]);
    if (uint64_t(dirAt) + dirSize > size || dirSize > 64u << 20) return false;
    std::vector<uint8_t> d(dirSize); f.seekg(dirAt);
    if (!f.read(reinterpret_cast<char *>(d.data()), dirSize)) return false;
    for (size_t at = 0, i = 0; i < entries && at + 46 <= d.size() && u32(&d[at]) == 0x02014b50; ++i) {
        const uint8_t *h = &d[at];
        const uint32_t method = u16(h + 10), packed = u32(h + 20), full = u32(h + 24), n = u16(h + 28), local = u32(h + 42);
        if (at + 46 + n > d.size()) return false;
        const std::string entry(reinterpret_cast<const char *>(h + 46), n);
        at += 46 + n + u16(h + 30) + u16(h + 32);
        if (!inList(extensions, extension(entry)) || !full || full > 1u << 30 || uint64_t(local) + 30 > size || (method != 0 && method != 8) || (u16(h + 8) & 1)) continue;
        uint8_t l[30]; f.clear(); f.seekg(local);
        if (!f.read(reinterpret_cast<char *>(l), 30) || u32(l) != 0x04034b50) return false;
        const uint64_t body = uint64_t(local) + 30 + u16(l + 26) + u16(l + 28);
        if (body + packed > size) return false;
        std::vector<uint8_t> in(packed); f.seekg(std::streamoff(body));
        if (!f.read(reinterpret_cast<char *>(in.data()), packed)) return false;
        name = entry;
        if (method == 0) { data = std::move(in); return data.size() == full; }
        data.resize(full);
        return stbi_zlib_decode_noheader_buffer(reinterpret_cast<char *>(data.data()), int(full), reinterpret_cast<const char *>(in.data()), int(packed)) == int(full);
    }
    return false;
}

}  // namespace vey
