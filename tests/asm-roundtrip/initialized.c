#include "zx/memory.h"

extern const unsigned char zx_image[];
extern const uint64_t zx_image_size;
void zx_native_bind(ZxRuntime *);

static inline uintptr_t native_stack(void) {
  uintptr_t sp;
#if defined(__x86_64__)
  __asm__ volatile("mov %%rsp, %0" : "=r"(sp) : : "memory");
#else
  __asm__ volatile("mov %0, sp" : "=r"(sp) : : "memory");
#endif
  return sp;
}

int main(void) {
  ZxRuntime runtime = {0};
  zx_load(&runtime, zx_image, zx_image_size);
  zx_native_bind(&runtime);
  zx_initialize(&runtime);
  if (MAIN_INDEX >= runtime.program.function_count) {
    __builtin_trap();
  }
  ZxFunction *body = &runtime.program.functions[MAIN_INDEX];
  if (!body->native || body->native == zx_interpret) {
    __builtin_trap();
  }
  zx_memory_stack_start(&runtime.memory);
  uint32_t stack = runtime.memory.stack;
  uintptr_t sp = native_stack();
  ZxValue result = zx_call_direct(&runtime, MAIN_INDEX, NULL, 0);
  if (native_stack() != sp || runtime.memory.stack != stack ||
      result.type != ZX_NUMBER ||
      !(result.number >= INT32_MIN && result.number <= UINT32_MAX) ||
      result.number != (int64_t)result.number) {
    __builtin_trap();
  }
  zx_dispose(&runtime);
  /* The tagged value can hold a signed int or the unsigned bits of i32.
     Convert through a type that represents both before taking the exit byte. */
  return (uint8_t)(int64_t)result.number;
}
