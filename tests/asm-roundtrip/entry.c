#include <stdint.h>
#include <stddef.h>

/* Native ABI prefix from src/zx/runtime.h. The C lowering uses slot zero's
 * word as its static arena address. These fixtures have zero-initialized BSS. */
typedef struct {
  int type;
  uint64_t word;
} Value;

typedef struct {
  unsigned char *base;
  uint32_t stack, stack_limit, stack_bytes, size;
  unsigned char *ref_grains;
  Value **globals;
} Memory;

static unsigned char bytes[2 << 20] __attribute__((aligned(16)));
static unsigned char grains[sizeof bytes / 64];
static Value slots[SLOTS] = {{-20, 4096}};
static Value *modules[] = {slots};
static Memory memory = {bytes,        sizeof bytes, (1 << 20) + 1024, 1 << 20,
                        sizeof bytes, grains,       modules};
extern int generated_main(unsigned, Memory *, void *) __asm__(BODY);

int main(void) {
  int result = generated_main(128, &memory, 0);
  if (memory.stack != sizeof bytes) {
    __builtin_trap();
  }
  return result;
}

void *memset(void *dest, int value, size_t count) {
  unsigned char *p = dest;
  while (count--) {
    *p++ = (unsigned char)value;
  }
  return dest;
}

float truncf(float value) {
  union {
    float number;
    uint32_t bits;
  } x = {value};

  int exponent = (int)((x.bits >> 23) & 255) - 127;
  if (exponent < 0) {
    x.bits &= UINT32_C(1) << 31;
  } else if (exponent < 23) {
    x.bits &= ~((UINT32_C(1) << (23 - exponent)) - 1);
  }
  return x.number;
}

double trunc(double value) {
  union {
    double number;
    uint64_t bits;
  } x = {value};

  int exponent = (int)((x.bits >> 52) & 2047) - 1023;
  if (exponent < 0) {
    x.bits &= UINT64_C(1) << 63;
  } else if (exponent < 52) {
    x.bits &= ~((UINT64_C(1) << (52 - exponent)) - 1);
  }
  return x.number;
}

/* Any unexpected runtime operation (including guest abort or exhausting
 * the preallocated stack) must terminate the run. */
_Noreturn void zx_ir_typed_failure(void *memory, void *trace, unsigned reason,
                                   unsigned line, unsigned function) {
  __builtin_trap();
}

_Noreturn unsigned zx_ir_memory(Memory *m, unsigned op, unsigned a, unsigned b,
                                unsigned c) {
  __builtin_trap();
}

uint64_t zx_ir_typed_call(Memory *m, unsigned id, unsigned caller, unsigned line, ...) {
#ifdef INPUT_ID
  extern int getchar(void);
  if (id == INPUT_ID) {
    return (uint32_t)getchar();
  }
#endif
  __builtin_trap();
}
