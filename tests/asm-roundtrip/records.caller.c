#include <stdio.h>
#include "records.h"

int main(void) {
  unsigned x = getchar();
  unsigned index = getchar();
  Pair original = {x * 0.5f - 13.0f, 7.25f + x};
  Packet input = {x, 0x57, 0x8123u + 37 * x, 31.125f - x};
  Pair result = transform(original, x);
  Packet output = adjust(input, result);
  Packed bytes = {x + 3, 0.875f + x, x * 13};
  Packed merged = merge(bytes, output);
  if (sizeof(Packed) != 7 || bytes.tag != ((x + 3) & 255) ||
      bytes.weight != 0.875f + x || bytes.count != x * 13) {
    return 199;
  }
  if (sizeof(Pair) != 8 || sizeof(Packet) != 8 || original.x != x * 0.5f - 13.0f ||
      original.y != 7.25f + x || input.tag != x || input.guard != 0x57 ||
      input.weight != 31.125f - x || input.count != 0x8123u + 37 * x) {
    return 199;
  }
  if (index < 8) {
    return ((unsigned char *)&result)[index];
  }
  if (index < 16) {
    return ((unsigned char *)&output)[index - 8];
  }
  return ((unsigned char *)&merged)[index - 16];
}
