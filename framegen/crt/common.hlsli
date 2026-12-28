// The five old screens of VeyAmux for Linux (Retro TV: LxCrtGeom, LxCrtLottes, LxCrtEasymode, LxZfastCrt, LxZfastLcd), for retro games, the test
// and PS5 games alike. shrink.hlsl first makes the picture as small as such a screen shows it (src: a pixel for each it draws); then one of the
// looks draws that at the full size. Pictures are in the screen's codes (gamma 2.2), which is what these shaders were written for, so what Linux
// needs to get there from linear light is left out. Each is a port of a libretro slang shader (libretro/slang-shaders) with its own defaults;
// their authors and licences stand in each file.
#include "../veyamux/common.hlsli"
[[vk::binding(0)]] cbuffer P { uint srcW; uint srcH; uint dstW; uint dstH; uint solid; uint p0; uint p1; uint p2; };
TEX(float4, src, 1);
OUT(float4, dst, 16);
static const float2 simSize = float2(srcW, srcH), simInv = 1.0 / float2(srcW, srcH);
float3 SrcGamma(float2 c) { return AT(src, c).rgb; }          // (always asked for at the middle of a pixel, or where a linear filter is wanted)
void RetroWrite(uint2 p, float3 c) { dst[p] = float4(saturate(c), 1.0); }
