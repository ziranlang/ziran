/* Calls from a general function into number-only ones, directly and through
   pointers, with every C argument width. The last line stops in a named one. */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
  char tag[3];
  short order;
  double weight;
  char end;
} Item;

static int by_order(const void *a, const void *b) {
  int x = ((const Item *)a)->order, y = ((const Item *)b)->order;
  return x < y ? -1 : x > y;
}

static double mixed(signed char a, unsigned b, long long c, float d, bool e) {
  return a + b * 2.0 + (double)c + d + e;
}

static long long wide(long long x) {
  return -x;
}

static void store(int *to, unsigned char value) {
  *to = value;
}

static bool negative(int x) {
  return x < 0;
}

static int apply(int (*f)(int, int), int x) {
  return f(-4, x);
}

static int divide(int a, int b) {
  return a / b;
}

int main(void) {
  Item items[50];
  for (int i = 0; i < 50; i++) {
    short order = (short)(i * 7919 % 101 - 50);
    items[i] = (Item){.order = order, .weight = order * 2.0, .end = (char)order};
    items[i].tag[2] = (char)(order + 1);
  }
  qsort(items, 50, sizeof *items, by_order);
  for (int i = 0; i < 50; i++) {
    short order = items[i].order;
    assert(!i || items[i - 1].order <= order);
    assert(items[i].weight == order * 2.0 && items[i].end == (char)order);
    assert(items[i].tag[2] == (char)(order + 1));
  }
  double (*through)(signed char, unsigned, long long, float, bool) = mixed;
  assert(mixed(-3, 4000000000u, -5, 0.5f, true) == 7999999993.5);
  assert(through(-3, 4000000000u, -5, 0.5f, true) == 7999999993.5);
  assert(wide(1LL << 60) == -(1LL << 60));
  int stored = 0;
  store(&stored, (unsigned char)511);
  assert(stored == 255 && negative(-1) && !negative(1));
  assert(apply(divide, -2) == 2);
  printf("callbacks ok\n");
  return apply(divide, stored - 255);
}
