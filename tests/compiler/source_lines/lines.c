#include <stdio.h>
#include <stdlib.h>
static int divide(int a, int b) {
  return a / b;
}

int main(void) {
  printf("%d\n", divide(6, 2));
  int *p = NULL;
  printf("%d\n", divide(6, p == NULL ? 0 : 1));
  return 0;
}
