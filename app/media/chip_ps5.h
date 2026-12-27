// libSceVideodec2 and the memory it needs, as far as VeyAmux uses them. The layouts are ProsperoLight's (BlackBearReloaded, GPL-3.0-or-later).
// Included inside namespace vey.
struct DecoderConfig { uint64_t size; uint32_t resource, codec, profile, level; int32_t width, height, pictures; uint32_t depth; uint64_t queue, affinity; int32_t priority; uint32_t progressive, checkMemory, reserved; };
struct DecoderMemory { uint64_t size, cpuBytes; void *cpu; uint64_t gpuBytes; void *gpu; uint64_t bothBytes; void *both; uint64_t frameBytes; uint32_t frameAlign, reserved; };
struct ComputeConfig { uint64_t size; uint16_t pipe, queue; uint8_t checkMemory, reserved0; uint16_t reserved1; };
struct ComputeMemory { uint64_t size, bytes; void *at; };
struct DecoderInput { uint64_t size; void *au; uint64_t bytes, pts, dts, attached; };
struct DecoderFrame { uint64_t size; void *buffer; uint64_t bytes; uint32_t accepted, reserved; };
struct DecoderOutput { uint64_t size; uint8_t valid, error, pictures, padding; uint32_t codec, width, pitch, height, reserved; void *buffer; uint64_t bytes; uint32_t format, pitchBytes; };
static_assert(sizeof(DecoderConfig) == 72 && sizeof(DecoderMemory) == 72 && sizeof(ComputeConfig) == 16 && sizeof(ComputeMemory) == 24 && sizeof(DecoderInput) == 48 && sizeof(DecoderFrame) == 32 && sizeof(DecoderOutput) == 56);
extern "C" {
int sceSysmoduleLoadModule(uint16_t id);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAllocateDirectMemory(int64_t from, int64_t to, size_t size, size_t align, int type, int64_t *start);
int sceKernelMapDirectMemory(void **at, size_t size, int protection, int flags, int64_t start, size_t align);
int sceKernelReleaseDirectMemory(int64_t start, size_t size);
int sceKernelMunmap(void *at, size_t size);
int sceKernelMapNamedFlexibleMemory(void **at, size_t size, int protection, int flags, const char *name);
int sceKernelReleaseFlexibleMemory(void *at, size_t size);
int sceVideodec2QueryComputeMemoryInfo(ComputeMemory *);
int sceVideodec2AllocateComputeQueue(const ComputeConfig *, const ComputeMemory *, void **queue);
int sceVideodec2ReleaseComputeQueue(void *queue);
int sceVideodec2QueryDecoderMemoryInfo(const DecoderConfig *, DecoderMemory *);
int sceVideodec2CreateDecoder(const DecoderConfig *, const DecoderMemory *, void **decoder);
int sceVideodec2DeleteDecoder(void *decoder);
int sceVideodec2Reset(void *decoder);
int sceVideodec2Decode(void *decoder, DecoderInput *, DecoderFrame *, DecoderOutput *);
int sceVideodec2Flush(void *decoder, DecoderFrame *, DecoderOutput *);
}
