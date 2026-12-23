#include "internal.h"
#include "../events.h"
#include "../../ui/dialog.h"
#include "../../ui/tree.h"
#include <stdlib.h>

/* The element a finger came down on. Every element around it with a touch handler hears
 * of the whole contact, also when another one takes the press or a list the finger. */
static char *touched;

int zx_ui_touched(void) {
  return touched != NULL;
}

void zx_ui_touch_begin(int x, int y) {
  free(touched);
  touched = NULL;
  int hit = ui_pointer_hit(zx_ui.bundle, x, y);
  for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
    if (zx_ui.bundle->node[at].touch_event != EVENT_ENTRY) {
      touched = ui_capture_name(zx_ui.bundle, hit);
      return;
    }
  }
}

/* Tells of a contact on the way in, from the outermost element, and on the way out.
 * Returns whether a handler changed the page. */
static int tell(ZxValue packet, ZxValue handlers) {
  ZxRuntime *r = zx_ui.runtime;
  size_t count = handlers.heap->length;
  int used = 0;
  for (size_t i = 0; i < 2 * count; i++) {
    int inwards = i < count;
    zx_set(r, packet, zx_utf8(r, "capture"), zx_boolean(inwards));
    ZxValue result = zx_event_call(
        r, handlers.heap->items[inwards ? count - 1 - i : i - count], packet);
    used |= result.type != ZX_BOOLEAN || zx_truth(result);
  }
  return used;
}

void zx_ui_touch(int phase, int x, int y) {
  if (!touched) {
    return;
  }
  ZxRuntime *r = zx_ui.runtime;
  ZxValue values[] = {zx_array(r, NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, values, 2};
  r->roots = &roots;
  for (int at = ui_capture_find(zx_ui.bundle, touched); at >= 0;
       at = zx_ui.bundle->node[at].parent) {
    int event = zx_ui.bundle->node[at].touch_event;
    if (event != EVENT_ENTRY) {
      zx_array_push(r, values[0], zx_ui.events.heap->items[event]);
    }
  }
  values[1] = zx_ui_pointer_packet(x, y, 0, zx_ui.pointer_type);
  static const char *const names[] = {"start", "move", "end", "cancel"};
  zx_set(r, values[1], zx_utf8(r, "phase"), zx_utf8(r, names[phase]));
  if (phase >= TOUCH_END) {
    free(touched);
    touched = NULL;
  }
  if (tell(values[1], values[0])) {
    zx_ui_update();
  }
  r->roots = roots.parent;
}
