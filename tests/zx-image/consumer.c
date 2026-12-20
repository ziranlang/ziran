/* A host of libzx.a: no compiler, provider registry, display or file loader. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static int released;

static void release(const unsigned char *bytes, size_t size) {
  ++released;
  assert(munmap((void *)bytes, size) == 0);
}

static void execute(ZxRuntime *r, const char *probe) {
  zx_initialize(r);
  if (r->program.entry >= 0) {
    ZxValue fn = *zx_global(r, r->program.root, (uint32_t)r->program.entry);
    zx_call(r, fn, NULL, 0);
  }
  if (probe) {
    char *module =
        zx_to_utf8(r, r->program.strings[r->program.modules[r->program.root].id]);
    ZxValue fn = zx_export(r, module, "probe");
    free(module);
    ZxValue result = zx_call(r, fn, NULL, 0);
    assert(result.type == ZX_NUMBER && result.number == 43);
  }
}

int main(int argc, char **argv) {
  assert(argc >= 3);
  FILE *in = fopen(argv[1], "rb");
  assert(in && !fseek(in, 0, SEEK_END));
  long length = ftell(in);
  assert(length >= 0 && !fseek(in, 0, SEEK_SET));
  /* An empty file is a malformed image; the mapping itself needs one byte. */
  size_t size = (size_t)length, mapped = size ? size : 1;
  unsigned char *bytes =
      mmap(NULL, mapped, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  assert(bytes != MAP_FAILED && fread(bytes, 1, size, in) == size);
  assert(!fclose(in));
  ZxRuntime r = {0};
  char message[256];
  int valid = zx_protected_load(&r, bytes, size, message, sizeof message);
  if (!strcmp(argv[2], "invalid")) {
    assert(!valid);
    zx_dispose(&r);
    assert(!munmap(bytes, mapped));
    return 0;
  }
  assert(valid && zx_image_is_current(bytes, size));
  execute(&r, argc > 3 ? argv[3] : NULL);
  zx_dispose(&r);
  /* Every short prefix must be classified without reading outside it. */
  assert(!zx_image_is_current(NULL, 0));
  for (size_t n = 0; n < ZX_IMAGE_HEADER_SIZE; ++n) {
    unsigned char *prefix = malloc(n ? n : 1);
    memcpy(prefix, bytes, n);
    assert(!zx_image_is_current(prefix, n));
    free(prefix);
  }
  /* Lazy decode borrows the host's buffer, including through disposal. */
  memset(&r, 0, sizeof r);
  zx_load_resident(&r, bytes, size, NULL);
  execute(&r, argc > 3 ? argv[3] : NULL);
  zx_dispose(&r);
  assert(bytes[0] == 'Z');
  if (size <= 1024) {
    static unsigned char storage[1024];
    memcpy(storage, bytes, size);
    memset(&r, 0, sizeof r);
    zx_load_resident(&r, storage, size, NULL);
    execute(&r, argc > 3 ? argv[3] : NULL);
    zx_dispose(&r);
    assert(storage[0] == 'Z');
  }
  /* A host may instead explicitly transfer ownership of that mapping. */
  memset(&r, 0, sizeof r);
  zx_load_resident(&r, bytes, size, NULL);
  r.program.release_image = release;
  execute(&r, argc > 3 ? argv[3] : NULL);
  zx_dispose(&r);
  assert(released == 1);
  zx_dispose(&r);
  assert(released == 1);
  /* A rejected owned buffer also releases exactly once during cleanup. */
  bytes = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  assert(bytes != MAP_FAILED);
  memset(&r, 0, sizeof r);
  r.program.mapped = bytes;
  r.program.mapped_size = size;
  r.program.release_image = release;
  assert(!zx_protected_load(&r, bytes, size, message, sizeof message));
  zx_dispose(&r);
  assert(released == 2);
  return 0;
}
