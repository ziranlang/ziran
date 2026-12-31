#include "internal.h"
#include "../events.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void select_changed(const Node *node, ZxValue value) {
  ZxValue roots[] = {
      value,
      node->input_event == 0xffff ? zx_void()
                                  : zx_ui.events.heap->items[node->input_event],
      node->change_event == 0xffff ? zx_void()
                                   : zx_ui.events.heap->items[node->change_event]};
  ZxRoots scope = {zx_ui.runtime->roots, roots, 3};
  zx_ui.runtime->roots = &scope;
  for (int i = 1; i < 3; i++) {
    if (roots[i].type == ZX_FUNCTION) {
      zx_call(zx_ui.runtime, roots[i], roots, 1);
    }
  }
  zx_ui.runtime->roots = scope.parent;
}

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
  select_changed(node, zx_utf8(zx_ui.runtime, zx_ui.bundle->node[option].option_value));
}

void zx_ui_select_picked(void) {
  Bundle *b = zx_ui.bundle;
  int index = select_focused(&zx_ui.dropdown, b);
  if (index < 0) {
    return;
  }
  select_store_picks(&zx_ui.dropdown, b);
  ZxValue values = zx_array(zx_ui.runtime, NULL, 0);
  ZxRoots scope = {zx_ui.runtime->roots, &values, 1};
  zx_ui.runtime->roots = &scope;
  for (int i = index + 1; i < b->nnode; i++) {
    if (b->node[i].select_picked && select_list(b, i) == index) {
      zx_set(zx_ui.runtime, values, zx_number((double)values.heap->length),
             zx_utf8(zx_ui.runtime, b->node[i].option_value));
    }
  }
  select_changed(&b->node[index], values);
  zx_ui.runtime->roots = scope.parent;
}

SelectMode zx_ui_select_mode(void) {
  unsigned modifiers = platform_modifiers();
  return modifiers & PlatformShift     ? SELECT_RANGE
         : modifiers & PlatformControl ? SELECT_TOGGLE
                                       : SELECT_ONLY;
}

static int dismiss_popup(void) {
  if (zx_ui.dropdown.open) {
    zx_ui.dropdown.open = 0;
    zx_ui_update();
    return 1;
  }
  for (size_t i = zx_ui.popovers.count; i > 0; i--) {
    int at = ui_node_find(zx_ui.bundle, zx_ui.popovers.layers[i - 1].id);
    if (at >= 0 && zx_ui.bundle->node[at].popover_persistent) {
      continue;
    }
    if (at >= 0 && zx_ui.bundle->node[at].dismiss_event != 0xffff) {
      zx_call(zx_ui.runtime,
              zx_ui.events.heap->items[zx_ui.bundle->node[at].dismiss_event], NULL, 0);
    }
    zx_ui_update();
    return 1;
  }
  return 0;
}

/* What closes the dialog is up to its closedby, as in HTML: "any" also takes a press
 * beside it, "none" nothing. An open dialog here is always modal, and a modal one
 * without a valid value takes close requests only: Escape and Back. A dialog that has
 * to know which of the two it was hears of the press through onDismiss instead. */
int zx_ui_dismiss_dialog(int beside) {
  if (!zx_ui.bundle->modal_root) {
    return 0;
  }
  const Node *dialog = &zx_ui.bundle->node[zx_ui.bundle->modal_root - 1];
  const SemAttr *closed = ui_node_attribute(dialog, SEM_CLOSEDBY);
  const char *by = closed && closed->str ? closed->str : "";
  if (beside ? strcasecmp(by, "any") : !strcasecmp(by, "none")) {
    return 0;
  }
  int event = beside && dialog->dismiss_event != 0xffff ? dialog->dismiss_event
                                                        : dialog->cancel_event;
  if (event != 0xffff) {
    zx_call(zx_ui.runtime, zx_ui.events.heap->items[event], NULL, 0);
  }
  zx_ui_update();
  return 1;
}

