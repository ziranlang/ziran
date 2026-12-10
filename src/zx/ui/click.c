#include "internal.h"
#include "../events.h"

/* Dispatch on the original tree, before refresh, so handlers see one event
 * even when a descendant changes the state that builds its ancestors. */
static int click_path(int index, int target, int secondary, ZxValue payload) {
  Node *node = &zx_ui.bundle->node[index];
  int found = index == target;
  for (int i = 0; !found && i < node->nkids; i++) {
    int result = click_path(node->kids[i], target, secondary, payload);
    if (result == 2) {
      return 2;
    }
    found = result;
  }
  if (!found) {
    return 0;
  }
  int handler = secondary ? node->context_event : node->event;
  if (ui_dialog_allows(zx_ui.bundle, index) && handler != 0xffff &&
      !zx_ui_node_flag(node, SEM_DISABLED) &&
      !zx_ui_node_flag(node, SEM_ARIA_DISABLED) &&
      zx_truth(
          zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[handler], payload))) {
    return 2;
  }
  return 1;
}

static int dispatch(int index, int secondary, ZxValue payload) {
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  int result = 0;
  for (int i = 0; i < zx_ui.bundle->nrootkids && !result; i++) {
    result = click_path(zx_ui.bundle->rootkids[i], index, secondary, payload);
  }
  zx_ui.runtime->roots = guard.parent;
  return result == 2;
}

int zx_ui_dispatch_click(int index, int x, int y, int detail) {
  if (dispatch(index, 0,
               zx_click_event(zx_ui.runtime, x, y, detail, platform_modifiers()))) {
    return 1;
  }
  for (int at = index; at >= 0; at = zx_ui.bundle->node[at].parent) {
    Node *node = &zx_ui.bundle->node[at];
    if (zx_ui_form_button(at)) {
      return !zx_ui_node_flag(node, SEM_DISABLED) &&
             !zx_ui_node_flag(node, SEM_ARIA_DISABLED) && zx_ui_form_submit(at);
    }
  }
  return 0;
}

int zx_ui_dispatch_context_menu(int index, int x, int y) {
  return dispatch(
      index, 1,
      zx_pointer_event(zx_ui.runtime, x, y, 2, platform_modifiers(), "mouse"));
}
