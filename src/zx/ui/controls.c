#include "internal.h"
#include "../events.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

void zx_ui_select_commit(int option) {
  int index = select_focused(&zx_ui.dropdown, zx_ui.bundle);
  if (index < 0) {
    return;
  }
  Node *node = &zx_ui.bundle->node[index];
  int changed = node->select_choice != option;
  select_store(&zx_ui.dropdown, zx_ui.bundle, option);
  if (!changed) {
    return;
  }
  ZxValue roots[] = {
      zx_utf8(zx_ui.runtime, zx_ui.bundle->node[option].option_value),
      node->input_event == 0xffff ? (ZxValue){.type = ZX_VOID}
                                  : zx_ui.events.heap->items[node->input_event],
      node->change_event == 0xffff ? (ZxValue){.type = ZX_VOID}
                                   : zx_ui.events.heap->items[node->change_event]};
  ZxRoots scope = {zx_ui.runtime->roots, roots, 3};
  zx_ui.runtime->roots = &scope;
  if (roots[1].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[1], roots, 1);
  }
  if (roots[2].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[2], roots, 1);
  }
  zx_ui.runtime->roots = scope.parent;
}

int zx_ui_dismiss(void) {
  if (zx_ui.dropdown.open) {
    zx_ui.dropdown.open = 0;
    zx_ui_update();
    return 1;
  }
  if (zx_ui.popovers.count) {
    int at =
        ui_node_find(zx_ui.bundle, zx_ui.popovers.layers[zx_ui.popovers.count - 1].id);
    if (at >= 0 && zx_ui.bundle->node[at].dismiss_event != 0xffff) {
      zx_call(zx_ui.runtime,
              zx_ui.events.heap->items[zx_ui.bundle->node[at].dismiss_event], NULL, 0);
    }
    zx_ui_update();
    return 1;
  }
  if (!zx_ui.bundle->modal_root) {
    return 0;
  }
  int event = zx_ui.bundle->node[zx_ui.bundle->modal_root - 1].cancel_event;
  if (event != 0xffff) {
    zx_call(zx_ui.runtime, zx_ui.events.heap->items[event], NULL, 0);
  }
  zx_ui_update();
  return 1;
}

int zx_ui_choice_activate(Node *node) {
  int kind = choice_kind(node);
  if (!kind || zx_ui_node_flag(node, SEM_DISABLED) ||
      zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
    return 0;
  }
  if (kind == 2 && zx_ui_node_flag(node, SEM_CHECKED)) {
    return 1;
  }
  int checked = choice_store(&zx_ui.choices, zx_ui_node_string(node, SEM_ID));
  ZxValue roots[] = {
      zx_boolean(checked),
      node->input_event == 0xffff ? (ZxValue){.type = ZX_VOID}
                                  : zx_ui.events.heap->items[node->input_event],
      node->change_event == 0xffff ? (ZxValue){.type = ZX_VOID}
                                   : zx_ui.events.heap->items[node->change_event]};
  ZxRoots guard = {zx_ui.runtime->roots, roots, 3};
  zx_ui.runtime->roots = &guard;
  if (roots[1].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[1], roots, 1);
  }
  if (roots[2].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[2], roots, 1);
  }
  zx_ui.runtime->roots = guard.parent;
  return 1;
}

void zx_ui_range_publish(Node *node, double value, int input, int change) {
  if (input) {
    range_store(&zx_ui.ranges, node, value);
  }
  ZxValue roots[] = {zx_text(zx_ui.runtime, zx_number(value)),
                     !input || node->input_event == 0xffff
                         ? zx_void()
                         : zx_ui.events.heap->items[node->input_event],
                     !change || node->change_event == 0xffff
                         ? zx_void()
                         : zx_ui.events.heap->items[node->change_event]};
  ZxRoots guard = {zx_ui.runtime->roots, roots, 3};
  zx_ui.runtime->roots = &guard;
  if (roots[1].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[1], roots, 1);
  }
  if (roots[2].type == ZX_FUNCTION) {
    zx_call(zx_ui.runtime, roots[2], roots, 1);
  }
  zx_ui.runtime->roots = guard.parent;
}

int zx_ui_range(int index, double value, int direction) {
  if (index < 0 || index >= zx_ui.bundle->nnode ||
      !ui_dialog_allows(zx_ui.bundle, index)) {
    return 0;
  }
  Node *node = &zx_ui.bundle->node[index];
  if (!range_kind(node) || !node->range || node->w <= 0 || node->h <= 0 ||
      zx_ui_node_flag(node, SEM_DISABLED) || zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
    return 0;
  }
  if (direction) {
    range_key(node, direction < 0 ? 0xff51 : 0xff53, &value);
  } else {
    if (!isfinite(value)) {
      return 0;
    }
    value = range_clamp(node->range, value);
  }
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, index, 1);
  zx_ui_input_focus(-1);
  if (value != node->range->value) {
    zx_ui_range_publish(node, value, 1, 1);
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
  return 1;
}

