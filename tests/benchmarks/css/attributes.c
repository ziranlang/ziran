/* Exercise both query parsing and the compiled stylesheet path. */
#include "ui/css/internal.h"
#include <time.h>

static void profile(void) {
  char value[2049];
  memset(value, 'x', sizeof value - 1);
  memcpy(value, "start-", 6);
  memcpy(value + sizeof value - 5, " end", 5);
  CssAttribute attr = {"data-x", value};
  CssNode node = {.tag = "div", .attributes = &attr, .attribute_count = 1};
  const char *queries[] = {"[data-x^=other]", "[data-x$=END i]", "[data-x|=other]",
                           "[data-x~=end]", "[data-x*=other]"};
  for (size_t i = 0; i < sizeof queries / sizeof *queries; i++) {
    CssFilter filter;
    CssSelector *compiled = css_selector_compile(queries[i], &filter);
    for (int path = 0; path < 2; path++) {
      int hits = 0;
      clock_t start = clock();
      for (int j = 0; j < 10000; j++) {
        hits += path ? css_selector_match(compiled, &node, NULL, NULL)
                     : css_match(queries[i], &node, NULL);
      }
      printf("%s %s %d %.3f ms\n", queries[i], path ? "compiled" : "query", hits,
             1000.0 * (clock() - start) / CLOCKS_PER_SEC);
    }
    css_selector_free(compiled);
  }
}

int main(int argc, char **argv) {
  if (argc == 1) {
    profile();
    return 0;
  }
  for (int i = 1; i + 1 < argc; i += 2) {
    CssAttribute attr = {"data-x", argv[i + 1]};
    CssNode node = {.tag = "div", .attributes = &attr, .attribute_count = 1};
    CssFilter filter;
    CssSelector *compiled = css_selector_compile(argv[i], &filter);
    printf("%d %d\n", css_match(argv[i], &node, NULL),
           css_selector_match(compiled, &node, NULL, NULL));
    css_selector_free(compiled);
  }
  return 0;
}
