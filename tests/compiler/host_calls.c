/* Functions of numbers that call a native function or a function value. host_calls.py
 * compares the compiled program with the interpreted one and with a native compiler,
 * and looks for the calls in the compiled code. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !__STDC_HOSTED__ /* An app, not the native compiler. */
#include <zx.h>
#endif

typedef void (*Event)(int, const char *);
typedef double (*Measure)(double, float, int, _Bool);
typedef _Bool (*Check)(unsigned);
typedef int64_t (*Wide)(int64_t, int); /* Not with typed calls: pairs of numbers. */

typedef struct {
  Event event;
  Measure measure;
  Check check;
  Wide wide;
  void (*plain)(void);
  int calls;
} Table;

static int64_t total;
static Table *current;

static void add(int n, const char *text) {
  total = total * 31 + n + (int64_t)strlen(text);
}

static void replace(int n, const char *text) {
  current->event = add; /* While the call through the same place runs. */
  total ^= (int64_t)n << 33;
}

static void again(int n, const char *text) {
  current->calls++;
  if (n) {
    current->event(n - 1, text);
  }
}

static void bump(void) {
  total++;
}

static double mix(double d, float f, int i, _Bool b) {
  return d * 2 + f + i * (b ? 1 : 1000);
}

static _Bool big(unsigned n) {
  return n > 0x80000000u;
}

static int64_t shift(int64_t n, int by) {
  return n << by;
}

static void send(Table *t, int n, const char *text) {
  t->event(n, text);
}

static void send_twice(Table *t, int n, const char *text) {
  t->event(n, text);
  t->event(n + 1, text + 1);
}

static void send_plain(Table *t) {
  t->plain();
}

static void send_many(Table *t, int count) {
  for (int i = 0; i < count; i++) {
    if (i % 3) {
      t->event(i, i & 1 ? "odd" : "even");
    } else {
      t->plain();
    }
  }
}

static double send_measure(Table *t, int n) {
  return t->measure(n * 0.5, 0.25f, -n, n & 1);
}

static int send_check(Table *t, unsigned n) {
  return t->check(n) ? 10 : t->check(~n) ? 20 : 30;
}

static int64_t send_wide(Table *t, int64_t n) {
  return t->wide(n, 7) + 1;
}

/* The result of one call is an argument of the next one. */
static double send_chain(Table *t, int count) {
  double sum = 0;
  for (int i = 0; i < count; i++) {
    sum = t->measure(sum / 4, (float)i, t->check((unsigned)i << 24) ? i : -i, i > 5);
  }
  return sum;
}

#if !__STDC_HOSTED__
static double now(void) {
  return zxv_as_number(zxv_call0(zxv_native("time.monotonicMilliseconds")));
}

static int later(int rounds) {
  double first = now(), last = first;
  for (int i = 0; i < rounds; i++) {
    double next = now();
    if (next < last) {
      return 0;
    }
    last = next;
  }
  return last >= first && first > 0;
}
#else
static int later(int rounds) {
  return rounds > 0;
}
#endif

int main(int count, char **words) {
  Table *t = calloc(1, sizeof *t);
  current = t;
  t->event = add;
  t->measure = mix;
  t->check = big;
  t->wide = shift;
  t->plain = bump;
  send(t, 5, "five");
  send_twice(t, 6, "six");
  send_plain(t);
  send_many(t, 1000);
  printf("%lld\n", (long long)total);
  printf("%.3f %.3f\n", send_measure(t, 3), send_measure(t, -4));
  printf("%d %d %d\n", send_check(t, 1), send_check(t, 0xf0000000u),
         send_check(t, 0x7fffffffu));
  printf("%lld\n", (long long)send_wide(t, INT64_C(0x123456789abcd)));
  printf("%.6f\n", send_chain(t, 200));
  t->event = replace;
  send(t, 1, "first");
  send(t, 1, "second");
  printf("%lld\n", (long long)total);
  t->event = again;
  send(t, 200, "deep");
  printf("%d\n", t->calls);
  printf("%d\n", later(20000));
  if (!strcmp(words[count - 1], "none")) {
    t->event = NULL;
    send(t, 1, "none");
  }
  free(t);
  return 0;
}
