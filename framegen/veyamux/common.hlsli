// VeyAmux's own frame generation, as in VeyAmux for Linux (MotionEstimator.cpp, LxLuma, LxLkLevel, LxMvFill, LxMvSelect, LxStatic and
// LxInterp variant 4), for a game on the PS5. The pictures are the game's own finished ones, in the codes the screen gets (sRGB), 8 or 10
// bits. Each texture has a sampler of its own at the same binding: the PS5 compiler (tools/fg-shaders.sh) knows them joined.
#define TEX(type, name, n) [[vk::combinedImageSampler]][[vk::binding(n)]] Texture2D<type> name; [[vk::combinedImageSampler]][[vk::binding(n)]] SamplerState s_##name
#define OUT(type, name, n) [[vk::binding(n)]] RWTexture2D<type> name
#define AT(name, uv) name.SampleLevel(s_##name, uv, 0)
#define STILL (4.5 / 255.0)                         // still.hlsl counts to 5 where nothing has changed but there is no edge either; 1 is what stands still for good
