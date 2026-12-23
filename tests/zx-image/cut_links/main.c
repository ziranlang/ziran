/* A small engine for test.ts: functions that only their addresses reach. */
#include <stdint.h>

typedef int (*Function)(int);

__attribute__((export_name("zx_part_missing"))) void zx_part_missing(unsigned part) {
  (void)part;
  __builtin_trap();
}

static int twice(int x) {
  return 2 * x;
}

static int half(int x) {
  return x / 2;
}

static int unused(int x) {
  return x * x * x;
}

/* An address at an odd place, whose last byte the finished data leaves out. */
struct __attribute__((packed)) Odd {
  char kind;
  Function call;
};
static volatile struct Odd odd = {7, twice};
/* Numbers like those of the table, where nothing says that they are no addresses. */
static const volatile uint32_t numbers[] = {1281301, 1281302, 1281303, 1281304};

static Function volatile chosen;

/* Told apart from the other functions, but never called. */
__attribute__((export_name("is_unused"))) int is_unused(void) {
  return chosen == unused;
}

int all(Function a, Function b, Function c, int x) {
  chosen = b;
  int sum = a(x) + chosen(x);
  chosen = c;
  return sum + chosen(x);
}

__attribute__((export_name("run"))) int run(int x) {
  chosen = half;
  int sum = odd.call(x) + chosen(x);
  for (int i = 0; i < 4; i++) {
    sum += (int)(numbers[i] - 1281301) == i;
  }
  return sum;
}
