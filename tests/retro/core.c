/* A made-up libretro core for tests/online_test.cpp: its state is a sum over everything both players do, so two of them only stay alike when they run the
 * same pictures. FAKE_LOG: a file that gets "picture sum" for each. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../external/libretro/libretro.h"
static struct { uint64_t sum; uint32_t frame; uint8_t ram[2048], save[64]; } now;
static retro_environment_t environment; static retro_video_refresh_t video; static retro_audio_sample_batch_t audio; static retro_input_poll_t poll; static retro_input_state_t input; static FILE *out;
void retro_set_environment(retro_environment_t f) { environment = f; }
void retro_set_video_refresh(retro_video_refresh_t f) { video = f; }
void retro_set_audio_sample(retro_audio_sample_t f) { (void)f; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t f) { audio = f; }
void retro_set_input_poll(retro_input_poll_t f) { poll = f; }
void retro_set_input_state(retro_input_state_t f) { input = f; }
void retro_init(void) { const char *l = getenv("FAKE_LOG"); if (l) out = fopen(l, "w"); }
void retro_deinit(void) { if (out) fclose(out); out = NULL; }
unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_get_system_info(struct retro_system_info *i) { memset(i, 0, sizeof(*i)); i->library_name = "Fake"; i->library_version = "1.0"; i->valid_extensions = "nes"; }
void retro_get_system_av_info(struct retro_system_av_info *i) { memset(i, 0, sizeof(*i)); i->geometry.base_width = i->geometry.max_width = i->geometry.base_height = i->geometry.max_height = 64; i->geometry.aspect_ratio = 1; i->timing.fps = 60; i->timing.sample_rate = 48000; }
void retro_set_controller_port_device(unsigned p, unsigned d) { (void)p; (void)d; }
void retro_reset(void) { memset(&now, 0, sizeof(now)); }
bool retro_load_game(const struct retro_game_info *g) { enum retro_pixel_format f = RETRO_PIXEL_FORMAT_XRGB8888; environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &f); retro_reset(); return g && g->data; }
bool retro_load_game_special(unsigned t, const struct retro_game_info *g, size_t n) { (void)t; (void)g; (void)n; return false; }
void retro_unload_game(void) {}
unsigned retro_get_region(void) { return 0; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned i, bool e, const char *c) { (void)i; (void)e; (void)c; }
size_t retro_serialize_size(void) { return sizeof(now); }
bool retro_serialize(void *d, size_t n) { if (n < sizeof(now)) return false; memcpy(d, &now, sizeof(now)); return true; }
bool retro_unserialize(const void *d, size_t n) { if (n < sizeof(now)) return false; memcpy(&now, d, sizeof(now)); return true; }
void *retro_get_memory_data(unsigned id) { return id == RETRO_MEMORY_SYSTEM_RAM ? now.ram : id == RETRO_MEMORY_SAVE_RAM ? now.save : NULL; }
size_t retro_get_memory_size(unsigned id) { return id == RETRO_MEMORY_SYSTEM_RAM ? sizeof(now.ram) : id == RETRO_MEMORY_SAVE_RAM ? sizeof(now.save) : 0; }
void retro_run(void) {
    static uint32_t picture[64 * 64]; static int16_t sound[1600];
    poll(); for (unsigned p = 0; p < 2; ++p) { for (unsigned b = 0; b < 16; ++b) now.sum = now.sum * 1000003u + (uint64_t)input(p, RETRO_DEVICE_JOYPAD, 0, b) * (p * 16 + b + 1); now.sum = now.sum * 31 + (uint16_t)input(p, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT, RETRO_DEVICE_ID_ANALOG_X); }
    ++now.frame; now.ram[0x10] = (uint8_t)(now.frame / 60); memcpy(now.save, &now.sum, 8);
    if (out) { fprintf(out, "%u %llu\n", now.frame, (unsigned long long)now.sum); fflush(out); }
    for (int i = 0; i < 64 * 64; ++i) picture[i] = (uint32_t)now.sum ^ (uint32_t)i; video(picture, 64, 64, 256); audio(sound, 800);
}
