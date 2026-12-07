#include "../../zx/runtime.h"

static int random_bytes(void *host, unsigned char *bytes, size_t length) {
  (void)host;
  FILE *source = fopen("/dev/urandom","rb");
  if (!source) return 0;
  int ok = fread(bytes,1,length,source) == length;
  if (fclose(source)) ok = 0;
  return ok;
}
void zx_host_prepare(ZxRuntime *r) {
  void zx_documents_prepare(ZxRuntime *);
  zx_documents_prepare(r);
  r->random_bytes = random_bytes;
}
