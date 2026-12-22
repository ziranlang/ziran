/* cc -std=gnu11 -ffunction-sections -Wl,--gc-sections tests/ui_select_pointer_test.c \
 *   src/ui/select.c src/ui/tree.c -lm -o /var/tmp/ui-select-pointer
 */
#include "../src/ui/select.h"
#include "../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void bundle_fatal(const char *fmt, ...) {
  (void)fmt;
  abort();
}

int main(void) {
  Bundle *b = calloc(1, sizeof *b);
  assert(b);
  b->nnode = 6;
  b->node[0] = (Node){.tag = UI_TAG_select,
                      .nsem = 1,
                      .sem = {{.key = SEM_ID, .type = SEM_STRING, .str = "picker"}},
                      .nkids = 4,
                      .kids = (uint16_t[]){1, 2, 3, 5}};
  b->node[1].tag = b->node[2].tag = b->node[4].tag = b->node[5].tag = UI_TAG_option;
  b->node[3] = (Node){.tag = UI_TAG_optgroup,
                      .nsem = 1,
                      .sem = {{.key = SEM_DISABLED, .int_value = 1}},
                      .nkids = 1,
                      .kids = (uint16_t[]){4}};
  /* One offscreen option, then an option, a disabled group and its child,
   * and the final option. The menu has a one-pixel top and bottom border. */
  SelectMenu menu = {.id = "picker",
                     .open = 1,
                     .top = 1,
                     .x = 20,
                     .y = 30,
                     .w = 200,
                     .h = 122,
                     .row = 30};
  int option = -1;
  assert(!select_hover(&menu, b, 220, 31) && menu.open);
  assert(select_hover(&menu, b, 219, 31) && menu.hot == 1);
  assert(!select_hover(&menu, b, 20, 60));
  assert(select_click(&menu, b, 20, 60, &option) == 2 && option == 2);
  for (int y = 61; y <= 120; y += 30) {
    assert(!select_hover(&menu, b, 219, y));
    assert(select_click(&menu, b, 219, y, &option) == 1);
  }
  assert(select_hover(&menu, b, 20, 121) && menu.hot == 4);
  assert(select_click(&menu, b, 219, 150, &option) == 2 && option == 5);
  assert(select_click(&menu, b, 219, 151, &option) == 1 && menu.open);
  assert(select_click(&menu, b, 220, 150, &option) == 1 && !menu.open);
  assert(!select_hover(&menu, b, 20, 31));
  free(b);
  puts("Select hover and click agree across full rows, scroll offsets and disabled "
       "groups");
  return 0;
}
