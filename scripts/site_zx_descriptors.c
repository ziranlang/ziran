/* Emit the public reader's record boundaries for the SDK example diagrams. */
#include "descriptors.h"
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 4) {
    return 2;
  }
  size_t length = strtoul(argv[1], NULL, 10);
  uint32_t revision = strtoul(argv[2], NULL, 10);
  uint32_t texts = strtoul(argv[3], NULL, 10);
  unsigned char *bytes = malloc(length);
  if (!bytes || fread(bytes, 1, length, stdin) != length) {
    free(bytes);
    return 2;
  }
  ZxDescriptors table;
  int ok = zx_descriptors_read(&table, bytes, length, 0, revision, texts) &&
           table.at == length;
  if (ok) {
    for (uint32_t i = 0; i < table.count; ++i) {
      printf("%u\n", (unsigned)table.starts[i]);
    }
  }
  zx_descriptors_dispose(&table);
  free(bytes);
  return ok ? 0 : 1;
}
