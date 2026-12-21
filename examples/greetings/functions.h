#include <stdio.h>

static double twice(double value) {
  return value * 2;
}

static void greet(const char *name) {
  printf("Hello, %s!", name);
}

static void describe(const char *name, int value) {
  greet(name);
  printf(" %d\n", (int)twice(value));
}
