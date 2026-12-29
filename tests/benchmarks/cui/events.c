/* Queue an input and a selection per field, then apply them in layout order.
   Includes allocation, lookup and cleanup. Text conversion is independent. */
#include "changes.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* The linked event queue in CUI 85c3b07. */
typedef struct Event {
  struct Event *next;
  uint32_t id;
  char *text;
  int anchor, caret;
  bool activated;
} Event;

static Event *lookup(Event **head, uint32_t id, bool create) {
  for (Event *c = *head; c; c = c->next) {
    if (c->id == id) {
      return c;
    }
  }
  if (!create) {
    return NULL;
  }
  Event *c = calloc(1, sizeof *c);
  assert(c);
  c->id = id;
  c->anchor = c->caret = -1;
  c->next = *head;
  *head = c;
  return c;
}

static uint32_t ids[2048];

static int original(int count) {
  Event *head = NULL;
  for (int i = 0; i < count; i++) {
    lookup(&head, ids[i], true)->anchor = i;
  }
  for (int i = 0; i < count; i++) {
    lookup(&head, ids[i], true)->caret = i + 1;
  }
  int sum = 0;
  for (int i = 0; i < count * 2; i++) {
    Event *c = lookup(&head, ids[i], false);
    if (c) {
      sum += c->anchor + c->caret;
    }
  }
  while (head) {
    Event *c = head;
    head = c->next;
    free(c->text);
    free(c);
  }
  return sum;
}

static int indexed(int count) {
  static CuiChanges batch;
  for (int i = 0; i < count; i++) {
    zx_cui_change(&batch, ids[i], true)->anchor = i;
  }
  for (int i = 0; i < count; i++) {
    zx_cui_change(&batch, ids[i], true)->caret = i + 1;
  }
  int sum = 0;
  for (int i = 0; i < count * 2; i++) {
    CuiChange *c = zx_cui_change(&batch, ids[i], false);
    if (c) {
      sum += c->anchor + c->caret;
    }
  }
  zx_cui_changes_clear(&batch);
  return sum;
}

static double measure(int (*fn)(int), int count) {
  int repeats = 8192 / count;
  struct timespec a, b;
  clock_gettime(CLOCK_MONOTONIC, &a);
  for (int i = 0; i < repeats; i++) {
    assert(fn(count) == count * count);
  }
  clock_gettime(CLOCK_MONOTONIC, &b);
  return (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) * 1e-6;
}

static int compare(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

int main(void) {
  /* Mix the low bits as real widget identifiers do, allowing collisions. */
  for (uint32_t i = 0; i < 2048; i++) {
    uint32_t v = i * 2654435761u;
    ids[i] = v ^ (v >> 16);
  }
  for (int n = 1; n <= 1024; n *= 4) {
    double old[9], now[9];
    for (int i = 0; i < 9; i++) {
      if (!(i % 2)) {
        old[i] = measure(original, n);
      }
      now[i] = measure(indexed, n);
      if (i % 2) {
        old[i] = measure(original, n);
      }
    }
    qsort(now, 9, sizeof *now, compare);
    qsort(old, 9, sizeof *old, compare);
    printf("%4d fields x %4d: %.6f -> %.6f ms (%.2fx)\n", n, 8192 / n, old[4], now[4],
           old[4] / now[4]);
  }
}
