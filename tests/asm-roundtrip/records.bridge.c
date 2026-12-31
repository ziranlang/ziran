#include "records.h"
#include "zx/memory.h"

extern const unsigned char zx_image[];
extern const uint64_t zx_image_size;
void zx_native_bind(ZxRuntime *);
int caller(void);

static ZxRuntime runtime;

/* ZX's C99 frontend passes these float-containing records as byte copies in
 * linear memory, with an explicit result address. The native C ABI boundary
 * is between the separately compiled caller and this marshalling code. */
static void invoke(unsigned id, unsigned out, unsigned in, unsigned last) {
  ZxFunction *fn = &runtime.program.functions[id];
  if (!fn->native || fn->native == zx_interpret || fn->arity != 3) {
    __builtin_trap();
  }
  ZxValue args[] = {zx_number(out), zx_number(in), zx_number(last)};
  unsigned stack = runtime.memory.stack;
  zx_call_direct(&runtime, id, args, 3);
  if (runtime.memory.stack != stack) {
    __builtin_trap();
  }
}

Pair transform(Pair point, unsigned seed) {
  ZxMemory *m = &runtime.memory;
  unsigned at = zx_memory_stack_enter(m, 16);
  memcpy(m->base + at, &point, sizeof point);
  invoke(TRANSFORM, at + 8, at, seed);
  Pair result;
  memcpy(&result, m->base + at + 8, sizeof result);
  zx_memory_stack_leave(m, 16);
  return result;
}

Packet adjust(Packet packet, Pair point) {
  ZxMemory *m = &runtime.memory;
  unsigned at = zx_memory_stack_enter(m, 32);
  memcpy(m->base + at, &point, sizeof point);
  memcpy(m->base + at + 8, &packet, sizeof packet);
  invoke(ADJUST, at + 24, at + 8, at);
  Packet result;
  memcpy(&result, m->base + at + 24, sizeof result);
  zx_memory_stack_leave(m, 32);
  return result;
}

Packed merge(Packed bytes, Packet other) {
  ZxMemory *m = &runtime.memory;
  unsigned at = zx_memory_stack_enter(m, 32);
  memcpy(m->base + at, &other, sizeof other);
  memcpy(m->base + at + 8, &bytes, sizeof bytes);
  memset(m->base + at + 16, 0x5a, 16);
  invoke(MERGE, at + 18, at + 8, at);
  Packed result;
  memcpy(&result, m->base + at + 18, sizeof result);
  if (m->base[at + 15] || m->base[at + 17] != 0x5a || m->base[at + 25] != 0x5a) {
    __builtin_trap();
  }
  zx_memory_stack_leave(m, 32);
  return result;
}

int main(void) {
  zx_load(&runtime, zx_image, zx_image_size);
  zx_native_bind(&runtime);
  zx_initialize(&runtime);
  zx_memory_stack_start(&runtime.memory);
  unsigned stack = runtime.memory.stack;
  int status = caller();
  if (runtime.memory.stack != stack) {
    __builtin_trap();
  }
  zx_dispose(&runtime);
  return status;
}