int zx_ui_dismiss(void) {
  return dismiss_popup() || zx_ui_dismiss_dialog(0);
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

int zx_ui_form_button(int index) {
  return ui_form_submit_button(zx_ui.bundle, index) &&
         ui_form_owner(zx_ui.bundle, index) >= 0;
}

static int valid_email(const char *s) {
  const char *at = strchr(s, '@');
  if (!at || at == s || !at[1] || strchr(at + 1, '@')) {
    return 0;
  }
  for (const char *p = s; *p; p++) {
    if ((unsigned char)*p <= ' ') {
      return 0;
    }
  }
  const char *domain = at + 1;
  if (domain[0] == '.' || domain[strlen(domain) - 1] == '.' || strstr(domain, "..")) {
    return 0;
  }
  return 1;
}

static int valid_url(const char *s) {
  const char *colon = strchr(s, ':');
  if (!colon || colon == s) {
    return 0;
  }
  for (const char *p = s; p < colon; p++) {
    unsigned char c = (unsigned char)*p;
    int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    int rest = (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
    if (!alpha && (p == s || !rest)) {
      return 0;
    }
  }
  return 1;
}

static int radio_checked(const Bundle *b, int form, const char *group) {
  for (int i = 0; i < b->nnode; i++) {
    const Node *n = &b->node[i];
    if (choice_kind(n) == 2 && ui_form_owner(b, i) == form &&
        !zx_ui_node_flag(n, SEM_DISABLED) &&
        !strcmp(select_string(n, SEM_NAME), group) && zx_ui_node_flag(n, SEM_CHECKED)) {
      return 1;
    }
  }
  return 0;
}

static int form_invalid_control(int form) {
  const Bundle *b = zx_ui.bundle;
  for (int i = 0; i < b->nnode; i++) {
    const Node *c = &b->node[i];
    if (ui_form_owner(b, i) != form || zx_ui_node_flag(c, SEM_DISABLED) ||
        range_kind(c) || ui_form_submit_button(b, i)) {
      continue;
    }
    int required = zx_ui_node_flag(c, SEM_REQUIRED);
    int choice = choice_kind(c);
    if (choice == 1) {
      if (required && !zx_ui_node_flag(c, SEM_CHECKED)) {
        return i;
      }
      continue;
    }
    if (choice == 2) {
      if (required) {
        const char *group = select_string(c, SEM_NAME);
        if (*group ? !radio_checked(b, form, group)
                   : !zx_ui_node_flag(c, SEM_CHECKED)) {
          return i;
        }
      }
      continue;
    }
    if (!select_tag(c, "input") && !select_tag(c, "textarea") &&
        !select_tag(c, "select")) {
      continue;
    }
    const char *value = select_string(c, SEM_VALUE);
    if (select_tag(c, "select")) {
      value = c->select_choice >= 0 ? b->node[c->select_choice].option_value : "";
    }
    if (required && !*value) {
      return i;
    }
    if (*value && select_tag(c, "input")) {
      const char *type = select_string(c, SEM_TYPE);
      if (!strcasecmp(type, "email") && !valid_email(value)) {
        return i;
      }
      if (!strcasecmp(type, "url") && !valid_url(value)) {
        return i;
      }
    }
  }
  return -1;
}

void zx_ui_form_submitted(void) {
  zx_ui.form_submission++;
  zx_ui.refresh_pending = 1;
}

unsigned zx_ui_form_submission(void) {
  return zx_ui.form_submission;
}

static ZxValue submit_success(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  zx_ui_form_submitted();
  return zx_void();
}

int zx_ui_unfold(int index) {
  const Bundle *b = zx_ui.bundle;
  if (!b->node[index].opener) {
    return 0;
  }
  choice_store(&zx_ui.choices,
               zx_ui_node_string(&b->node[b->node[index].parent], SEM_ID));
  return 1;
}

static ZxValue submit_noop(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)r;
  (void)self;
  (void)args;
  (void)count;
  return zx_void();
}

static void submit_form(int form) {
  int invalid = form_invalid_control(form);
  if (invalid >= 0) {
    const Node *c = &zx_ui.bundle->node[invalid];
    ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, invalid, 1);
    if (!choice_kind(c) && !select_tag(c, "select")) {
      zx_ui_input_focus(invalid);
    } else {
      zx_ui_input_focus(-1);
    }
    zx_ui.reveal_focus = 1;
    return;
  }
  Node *node = &zx_ui.bundle->node[form];
  if (node->submit_event != 0xffff) {
    ZxValue roots[] = {zx_void(), zx_void(), zx_void(),
                       zx_void(), zx_void(), zx_void()};
    ZxRoots guard = {zx_ui.runtime->roots, roots, 6};
    zx_ui.runtime->roots = &guard;
    roots[0] = zx_native_closure(zx_ui.runtime, submit_noop, NULL, 0);
    roots[1] = zx_utf8(zx_ui.runtime, "preventDefault");
    roots[2] = zx_utf8(zx_ui.runtime, "stopPropagation");
    roots[4] = zx_utf8(zx_ui.runtime, "submitted");
    roots[5] = zx_native_closure(zx_ui.runtime, submit_success, NULL, 0);
    ZxValue keys[] = {roots[1], roots[2], roots[4]};
    ZxValue values[] = {roots[0], roots[0], roots[5]};
    roots[3] = zx_object(zx_ui.runtime, keys, values, 3);
    zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[node->submit_event],
                  roots[3]);
    zx_ui.runtime->roots = guard.parent;
  }
}

