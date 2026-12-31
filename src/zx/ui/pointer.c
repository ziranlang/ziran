#include "internal.h"
#include "../../ui/pinch.h"
#include "../events.h"
#include "../../ui/labels.h"
#include "../../ui/svg.h"
#include "../../ui/selection.h"
#include "../../ui/scene3d.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

void zx_ui_popover_outside(int x, int y) {
  if (zx_ui.dropdown.open) {
    return;
  }
  for (size_t i = zx_ui.popovers.count; i > 0; i--) {
    int at = ui_node_find(zx_ui.bundle, zx_ui.popovers.layers[i - 1].id);
    if (at < 0) {
      return;
    }
    Node *node = &zx_ui.bundle->node[at];
    if (node->popover_persistent) {
      continue;
    }
    int anchor = ui_node_find(zx_ui.bundle, node->popover_anchor);
    if (ui_popover_hit(&zx_ui.popovers, zx_ui.bundle, x, y) == at) {
      return;
    }
    if (anchor >= 0) {
      if (ui_node_box_hit(zx_ui.bundle, anchor, x, y)) {
        return;
      }
    }
    if (node->dismiss_event == 0xffff) {
      return;
    }
    size_t before = zx_ui.popovers.count;
    zx_call(zx_ui.runtime, zx_ui.events.heap->items[node->dismiss_event], NULL, 0);
    zx_ui_update();
    if (before == zx_ui.popovers.count) {
      return;
    }
    i = zx_ui.popovers.count + 1;
  }
}

/* Buttons keep the coordinates of their element, which a transform maps
 * into the window. LX and LY receive the pixel in those coordinates. */
static int button_hit(const AppButton *b, int x, int y, int *lx, int *ly) {
  double px, py;
  if (b->arg < 0 || b->arg >= zx_ui.bundle->nnode ||
      !ui_node_hit_point(zx_ui.bundle, b->arg, x, y, &px, &py)) {
    return 0;
  }
  const short *slop = zx_ui.bundle->node[b->arg].press_slop;
  if (px < (double)b->x - slop[3] || py < (double)b->y - slop[0] ||
      px >= (double)b->x + b->w + slop[1] || py >= (double)b->y + b->h + slop[2]) {
    return 0;
  }
  *lx = (int)floor(px);
  *ly = (int)floor(py);
  return 1;
}

static AppButton *click_target(int x, int y, int *lx, int *ly) {
  zx_ui_popover_outside(x, y);
  int popup = ui_popover_hit(&zx_ui.popovers, zx_ui.bundle, x, y);
  for (int i = zx_ui.bundle->scene.nbutton - 1; i >= 0; i--) {
    AppButton *b = &zx_ui.bundle->scene.button[i];
    if (!button_hit(b, x, y, lx, ly)) {
      continue;
    }
    Node *hit = &zx_ui.bundle->node[b->arg];
    if (zx_ui.bundle->style[hit->style_id].pointer_events) {
      continue;
    }
    if (!ui_dialog_pointer_allows(zx_ui.bundle, b->arg) ||
        (popup >= 0 && !ui_node_contains(zx_ui.bundle, popup, b->arg))) {
      continue;
    }
    if (b->kind == 5 && !svg_hit(zx_ui.bundle, b->arg, *lx, *ly)) {
      continue;
    }
    if (b->kind == 10 && !scene3d_hit(zx_ui.bundle, b->arg, *lx, *ly)) {
      continue;
    }
    return b;
  }
  return NULL;
}

static int click_disabled(const AppButton *b) {
  return zx_ui_node_flag(&zx_ui.bundle->node[b->arg], SEM_DISABLED) ||
         zx_ui_node_flag(&zx_ui.bundle->node[b->arg], SEM_ARIA_DISABLED);
}

static int click_slop(void) {
  return zx_ui.pointer_type && strcmp(zx_ui.pointer_type, "mouse") &&
                 *zx_ui.pointer_type
             ? 100
             : 4;
}

/* A press focuses the nearest focusable element around what it hits. Look no
 * further out than BOUND, or everywhere when it is negative. HTML has no such
 * bound, and a press on nothing focusable removes the focus. */
static int press_focus(int x, int y, int bound) {
  int at = ui_pointer_hit(zx_ui.bundle, x, y), limit = zx_ui.html_input ? -1 : bound;
  while (at >= 0 && at != limit && !ui_dialog_focusable(zx_ui.bundle, at)) {
    at = zx_ui.bundle->node[at].parent;
  }
  if (at >= 0 || !zx_ui.html_input) {
    return at >= 0 ? at : bound;
  }
  /* A rich text field lies behind the text it draws, not around it. */
  while (bound >= 0 && !ui_dialog_focusable(zx_ui.bundle, bound)) {
    bound = zx_ui.bundle->node[bound].parent;
  }
  return bound;
}

/* What a tap does while a text field has the focus, by the persistTaps of the rules
 * around it. "never": it only takes the focus away. "handled": it does so when nothing
 * reacts to it. "always": the field keeps the focus. */
typedef enum { TAPS_FREE, TAPS_NEVER, TAPS_HANDLED, TAPS_ALWAYS } TapRule;

static int tap_dismisses;
static int press_x, press_y;

static TapRule tap_rule(int hit) {
  if (!zx_ui.focused_input || !zx_ui.pointer_type ||
      strcmp(zx_ui.pointer_type, "touch")) {
    return TAPS_FREE;
  }
  TapRule found = TAPS_FREE;
  for (int at = hit; at >= 0; at = zx_ui.bundle->node[at].parent) {
    const Node *node = &zx_ui.bundle->node[at];
    if (select_tag(node, "input") || select_tag(node, "textarea")) {
      return TAPS_FREE;
    }
    if (node->scroll_rules == EVENT_ENTRY) {
      continue;
    }
    ZxValue rule = zx_ui_evaluate(
        zx_ui_get(zx_ui.events.heap->items[node->scroll_rules], "persistTaps"));
    if (zx_ui_key_is(rule, "never")) {
      return TAPS_NEVER;
    }
    if (zx_ui_key_is(rule, "handled")) {
      found = TAPS_HANDLED;
    } else if (zx_ui_key_is(rule, "always") && found == TAPS_FREE) {
      found = TAPS_ALWAYS;
    }
  }
  return found;
}

static void click_outside(int x, int y) {
  int hit = ui_pointer_hit(zx_ui.bundle, x, y), called = 0;
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    const Node *node = &zx_ui.bundle->node[i];
    if (node->outside_event == EVENT_ENTRY ||
        (hit >= 0 && ui_node_contains(zx_ui.bundle, i, hit))) {
      continue;
    }
    zx_event_call(zx_ui.runtime, zx_ui.events.heap->items[node->outside_event],
                  zx_void());
    called = 1;
  }
  if (called) {
    zx_ui_update();
  }
}