static int form_owner(int index) {
  for (int at = index; at >= 0; at = zx_ui.bundle->node[at].parent) {
    if (select_tag(&zx_ui.bundle->node[at], "form")) {
      return at;
    }
  }
  return -1;
}

int zx_ui_form_button(int index) {
  Node *node = &zx_ui.bundle->node[index];
  const char *type = zx_ui_node_string(node, SEM_TYPE);
  return form_owner(index) >= 0 &&
         ((select_tag(node, "button") && strcmp(type, "button") &&
           strcmp(type, "reset")) ||
          (select_tag(node, "input") && !strcmp(type, "submit")));
}

int zx_ui_form_submit(int index) {
  int form = form_owner(index);
  if (form < 0 || !ui_dialog_allows(zx_ui.bundle, index)) {
    return 0;
  }
  Node *node = &zx_ui.bundle->node[form];
  if (node->submit_event != 0xffff) {
    zx_call(zx_ui.runtime, zx_ui.events.heap->items[node->submit_event], NULL, 0);
  }
  return 1;
}

static int implicit_form_submit(int index) {
  Node *node = &zx_ui.bundle->node[index];
  const char *type = zx_ui_node_string(node, SEM_TYPE);
  if (!select_tag(node, "input") ||
      (*type && strcmp(type, "text") && strcmp(type, "search") && strcmp(type, "url") &&
       strcmp(type, "tel") && strcmp(type, "email") && strcmp(type, "password") &&
       strcmp(type, "number")) ||
      zx_ui_node_flag(node, SEM_DISABLED)) {
    return 0;
  }
  int form = form_owner(index), fields = 0;
  if (form < 0) {
    return 0;
  }
  for (int i = form + 1; i < zx_ui.bundle->nnode; i++) {
    if (form_owner(i) != form) {
      continue;
    }
    Node *field = &zx_ui.bundle->node[i];
    if (zx_ui_form_button(i)) {
      if (!zx_ui_node_flag(field, SEM_DISABLED) &&
          !zx_ui_node_flag(field, SEM_ARIA_DISABLED)) {
        zx_ui_dispatch_click(i, field->x + field->w / 2, field->y + field->h / 2, 0);
      }
      return 1;
    }
    const char *kind = zx_ui_node_string(field, SEM_TYPE);
    if (select_tag(field, "input") &&
        (!*kind || !strcmp(kind, "text") || !strcmp(kind, "search") ||
         !strcmp(kind, "url") || !strcmp(kind, "tel") || !strcmp(kind, "email") ||
         !strcmp(kind, "password") || !strcmp(kind, "number"))) {
      fields++;
    }
  }
  if (fields == 1) {
    zx_ui_form_submit(index);
  }
  return 1;
}

int zx_ui_activate(int index) {
  if (index < 0 || index >= zx_ui.bundle->nnode ||
      !ui_dialog_allows(zx_ui.bundle, index)) {
    return 0;
  }
  Node *node = &zx_ui.bundle->node[index];
  if ((node->event == 0xffff && !choice_kind(node) && !zx_ui_form_button(index)) ||
      node->w <= 0 || node->h <= 0 || zx_ui_node_flag(node, SEM_DISABLED) ||
      zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
    return 0;
  }
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, index, 1);
  zx_ui_input_focus(-1);
  free(zx_ui.dropdown.id);
  zx_ui.dropdown.id = NULL;
  zx_ui.dropdown.open = 0;
  if (!zx_ui_dispatch_click(index, node->x + node->w / 2, node->y + node->h / 2, 0)) {
    zx_ui_choice_activate(node);
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
  return 1;
}

// Search once, then bubble along the focused path. One means the path was
// found, two means a handler consumed it; siblings never receive the event.
static int key_path(int index, int target, ZxValue payload) {
  Node *node = &zx_ui.bundle->node[index];
  int found = index == target || target < 0;
  for (int i = 0; !found && i < node->nkids; i++) {
    int result = key_path(node->kids[i], target, payload);
    if (result == 2) {
      return 2;
    }
    found = result;
  }
  if (!found) {
    return 0;
  }
  if (node->key_event != 0xffff && !zx_ui_node_flag(node, SEM_DISABLED) &&
      zx_truth(zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[node->key_event],
                             payload))) {
    return 2;
  }
  return 1;
}

