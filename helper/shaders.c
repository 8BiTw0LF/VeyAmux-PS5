/* The compiled shaders (tools/fg-shaders.sh), inside the helper. SPDX-License-Identifier: GPL-3.0-or-later */
#include "frames.h"
#define SHADER(name) __asm__(".section .rodata\n.balign 16\nvey_" #name ":\n.incbin \"" SHADERS "/" #name ".ngs\"\nvey_" #name "_end:\n.previous\n"); \
    extern const unsigned char vey_##name[]; extern const unsigned char vey_##name##_end[]
SHADER(luma); SHADER(flow); SHADER(fill); SHADER(select); SHADER(still); SHADER(held); SHADER(cut); SHADER(between); SHADER(panel);
const unsigned char *const frames_panel_shader = vey_panel, *const frames_panel_shader_end = vey_panel_end;
const unsigned char *const frames_shader[FG_SHADERS] = { vey_luma, vey_flow, vey_fill, vey_select, vey_still, vey_held, vey_cut, vey_between };
const unsigned char *const frames_shader_end[FG_SHADERS] = { vey_luma_end, vey_flow_end, vey_fill_end, vey_select_end, vey_still_end, vey_held_end, vey_cut_end, vey_between_end };
#define LOOK(name) __asm__(".section .rodata\n.balign 16\nvey_" #name ":\n.incbin \"" CRT_SHADERS "/" #name ".ngs\"\nvey_" #name "_end:\n.previous\n"); \
    extern const unsigned char vey_##name[]; extern const unsigned char vey_##name##_end[]
LOOK(shrink); LOOK(geom); LOOK(lottes); LOOK(easymode); LOOK(zfast); LOOK(lcd);
const unsigned char *const frames_look[FRAMES_LOOKS] = { vey_shrink, vey_geom, vey_lottes, vey_easymode, vey_zfast, vey_lcd };
const unsigned char *const frames_look_end[FRAMES_LOOKS] = { vey_shrink_end, vey_geom_end, vey_lottes_end, vey_easymode_end, vey_zfast_end, vey_lcd_end };
#define OLD(name) __asm__(".section .rodata\n.balign 16\nvey_old_" #name ":\n.incbin \"" CRT_SHADERS "/ps4/" #name ".ngs\"\nvey_old_" #name "_end:\n.previous\n"); \
    extern const unsigned char vey_old_##name[]; extern const unsigned char vey_old_##name##_end[]
OLD(shrink); OLD(geom); OLD(lottes); OLD(easymode); OLD(zfast); OLD(lcd);
const unsigned char *const frames_old_look[FRAMES_LOOKS] = { vey_old_shrink, vey_old_geom, vey_old_lottes, vey_old_easymode, vey_old_zfast, vey_old_lcd };
const unsigned char *const frames_old_look_end[FRAMES_LOOKS] = { vey_old_shrink_end, vey_old_geom_end, vey_old_lottes_end, vey_old_easymode_end, vey_old_zfast_end, vey_old_lcd_end };
