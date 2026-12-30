#include "internal.h"
#include "../events.h"
#include <string.h>

static int call(int index, int kind, ZxValue *event) {
  Node *n = &zx_ui.bundle->node[index];
  if (n->pointer_event[kind] == 0xffff ||
      !ui_dialog_pointer_allows(zx_ui.bundle, index) ||
      zx_ui_node_flag(n, SEM_DISABLED) || zx_ui_node_flag(n, SEM_ARIA_DISABLED)) {
    return 0;
  }
  if (event->type == ZX_VOID) {
    *event = zx_ui_pointer_packet(zx_ui.pointer.x, zx_ui.pointer.y, 0,
                                  zx_ui.pointer_type ? zx_ui.pointer_type : "mouse");
  }
  zx_ui_name_element(*event, "listener", index);
  ZxValue result = zx_event_call(
      zx_ui.runtime, zx_ui.events.heap->items[n->pointer_event[kind]], *event);
  return result.type != ZX_BOOLEAN || zx_truth(result);
}

/* Boundary events belong to each entered/left ancestor. Movement bubbles from
 * the hit element. Dispatch before refreshing the tree, like click events. */
int zx_ui_pointer_hover(int hit, int moving, int *invoked) {
  if (zx_ui.pointer.capture) {
    ZxValue event = zx_void();
    ZxRoots guard = {zx_ui.runtime->roots, &event, 1};
    zx_ui.runtime->roots = &guard;
    int called = 0;
    if (moving) {
      for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
        called |= call(at, 1, &event);
      }
    }
    zx_ui.runtime->roots = guard.parent;
    if (invoked) {
      *invoked = event.type != ZX_VOID;
    }
    return called;
  }
  static unsigned char inside[BUNDLE_MAX_NODE];
  memset(inside, 0, (size_t)zx_ui.bundle->nnode);
  for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
    inside[at] = 1;
  }
  ZxValue event = zx_void();
  ZxRoots guard = {zx_ui.runtime->roots, &event, 1};
  zx_ui.runtime->roots = &guard;
  int called = 0;
  for (int i = zx_ui.bundle->nnode - 1; !zx_ui.pointer.capture && i >= 0; i--) {
    if ((zx_ui.pointer.state[i] & CSS_HOVER) && !inside[i]) {
      called |= call(i, 5, &event);
    }
  }
  for (int i = 0; !zx_ui.pointer.capture && i < zx_ui.bundle->nnode; i++) {
    if (inside[i] && !(zx_ui.pointer.state[i] & CSS_HOVER)) {
      called |= call(i, 4, &event);
    }
  }
  if (moving) {
    for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
      called |= call(at, 1, &event);
    }
  }
  zx_ui.runtime->roots = guard.parent;
  if (invoked) {
    *invoked = event.type != ZX_VOID;
  }
  return called;
}
