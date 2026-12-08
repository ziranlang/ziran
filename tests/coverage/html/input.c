#include "../../../src/ui/text_input.h"
#include "../../../src/ui/range.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Exercise Ziran's native editor, never the host browser's HTML implementation. */
int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  TextInput input = {0};
  int pass = 0;
  if (!strcmp(argv[1], "maxlength-utf16")) {
    text_input_sync(&input, "a");
    text_input_select(&input, 1, 0);
    text_input_replace(&input, "😀b", 3);
    pass = !strcmp(input.value, "a😀");
  } else if (!strcmp(argv[1], "maxlength-replacement")) {
    text_input_sync(&input, "a😀z");
    text_input_select(&input, 1, 0);
    text_input_select(&input, 5, 1);
    text_input_replace(&input, "花x", 3);
    pass = !strcmp(input.value, "a花z");
  } else if (!strcmp(argv[1], "selection-replacement")) {
    text_input_sync(&input, "a花z");
    text_input_select(&input, 1, 0);
    text_input_select(&input, 4, 1);
    text_input_replace(&input, "x", SIZE_MAX);
    pass = !strcmp(input.value, "axz");
  } else if (!strcmp(argv[1], "selection-backward")) {
    text_input_sync(&input, "abc");
    text_input_select(&input, 3, 0);
    text_input_select(&input, 1, 1);
    text_input_replace(&input, "x", SIZE_MAX);
    pass = !strcmp(input.value, "ax");
  } else if (!strcmp(argv[1], "range-default")) {
    pass = range_model("", "", "", "", "").value == 50;
  } else if (!strcmp(argv[1], "range-invalid")) {
    const char *values[] = {"NaN", "Infinity", "0x20", "1.", "+1", " 1", "1e999"};
    pass = 1;
    for (size_t i = 0; i < sizeof values / sizeof *values; i++) {
      pass &= range_model("0", "10", "1", "", values[i]).value == 5;
    }
  } else if (!strcmp(argv[1], "range-reversed")) {
    pass = range_model("8", "2", "1", "", "10").value == 8;
  } else if (!strcmp(argv[1], "range-min")) {
    pass = range_model("2.5", "9.5", "any", "", "-10").value == 2.5;
  } else if (!strcmp(argv[1], "range-max")) {
    pass = range_model("2.5", "9.5", "any", "", "100").value == 9.5;
  } else if (!strcmp(argv[1], "range-step-tie")) {
    pass = range_model("0", "10", "3", "", "1.5").value == 3 &&
           fabs(range_model("-.5", ".5", ".2", "", "0").value - .1) < 1e-15;
  } else if (!strcmp(argv[1], "range-step-bound")) {
    pass = range_model("0", "10", "3", "", "10").value == 9 &&
           range_model("1", "7.8", ".1", "", "15.37").value == 7.8;
  } else if (!strcmp(argv[1], "range-decimal-bound")) {
    pass = range_model("3.8", "5.199999999999999", ".01", "", "11.22").value == 5.19;
  } else if (!strcmp(argv[1], "range-step-base")) {
    RangeModel r = range_model("", "", "1", "25.5", "26.4");
    pass = r.value == 26.5 && range_clamp(&r, 27.4) == 27.5;
  } else if (!strcmp(argv[1], "range-any")) {
    pass = range_model("0", "1", "AnY", "", ".125").value == .125;
  } else if (!strcmp(argv[1], "range-invalid-step")) {
    const char *steps[] = {"0", "-1", "NaN", "Infinity", "bad"};
    pass = 1;
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
      pass &= range_model("0", "10", steps[i], "", "2.5").value == 3;
    }
  } else if (!strcmp(argv[1], "range-negative")) {
    pass = range_model("-10", "-2", ".5", "", "-8.25").value == -8;
  } else if (!strcmp(argv[1], "range-large")) {
    pass = range_model("1e308", "1.7e308", "any", "", "").value == 1.35e308;
  } else if (!strcmp(argv[1], "range-tiny")) {
    pass = range_model("0", "1e-199", "any", "", "1e-200").value == 1e-200;
  } else {
    return 2;
  }
  text_input_dispose(&input);
  puts(pass ? "true" : "false");
  return 0;
}
