#include <stdio.h>
static int depth;
int main(void) {
  if (depth++ < 2) {
    int inner = main();
    printf("%d\n", inner);
    return inner + 1;
  }
  return 1;
}
