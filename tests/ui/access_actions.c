#include "../../src/zx/ui/access_actions.h"
#include <assert.h>
#include <stdio.h>

void zx_react_prepare(ZxRuntime *, void *);

static const A11yNode *find_view(const char *id) {
  assert(a11y_build(zx_ui.bundle) >= 0);
  for (int i = 1; i < a11y_count(); i++) {
    const A11yNode *node = a11y_node(i);
    if (node->id_attr && !strcmp(node->id_attr, id)) {
      return node;
    }
  }
  assert(!"missing accessible view");
  return NULL;
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  unsigned char *bytes = malloc(n);
  assert(fread(bytes, 1, n, f) == (size_t)n);
  fclose(f);
  ZxRuntime r = {0};
  zx_load(&r, bytes, n);
  zx_ui_prepare(&r);
  zx_react_prepare(&r, NULL);
  zx_start(&r);
  zx_ui_open(&r);
  /* ARIA states arrive as text. */
  const unsigned pressed = A11Y_TOGGLE | A11Y_PRESSED;
  assert((find_view("bold")->flags & pressed) == pressed);
  assert((find_view("italic")->flags & pressed) == A11Y_TOGGLE);
  assert((find_view("day")->flags & (pressed | A11Y_SELECTED)) == A11Y_SELECTED);
  assert(!(find_view("week")->flags & (pressed | A11Y_SELECTED)));
  assert(!strcmp(find_view("timer")->value, "30"));
  assert(!strcmp(find_view("mix")->value, "0.35"));
  /* A card is one stop with all its words, and a button on it another. */
  assert(!strcmp(find_view("card")->name, "A card with words"));
  assert(!strcmp(find_view("inside")->name, "Open"));
  assert(!strcmp(find_view("own")->name, "Own words"));
  const A11yNode *ordinary = find_view("ordinary");
  assert(!(ordinary->flags & A11Y_PASSWORD));
  assert(ordinary->value && !strcmp(ordinary->value, "Visible"));
  const A11yNode *secret = find_view("secret");
  assert(secret->flags & A11Y_PASSWORD);
  assert(secret->name && !strcmp(secret->name, "Hidden password"));
  assert(!secret->value);
  assert(find_view("actions")->flags & A11Y_FOCUSABLE);
  assert(perform_access_action(find_view("silent"), 16));
  ZxValue items = access_items(access_record(find_view("actions")));
  assert(items.type == ZX_ARRAY && items.heap->length == 8);
  ZxValue label = zx_ui_get(items.heap->items[6], "label");
  assert(label.type == ZX_STRING && label.heap->length == 8 &&
         label.heap->text[0] == 0xc9);
  const int ids[] = {16, 32, 4096, 8192, 262144, 524288, 0x3f000000, 0x3f000001};
  for (size_t i = 0; i < 8; i++) {
    assert(access_action_id(zx_ui_get(items.heap->items[i], "name")) == ids[i]);
  }
  assert(!perform_access_action(find_view("disabled"), 16));
  assert(!perform_access_action(find_view("plain"), 16));
  assert(!perform_access_action(find_view("actions"), 64));
  for (size_t i = 0; i < 8; i++) {
    assert(perform_access_action(find_view("actions"), ids[i]));
  }
  assert(!perform_access_action(find_view("actions"), ids[7]));
  assert(perform_access_action(find_view("actions"), ids[6]));
  assert(perform_access_action(find_view("adjustable"), 4096));
  clear_access_actions();
  zx_ui_close();
  zx_dispose(&r);
  free(bytes);
}