int zx_ui_form_submit(int index) {
  int form = ui_form_owner(zx_ui.bundle, index);
  if (form < 0 || !ui_dialog_allows(zx_ui.bundle, index)) {
    return 0;
  }
  submit_form(form);
  return 1;
}

/* KEYBOARD is whether the focus that moves shows its ring, as after a key. */
static int activate(int index, int keyboard) {
  if (index < 0 || index >= zx_ui.bundle->nnode ||
      !ui_dialog_allows(zx_ui.bundle, index)) {
    return 0;
  }
  Node *node = &zx_ui.bundle->node[index];
  int editor = select_tag(node, "textarea") ||
               (select_tag(node, "input") && !choice_kind(node) && !range_kind(node) &&
                !ui_form_submit_button(zx_ui.bundle, index));
  if ((!editor && node->event == 0xffff && !choice_kind(node) && !node->opener &&
       !zx_ui_form_button(index) && !ui_node_web_link(node)) ||
      node->w <= 0 || node->h <= 0 || zx_ui_node_flag(node, SEM_DISABLED) ||
      zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
    return 0;
  }
  ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, index, keyboard);
  zx_ui_input_focus(editor ? index : -1);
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

int zx_ui_activate(int index) {
  return activate(index, 1);
}

int zx_ui_activate_pointer(int index) {
  return activate(index, 0);
}

static int key_handlers(unsigned long key, const char *text) {
  int focused = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle), handled = 0;
  if (focused >= 0 && !ui_dialog_allows(zx_ui.bundle, focused)) {
    return 0;
  }
  ZxValue payload = zx_key_event(zx_ui.runtime, key, text, platform_modifiers());
  ZxRoots guard = {zx_ui.runtime->roots, &payload, 1};
  zx_ui.runtime->roots = &guard;
  // Bubble directly through parent links. Without focus only roots receive keys.
  int invoked = 0;
  for (int root = 0, index = focused;
       index >= 0 || (focused < 0 && root < zx_ui.bundle->nrootkids);) {
    if (focused < 0) {
      index = zx_ui.bundle->rootkids[root++];
    }
    if (zx_ui.popovers.next_serial && zx_ui_node_window(index) != zx_ui.key_window) {
      break;
    }
    const Node *node = &zx_ui.bundle->node[index];
    index = node->parent;
    if (node->key_event == EVENT_ENTRY || zx_ui_node_flag(node, SEM_DISABLED)) {
      continue;
    }
    invoked++;
    if (zx_truth(zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[node->key_event],
                               payload))) {
      handled = 1;
      break;
    }
  }
  for (int i = 0; !handled && i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->document_key_event == EVENT_ENTRY ||
        (zx_ui.popovers.next_serial && zx_ui_node_window(i) != zx_ui.key_window)) {
      continue;
    }
    invoked++;
    handled = zx_truth(zx_event_call(
        zx_ui.runtime, zx_ui.events.heap->items[node->document_key_event], payload));
  }
  zx_ui.runtime->roots = guard.parent;
  // Forwarded input may only affect a later frame. Never suppress a refresh
  // owed to an earlier handler or a pending focus request.
  if (handled && invoked == 1 && !zx_ui.pending_focus) {
    ZxValue refresh = zx_ui_get(payload, "refresh");
    if (refresh.type == ZX_BOOLEAN && !refresh.number) {
      return 1;
    }
  }
  if (handled) {
    zx_ui.reveal_focus = 1;
  }
  if (handled || (zx_ui.popovers.count && (key == 0xff09 || key == 0xfe20))) {
    zx_ui_update();
  }
  return handled;
}

