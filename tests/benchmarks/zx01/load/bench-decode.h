/* Read common operands directly into the consumer's slots. The other shapes
   use the reference codec. Both paths enforce shortest-width encoding. */
#include "packed.h"

typedef struct {
  uint32_t local[10], *words, *args, op, type, count;
} BenchInstruction;

static inline ZxpStatus bench_decode(const unsigned char *p, size_t length,
                                     BenchInstruction *item, size_t capacity,
                                     size_t *used) {
  *used = 0;
  if (length < 2) {
    return ZXP_TRUNCATED_HEADER;
  }
  unsigned h = p[0] | (unsigned)p[1] << 8;
  unsigned n = h >> 14;
  unsigned width = (h >> 12) & 3;
  if (n < 3 && width < 2) {
    size_t size = 2 + (n << width);
    if (size > length) {
      return ZXP_TRUNCATED_OPERANDS;
    }
    if (capacity <= n) {
      return ZXP_OUTPUT_FULL;
    }
    uint32_t *a = item->words;
    if (width == 0) {
      if (n) {
        a[0] = p[2];
      }
      if (n == 2) {
        a[1] = p[3];
      }
    } else {
      if (!n || !(p[3] | (n == 2 ? p[5] : 0))) {
        return ZXP_NONCANONICAL_WIDTH;
      }
      a[0] = p[2] | (uint32_t)p[3] << 8;
      if (n == 2) {
        a[1] = p[4] | (uint32_t)p[5] << 8;
      }
    }
    item->op = h & 127;
    item->type = (h >> 7) & 31;
    item->count = n;
    item->args = a;
    *used = size;
    return ZXP_OK;
  }
  size_t written;
  ZxpStatus status = zxp_decode_one(p, length, used, item->words, capacity, &written);
  if (status != ZXP_OK) {
    return status;
  }
  uint32_t header = item->words[0];
  item->op = header & 255;
  item->type = (header >> 8) & 255;
  item->count = header >> 16;
  item->args = item->words + 1;
  if (item->count == ZXP_EXTENDED_COUNT) {
    item->count = *item->args++;
  }
  return ZXP_OK;
}
