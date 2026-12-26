#define BENCH_ROUNDS 20000
__attribute__((import_module("env"), import_name("putchar"))) extern int putchar(int c);

void xorshift(void) {
  unsigned x = 1, sum = 0;
  for (unsigned i = 0; i < BENCH_ROUNDS; i++) {
    x = (x ^ (x << 7)) & 65535u;
    x = (x ^ (x >> 9)) & 65535u;
    x = (x ^ (x << 8)) & 65535u;
    sum = (sum + x + i) & 65535u;
  }
  unsigned result = (x << 16) | sum;
  for (int shift = 28; shift >= 0; shift -= 4) {
    putchar("0123456789abcdef"[(result >> shift) & 15u]);
  }
  putchar(10);
}
