#ifndef DATABASE_BENCH_H
#define DATABASE_BENCH_H

/* Each test prints its name, the number of its steps, a sum over everything it read and
 * its time in microseconds. The sums of the native program and the app must be equal.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static uint64_t bench_sum;
static struct timeval bench_begin;

static inline void bench_start(void) {
  bench_sum = 14695981039346656037u;
  gettimeofday(&bench_begin, NULL);
}

static inline void bench_add(uint64_t value) {
  bench_sum = (bench_sum ^ value) * 1099511628211u;
}

static inline void bench_real(double value) {
  uint64_t bits;
  memcpy(&bits, &value, sizeof bits);
  bench_add(bits);
}

/* The size and both ends of a text are enough to see that it arrived. */
static inline void bench_text(const char *text, size_t size) {
  bench_add(size);
  if (size) {
    bench_add((unsigned char)text[0] | (uint64_t)(unsigned char)text[size - 1] << 8);
  }
}

static inline void bench_end(const char *name, int steps) {
  struct timeval now;
  gettimeofday(&now, NULL);
  int64_t spent = (int64_t)(now.tv_sec - bench_begin.tv_sec) * 1000000 +
                  (now.tv_usec - bench_begin.tv_usec);
  printf("%s\t%d\t%016llx\t%lld\n", name, steps, (unsigned long long)bench_sum,
         (long long)spent);
}

static inline void bench_fail(const char *what, const char *why) {
  fprintf(stderr, "%s failed: %s\n", what, why ? why : "");
  exit(1);
}

/* Ask for the message only after an error, as programs do. */
#define bench_need(ok, what, why)                                                      \
  do {                                                                                 \
    if (!(ok)) {                                                                       \
      bench_fail(what, why);                                                           \
    }                                                                                  \
  } while (0)

/* COUNT texts of at most 31 bytes, so that no test spends its time on making them. */
typedef struct BenchText {
  char text[32];
  int size;
} BenchText;

static inline BenchText *bench_texts(const char *format, int count) {
  BenchText *list = malloc((size_t)count * sizeof *list);
  bench_need(list != NULL, "malloc", "");
  for (int i = 0; i < count; i++) {
    list[i].size = snprintf(list[i].text, sizeof list[i].text, format, i);
  }
  return list;
}
#endif
