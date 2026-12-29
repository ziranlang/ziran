/* C99 frontend package fixture: preprocessing, records, pointers and control flow. */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#define COUNT 5
#define SQUARE(x) ((x) * (x))
#if COUNT > 3
#define LABEL "many"
#else
#define LABEL "few"
#endif

struct point {
  int x;
  int y;
};

static int total(const struct point *points, int count) {
  int sum = 0;
  for (int i = 0; i < count; i++) {
    sum += SQUARE(points[i].x) + points[i].y;
  }
  return sum;
}

static const char *kind(int n) {
  switch (n % 3) {
  case 0:
    return "zero";
  case 1:
    return "one";
  default:
    return "two";
  }
}

/* Both names hash to the same initial slot as int. Replacing a cached
   name must preserve earlier tokens and the keyword for later headers. */
int main(void) {
  int word1383 = 17, word1464 = 25;
  if (word1383 + word1464 != 42) {
    return 1;
  }
  struct point points[COUNT];
  for (int i = 0; i < COUNT; i++) {
    points[i] = (struct point){i, 2 * i + 1};
  }
  char name[16];
  strcpy(name, LABEL);
  unsigned char wrapped = (unsigned char)260;
  printf("c99-frontend %s %d %u %s %zu\n", name, total(points, COUNT), wrapped,
         kind(total(points, COUNT)), strlen(name));
  /* An earlier call can unwind before any of these locals are in scope. */
  jmp_buf env;
  volatile int stage = 0;
  const int expected = points[3].y;
  switch (setjmp(env)) {
  case 0:
    stage = expected;
    longjmp(env, 0);
    break;
  case 1:
    if (stage != 7 || expected != 7) {
      return 1;
    }
    stage++;
    longjmp(env, 17);
    break;
  case 17:
    return stage != 8 || expected != 7 || points[3].y != 7;
  }
  return 2;
}
