/* cc -std=c99 -ffunction-sections -fdata-sections tests/image_providers_test.c
 * src/zx/resources.c -Wl,--gc-sections -o /tmp/image-providers-test */
#include "../src/zx/runtime.h"
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

static jmp_buf exhausted;

_Noreturn void zx_error(const char *message, ...) {
  assert(strcmp(message, "too many image providers") == 0);
  longjmp(exhausted, 1);
}

static int load(void *host, int id, const unsigned char **bytes, size_t *size,
                const char **mime, int *revision) {
  *bytes = host;
  *size = 1;
  *mime = "image/test";
  *revision = id;
  return 1;
}

int main(void) {
  ZxRuntime *runtime = calloc(1, sizeof *runtime);
  ZxRuntime *other = calloc(1, sizeof *other);
  assert(runtime && other && ZX_IMAGE_PROVIDERS > 4);
  assert((int64_t)ZX_IMAGE_PROVIDERS * ZX_IMAGE_SPAN <= INT32_MAX);
  unsigned char hosts[ZX_IMAGE_PROVIDERS + 1];
  for (int i = 0; i < ZX_IMAGE_PROVIDERS; i++) {
    hosts[i] = (unsigned char)i;
    int base = zx_image_provider(runtime, load, NULL, &hosts[i]);
    assert(base == i * ZX_IMAGE_SPAN);
    assert(!zx_image_provider_for(runtime, base));
    const ZxImageProvider *provider = zx_image_provider_for(runtime, base + 1);
    assert(provider && provider->host == &hosts[i] && provider->load == load);
    const unsigned char *bytes;
    const char *mime;
    size_t size;
    int revision;
    assert(provider->load(provider->host, base + 1, &bytes, &size, &mime, &revision));
    assert(bytes == &hosts[i] && size == 1 && revision == base + 1);
    assert(strcmp(mime, "image/test") == 0);
    assert(zx_image_provider_for(runtime, base + ZX_IMAGE_SPAN - 1) == provider);
  }
  assert(!zx_image_provider_for(runtime, 0));
  assert(!zx_image_provider_for(runtime, -1));
  assert(!zx_image_provider_for(runtime, INT32_MIN));
  assert(!zx_image_provider_for(runtime, INT32_MAX));
  if (!setjmp(exhausted)) {
    zx_image_provider(runtime, load, NULL, &hosts[ZX_IMAGE_PROVIDERS]);
    assert(!"exhausted registration must fail");
  }
  const int released = 5 * ZX_IMAGE_SPAN + 1;
  zx_image_provider_close(runtime, &hosts[5]);
  assert(!zx_image_provider_for(runtime, released));
  assert(zx_image_provider(runtime, load, NULL, &hosts[ZX_IMAGE_PROVIDERS]) ==
         released - 1);
  assert(zx_image_provider_for(runtime, released)->host == &hosts[ZX_IMAGE_PROVIDERS]);
  assert(zx_image_provider(other, load, NULL, hosts) == 0);
  zx_image_provider_close(runtime, hosts);
  assert(!zx_image_provider_for(runtime, 1));
  assert(zx_image_provider_for(other, 1)->host == hosts);
  free(runtime);
  free(other);
  puts("PASS: all image-provider namespaces route independently, reject invalid "
       "handles, close, reuse and bound exhaustion");
  return 0;
}