static int key_event(unsigned long key, const char *text) {
  // Escape and system Back dismiss one layer before focused controls or app navigation.
  // In HTML the page sees Escape before its dialog and may keep the dialog open.
  int escape = key == 0xff1b;
  if (escape && (zx_ui.html_input ? dismiss_popup() : zx_ui_dismiss())) {
    return 1;
  }
  return key_handlers(key, text) ||
         (escape && zx_ui.html_input && zx_ui_dismiss_dialog(0));
}

/* A modifier alone belongs to a click as often as to a key. */
static void keys_used(unsigned long key) {
  zx_ui.dialogs.keys |= key < 0xffe1 || key > 0xffee;
}

int zx_ui_key_event(unsigned long key, const char *text) {
  keys_used(key);
  if (ui_dialog_key_spent(&zx_ui.dialogs, key, zx_frame_clock())) {
    return 1;
  }
  return key_event(key, text);
}

/* The Back of a phone is no key: focus that it moves shows no ring. */
int zx_ui_back(void) {
  return key_event(0xff1b, "");
}

int zx_ui_form_enter(void) {
  int current = ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle);
  if (current < 0 || !ui_dialog_allows(zx_ui.bundle, current)) {
    return 0;
  }
  int target = ui_form_implicit_target(zx_ui.bundle, current);
  if (target == UI_FORM_ENTER_IGNORED) {
    return 0;
  }
  if (target >= 0 && ui_dialog_allows(zx_ui.bundle, target)) {
    const Node *node = &zx_ui.bundle->node[target];
    if (ui_node_tag(node, "form")) {
      submit_form(target);
    } else if (!ui_node_flag(node, SEM_ARIA_DISABLED)) {
      zx_ui_dispatch_click(target, node->x + node->w / 2, node->y + node->h / 2, 0);
    }
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
  return 1;
}

void zx_ui_key(unsigned long key, const char *text) {
  keys_used(key);
  if (ui_dialog_key_spent(&zx_ui.dialogs, key, zx_frame_clock())) {
    return;
  }
  /* Composition owns Enter and deletion before rich key handlers can split
   * or merge blocks. The IME publishes its committed text separately. */
  if (zx_ui.focused_input && *platform_composition_text() &&
      (key == 0xff0d || key == 0xff08 || key == 0xffff)) {
    return;
  }
  if (key_event(key, text) || zx_ui_text_key(key)) {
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
    if (select_tag(node, "button") || zx_ui_form_button(current) || choice_kind(node) ||
        node->svg || node->opener || (key == 0xff0d && select_tag(node, "a"))) {
      zx_ui_activate(current);
      return;
    }
  }
  int option = -1,
      result =
          select_key(&zx_ui.dropdown, zx_ui.bundle, key,
                     platform_modifiers() & (PlatformControl | PlatformAlt) ? "" : text,
                     zx_ui_select_mode(), &option);
  if (result == 2) {
    zx_ui_select_commit(option);
  } else if (result == 3) {
    zx_ui_select_picked();
  }
  if (!result) {
    if (key == 0xff55 || key == 0xff56) {
      zx_ui_scroll_page(key == 0xff55 ? -1 : 1);
      return;
    }
    if (zx_ui_input_key(key, text)) {
      return;
    }
  }
  zx_ui.reveal_focus = 1;
  zx_ui_update();
}