/* A finger has no key to add a choice with, so each tap adds or removes one. */
static void click_list(int list, int option) {
  Bundle *b = zx_ui.bundle;
  if (select_focused(&zx_ui.dropdown, b) != list) {
    select_focus(&zx_ui.dropdown, b, list, 0);
  }
  if (b->node[option].tag != UI_TAG_option || b->node[option].select_disabled) {
    return;
  }
  if (!select_many(&b->node[list])) {
    zx_ui_select_commit(option);
    return;
  }
  int touch = zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch");
  if (select_pick(&zx_ui.dropdown, b, option,
                  touch ? SELECT_TOGGLE : zx_ui_select_mode())) {
    zx_ui_select_picked();
  }
}

static int in_window(int x, int y) {
  const App *scene = &zx_ui.bundle->scene;
  if (x >= scene->w) {
    for (int i = 0; i < APP_PANELS; i++) {
      if (app_clip_contains(scene->panels[i].layer.box, x, y)) {
        return 1;
      }
    }
  }
  return (x >= 0 && y >= 0 && x < scene->w && y < scene->h) ||
         app_clip_contains(scene->picture.box, x, y);
}

void zx_ui_click(int x, int y) {
  zx_ui_text_tap(x, y);
  if (tap_dismisses) {
    tap_dismisses = 0;
    zx_ui_input_focus(-1);
    zx_ui_update();
    return;
  }
  if (!in_window(x, y)) {
    return;
  }
  click_outside(x, y);
  int option = -1, result = select_click(&zx_ui.dropdown, zx_ui.bundle, x, y, &option);
  if (result) {
    zx_ui.pointer.click_count = 0;
    if (result == 2) {
      zx_ui_select_commit(option);
    }
    zx_ui_update();
    return;
  }
  int lx, ly;
  AppButton *b = click_target(x, y, &lx, &ly);
  if (b) {
    int list = b->kind == 11 ? select_list(zx_ui.bundle, b->arg) : -1;
    if (click_disabled(b) ||
        (list >= 0 && zx_ui_node_flag(&zx_ui.bundle->node[list], SEM_DISABLED))) {
      zx_ui.pointer.click_count = 0;
      return;
    }
    zx_ui.pointer.consumed = 1;
    int keeps = tap_rule(b->arg) != TAPS_FREE;
    if (!keeps) {
      ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle,
                      press_focus(x, y, list >= 0 ? list : b->arg), 0);
    }
    /* A list box keeps its place for a range from click to click. */
    if (list < 0 || select_focused(&zx_ui.dropdown, zx_ui.bundle) != list) {
      free(zx_ui.dropdown.id);
      zx_ui.dropdown.id = NULL;
      zx_ui.dropdown.open = 0;
    }
    int clicks = ui_pointer_click(&zx_ui.pointer, zx_ui.bundle, b->arg, x, y,
                                  zx_frame_clock(), click_slop());
    if (b->kind == 3) {
      zx_ui_input_position(b, lx, ly, (platform_modifiers() & PlatformShift) != 0,
                           clicks);
      zx_ui.selecting = zx_ui.focused_input != NULL;
    } else if (!keeps) {
      zx_ui_input_focus(-1);
    }
    int consumed = zx_ui_dispatch_click(b->arg, x, y, clicks);
    if (consumed) {
      zx_ui_update();
      return;
    }
    if (b->kind == 8) {
      Node *node = &zx_ui.bundle->node[b->arg];
      double value = range_pointer(node, lx);
      if (value != node->range->value) {
        zx_ui_range_publish(node, value, 1, 1);
      }
    } else if (b->kind == 7) {
      int index = label_target(zx_ui.bundle, b->arg);
      if (ui_dialog_focusable(zx_ui.bundle, index)) {
        Node *target = &zx_ui.bundle->node[index];
        ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, index, 0);
        if (choice_kind(target) || select_tag(target, "button") ||
            ui_form_submit_button(zx_ui.bundle, index)) {
          zx_ui_activate_pointer(index);
        } else if (select_tag(target, "select")) {
          zx_ui_input_focus(-1);
          select_focus(&zx_ui.dropdown, zx_ui.bundle, index, 0);
        } else if (select_tag(target, "input") || select_tag(target, "textarea")) {
          zx_ui_input_focus(index);
        }
      }
    } else if (b->kind == 6) {
      zx_ui_choice_activate(&zx_ui.bundle->node[b->arg]);
    } else if (list >= 0) {
      click_list(list, b->arg);
    } else if (b->kind == 4) {
      if (zx_ui_node_flag(&zx_ui.bundle->node[b->arg], SEM_DISABLED)) {
        return;
      }
      select_focus(&zx_ui.dropdown, zx_ui.bundle, b->arg, 1);
    }
    zx_ui_update();
    return;
  }
  zx_ui.pointer.click_count = 0;
  if (tap_rule(ui_pointer_hit(zx_ui.bundle, x, y)) == TAPS_ALWAYS) {
    zx_ui_update();
    return;
  }
  int focus = press_focus(x, y, -1);
  if (focus >= 0 || zx_ui.html_input) {
    ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, focus, 0);
  }
  zx_ui_input_focus(-1);
  free(zx_ui.dropdown.id);
  zx_ui.dropdown.id = NULL;
  zx_ui.dropdown.open = 0;
  zx_ui_update();
}

void zx_ui_context_menu(int x, int y) {
  zx_ui.pointer.click_count = 0;
  if (zx_ui.pointer.down || tap_dismisses || !in_window(x, y)) {
    return;
  }
  int option = -1;
  if (select_click(&zx_ui.dropdown, zx_ui.bundle, x, y, &option)) {
    zx_ui_update();
    return;
  }
  int lx, ly;
  AppButton *b = click_target(x, y, &lx, &ly);
  int usable = b && !click_disabled(b);
#ifdef PLATFORM_MENUS
  /* As in browsers, a field takes the focus, and the caret unless it holds a selection.
   * Then the menu shows, unless a handler took the click. */
  int field = usable && b->kind == 3;
  if (field && (zx_ui_input_node() != &zx_ui.bundle->node[b->arg] ||
                zx_ui.editor.anchor == zx_ui.editor.cursor)) {
    ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, press_focus(x, y, b->arg), 0);
    zx_ui_input_position(b, lx, ly, 0, 1);
  }
  int control = b && ui_form_control(&zx_ui.bundle->node[b->arg]);
#endif
  int consumed = usable && zx_ui_dispatch_context_menu(b->arg, x, y, 0);
  zx_ui_update();
#ifdef PLATFORM_MENUS
  if (!consumed && field) {
    zx_ui_input_menu(x, y);
  } else if (!consumed && !control) {
    zx_ui_text_menu(ui_pointer_hit(zx_ui.bundle, x, y), x, y);
  }
#else
  (void)consumed;
#endif
}

