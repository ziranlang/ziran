/* Standalone C99 caller. No ZX, GLib or spreadsheet engine. */
#include "../../modules/formula/axis.h"
#include "../../modules/formula/decimal.h"
#include <assert.h>
#include <string.h>

int main(void) {
  char pattern[66];
  int minimum, maximum;
  for (int digits = 1; digits <= 30; digits++) {
    for (int required = 0; required <= digits; required++) {
      assert(
          formula_decimal_pattern(pattern, sizeof pattern, 30, required, digits, true));
      assert(formula_decimal_places(pattern, 30, &minimum, &maximum));
      assert(minimum == required && maximum == digits);
    }
  }
  assert(formula_decimal_pattern(pattern, 10, 1, 2, 3, true));
  assert(strcmp(pattern, "#,##0.00#") == 0);
  assert(!formula_decimal_pattern(pattern, 9, 1, 2, 3, true));
  assert(!formula_decimal_pattern(pattern, 10, 1, 3, 2, true));
  assert(!formula_decimal_places("0.#%", 30, &minimum, &maximum));
  assert(!formula_decimal_places("0.0.0", 30, &minimum, &maximum));
  assert(!formula_decimal_places("0.###", 2, &minimum, &maximum));
  /* Compare the interval operation against enumerating every surviving cell. */
  for (int first = 0; first < 10; first++) {
    for (int last = 0; last < 10; last++) {
      for (int start = 0; start < 10; start++) {
        for (int delta = -5; delta <= 5; delta++) {
          int low = -1, high = -1;
          for (int pos = first;; pos += first < last ? 1 : -1) {
            if (pos < start || pos >= start - delta) {
              high = pos < start ? pos : pos + delta;
              if (low < 0) {
                low = high;
              }
            }
            if (pos == last) {
              break;
            }
          }
          int a = first, b = last;
          assert(formula_shift_interval(&a, &b, start, delta) == (low >= 0));
          assert(low < 0 || (a == low && b == high));
        }
      }
    }
  }
  return 0;
}
