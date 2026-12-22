/* In C, `flag ? NULL : pointer` has the type of the pointer. */
#include <stddef.h>
#include <stdio.h>

typedef double (*Operation)(void *, double);

static double add(void *context, double x) {
  (void)context;
  return x + 1;
}

static int use(Operation f) {
  return !f ? -1 : (int)f(NULL, 5);
}

static int first(const char *s) {
  return s ? s[0] : -1;
}

int main(int argc, char **argv) {
  (void)argv;
  int yes = argc < 100, no = !yes;
  char word[] = {(char)('a' + no), 0};
  void *any = word;
  int ok = use(no ? NULL : add) == 6 && use(no ? 0 : add) == 6 &&
           use(no ? add : NULL) == -1 && use(yes ? add : 0) == 6 &&
           use(yes ? NULL : add) == -1 && first(no ? NULL : word) == 'a' &&
           first(yes ? 0 : word) == -1 && first(no ? word : any) == 'a';
  printf("null choice: %s\n", ok ? "ok" : "wrong");
  return !ok;
}
