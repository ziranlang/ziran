#include "../../zx/runtime.h"
#if defined(__linux__) && !defined(__ANDROID__)
#include "../window.h"
#include "linux.h"
#include "tk.h"
#endif

static int random_bytes(void *host, unsigned char *bytes, size_t length) {
  (void)host;
  FILE *source = fopen("/dev/urandom", "rb");
  if (!source) {
    return 0;
  }
  int ok = fread(bytes, 1, length, source) == length;
  if (fclose(source)) {
    ok = 0;
  }
  return ok;
}

void zx_host_prepare(ZxRuntime *r) {
  r->random_bytes = random_bytes;
#if defined(__linux__) && !defined(__ANDROID__)
  zx_register_native(r, "platform.linux.syscall", linux_syscall);
  zx_register_native(r, "platform.linux.abi", linux_abi);
  zx_register_native(r, "platform.tk", tk_host);
  if (r->program.view >= 0) {
    zx_register_unsupported_window(r);
  }
#endif
}
