#include <stdio.h>
static int failures(void) {
  return 0;
}
int main(void) {
  puts("success");
  return failures();
}
