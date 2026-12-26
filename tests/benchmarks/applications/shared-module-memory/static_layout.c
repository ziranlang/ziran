/* Untimed check for a linked ZX image inside a read-only executable segment. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
  assert(argc == 4);
  int file = open(argv[1], O_RDONLY);
  struct stat info;
  assert(file >= 0 && !fstat(file, &info) && info.st_size > 0);
  size_t offset = strtoull(argv[2], NULL, 0);
  size_t size = strtoull(argv[3], NULL, 0);
  assert(offset < (size_t)info.st_size && size <= (size_t)info.st_size - offset);
  const unsigned char *base = mmap(NULL, info.st_size, PROT_READ, MAP_PRIVATE, file, 0);
  assert(base != MAP_FAILED && !close(file));
  const unsigned char *image = base + offset;
  ZxRuntime view = {0}, copy = {0};
  ZxImageLayout layout;
  zx_load_static(&view, image, size);
  zx_load_with_layout(&copy, image, size, &layout);
  assert(view.program.resource_count == copy.program.resource_count);
  assert(view.program.resource_count == view.program.borrowed_resources);
  assert(!copy.program.borrowed_resources && !view.program.reader);
  size_t total = 0;
  for (uint32_t i = 0; i < view.program.resource_count; i++) {
    const ZxResource *a = &view.program.resources[i], *b = &copy.program.resources[i];
    assert(a->bytes == image + layout.resource_payloads[i]);
    assert(a->bytes != b->bytes && a->length == b->length);
    assert(!memcmp(a->bytes, b->bytes, a->length));
    total += a->length;
  }
  printf("%u resources, %zu payload bytes, %zu image bytes\n",
         view.program.resource_count, total, size);
  free(layout.module_offsets);
  free(layout.function_offsets);
  free(layout.resource_payloads);
  zx_dispose(&copy);
  zx_dispose(&view);
  assert(!munmap((void *)base, info.st_size));
  return 0;
}