int zx_ui_touch_menu(int x, int y) {
  int lx, ly;
  AppButton *b =
      tap_dismisses || !in_window(x, y) ? NULL : click_target(x, y, &lx, &ly);
  if (!b || click_disabled(b) || !zx_ui_dispatch_context_menu(b->arg, x, y, 1)) {
    return 0;
  }
  zx_ui.pointer.click_count = 0;
  zx_ui_update();
  return 1;
}

static Node *pointer_capture(void) {
  int index = ui_capture_find(zx_ui.bundle, zx_ui.pointer.capture);
  return index >= 0 ? &zx_ui.bundle->node[index] : NULL;
}

/* Only the synchronous dispatch owns this contact snapshot. Single-pointer
 * events retain their small payload and their existing mouse semantics. */
static UiPinch pinch;

static struct {
  float points[32 * 3];
  int count, changed, phase;
} contacts;

void zx_ui_offset(ZxValue packet, const char *const names[2], int target, int x,
                  int y) {
  ZxRuntime *r = zx_ui.runtime;
  int left, top;
  if (target >= 0 && ui_node_local_point(zx_ui.bundle, target, x, y, &left, &top)) {
    const Node *node = &zx_ui.bundle->node[target];
    zx_set(r, packet, zx_utf8(r, names[0]), zx_number(left - node->x));
    zx_set(r, packet, zx_utf8(r, names[1]), zx_number(top - node->y));
  }
}

/* A finger keeps the box it pressed until it lifts, also outside it. */
static int pointer_box(int x, int y) {
  return zx_ui.pointer.pressed ? ui_capture_find(zx_ui.bundle, zx_ui.pointer.pressed)
                               : ui_pointer_hit(zx_ui.bundle, x, y);
}

static void pointer_contacts(ZxRuntime *r, ZxValue packet) {
  static const char *const names[] = {"locationX", "locationY"};
  ZxValue touches[32], changed[32];
  size_t n = 0, m = 0;
  for (int i = 0; i < contacts.count; i++) {
    const float *point = contacts.points + i * 3;
    ZxValue keys[] = {zx_utf8(r, "identifier"), zx_utf8(r, "pageX"),
                      zx_utf8(r, "pageY")};
    ZxValue values[] = {zx_number(point[0]), zx_number(point[1]), zx_number(point[2])};
    ZxValue record = zx_object(r, keys, values, 3);
    int left = (int)roundf(point[1]), top = (int)roundf(point[2]);
    zx_ui_offset(record, names, pointer_box(left, top), left, top);
    if (contacts.phase != 3 && (contacts.phase != 2 || i != contacts.changed)) {
      touches[n++] = record;
    }
    if (contacts.phase == 1 || contacts.phase == 3 || i == contacts.changed) {
      changed[m++] = record;
    }
  }
  zx_set(r, packet, zx_utf8(r, "touches"), zx_array(r, touches, n));
  zx_set(r, packet, zx_utf8(r, "changedTouches"), zx_array(r, changed, m));
  zx_set(r, packet, zx_utf8(r, "touchPhase"), zx_number(contacts.phase));
}

ZxValue zx_ui_pointer_packet(int x, int y, int button, const char *type) {
  int box = pointer_box(x, y);
  ZxValue packet =
      zx_pointer_event(zx_ui.runtime, x, y, button, platform_modifiers(), type);
  static const char *const names[] = {"offsetX", "offsetY"};
  zx_ui_offset(packet, names, box, x, y);
  zx_ui_name_element(packet, "element", box);
  if (contacts.count) {
    pointer_contacts(zx_ui.runtime, packet);
  }
  return packet;
}

/* Where NODE is on the page. A press ends outside a region around the box that took
 * it, and only the renderer knows that box. */
ZxValue zx_ui_node_box(const Node *node, int x, int y) {
  ZxRuntime *r = zx_ui.runtime;
  int left, top;
  if (!ui_node_local_point(zx_ui.bundle, (int)(node - zx_ui.bundle->node), x, y, &left,
                           &top)) {
    return zx_void();
  }
  ZxValue keys[] = {zx_utf8(r, "x"), zx_utf8(r, "y"), zx_utf8(r, "width"),
                    zx_utf8(r, "height")};
  ZxValue values[] = {zx_number(x - (left - node->x)), zx_number(y - (top - node->y)),
                      zx_number(node->w), zx_number(node->h)};
  return zx_object(r, keys, values, 4);
}

static int pointer_event_result(Node *node, int kind, int x, int y, ZxValue *targets) {
  if (!node || node->pointer_event[kind] == 0xffff ||
      zx_ui_node_flag(node, SEM_DISABLED) || zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
    return 0;
  }
  ZxValue handler = zx_ui.events.heap->items[node->pointer_event[kind]];
  ZxValue packet = zx_ui_pointer_packet(x, y, zx_ui.pointer_button, zx_ui.pointer_type);
  zx_ui_name_element(packet, "listener", (int)(node - zx_ui.bundle->node));
  if (!kind) {
    zx_set(zx_ui.runtime, packet, zx_utf8(zx_ui.runtime, "box"),
           zx_ui_node_box(node, x, y));
  }
  ZxValue result = zx_event_call(zx_ui.runtime, handler, packet);
  if (targets && result.type == ZX_OBJECT) {
    *targets = zx_ui_get(result, "refreshBindings");
  }
  return result.type != ZX_BOOLEAN || zx_truth(result);
}

static int pointer_call(Node *node, int kind, int x, int y) {
  return pointer_event_result(node, kind, x, y, NULL);
}

void zx_ui_middle_press(int x, int y) {
  if (zx_ui.pointer.down) {
    return;
  }
  int target = ui_pointer_hit(zx_ui.bundle, x, y);
  while (target >= 0 && ui_dialog_pointer_allows(zx_ui.bundle, target)) {
    Node *node = &zx_ui.bundle->node[target];
    if (node->pointer_middle && node->pointer_event[0] != 0xffff &&
        !zx_ui_node_flag(node, SEM_DISABLED) &&
        !zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
      zx_ui.pointer_type = "mouse";
      zx_ui.pointer_button = 1;
      zx_ui.pointer.x = x;
      zx_ui.pointer.y = y;
      zx_ui.pointer.valid = zx_ui.pointer.down = 1;
      free(zx_ui.pointer.capture);
      zx_ui.pointer.capture = ui_capture_name(zx_ui.bundle, target);
      pointer_call(node, 0, x, y);
      zx_ui_update();
      return;
    }
    if (node->dialog_open || node->popover_open) {
      return;
    }
    target = node->parent;
  }
}

void zx_ui_middle_release(int x, int y) {
  if (zx_ui.pointer_button == 1) {
    zx_ui_pointer_up(x, y, 0);
  }
}

/* PointerYields is true, or a function that answers now. */
int zx_ui_gives_way(const Node *node) {
  if (range_kind(node)) {
    return zx_ui.ranges.waits;
  }
  if (node->pointer_yields == EVENT_ENTRY) {
    return 0;
  }
  ZxValue yields = zx_ui.events.heap->items[node->pointer_yields];
  return yields.type != ZX_FUNCTION ||
         zx_truth(zx_call(zx_ui.runtime, yields, NULL, 0));
}

