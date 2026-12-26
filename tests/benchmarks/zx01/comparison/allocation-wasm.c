/* Freestanding Wasm has no libc heap. Allocate one guest stack frame per round. */
#define BENCH_ROUNDS 20000

__attribute__((noinline)) static unsigned batch(unsigned i, unsigned sum) {
  unsigned values[256];
  for (unsigned j = 0; j < 256; j++) {
    values[j] = (i + j) & 65535u;
  }
  for (unsigned j = 0; j < 256; j++) {
    sum = (sum + values[j]) & 65535u;
  }
  return sum;
}

unsigned workload(void) {
  unsigned sum = 0;
  for (unsigned i = 0; i < BENCH_ROUNDS; i++) {
    sum = batch(i, sum);
  }
  return sum;
}
