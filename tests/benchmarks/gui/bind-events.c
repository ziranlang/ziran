/* Exercise the native event binding pass on a grid of day buttons. */
#include "zx/ui/internal.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

ZxUiState zx_ui;
static ZxValue frame_props, replacement;

static ZxValue change_handler(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  (void)args;
  (void)n;
  zx_set(r, frame_props, zx_utf8(r, "onError"), replacement);
  return zx_void();
}

int main(void) {
  ZxRuntime r = {0};
  zx_initialize(&r);
  zx_ui.runtime = &r;
  zx_ui.events = zx_array(&r, NULL, 0);
  const char *fields[] = {"id",
                          "className",
                          "key",
                          "width",
                          "height",
                          "aria-label",
                          "aria-pressed",
                          "onKeyDown",
                          "onPointerDown",
                          "pointerYields",
                          "onPointerMove",
                          "onPointerUp",
                          "onPointerCancel",
                          "onClick",
                          "onContextMenu",
                          "children"};

  enum { count = sizeof fields / sizeof *fields };

  r.program.function_count = count;
  r.program.functions = calloc(count, sizeof *r.program.functions);
  assert(r.program.functions);
  ZxValue keys[count], values[count];
  for (int i = 0; i < count; i++) {
    keys[i] = zx_utf8(&r, fields[i]);
    values[i] = fields[i][0] == 'o' ? zx_closure(&r, i, NULL, 0) : zx_number(i);
  }
  ZxValue props = zx_object(&r, keys, values, count);
  Node node = {0};
  for (int round = 0; round < 9; round++) {
    clock_t start = clock();
    for (int i = 0; i < 100000; i++) {
      zx_ui.events.heap->length = 0;
      zx_ui_bind_events(&node, props, 0);
    }
    printf("%.3f\n", 1000.0 * (clock() - start) / CLOCKS_PER_SEC);
    assert(zx_ui.events.heap->length == 8);
    assert(node.pointer_yields == 0 && node.pointer_event[0] == 1);
    assert(node.pointer_event[3] == 4 && node.event == 5 && node.context_event == 6);
    assert(node.key_event == 7 && zx_ui.events.heap->items[7].heap == values[7].heap);
  }
  /* A name with the same first and last characters and length as onClick
   * must not capture its slot. The first duplicate still wins. */
  ZxValue names[] = {zx_utf8(&r, "onClack"), keys[13], keys[13], keys[7]};
  ZxValue items[] = {values[8], values[13], values[10], zx_number(1)};
  zx_ui.events.heap->length = 0;
  zx_ui_bind_events(&node, zx_object(&r, names, items, 4), 0);
  assert(zx_ui.events.heap->length == 1 && node.event == 0);
  assert(zx_ui.events.heap->items[0].heap == values[13].heap);

  /* A reactive frame property can replace a later handler during binding. */
  ZxValue frame_keys[] = {zx_utf8(&r, "onError"), zx_utf8(&r, "onFrame"),
                          zx_utf8(&r, "viewTransitionTypes")};
  ZxValue frame_items[] = {values[7], values[8],
                           zx_native_closure(&r, change_handler, NULL, 0)};
  frame_props = zx_object(&r, frame_keys, frame_items, 3);
  replacement = values[10];
  zx_ui.events.heap->length = 0;
  zx_ui_bind_events(&node, frame_props, 0);
  assert(zx_ui.frames.count == 1 && zx_ui.events.heap->length == 2);
  assert(node.error_event == 1 && zx_ui.events.heap->items[1].heap == replacement.heap);
  free(zx_ui.frames.items);
  zx_dispose(&r);
}
