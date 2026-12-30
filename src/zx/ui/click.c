#include "internal.h"
#include "../events.h"

/* The hit test already found the target. Bubble through its parents on the
 * original tree before refreshing, even if a handler changes application state. */
static int dispatch(int index, int secondary, ZxValue payload) {
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  int consumed = 0;
  zx_ui_name_element(payload, "element", index);
  for (int at = index; at >= 0; at = zx_ui.bundle->node[at].parent) {
    const Node *node = &zx_ui.bundle->node[at];
    int handler = secondary ? node->context_event : node->event;
    if (handler != 0xffff && ui_dialog_pointer_allows(zx_ui.bundle, at) &&
        !zx_ui_node_flag(node, SEM_DISABLED) &&
        !zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
      zx_ui_name_element(payload, "listener", at);
      if (zx_truth(zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[handler],
                                 payload))) {
        consumed = 1;
        break;
      }
    }
  }
  zx_ui.runtime->roots = guard.parent;
  return consumed;
}

int zx_ui_dispatch_click(int index, int x, int y, int detail) {
  static const char *const names[] = {"offsetX", "offsetY"};
  ZxValue packet = zx_click_event(zx_ui.runtime, x, y, detail, platform_modifiers());
  zx_ui_offset(packet, names, index, x, y);
  if (dispatch(index, 0, packet)) {
    return 1;
  }
  int control = 0;
  for (int at = index; at >= 0; at = zx_ui.bundle->node[at].parent) {
    Node *node = &zx_ui.bundle->node[at];
    control |= ui_form_control(node) || node->tag == UI_TAG_label;
#if defined(__linux__) && !defined(__ANDROID__)
    const char *url = ui_node_web_link(node);
    if (url && ui_dialog_pointer_allows(zx_ui.bundle, at) &&
        !zx_ui_node_flag(node, SEM_DISABLED) &&
        !zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
      platform_open_url(url);
      return 1;
    }
#endif
    if (zx_ui_form_button(at)) {
      return !zx_ui_node_flag(node, SEM_DISABLED) &&
             !zx_ui_node_flag(node, SEM_ARIA_DISABLED) && zx_ui_form_submit(at);
    }
    if (!control && zx_ui_unfold(at)) {
      return 1;
    }
  }
  return 0;
}

int zx_ui_dispatch_context_menu(int index, int x, int y, int touch) {
  return dispatch(index, 1,
                  zx_pointer_event(zx_ui.runtime, x, y, touch ? 0 : 2,
                                   platform_modifiers(), touch ? "touch" : "mouse"));
}
