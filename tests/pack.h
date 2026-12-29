/* A graph pack made up for the tests: the format of fgng/common/ng_pack.h with a shader of marker words. Nothing of Lossless Scaling's is in it.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdlib.h>
#include <string.h>
#include "../helper/fgng/common/ng_pack.h"
#include "../helper/fgng/common/ng_shader_file.h"
enum { PACK_REAL = 60, PACK_PASSES = PACK_REAL * 2 + 4, PACK_A = 0, PACK_NEWER, PACK_ADDED, PACK_OLDER, PACK_IMAGES };        /* (so many passes that a short list has no room for them) */
static struct { struct ngs_header h; struct ngs_binding b[3]; uint32_t pad[2], code[4]; } pack_shader = {
    { .magic = NGS_MAGIC, .header_bytes = 96, .code_bytes = 16, .wave_size = 32, .workgroup = { 8, 8, 1 }, .rsrc1 = 0x602c0001, .rsrc2 = 0x00000986, .user_words = 3, .table_user_word = 2, .table_bytes = 96, .address32_hi = 2, .binding_count = 3 },
    { { 0, NGS_UNIFORM_BUFFER, 16, 0 }, { 1, NGS_SAMPLED_IMAGE, 48, 16 }, { 16, NGS_STORAGE_IMAGE, 32, 64 } }, { 0, 0 }, { 0xa0a0a0a0u, 0xbe830382u, 0xa2a2a2a2u, 0xa3a3a3a3u } };
static void *pack_make(uint32_t w, uint32_t h, size_t *bytes) {
    static const uint32_t phase_at = 48; unsigned char *const f = aligned_alloc(64, 0x10000); memset(f, 0, 0x10000); uint32_t n = sizeof(struct ngp_header); struct ngp_header head = { .magic = NGP_MAGIC, .header_bytes = sizeof(head), .frame_w = w, .frame_h = h, .states = 2, .phase_at = phase_at };
#define PART(field, count, from, size) do { n = (n + 15u) & ~15u; head.field = n; memcpy(f + n, from, size); n += (uint32_t)(size); } while (0)
    const struct ngp_image images[PACK_IMAGES] = { { 64, 36, NGP_RGBA8, NGP_WORK, 0 }, { w, h, NGP_RGBA8, NGP_NEWER, 0 }, { w, h, NGP_RGBA8, NGP_ADDED, 0 }, { w, h, NGP_RGBA8, NGP_OLDER, 0 } };
    head.image_count = PACK_IMAGES; PART(images_at, 0, images, sizeof(images));
    n = (n + 15u) & ~15u; const struct ngp_shader one = { n, sizeof(pack_shader) }; memcpy(f + n, &pack_shader, sizeof(pack_shader)); n += sizeof(pack_shader); head.shader_count = 1; PART(shaders_at, 0, &one, sizeof(one));
    const struct ngp_list lists[4] = { { NGP_REAL, 0, 0, 0, PACK_REAL }, { NGP_REAL, 1, 0, PACK_REAL, PACK_REAL }, { NGP_ADDED_LIST, 0, 0, PACK_REAL * 2, 2 }, { NGP_ADDED_LIST, 1, 0, PACK_REAL * 2 + 2, 2 } }; head.list_count = 4; PART(lists_at, 0, lists, sizeof(lists));
    struct ngp_pass passes[PACK_PASSES]; struct ngp_bind binds[PACK_PASSES * 3];
    for (uint32_t i = 0; i < PACK_PASSES; ++i) {         /* the last two of a state: the older picture is read, then the new one becomes the one between */
        const uint32_t added = i > PACK_REAL * 2 && (i & 1), old = i >= PACK_REAL * 2 && !(i & 1); passes[i] = (struct ngp_pass){ 0, added ? (w + 7) / 8 : 8, added ? (h + 7) / 8 : 5, 3, i * 3 };
        binds[i * 3] = (struct ngp_bind){ 0, NGP_BLOCK, 0, 0, 0, 0 }; binds[i * 3 + 1] = (struct ngp_bind){ 1, NGP_READ, 0, 0, old ? PACK_OLDER : PACK_NEWER, 0 }; binds[i * 3 + 2] = (struct ngp_bind){ 16, NGP_WRITE, 0, 0, added ? PACK_ADDED : PACK_A, 0 };
    }
    head.pass_count = PACK_PASSES; PART(passes_at, 0, passes, sizeof(passes)); head.bind_count = PACK_PASSES * 3; PART(binds_at, 0, binds, sizeof(binds));
    const unsigned char block[64] = { 1, 2, 3 }; head.block_bytes = sizeof(block); PART(block_at, 0, block, sizeof(block));
#undef PART
    head.file_bytes = n; memcpy(f, &head, sizeof(head)); head.sum = ngp_sum(f, n); memcpy(f, &head, sizeof(head)); *bytes = n; return f;
}