int zx_ui_key_event(unsigned long key, const char *text) {
  int focused = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle), handled = 0;
  if (focused >= 0 && !ui_dialog_allows(zx_ui.bundle, focused)) {
    return 0;
  }
  ZxValue payload = zx_key_event(zx_ui.runtime, key, text, platform_modifiers());
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  if (key == 0xff1b &&
      (zx_ui.dropdown.open || zx_ui.popovers.count || zx_ui.bundle->modal_root)) {
    // Let the top layer dismiss before an ancestor's application navigation.
    if (focused >= 0) {
      Node *node = &zx_ui.bundle->node[focused];
      if (node->key_event != 0xffff && !zx_ui_node_flag(node, SEM_DISABLED)) {
        handled = zx_truth(zx_event_call(
            zx_ui.runtime, zx_ui.events.heap->items[node->key_event], payload));
      }
    }
  } else {
    for (int i = 0; i < zx_ui.bundle->nrootkids; i++) {
      int result = key_path(zx_ui.bundle->rootkids[i], focused, payload);
      if (result == 2) {
        handled = 1;
        break;
      }
      if (result && focused >= 0) {
        break;
      }
    }
  }
  zx_ui.runtime->roots = guard.parent;
  if (handled) {
    zx_ui.reveal_focus = 1;
  }
  if (handled || (zx_ui.popovers.count && (key == 0xff09 || key == 0xfe20))) {
    zx_ui_update();
  }
  return handled;
}

int zx_ui_back(void) {
  return zx_ui_dismiss() || zx_ui_key_event(0xff1b, "");
}

int zx_ui_form_enter(void) {
  int current = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  if (current < 0 || !ui_dialog_allows(zx_ui.bundle, current) ||
      !implicit_form_submit(current)) {
    return 0;
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
  return 1;
}

void zx_ui_key(unsigned long key, const char *text) {
  if (zx_ui_key_event(key, text)) {
    return;
  }
  if (key == 0xff1b && zx_ui_dismiss()) {
    return;
  }
  int current = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  if (current >= 0 && range_kind(&zx_ui.bundle->node[current]) &&
      ui_dialog_allows(zx_ui.bundle, current)) {
    Node *node = &zx_ui.bundle->node[current];
    double value;
    if (!zx_ui_node_flag(node, SEM_DISABLED) &&
        !zx_ui_node_flag(node, SEM_ARIA_DISABLED) && range_key(node, key, &value)) {
      if (value != node->range->value) {
        zx_ui_range_publish(node, value, 1, 1);
      }
      zx_ui.reveal_focus = 1;
      zx_ui_update();
      return;
    }
  }
  if (key == 0xff0d && zx_ui_form_enter()) {
    return;
  }
  if (!zx_ui.focused_input && current >= 0 &&
      choice_kind(&zx_ui.bundle->node[current]) == 2 &&
      (key == 0xff51 || key == 0xff52 || key == 0xff53 || key == 0xff54)) {
    const char *group = zx_ui_node_string(&zx_ui.bundle->node[current], SEM_NAME);
    int direction = (key == 0xff51 || key == 0xff52) ? -1 : 1;
    if (*group) {
      for (int i = 1; i <= zx_ui.bundle->nnode; i++) {
        int at = (current + direction * i + zx_ui.bundle->nnode) % zx_ui.bundle->nnode;
        Node *node = &zx_ui.bundle->node[at];
        if (choice_kind(node) == 2 &&
            !strcmp(zx_ui_node_string(node, SEM_NAME), group) && node->w > 0 &&
            node->h > 0 && !zx_ui_node_flag(node, SEM_DISABLED) &&
            ui_dialog_allows(zx_ui.bundle, at)) {
          zx_ui_activate(at);
          return;
        }
      }
    }
  }
  if (!zx_ui.focused_input && !zx_ui.dropdown.open && current >= 0 &&
      (key == 0xff0d || key == ' ')) {
    Node *node = &zx_ui.bundle->node[current];
    if (select_tag(node, "button") || choice_kind(node) || node->svg ||
        (key == 0xff0d && select_tag(node, "a"))) {
      zx_ui_activate(current);
      return;
    }
  }
  int option = -1,
      result = select_key(
          &zx_ui.dropdown, zx_ui.bundle, key,
          platform_modifiers() & (PlatformControl | PlatformAlt) ? "" : text, &option);
  if (result == 2) {
    zx_ui_select_commit(option);
  }
  if (!result) {
    if (key == 0xff55 || key == 0xff56) {
      zx_ui_scroll_focus((key == 0xff55 ? -1 : 1) * zx_ui.bundle->scene.h * 4 / 5);
      return;
    }
    zx_ui_input_key(key, text);
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
}
