// VeyAmux for Linux: "Retro TV" - CRT-Geom (curved CRT with scanlines and an aperture-grille mask).
//
// Port of crt-geom as used by ShaderGlass (https://github.com/mausimus/ShaderGlass, preset crt/crt-geom), which imports
// libretro slang-shaders commit a4f3aeec04fcb2624ec6df5dd17e38f9b575eab9 crt/shaders/crt-geom.slang (preset
// crt/crt-geom.slangp: filter_linear = false, scale_type = viewport). ShaderGlass ships it only as compiled DirectX
// bytecode, so this is a port of that same source, with ShaderGlass' default parameters:
//
//     CRT-interlaced
//
//     Copyright (C) 2010-2012 cgwg, Themaister and DOLLS
//
//     This program is free software; you can redistribute it and/or modify it
//     under the terms of the GNU General Public License as published by the Free
//     Software Foundation; either version 2 of the License, or (at your option)
//     any later version.
//
//     (cgwg gave their consent to have the original version of this shader
//     distributed under the GPL in this message:
//
//     http://board.byuu.org/viewtopic.php?p=26075#p26075
//
//     "Feel free to distribute my shaders under the GPL. After all, the
//     barrel distortion code was taken from the Curvature shader, which is
//     under the GPL."
//     )
//     This shader variant is pre-configured with screen curvature
//
// VeyAmux changes (the picture is the same):
// - Compute shader, one thread per output pixel; the picture is in gamma 2.2 going in and coming out, as libretro hands it over.
// - The glass is not tilted, so what follows from that is worked out beforehand (stretch).
// - No interlace: what comes in has all its lines.
// - Only the default mask pattern (mask_type 1, aperture grille) is included.
#include "common.hlsli"
#define PI 3.141592653589
static const float CRTgamma = 2.4, monitorgamma = 2.2, d = 1.5, R = 2.0, cornersize = 0.03, cornersmooth = 1000.0, DOTMASK = 0.3, scanline_weight = 0.3, stretch = 0.971448;
static const float2 aspect = float2(1.0, 0.75);
float2 bkwtrans(float2 xy) {
    const float A = dot(xy, xy) + d * d, B = 2.0 * (-R * d - d * d), C = d * d + 2.0 * R * d, c = (-B - sqrt(B * B - 4.0 * A * C)) / (2.0 * A);
    const float2 uv = c * xy / R; const float a = sqrt(max(1.0 - dot(uv, uv), 0.0)), r = max(R * acos(a), 1e-5);
    return uv * r / sin(r / R);
}
float2 transform(float2 coord) { return bkwtrans((coord - 0.5) * aspect * stretch) / aspect + 0.5; }
float corner(float2 coord) { coord = min(coord, 1.0 - coord) * aspect; const float2 cdist = cornersize; coord = cdist - min(coord, cdist); return saturate((cdist.x - length(coord)) * cornersmooth); }
float3 scanlineWeights(float distance, float3 color) {
    const float3 wid = 2.0 + 2.0 * pow(color, 4.0), weights = distance / scanline_weight;
    return 1.4 * exp(-pow(weights * rsqrt(0.5 * wid), wid)) / (0.6 + 0.2 * wid);
}
float3 TEX2D(float2 c) { return pow(max(SrcGamma(c), 1e-5), CRTgamma); }
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= dstW || id.y >= dstH) return;
    const float2 OutputSize = float2(dstW, dstH), vTexCoord = (float2(id.xy) + 0.5) / OutputSize * 1.00001, one = simInv;
    float2 xy = transform(vTexCoord); const float cval = corner(xy);
    const float2 ratio_scale = xy * simSize - 0.5;
    const float2 xyR = transform(vTexCoord + float2(1.0 / OutputSize.x, 0.0)), xyD = transform(vTexCoord + float2(0.0, 1.0 / OutputSize.y));
    const float filter_ = (abs(xyR.y - xy.y) + abs(xyD.y - xy.y)) * simSize.y;
    float2 uv_ratio = frac(ratio_scale); xy = (floor(ratio_scale) + 0.5) * simInv;
    float4 coeffs = max(abs(PI * float4(1.0 + uv_ratio.x, uv_ratio.x, 1.0 - uv_ratio.x, 2.0 - uv_ratio.x)), 1e-5);
    coeffs = 2.0 * sin(coeffs) * sin(coeffs / 2.0) / (coeffs * coeffs); coeffs /= dot(coeffs, 1.0);
    const float3 col = saturate(TEX2D(xy + float2(-one.x, 0.0)) * coeffs.x + TEX2D(xy) * coeffs.y + TEX2D(xy + float2(one.x, 0.0)) * coeffs.z + TEX2D(xy + float2(2.0 * one.x, 0.0)) * coeffs.w);
    const float3 col2 = saturate(TEX2D(xy + float2(-one.x, one.y)) * coeffs.x + TEX2D(xy + float2(0.0, one.y)) * coeffs.y + TEX2D(xy + one) * coeffs.z + TEX2D(xy + float2(2.0 * one.x, one.y)) * coeffs.w);
    float3 weights = scanlineWeights(uv_ratio.y, col), weights2 = scanlineWeights(1.0 - uv_ratio.y, col2);
    uv_ratio.y += 1.0 / 3.0 * filter_; weights = (weights + scanlineWeights(uv_ratio.y, col)) / 3.0; weights2 = (weights2 + scanlineWeights(abs(1.0 - uv_ratio.y), col2)) / 3.0;
    uv_ratio.y -= 2.0 / 3.0 * filter_; weights += scanlineWeights(abs(uv_ratio.y), col) / 3.0; weights2 += scanlineWeights(abs(1.0 - uv_ratio.y), col2) / 3.0;
    const float3 mul_res = (col * weights + col2 * weights2) * cval;
    // the mask: magenta and green stripes
    const float3 mask = fmod(floor(vTexCoord.x * OutputSize.x), 2.0) < 0.5 ? float3(1.0, 0.0, 1.0) : float3(0.0, 1.0, 0.0);
    const float2 each = OutputSize * simInv; const float fbright = 127.5 / (each.x * each.y), aperture_average = lerp(1.0 - DOTMASK, 1.0, fbright), ifbright = 1.0 / fbright;
    const float3 clow = (1.0 - DOTMASK) * mul_res, chi = ifbright * aperture_average * mul_res - (ifbright - 1.0) * clow;
    RetroWrite(id.xy, pow(max(lerp(clow, chi, mask), 0.0), 1.0 / monitorgamma));
}
