#ifndef ZIRAN_COMPILER_EMIT_H
#define ZIRAN_COMPILER_EMIT_H
#include "compiler.h"
#include <stdlib.h>
#include <string.h>

/* Instructions grow from the front and their operands from the back of a
 * single allocation owned by the function. Patches use instruction indices.
 * Neither an instruction nor an operand pointer survives the next emit. */
typedef struct {
  size_t capacity, used;
} CodeBuffer;

static inline uint32_t append_instruction(CodeBuffer *buffer, ZxFunction *fn,
                                          uint32_t op, const uint32_t *args,
                                          size_t count, int result, uint32_t reg) {
  if (count > UINT32_MAX - result || fn->length == UINT32_MAX ||
      count + result > (SIZE_MAX - buffer->used) / sizeof *args) {
    zx_error("function size overflow");
  }
  size_t size = (count + result) * sizeof *args, used = buffer->used + size;
  size_t n = (size_t)fn->length + 1;
  if (n > (SIZE_MAX - used) / sizeof *fn->code) {
    zx_error("function size overflow");
  }
  size_t need = n * sizeof *fn->code + used;
  if (need > buffer->capacity) {
    size_t capacity = buffer->capacity ? buffer->capacity : 128;
    while (capacity < need) {
      capacity = capacity <= SIZE_MAX / 2 ? capacity * 2 : need;
    }
    unsigned char *bytes = realloc(fn->code, capacity);
    if (!bytes) {
      zx_error("out of memory");
    }
    fn->code = (ZxInstruction *)bytes;
    fn->packed_operands = 1;
    if (buffer->used) {
      memmove(bytes + capacity - buffer->used, bytes + buffer->capacity - buffer->used,
              buffer->used);
    }
    uint32_t *end = (uint32_t *)(bytes + capacity);
    for (uint32_t i = 0; i < fn->length; i++) {
      end -= fn->code[i].count;
      fn->code[i].args = end;
    }
    buffer->capacity = capacity;
  }
  buffer->used = used;
  uint32_t *out = (uint32_t *)((unsigned char *)fn->code + buffer->capacity - used);
  if (result) {
    out[0] = reg;
  }
  if (count) {
    memcpy(out + result, args, count * sizeof *args);
  }
  uint32_t index = fn->length++;
  fn->code[index] = (ZxInstruction){op, (uint32_t)count + result, out};
  return index;
}
#endif
