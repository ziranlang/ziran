#include <stdio.h>
#include <stdlib.h>
static void bye(void) {
  puts("handler");
}
static int failures(int n) {
  return n * 3;
}
int main(void) {
  atexit(bye);
  if (failures(0)) {
    return 9;
  }
  puts("computed");
  return failures(1);
}
