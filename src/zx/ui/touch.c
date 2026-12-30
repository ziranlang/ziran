#include "internal.h"
#include "../events.h"
#include "../../ui/dialog.h"
#include "../../ui/tree.h"
#include <stdlib.h>
#include <string.h>

/* The element a finger came down on. Every element around it with a touch handler hears
 * of the whole contact, also when another one takes the press or a list the finger. */
static char *touched;
/* What touches it. The elements hear of a contact before its press sets the type of the
 * pointer, which is still the one before, or none at all. */
static const char *touched_by;

int zx_ui_touched(void) {
  return touched != NULL;
}

static int listens(const Node *node, int responder) {
  return (responder ? node->responder_event : node->touch_event) != EVENT_ENTRY;
}

void zx_ui_touch_begin(int x, int y, const char *type) {
  free(touched);
  touched = NULL;
  touched_by = type;
  int hit = ui_pointer_hit(zx_ui.bundle, x, y);
  for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
    const Node *node = &zx_ui.bundle->node[at];
    if (listens(node, 0) || listens(node, 1)) {
      touched = ui_capture_name(zx_ui.bundle, hit);
      return;
    }
  }
}

/* Tells of a contact on the way in, from the outermost element, and on the way out.
 * Rank 0 is the outermost. Returns whether a handler changed the page. */
static int tell(ZxValue packet, ZxValue handlers, ZxValue boxes, ZxValue elements) {
  ZxRuntime *r = zx_ui.runtime;
  size_t count = handlers.heap->length;
  int used = 0;
  for (size_t i = 0; i < 2 * count; i++) {
    int inwards = i < count;
    size_t at = inwards ? count - 1 - i : i - count;
    zx_set(r, packet, zx_utf8(r, "capture"), zx_boolean(inwards));
    zx_set(r, packet, zx_utf8(r, "rank"), zx_number((double)(count - 1 - at)));
    zx_set(r, packet, zx_utf8(r, "listener"), elements.heap->items[at]);
    if (at < boxes.heap->length) {
      zx_set(r, packet, zx_utf8(r, "box"), boxes.heap->items[at]);
    }
    ZxValue result = zx_event_call(r, handlers.heap->items[at], packet);
    used |= result.type != ZX_BOOLEAN || zx_truth(result);
  }
  return used;
}

static void contact(const char *phase, int x, int y, int responder) {
  if (!touched) {
    return;
  }
  ZxRuntime *r = zx_ui.runtime;
  ZxValue values[] = {zx_array(r, NULL, 0), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, values, 4};
  r->roots = &roots;
  values[2] = zx_array(r, NULL, 0);
  values[3] = zx_array(r, NULL, 0);
  int hit = ui_capture_find(zx_ui.bundle, touched);
  for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
    const Node *node = &zx_ui.bundle->node[at];
    if (listens(node, responder)) {
      int event = responder ? node->responder_event : node->touch_event;
      zx_array_push(r, values[0], zx_ui.events.heap->items[event]);
      zx_array_push(r, values[3], zx_ui_element_props(at));
      if (responder && !strcmp(phase, "start")) {
        zx_array_push(r, values[2], zx_ui_node_box(node, x, y));
      }
    }
  }
  if (values[0].heap->length) {
    values[1] = zx_ui_pointer_packet(x, y, 0, touched_by);
    zx_set(r, values[1], zx_utf8(r, "phase"), zx_utf8(r, phase));
    zx_ui_name_element(values[1], "element", hit);
    if (tell(values[1], values[0], values[2], values[3])) {
      zx_ui_update();
    }
  }
  r->roots = roots.parent;
}

static const char *const phases[] = {"start", "move", "end", "cancel"};

void zx_ui_respond(int phase, int x, int y) {
  contact(phases[phase], x, y, 1);
}

int zx_ui_responder_holds(void) {
  int holds = 0;
  for (int at = touched ? ui_capture_find(zx_ui.bundle, touched) : -1;
       at >= 0 && !holds; at = zx_ui.bundle->node[at].parent) {
    const Node *node = &zx_ui.bundle->node[at];
    holds = listens(node, 1) && node->pointer_yields != EVENT_ENTRY &&
            !zx_ui_gives_way(node);
  }
  return holds;
}

void zx_ui_touch(int phase, int x, int y) {
  if (phase == TOUCH_MOVE) {
    zx_ui_respond(phase, x, y);
  }
  contact(phases[phase], x, y, 0);
  /* A lifted finger can still leave others down. */
  if (phase == TOUCH_CANCEL || (phase == TOUCH_END && !zx_ui.pointer.down)) {
    contact("over", x, y, 1);
    free(touched);
    touched = NULL;
  }
}
