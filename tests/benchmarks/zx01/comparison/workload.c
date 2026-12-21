/* Shared algorithm, specialized by the runner before compilation. */
#define BENCH_CASE 0
#define BENCH_ROUNDS 20000

#ifndef __wasm__
#include <stdio.h>
#include <stdlib.h>
#endif

static unsigned values[256];

#ifdef __wasm__
__attribute__((import_module("env"), import_name("putchar"))) extern int putchar(int c);
__attribute__((import_module("env"), import_name("getchar"))) extern int getchar(void);

void hello(void) {
  const char *text = "Hello, world!\n";
  for (unsigned i = 0; text[i]; i++) {
    putchar((unsigned char)text[i]);
  }
}

unsigned input(void) {
  unsigned sum = 0;
  int c;
  while ((c = getchar()) != -1) {
    sum = (sum + (unsigned)c) & 65535u;
  }
  return sum;
}
#endif

static unsigned fib(unsigned n) {
  if (n < 2) {
    return n;
  }
  return fib(n - 1) + fib(n - 2);
}

unsigned workload(void) {
  unsigned rounds = BENCH_ROUNDS;
  unsigned sum = 0;
  double total = 0.0;
  const char *text = "portable ZX01";
  for (unsigned i = 0; i < rounds; i++) {
    if (BENCH_CASE == 1) {
      sum = (sum + ((i * 17u + 3u) & 65535u)) & 65535u;
    } else if (BENCH_CASE == 2) {
      total += (double)(i % 32u) * 0.125;
    } else if (BENCH_CASE == 3) {
      if (i % 3u == 0) {
        sum = (sum + i) & 65535u;
      } else {
        sum = (sum + 65536u - (i & 65535u)) & 65535u;
      }
    } else if (BENCH_CASE == 4) {
      sum = (sum + fib(10u + i % 3u)) & 65535u;
    } else if (BENCH_CASE == 5) {
      for (unsigned j = 0; j < 13; j++) {
        sum = (sum + (unsigned char)text[j]) & 65535u;
      }
    } else if (BENCH_CASE == 6) {
      values[i % 256u] = i & 65535u;
      sum = (sum + values[(i * 7u) % 256u]) & 65535u;
    }
  }
  if (BENCH_CASE == 2) {
    return (unsigned)(total * 8.0);
  }
  return sum;
}

#ifndef __wasm__
int main(void) {
  if (BENCH_CASE == 0) {
    puts("Hello, world!");
  } else if (BENCH_CASE == 7) {
    unsigned sum = 0;
    int c;
    while ((c = getchar()) != EOF) {
      sum = (sum + (unsigned)c) & 65535u;
    }
    printf("%u\n", sum);
  } else if (BENCH_CASE == 8) {
    unsigned sum = 0;
    for (unsigned i = 0; i < BENCH_ROUNDS; i++) {
      unsigned *p = malloc(256 * sizeof(unsigned));
      if (!p) {
        return 2;
      }
      for (unsigned j = 0; j < 256; j++) {
        p[j] = (i + j) & 65535u;
      }
      for (unsigned j = 0; j < 256; j++) {
        sum = (sum + p[j]) & 65535u;
      }
      free(p);
    }
    printf("%u\n", sum);
  } else {
    printf("%u\n", workload());
  }
  return 0;
}
#endif
