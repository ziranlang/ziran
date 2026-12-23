/* Typed words, C memory and its limits. The last call reads outside the program's
   memory and ends it with an error. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t sieve[5000];
static double left[400], right[400], product[400];

static int fib(int n) {
  return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

static int primes(int n) {
  int count = 0;
  memset(sieve, 1, sizeof sieve);
  for (int i = 2; i < n; i++) {
    if (sieve[i]) {
      count++;
      for (int j = i + i; j < n; j += i) {
        sieve[j] = 0;
      }
    }
  }
  return count;
}

static uint32_t mix(int n) {
  uint32_t hash = 2166136261u;
  for (int i = 0; i < n; i++) {
    hash ^= (uint32_t)i & 255u;
    hash *= 16777619u;
    hash = (hash << 13) | (hash >> 19);
  }
  return hash;
}

static double matrix(int n) {
  double sum = 0;
  for (int i = 0; i < n * n; i++) {
    left[i] = i % 7;
    right[i] = i % 5;
  }
  for (int i = 0; i < n; i++) {
    for (int k = 0; k < n; k++) {
      for (int j = 0; j < n; j++) {
        product[i * n + j] += left[i * n + k] * right[k * n + j];
      }
    }
  }
  for (int i = 0; i < n * n; i++) {
    sum += product[i];
  }
  return sum;
}

static int64_t wide(int n) {
  int64_t value = 1;
  for (int i = 1; i < n; i++) {
    value = value * 1103515245 + i / 3 - (value >> 7) % 1000;
  }
  return value;
}

static float single(int n) {
  float sum = 0;
  for (int i = 1; i < n; i++) {
    sum += 1.0f / (float)i;
  }
  return sum;
}

static int down(int n, int stop) {
  char room[16];
  memset(room, n, sizeof room);
  return n == stop ? room[3] : down(n + 1, stop) + 1;
}

static int sum(const int *from, int n) {
  int total = 0;
  for (int i = 0; i < n; i++) {
    total += from[i];
  }
  return total;
}

int main(void) {
  int numbers[100];
  for (int i = 0; i < 100; i++) {
    numbers[i] = i;
  }
  printf("%d %d %u %.1f\n", fib(15), primes(5000), (unsigned)mix(3000), matrix(20));
  printf("%lld %.6f %d %d\n", (long long)wide(500), single(1000), down(0, 200),
         sum(numbers, 100));
  fflush(stdout);
  return sum(numbers + 100000000, 100);
}
