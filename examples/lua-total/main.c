#include <stdio.h>

int main(void) {
  int values[] = {2, 3, 5};
  const char *letters[] = {"a", "b"};
  int sum = 0;
  for (int i = 0; i < sizeof values / sizeof values[0]; i++) {
    sum += values[i];
  }
  printf("sum: %d\n", sum);
  printf("count: %d\n", (int)(sizeof letters / sizeof letters[0]));
  return 0;
}