int zx_ui_pointer_yield(int x, int y, int dx, int dy) {
  Node *held = pointer_capture();
  if (!held) {
    return 0;
  }
  int capture = (int)(held - zx_ui.bundle->node), vertical = abs(dy) >= abs(dx);
  if (!zx_ui_pan_takes(capture, vertical)) {
    /* A listener around a list can capture a press between its buttons.
     * Only a descendant on the original press path can claim that drag. */
    int pressed = pointer_box(press_x, press_y);
    if (!ui_node_contains(zx_ui.bundle, capture, pressed) ||
        !zx_ui_pan_takes(pressed, vertical)) {
      return 0;
    }
  }
  /* Sideways a range moves its own handle. */
  if ((range_kind(held) && !vertical) || !zx_ui_gives_way(held) ||
      zx_ui_responder_holds()) {
    return 0;
  }
  /* Cancel the pressed control at the current coordinates. The pan starts
   * where the finger went down, even when coalesced moves have already
   * crossed into another scroll container. */
  int start_x = press_x, start_y = press_y;
  zx_ui_pointer_up(x, y, 1);
  zx_ui.pointer.x = start_x;
  zx_ui.pointer.y = start_y;
  zx_ui.pointer.valid = zx_ui.pointer.down = 1;
  return 1;
}

/* The right button opens the context menu when pressed; its release reaches the
 * nearest onPointerUp. */
void zx_ui_secondary_release(int x, int y) {
  int button = zx_ui.pointer_button, invoked = 0;
  zx_ui.pointer_button = 2;
  for (int at = ui_pointer_hit(zx_ui.bundle, x, y);
       at >= 0 && !invoked && ui_dialog_pointer_allows(zx_ui.bundle, at);
       at = zx_ui.bundle->node[at].parent) {
    invoked = zx_ui.bundle->node[at].pointer_event[2] != 0xffff;
    if (invoked) {
      pointer_call(&zx_ui.bundle->node[at], 2, x, y);
    }
  }
  zx_ui.pointer_button = button;
  if (invoked) {
    zx_ui_update();
  }
}

static int modal_outside(int x, int y) {
  if (!zx_ui.bundle->modal_root || x < 0 || y < 0 || x >= zx_ui.bundle->scene.w ||
      y >= zx_ui.bundle->scene.h) {
    return 0;
  }
  if (ui_node_box_hit(zx_ui.bundle, zx_ui.bundle->modal_root - 1, x, y) ||
      ui_pointer_hit(zx_ui.bundle, x, y) >= 0) {
    return 0;
  }
  SelectMenu *menu = &zx_ui.dropdown;
  if (menu->open && x >= menu->x && y >= menu->y &&
      (double)x < (double)menu->x + menu->w && (double)y < (double)menu->y + menu->h) {
    return 0;
  }
  return 1;
}

static void pointer_up(int x, int y, int cancelled, int recenter);

// A paged stage has a centre slide and a neighbour on either side. Keep
// pointer capture through settling so that a single release updates the model.
static void finish_page(void) {
  PageGesture page = zx_ui.page;
  zx_ui.page = (PageGesture){0};
  pointer_up(page.end_x, page.end_y, !page.to, !page.to && page.tracking);
}

static void move_page(Node *node, int offset) {
  ScrollBox *box = node->scroll;
  if (box && box->x != offset) {
    box->x = offset;
    zx_ui_present_page(node);
  }
}

int zx_ui_page_frame(double time) {
  PageGesture *page = &zx_ui.page;
  Node *node = pointer_capture();
  if (!node || !node->scroll || !node->swipe_threshold) {
    zx_ui.page = (PageGesture){0};
    return -1;
  }
  if (!page->snapping) {
    // Pause live image replacement during motion. A held, stationary finger
    // must not block the application's timers or background work indefinitely.
    return time - page->started < 180 ? 0 : -1;
  }
  double t = (time - page->started) / page->duration;
  if (page->tracking) {
    if (t < 1) {
      return ZX_UI_UNCHANGED;
    }
    finish_page();
    return ZX_UI_CHANGED;
  }
  if (node->scroll->layout_x == page->to || t >= 1.25) {
    finish_page();
    return ZX_UI_CHANGED;
  }
  // The retained scroll moves the existing scene until the release callback
  // commits a new page. Rounding can leave successive samples at one pixel.
  if (t <= 0) {
    return ZX_UI_UNCHANGED;
  }
  double k = t >= 1 ? 0 : 1 - t;
  int offset = page->to + (int)lround((page->from - page->to) * k * k * k);
  if (offset == node->scroll->x) {
    return ZX_UI_UNCHANGED;
  }
  move_page(node, offset);
  return ZX_UI_PIXELS;
}

/* The lasting name of the type that a host gave. */
static const char *contact_type(const char *type) {
  return !strcmp(type, "touch")   ? "touch"
         : !strcmp(type, "pen")   ? "pen"
         : !strcmp(type, "mouse") ? "mouse"
                                  : "";
}

/* Native views require a fresh placement from the host on every frame. */
static int page_can_follow(const ScrollBox *box) {
  if (!box->slides || box->layout_x || zx_ui_panning()) {
    return 0;
  }
  for (int i = 0; i < zx_ui.bundle->nnode; i++) {
    if (ui_node_attribute(&zx_ui.bundle->node[i], SEM_NATIVE_VIEW)) {
      return 0;
    }
  }
  return 1;
}

