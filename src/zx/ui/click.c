#include "internal.h"
#include "../events.h"

/* Dispatch on the original tree, before refresh, so handlers see one event
 * even when a descendant changes the state that builds its ancestors. */
static int click_path(int index, int target, ZxValue payload) {
  Node *node = &zx_ui.bundle->node[index];
  int found = index == target;
  for (int i = 0; !found && i < node->nkids; i++) {
    int result = click_path(node->kids[i], target, payload);
    if (result == 2) {
      return 2;
    }
    found = result;
  }
  if (!found) {
    return 0;
  }
  if (ui_dialog_allows(zx_ui.bundle, index) && node->event != 0xffff &&
      !zx_ui_node_flag(node, SEM_DISABLED) &&
      !zx_ui_node_flag(node, SEM_ARIA_DISABLED) &&
      zx_truth(zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[node->event],
                             payload))) {
    return 2;
  }
  return 1;
}

int zx_ui_dispatch_click(int index, int x, int y, int detail) {
  ZxValue payload = zx_click_event(zx_ui.runtime, x, y, detail, platform_modifiers());
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  int result = 0;
  for (int i = 0; i < zx_ui.bundle->nrootkids && !result; i++) {
    result = click_path(zx_ui.bundle->rootkids[i], index, payload);
  }
  zx_ui.runtime->roots = guard.parent;
  return result == 2;
}
