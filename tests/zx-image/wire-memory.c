/* Saved-image memory schema consumer; assertions execute on each runner. */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
  int32_t *numbers = calloc(4, sizeof *numbers);
  assert(numbers && numbers[0] == 0 && numbers[3] == 0);
  numbers[0] = 43;
  numbers[1] = -17;
  int32_t *copy = malloc(4 * sizeof *copy);
  memcpy(copy, numbers, 4 * sizeof *copy);
  assert(copy[0] == 43 && copy[1] == -17);
  assert(memcmp(copy, numbers, 4 * sizeof *copy) == 0);
  numbers = realloc(numbers, 8 * sizeof *numbers);
  assert(numbers && numbers[0] == 43 && numbers[1] == -17);
  memset(numbers + 4, 0, 4 * sizeof *numbers);
  assert(numbers[7] == 0);
  free(copy);
  free(numbers);
  return 0;
}