static int pointer_press(int x, int y, const char *type, int refresh, int defer_style) {
  AppFollow finger = zx_ui.press_finger;
  zx_ui.press_finger = (AppFollow){0};
  zx_ui.press_style_pending = 0;
  zx_ui.pointer_at = zx_frame_clock();
  pinch = (UiPinch){0};
  zx_ui.dialogs.keys = 0;
  if (zx_ui.page.snapping) {
    finish_page();
  }
  if (zx_ui.pointer_button == 1) {
    zx_ui_pointer_up(x, y, 1);
  }
  const char *pointer_type = contact_type(type);
  if (zx_ui.pointer_type && strcmp(zx_ui.pointer_type, pointer_type)) {
    zx_ui.pointer.click_count = 0;
  }
  zx_ui.pointer_type = pointer_type;
  zx_ui.pointer.consumed = zx_ui.pointer.moved = 0;
  zx_ui.pointer.x = press_x = x;
  zx_ui.pointer.y = press_y = y;
  zx_ui.pointer.valid = zx_ui.pointer.down = 1;
  zx_ui.backdrop = BACKDROP_IDLE;
  tap_dismisses = 0;
  if (zx_ui.dropdown.open) {
    // An open select menu owns the press. Its click commits an option or
    // closes the menu, so no element beneath may capture the pointer.
    free(zx_ui.pointer.pressed);
    zx_ui.pointer.pressed = NULL;
    return 0;
  }
  if (modal_outside(x, y)) {
    // Keep the dialog up while Android decides whether this is a system
    // gesture. No part of the press may start a swipe on the page below.
    zx_ui.backdrop = BACKDROP_HELD;
    zx_ui.pointer.click_count = 0;
    free(zx_ui.pointer.pressed);
    zx_ui.pointer.pressed = NULL;
    return 1;
  }
  zx_ui_popover_outside(x, y);
  int popup = ui_popover_hit(&zx_ui.popovers, zx_ui.bundle, x, y);
  int hit = ui_pointer_hit(zx_ui.bundle, x, y);
  if (!strcmp(pointer_type, "mouse")) {
    zx_ui_text_press(hit, x, y);
  }
  free(zx_ui.pointer.pressed);
  if (tap_rule(hit) == TAPS_NEVER) {
    zx_ui.pointer.pressed = NULL;
    zx_ui.pointer.click_count = 0;
    tap_dismisses = 1;
    return 0;
  }
  zx_ui.pointer.pressed = hit >= 0 ? ui_capture_name(zx_ui.bundle, hit) : NULL;
  int invoked;
  zx_ui_pointer_hover(ui_pointer_target(&zx_ui.pointer, zx_ui.bundle), 0, &invoked);
  for (int i = zx_ui.bundle->scene.nbutton - 1; i >= 0; i--) {
    AppButton *b = &zx_ui.bundle->scene.button[i];
    int lx, ly;
    if (!button_hit(b, x, y, &lx, &ly) ||
        !ui_dialog_pointer_allows(zx_ui.bundle, b->arg) ||
        (b->kind == 5 && !svg_hit(zx_ui.bundle, b->arg, lx, ly))) {
      continue;
    }
    if (popup >= 0 && !ui_node_contains(zx_ui.bundle, popup, b->arg)) {
      continue;
    }
    Node *node = &zx_ui.bundle->node[b->arg];
    if (zx_ui.bundle->style[node->style_id].pointer_events) {
      continue;
    }
    if (b->kind == 10) {
      if (!scene3d_hit(zx_ui.bundle, b->arg, lx, ly)) {
        continue;
      }
      int clickable = 0;
      while (node->pointer_event[0] == 0xffff && node->scene3d &&
             !scene3d_is_root(node->scene3d) && node->parent >= 0) {
        clickable |= node->event != 0xffff;
        node = &zx_ui.bundle->node[node->parent];
      }
      /* A 3D object that takes taps keeps its press, so its click arrives. */
      if (clickable && scene3d_is_root(node->scene3d)) {
        break;
      }
    }
    if (range_kind(node) && !zx_ui_node_flag(node, SEM_DISABLED) &&
        !zx_ui_node_flag(node, SEM_ARIA_DISABLED)) {
      free(zx_ui.pointer.capture);
      zx_ui.pointer.capture =
          ui_capture_name(zx_ui.bundle, (int)(node - zx_ui.bundle->node));
      ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, b->arg, 0);
      zx_ui_input_focus(-1);
      free(zx_ui.dropdown.id);
      zx_ui.dropdown.id = NULL;
      zx_ui.dropdown.open = 0;
      zx_ui.ranges.start = node->range->value;
      zx_ui.ranges.changed = 0;
      zx_ui.ranges.waits = !strcmp(pointer_type, "touch");
      double value = range_pointer(node, lx);
      if (!zx_ui.ranges.waits && value != node->range->value) {
        zx_ui.ranges.changed = 1;
        zx_ui_range_publish(node, value, 1, 0);
      }
      zx_ui_update();
      return 1;
    }
    if ((node->pointer_event[0] != 0xffff || node->pinch_event != 0xffff) &&
        !zx_ui_node_flag(node, SEM_DISABLED)) {
      zx_ui.pointer.click_count = 0;
      free(zx_ui.pointer.capture);
      zx_ui.pointer.capture =
          ui_capture_name(zx_ui.bundle, (int)(node - zx_ui.bundle->node));
      int focus = press_focus(x, y, (int)(node - zx_ui.bundle->node));
      ui_dialog_focus(&zx_ui.dialogs, zx_ui.bundle, focus, 0);
      int blurred = zx_ui.html_input && zx_ui.focused_input &&
                    (focus < 0 || zx_ui_input_node() != &zx_ui.bundle->node[focus]);
      if (blurred) {
        zx_ui_input_focus(-1);
      }
      if (node->swipe_threshold > 0 && node->scroll &&
          node->scroll->retained == SCROLL_PAN && node->w > 0) {
        zx_ui.page =
            (PageGesture){.active = 1, .x = x, .y = y, .started = zx_frame_clock()};
        if (finger.gesture && !strcmp(type, "touch") && page_can_follow(node->scroll)) {
          zx_ui.page.follow = finger;
        }
      }
      if (pointer_call(node, 0, x, y) || invoked || blurred) {
        zx_ui_update();
      } else if (zx_ui.page.active) {
        if (!zx_ui.page.follow.gesture) {
          zx_ui_present_page(node);
        }
      } else if (defer_style) {
        /* Give a scroll gesture time to claim the finger before building a
         * pressed scene which would immediately be thrown away on cancel. */
        zx_ui.press_style_at =
            zx_frame_clock() + (node->pointer_yields == EVENT_ENTRY ? 0 : 100);
        zx_ui.press_style_pending = 1;
        zx_ui.press_style_revision = zx_ui_update_count();
      } else {
        zx_ui_update_pointer();
      }
      return 1;
    }
    if (b->kind == 3 && !click_disabled(b) &&
        (strcmp(zx_ui.pointer_type, "touch") ||
         ui_pointer_repeat(&zx_ui.pointer, zx_ui.bundle, b->arg, x, y, zx_frame_clock(),
                           click_slop()))) {
      zx_ui_click(x, y);
      return 1;
    }
    break;
  }
  if (refresh) {
    if (invoked) {
      zx_ui_update();
    } else {
      zx_ui_update_pointer();
    }
  }
  return 0;
}

static int pointer_down(int x, int y, const char *type, int defer_style) {
  zx_ui_touch_begin(x, y, contact_type(type));
  zx_ui_respond(TOUCH_START, x, y);
  int captured = pointer_press(x, y, type, 1, defer_style);
  zx_ui_touch(TOUCH_START, x, y);
  return captured;
}

int zx_ui_pointer_down(int x, int y, const char *type) {
  return pointer_down(x, y, type, 0);
}

int zx_ui_touch_down_on_frame(int x, int y) {
  return pointer_down(x, y, "touch", 1);
}

/* The element whose click waits for the release of the mouse, because another one can
 * still take the contact. */
static char *click_waits;

