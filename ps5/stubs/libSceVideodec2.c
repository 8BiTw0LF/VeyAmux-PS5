/* Only for linking: names what libSceVideodec2 exports, so that the title asks for it. Never packaged, never run. (VeyAmux) */
int sceVideodec2QueryComputeMemoryInfo(void *a) { (void)a;  return -1; }
int sceVideodec2AllocateComputeQueue(const void *a, const void *b, void **c) { (void)a; (void)b; (void)c;  return -1; }
int sceVideodec2ReleaseComputeQueue(void *a) { (void)a;  return -1; }
int sceVideodec2QueryDecoderMemoryInfo(const void *a, void *b) { (void)a; (void)b;  return -1; }
int sceVideodec2CreateDecoder(const void *a, const void *b, void **c) { (void)a; (void)b; (void)c;  return -1; }
int sceVideodec2DeleteDecoder(void *a) { (void)a;  return -1; }
int sceVideodec2Reset(void *a) { (void)a;  return -1; }
int sceVideodec2Decode(void *a, void *b, void *c, void *d) { (void)a; (void)b; (void)c; (void)d;  return -1; }
int sceVideodec2Flush(void *a, void *b, void *c) { (void)a; (void)b; (void)c;  return -1; }
