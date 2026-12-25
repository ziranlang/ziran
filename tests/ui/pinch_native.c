#include "../../src/zx/ui/internal.h"
#include "../../src/ui/tree.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void expect(const char *text) {
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (zx_ui.bundle->node[i].text && !strcmp(zx_ui.bundle->node[i].text, text)) {
      return;
    }
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (zx_ui.bundle->node[i].text) {
      fprintf(stderr, "text: %s\n", zx_ui.bundle->node[i].text);
    }
  }
  assert(!"missing expected UI text");
}

static void toggle(void) {
  int index = ui_node_find(zx_ui.bundle, "toggle");
  assert(index >= 0);
  Node *node = &zx_ui.bundle->node[index];
  assert(node->event != 0xffff);
  zx_call(zx_ui.runtime, zx_ui.events.heap->items[node->event], NULL, 0);
  zx_ui_update();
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
  zx_start(&r);
  zx_ui_open(&r);
  /* The first contact of all has no pointer before it whose type it could take. */
  assert(!zx_ui.pointer_type);
  assert(zx_ui_touch_down_on_frame(50, 100));
  zx_ui_pointer_up(50, 100, 1);
  zx_ui_update();
  expect("touch ");
  /* The same finger after a mouse, and a mouse after the finger. */
  zx_ui_pointer_move(60, 110);
  zx_ui_pointer_leave();
  assert(zx_ui_touch_down_on_frame(50, 100));
  zx_ui_pointer_up(50, 100, 1);
  zx_ui_press(50, 100, "mouse");
  zx_ui_pointer_up(50, 100, 1);
  zx_ui_update();
  expect("touch touch mouse ");
  /* A short touch has just one update. A held finger still gets its
   * pressed style after the pan recognition interval. */
  unsigned long updates = zx_ui_update_count();
  assert(zx_ui_touch_down_on_frame(50, 100));
  assert(zx_ui_update_count() == updates && zx_ui.press_style_pending);
  zx_ui_pointer_up(50, 100, 0);
  assert(!zx_ui.press_style_pending && zx_ui_update_count() == updates + 1);
  zx_ui_frame(zx_frame_clock());
  assert(zx_ui_update_count() == updates + 1);
  assert(zx_ui_touch_down_on_frame(50, 100));
  double due = zx_ui.press_style_at;
  zx_ui_frame(due - 1);
  assert(zx_ui.press_style_pending && zx_ui_update_count() == updates + 1);
  zx_ui_pointer_up(50, 100, 1);
  assert(!zx_ui.press_style_pending && zx_ui_update_count() == updates + 1);
  assert(zx_ui_touch_down_on_frame(50, 100));
  assert(zx_ui_frame(zx_ui.press_style_at) == ZX_UI_CHANGED);
  assert(zx_ui_update_count() == updates + 2 && !zx_ui.press_style_pending);
  zx_ui_pointer_up(50, 100, 1);
  assert(!zx_ui.pointer.capture);
  assert(zx_ui_pointer_down(50, 100, "touch"));
  float start[] = {7, 50, 100, 42, 150, 100};
  zx_ui_pointer_contacts(start, 2, 1, 0);
  expect("start:1:100:100");
  float move[] = {42, 225, 110, 7, 25, 110};
  zx_ui_pointer_contacts(move, 2, 0, 1);
  expect("move:2:125:110");
  zx_ui_pointer_contacts(move, 2, 1, 2);
  expect("end:2:125:110");
  float pan[] = {42, 245, 110};
  zx_ui_pointer_contacts(pan, 1, 0, 1);
  expect("pan:20");
  zx_ui_pointer_contacts(pan, 1, 0, 2);
  expect("0");
  assert(zx_ui_pointer_down(50, 100, "touch"));
  zx_ui_pointer_contacts(start, 2, 1, 0);
  zx_ui_pointer_contacts(start, 2, 0, 3);
  expect("cancel:1:100:100");
  assert(!zx_ui.pointer.down && !zx_ui.pointer.capture);
  assert(zx_ui_pointer_down(50, 100, "touch"));
  zx_ui_pointer_contacts(start, 2, 1, 0);
  toggle();
  assert(!zx_ui.pointer.down && !zx_ui.pointer.capture);
  toggle();
  expect("cancel:1:100:100");
  assert(zx_ui_pointer_down(50, 100, "touch"));
  float resumed[] = {7, 70, 100};
  zx_ui_pointer_contacts(resumed, 1, 0, 1);
  expect("pan:20");
  zx_ui_pointer_contacts(resumed, 1, 0, 2);
  zx_ui_close();
  zx_dispose(&r);
  free(bytes);
  puts("Native ZX01 UI contact types, pinch, reordered IDs, focal scale, lift-to-pan, "
       "cancel passed");
}