static char *waiting_click(int x, int y) {
  int lx, ly;
  const AppButton *b = click_target(x, y, &lx, &ly);
  int waits = b && b->kind != 3 && !click_disabled(b) &&
              zx_ui.bundle->node[b->arg].responder_event != EVENT_ENTRY;
  return waits ? ui_capture_name(zx_ui.bundle, b->arg) : NULL;
}

void zx_ui_press(int x, int y, const char *type) {
  if (!strcmp(type, "mouse") && zx_ui_bar_press(x, y)) {
    return;
  }
  zx_ui_touch_begin(x, y, contact_type(type));
  zx_ui_respond(TOUCH_START, x, y);
  int captured = pointer_press(x, y, type, 0, 0);
  zx_ui_touch(TOUCH_START, x, y);
  if (captured) {
    return;
  }
  free(click_waits);
  click_waits = waiting_click(x, y);
  unsigned long updates = zx_ui_update_count();
  if (!click_waits) {
    zx_ui_click(x, y);
  }
  if (zx_ui_update_count() == updates) {
    zx_ui_update();
  }
}

static ZxValue pinch_packet(UiPinchEvent e) {
  const char *phases[] = {"", "start", "move", "end", "cancel"};
  ZxRuntime *r = zx_ui.runtime;
  ZxValue keys[] = {zx_utf8(r, "phase"), zx_utf8(r, "clientX"), zx_utf8(r, "clientY"),
                    zx_utf8(r, "scale"), zx_utf8(r, "deltaX"),  zx_utf8(r, "deltaY")};
  ZxValue values[] = {zx_utf8(r, phases[e.phase]), zx_number(e.x),  zx_number(e.y),
                      zx_number(e.scale),          zx_number(e.dx), zx_number(e.dy)};
  return zx_object(r, keys, values, 6);
}

ZxValue zx_ui_pinch_handler(void) {
  Node *owner = pinch.active ? pointer_capture() : NULL;
  return owner && owner->pinch_event != 0xffff
             ? zx_ui.events.heap->items[owner->pinch_event]
             : zx_void();
}

void zx_ui_pinch_reconcile(ZxValue handler, int closing) {
  if (!pinch.active) {
    return;
  }
  Node *owner = pointer_capture();
  if (!closing && owner && owner->pinch_event != 0xffff) {
    return;
  }
  UiPinchEvent cancel = {4, pinch.x, pinch.y, pinch.scale, 0, 0};
  pinch = (UiPinch){0};
  zx_ui.pointer.down = zx_ui.pointer.valid = 0;
  zx_ui.pointer.consumed = 1;
  zx_ui.pointer.click_count = 0;
  free(zx_ui.pointer.capture);
  zx_ui.pointer.capture = NULL;
  free(zx_ui.pointer.pressed);
  zx_ui.pointer.pressed = NULL;
  zx_ui.page = (PageGesture){0};
  if (handler.type != ZX_VOID) {
    ZxRoots root = {zx_ui.runtime->roots, &handler, 1};
    zx_ui.runtime->roots = &root;
    zx_event_call(zx_ui.runtime, handler, pinch_packet(cancel));
    zx_ui.runtime->roots = root.parent;
  }
}

static void move_pointer(int x, int y);

void zx_ui_pointer_contacts(const float *points, int count, int changed, int phase) {
  if (!zx_ui.pointer.down || count < 1 || count > 32 || changed < 0 ||
      changed >= count) {
    return;
  }
  Node *owner = pointer_capture();
  while (owner && owner->pinch_event == 0xffff) {
    owner = owner->parent >= 0 ? &zx_ui.bundle->node[owner->parent] : NULL;
  }
  if (owner) {
    double samples[96];
    for (int i = 0; i < count * 3; i++) {
      samples[i] = points[i];
    }
    UiPinchEvent e = ui_pinch_update(&pinch, samples, count, changed, phase);
    if (e.phase) {
      int index = (int)(owner - zx_ui.bundle->node);
      zx_ui.pointer.consumed = 1;
      zx_ui.pointer.click_count = 0;
      if (e.phase == 1) {
        pointer_call(pointer_capture(), 3, zx_ui.pointer.x, zx_ui.pointer.y);
        free(zx_ui.pointer.capture);
        zx_ui.pointer.capture = ui_capture_name(zx_ui.bundle, index);
        zx_ui.page = (PageGesture){0};
      }
      ZxValue result = zx_event_call(
          zx_ui.runtime, zx_ui.events.heap->items[owner->pinch_event], pinch_packet(e));
      int refresh = result.type != ZX_BOOLEAN || zx_truth(result);
      if (e.phase >= 3) {
        if (phase == 3 || count == 1) {
          zx_ui_pointer_up((int)e.x, (int)e.y, 1);
        } else {
          int survivor = changed == 0 ? 1 : 0;
          zx_ui.pointer.x = (int)roundf(points[survivor * 3 + 1]);
          zx_ui.pointer.y = (int)roundf(points[survivor * 3 + 2]);
          pointer_call(pointer_capture(), 0, zx_ui.pointer.x, zx_ui.pointer.y);
        }
      }
      if (refresh) {
        zx_ui_update();
      }
      return;
    }
  }
  contacts.count = count;
  contacts.phase = phase;
  contacts.changed = changed;
  memcpy(contacts.points, points, (size_t)count * 3 * sizeof *points);
  int primary = phase == 2 && changed == 0 && count > 1 ? 1 : 0;
  int x = (int)roundf(points[primary * 3 + 1]),
      y = (int)roundf(points[primary * 3 + 2]);
  if (phase == 3 || (phase == 2 && count == 1)) {
    zx_ui_pointer_up(x, y, phase == 3);
  } else {
    if (phase != 1) {
      zx_ui_respond(phase == 0 ? TOUCH_START : TOUCH_END, x, y);
    }
    move_pointer(x, y);
    zx_ui_touch(phase == 0 ? TOUCH_START : phase == 1 ? TOUCH_MOVE : TOUCH_END, x, y);
  }
  contacts.count = 0;
}

static int page_offset(int dx, int width) {
  return dx < -width ? -width : dx > width ? width : dx;
}

static void drag_page(Node *node, int x, int y) {
  PageGesture *page = &zx_ui.page;
  int dx = page->x - x, dy = page->y - y;
  int moved = page->tracking || node->scroll->x;
  if (!moved && abs(dy) > 12 && abs(dy) >= abs(dx)) {
    page->vertical = 1;
  }
  if (page->vertical || (!moved && abs(dx) <= 3)) {
    return;
  }
  page->started = zx_frame_clock();
  if (page->follow.gesture && !contacts.count && node->scroll->slides &&
      node->scroll->retained == SCROLL_PAN) {
    if (!page->tracking) {
      page->tracking = 1;
      zx_ui_present_page(node);
    }
    return;
  }
  page->tracking = 0;
  page->follow.gesture = 0;
  move_page(node, page_offset(dx, node->w));
}

