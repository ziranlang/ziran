#include "../../src/zx/ui/internal.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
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
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, n);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  ScrollBox *box = node("scroll")->scroll;
  assert(box && box->max_y == 500);
  int first_y = node("first")->y;
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_frame(40) == ZX_UI_PIXELS);
  assert(zx_ui_update_count() == updates);
  assert(box->y == 40 && box->layout_y == 40);
  assert(node("first")->y == first_y - 40);
  assert(ui_node_contains(zx_ui.bundle, ui_node_find(zx_ui.bundle, "second"),
                          ui_pointer_hit(zx_ui.bundle, 10, 10)));
  assert(zx_ui_frame(40) == ZX_UI_UNCHANGED);
  assert(zx_ui_frame(999) == ZX_UI_PIXELS);
  assert(box->y == box->max_y);
  assert(zx_ui_frame(600) == ZX_UI_PIXELS);
  assert(box->y == 0);
  assert(zx_ui_frame(700) == ZX_UI_UNCHANGED);
  zx_ui.pointer.valid = 1;
  zx_ui.pointer.x = 10;
  zx_ui.pointer.y = 10;
  zx_ui_scroll_delta(0, 10);
  assert(box->y == 0 && zx_ui_update_count() == updates);
  zx_ui_scroll_delta(0, 40);
  assert(box->y == 40 && zx_ui_update_count() == updates);
  zx_ui_scroll_delta(0, 20);
  assert(zx_ui_update_count() > updates && node("scroll")->scroll->y == 40);
  updates = zx_ui_update_count();
  zx_ui_scroll_delta(0, 30);
  assert(zx_ui_update_count() > updates && node("scroll")->scroll->y == 70);
  updates = zx_ui_update_count();
  zx_ui.pointer.y = 110;
  zx_ui_scroll_delta(0, 40);
  assert(node("ordinary")->scroll->y == 40);
  assert(zx_ui_update_count() == updates);
  assert(zx_ui_frame(800) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() > updates);
  zx_ui_close();
  zx_dispose(&runtime);
  free(bytes);
  puts("Native scroll frames: retained geometry, hit testing, clamping, idle wheel, "
       "legacy booleans and independent scroll passed");
}