static void move_pointer(int x, int y) {
  if (zx_ui.backdrop != BACKDROP_IDLE) {
    return;
  }
  if (!contacts.count && zx_ui.pointer.valid && zx_ui.pointer.x == x &&
      zx_ui.pointer.y == y) {
    return;
  }
  if (zx_ui.pointer.down && ((double)x - zx_ui.pointer.click_x < -4 ||
                             (double)x - zx_ui.pointer.click_x > 4 ||
                             (double)y - zx_ui.pointer.click_y < -4 ||
                             (double)y - zx_ui.pointer.click_y > 4)) {
    zx_ui.pointer.click_count = 0;
  }
  zx_ui.pointer.x = x;
  zx_ui.pointer.y = y;
  zx_ui.pointer.valid = 1;
  if (zx_ui.dropdown.open) {
    if (select_hover(&zx_ui.dropdown, zx_ui.bundle, x, y)) {
      zx_ui_update_pointer();
    }
    return;
  }
  zx_ui_text_drag(x, y);
  Node *captured = pointer_capture();
  PageGesture *page = &zx_ui.page;
  if (page->active && captured && captured->swipe_threshold && captured->scroll) {
    if (!page->snapping) {
      drag_page(captured, x, y);
    }
    return;
  }
  if (captured && range_kind(captured)) {
    int changed = 0;
    int lx, ly;
    /* Hosts report a scroll after eight pixels. */
    if (zx_ui.ranges.waits) {
      zx_ui.ranges.waits = fabs((double)x - press_x) <= 8 ||
                           fabs((double)x - press_x) < fabs((double)y - press_y);
    }
    if (!zx_ui.ranges.waits && !zx_ui_node_flag(captured, SEM_DISABLED) &&
        !zx_ui_node_flag(captured, SEM_ARIA_DISABLED) &&
        ui_node_local_point(zx_ui.bundle, (int)(captured - zx_ui.bundle->node), x, y,
                            &lx, &ly)) {
      double value = range_pointer(captured, lx);
      if (value != captured->range->value) {
        changed = zx_ui.ranges.changed = 1;
        zx_ui_range_publish(captured, value, 1, 0);
      }
    }
    if (changed || ui_pointer_sync(&zx_ui.pointer, zx_ui.bundle,
                                   ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
                                   zx_ui.dialogs.keyboard)) {
      zx_ui_update();
    }
    return;
  }
  if (!captured && zx_ui.selecting) {
    Node *node = zx_ui_input_node();
    if (node) {
      for (int i = 0; i < zx_ui.bundle->scene.nbutton; i++) {
        AppButton *b = &zx_ui.bundle->scene.button[i];
        if (b->kind == 3 && b->arg == node - zx_ui.bundle->node) {
          int lx, ly;
          if (!ui_node_local_point(zx_ui.bundle, b->arg, x, y, &lx, &ly)) {
            return;
          }
          zx_ui_input_position(b, lx, ly, 1, 0);
          zx_ui_update();
          return;
        }
      }
    }
  }
  if (!captured && !zx_ui.pointer.down) {
    zx_ui.pointer_type = "mouse";
  }
  if (zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "mouse")) {
    zx_ui.pointer.moved = 1;
  }
  int target = ui_pointer_target(&zx_ui.pointer, zx_ui.bundle);
  int invoked;
  /* A small move can arrive before the list claims the finger. Keep the
   * deferred press deferred when handlers changed nothing. The scheduled
   * style pass samples the latest coordinates if the finger stays down. */
  if (zx_ui_pointer_hover(target, 1, &invoked)) {
    zx_ui_update();
  } else if (!(captured && zx_ui.press_style_pending &&
               zx_ui.press_style_revision == zx_ui_update_count()) &&
             ui_pointer_sync_target(&zx_ui.pointer, zx_ui.bundle, target,
                                    ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
                                    zx_ui.dialogs.keyboard)) {
    if (invoked) {
      zx_ui_update();
    } else {
      zx_ui_update_pointer();
    }
  } else if (invoked) {
    /* A move handler returning false needs no new tree, but may have moved a
     * scrollport. Publish the new geometry, including clips and hit targets. */
    for (const ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
      if (box->x != box->layout_x || box->y != box->layout_y) {
        zx_ui_update_pan();
        break;
      }
    }
  }
}

void zx_ui_pointer_move(int x, int y) {
  if (zx_ui_bar_drag(x, y)) {
    return;
  }
  int moved = x != zx_ui.pointer.x || y != zx_ui.pointer.y;
  move_pointer(x, y);
  if (moved && zx_ui.pointer.down) {
    zx_ui_touch(TOUCH_MOVE, x, y);
  }
}

static int settle_page(Node *captured, int x, int y, int *cancelled) {
  PageGesture *page = &zx_ui.page;
  int dx = page->x - x, dy = page->y - y;
  int commit = !*cancelled && !page->vertical && abs(dx) >= captured->swipe_threshold &&
               abs(dx) > 1.3 * abs(dy);
  /* The lift may be the last move. A followed strip stays at its layout
   * origin until now, so anchor the snap at the actual release position. */
  page->from =
      page->tracking ? page_offset(dx, captured->w) : captured->scroll->layout_x;
  page->to = commit ? (dx > 0 ? captured->w : -captured->w) : 0;
  if (!*cancelled && !page->snapping && page->from != page->to && captured->w > 0) {
    page->end_x = x;
    page->end_y = y;
    page->started = zx_frame_clock();
    page->duration = 75 + 130.0 * abs(page->from - page->to) / captured->w;
    page->snapping = 1;
    if (page->tracking) {
      captured->scroll->x = page->from;
    }
    zx_ui.pointer.down = 0;
    zx_ui_present_page(captured);
    return 1;
  }
  *cancelled = !commit;
  return 0;
}

static void release_pointer(int x, int y, int cancelled, int published, int recenter) {
  int unseen = cancelled && zx_ui.press_style_pending &&
               zx_ui.press_style_revision == zx_ui_update_count();
  zx_ui.press_style_pending = 0;
  zx_ui_text_release();
  pinch = (UiPinch){0};
  Node *captured = pointer_capture();
  PageGesture *page = &zx_ui.page;
  if (page->active && captured && captured->swipe_threshold && captured->scroll) {
    if (settle_page(captured, x, y, &cancelled)) {
      return;
    }
  }
  *page = (PageGesture){0};
  zx_ui.pointer.x = x;
  zx_ui.pointer.y = y;
  zx_ui.pointer.down = 0;
  zx_ui.selecting = 0;
  if (cancelled) {
    zx_ui.pointer.click_count = 0;
  }
  if (cancelled || (zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch"))) {
    zx_ui.pointer.valid = 0;
  } else if (zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "mouse")) {
    /* A click may replace the pressed node under a stationary mouse. Allow
     * hover on its replacement as soon as capture ends. */
    zx_ui.pointer.moved = 1;
  }
  if (zx_ui.backdrop != BACKDROP_IDLE) {
    int dismiss = !cancelled && zx_ui.backdrop == BACKDROP_HELD && modal_outside(x, y);
    zx_ui.backdrop = BACKDROP_IDLE;
    zx_ui.pointer.consumed = 1;
    if (dismiss) {
      zx_ui_dismiss_dialog(1);
    }
    return;
  }
  ZxValue targets = zx_void();
  if (captured && range_kind(captured)) {
    int lx, ly;
    if (!cancelled && !zx_ui_node_flag(captured, SEM_DISABLED) &&
        !zx_ui_node_flag(captured, SEM_ARIA_DISABLED) &&
        ui_node_local_point(zx_ui.bundle, (int)(captured - zx_ui.bundle->node), x, y,
                            &lx, &ly)) {
      double value = range_pointer(captured, lx);
      int input = value != captured->range->value;
      zx_ui_range_publish(captured, value, input,
                          (zx_ui.ranges.changed || input) &&
                              value != zx_ui.ranges.start);
    }
  } else {
    double start = zx_ui.frame_timing && captured ? zx_frame_clock() : 0;
    if (pointer_event_result(captured, cancelled ? 3 : 2, x, y,
                             cancelled ? NULL : &targets)) {
      unseen = 0;
      recenter = 0;
    }
    if (start) {
      zx_ui_frame_span("release", start);
    }
  }
  zx_ui.pointer_button = 0;
  free(zx_ui.pointer.capture);
  zx_ui.pointer.capture = NULL;
  ZxRoots roots = {zx_ui.runtime->roots, &targets, 1};
  zx_ui.runtime->roots = &roots;
  int invoked;
  zx_ui_pointer_hover(ui_pointer_target(&zx_ui.pointer, zx_ui.bundle), 0, &invoked);
  double start = zx_ui.frame_timing && targets.type == ZX_ARRAY ? zx_frame_clock() : 0;
  int targeted = !invoked && zx_ui_refresh_targets(targets);
  if (start) {
    zx_ui_frame_span("targets", start);
  }
  zx_ui.runtime->roots = roots.parent;
  if (targeted) {
    zx_ui_update_targets();
    return;
  }
  if (recenter && !invoked && captured && captured->swipe_threshold &&
      captured->scroll && captured->scroll->retained == SCROLL_PAN) {
    /* No selection changed. Undo the release offset in both the hit tree
     * and the published scene, then reconcile any changed focus selectors. */
    captured->scroll->x = 0;
    zx_ui_present_page(captured);
    if (!captured->scroll->layout_x) {
      if (ui_pointer_sync(&zx_ui.pointer, zx_ui.bundle,
                          ui_dialog_focused(&zx_ui.dialogs, zx_ui.bundle),
                          zx_ui.dialogs.keyboard)) {
        zx_ui_update_pointer();
      }
      return;
    }
  }
  if (unseen && captured && !invoked) {
    return;
  }
  if (captured || invoked) {
    zx_ui_update();
  } else if (!published) {
    zx_ui_update_pointer();
  }
}

static void pointer_up(int x, int y, int cancelled, int recenter) {
  zx_ui.pointer_at = zx_frame_clock();
  if (cancelled) {
    tap_dismisses = 0;
  }
  zx_ui_respond(cancelled ? TOUCH_CANCEL : TOUCH_END, x, y);
  char *from = click_waits, *to = from && !cancelled ? waiting_click(x, y) : NULL;
  click_waits = NULL;
  if (to && !strcmp(from, to)) {
    zx_ui_click(x, y);
  }
  free(from);
  free(to);
  release_pointer(x, y, cancelled, 0, recenter);
  zx_ui_touch(cancelled ? TOUCH_CANCEL : TOUCH_END, x, y);
}

void zx_ui_pointer_up(int x, int y, int cancelled) {
  if (zx_ui_bar_release()) {
    return;
  }
  pointer_up(x, y, cancelled, 0);
}

/* Android delivers the click and release together. Build the destination
 * with the finger already lifted, so the old pressed node's array position
 * cannot style a different control and force another layout. Keep the usual
 * event order when a pointer-leave handler needs the hovered path. */
void zx_ui_pointer_tap(int x, int y) {
  zx_ui.pointer_at = zx_frame_clock();
  zx_ui_respond(TOUCH_END, x, y);
  if (tap_dismisses) {
    zx_ui_click(x, y);
    release_pointer(x, y, 0, 0, 0);
    zx_ui_touch(TOUCH_END, x, y);
    return;
  }
  UiPointer *pointer = &zx_ui.pointer;
  int lifted = 0;
  if (!pointer->capture && zx_ui.pointer_type && !strcmp(zx_ui.pointer_type, "touch")) {
    int leave = 0;
    for (int i = 0; i < zx_ui.bundle->nnode; i++) {
      if ((pointer->state[i] & CSS_HOVER) &&
          zx_ui.bundle->node[i].pointer_event[5] != 0xffff) {
        leave = 1;
        break;
      }
    }
    if (!leave) {
      lifted = 1;
      pointer->down = pointer->valid = 0;
    }
  }
  unsigned long before = zx_ui_update_count();
  zx_ui_click(x, y);
  /* An uncaptured tap already published the released pointer state. Keep
   * release bookkeeping and handlers, but avoid laying out that frame twice. */
  release_pointer(x, y, 0, lifted && before != zx_ui_update_count(), 0);
  zx_ui_touch(TOUCH_END, x, y);
}

void zx_ui_pointer_leave(void) {
  if (!zx_ui.pointer.capture) {
    zx_ui.pointer.valid = 0;
    zx_ui_pointer_hover(-1, 0, NULL);
    zx_ui_update();
  }
}

int zx_ui_wheel(int x, int y, int at) {
  int invoked = 0;
  while (at >= 0 && ui_dialog_pointer_allows(zx_ui.bundle, at)) {
    Node *node = &zx_ui.bundle->node[at];
    if (node->wheel_event != 0xffff) {
      ZxValue payload = zx_wheel_delta_event(
          zx_ui.runtime, zx_ui.pointer.x, zx_ui.pointer.y, x, y, platform_modifiers());
      ZxValue result = zx_event_call(
          zx_ui.runtime, zx_ui.events.heap->items[node->wheel_event], payload);
      if (result.type == ZX_OBJECT && zx_ui_get(result, "handled").type != ZX_VOID) {
        ZxValue handled = zx_ui_get(result, "handled");
        ZxValue changed = zx_ui_get(result, "changed");
        if (handled.type != ZX_BOOLEAN || changed.type != ZX_BOOLEAN) {
          zx_error("wheel result requires boolean handled and changed");
        }
        if (handled.number) {
          return changed.number ? 1 : 2;
        }
        invoked |= changed.number ? 2 : 0;
      } else {
        invoked |= 2;
        if (zx_truth(result)) {
          return 1;
        }
      }
    }
    if (node->dialog_open || node->popover_open) {
      break;
    }
    at = node->parent;
  }
  return (invoked & 2) ? -1 : 0;
}
