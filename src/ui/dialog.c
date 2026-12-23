#include "dialog.h"
#include "tree.h"
#include "layout/internal.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

static char *copy(const char *s) {
  char *p = strdup(s ? s : "");
  if (!p) {
    bundle_fatal("cannot allocate dialog state");
  }
  return p;
}

int ui_dialog_allows(const Bundle *b, int index) {
  return !b->modal_root || ui_node_contains(b, b->modal_root - 1, index);
}

int ui_dialog_pointer_allows(const Bundle *b, int index) {
  if (ui_dialog_allows(b, index)) {
    return 1;
  }
  for (int at = index; at >= 0; at = b->node[at].parent) {
    if (b->node[at].popover_open && b->node[at].popover_persistent) {
      return 1;
    }
  }
  return 0;
}

static int tabindex(const Node *n, int *value) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_TABINDEX) {
      const SemAttr *a = &n->sem[i];
      if (a->type == SEM_INT) {
        *value = a->int_value;
        return 1;
      }
      if (a->type == SEM_STRING && a->str) {
        char *end;
        long v = strtol(a->str, &end, 10);
        if (end != a->str) {
          *value = v < INT_MIN ? INT_MIN : v > INT_MAX ? INT_MAX : (int)v;
          return 1;
        }
      }
    }
  }
  return 0;
}

int ui_dialog_focusable(const Bundle *b, int index) {
  if (index < 0 || index >= b->nnode) {
    return 0;
  }
  const Node *n = &b->node[index];
  int order = 0, explicit = tabindex(n, &order);
  if (ui_node_tag(n, "input")) {
    for (int i = 0; i < n->nsem; i++) {
      if (n->sem[i].key == SEM_TYPE && n->sem[i].str &&
          !strcmp(n->sem[i].str, "hidden")) {
        return 0;
      }
    }
  }
  return ui_node_visible(b, index) && ui_dialog_allows(b, index) &&
         !ui_node_flag(n, SEM_DISABLED) &&
         (explicit || n->opener || ui_node_tag(n, "button") ||
          ui_node_tag(n, "input") || ui_node_tag(n, "textarea") ||
          ui_node_tag(n, "select") || (n->svg && n->event != 0xffff) ||
          (ui_node_tag(n, "a") && n->event != 0xffff) || ui_node_web_link(n));
}

int ui_dialog_focused(const DialogState *state, const Bundle *b) {
  return ui_node_find(b, state->focus);
}

void ui_dialog_focus(DialogState *state, const Bundle *b, int index, int keyboard) {
  char *value = copy(index >= 0 && index < b->nnode ? ui_node_id(&b->node[index]) : "");
  free(state->focus);
  state->focus = value;
  state->keyboard = keyboard;
}

int ui_dialog_tab(DialogState *state, const Bundle *b, int backwards) {
  static int nodes[BUNDLE_MAX_NODE], orders[BUNDLE_MAX_NODE];
  int current = ui_dialog_focused(state, b), count = 0;
  for (int n = 0; n < b->nnode; n++) {
    if (ui_dialog_focusable(b, n)) {
      int order = 0;
      tabindex(&b->node[n], &order);
      if (order < 0) {
        continue;
      }
      int at = count++;
      while (at > 0 && order > 0 && (orders[at - 1] == 0 || orders[at - 1] > order)) {
        nodes[at] = nodes[at - 1];
        orders[at] = orders[at - 1];
        at--;
      }
      nodes[at] = n;
      orders[at] = order;
    }
  }
  if (!count) {
    return -1;
  }
  for (int i = 0; i < count; i++) {
    if (nodes[i] == current) {
      int next = (i + (backwards ? -1 : 1) + count) % count;
      ui_dialog_focus(state, b, nodes[next], 1);
      return nodes[next];
    }
  }
  /* A programmatically focused negative tabindex starts at its DOM position. */
  if (current >= 0) {
    for (int n = 0; n < count; n++) {
      int at = backwards ? count - 1 - n : n;
      if (orders[at] == 0 && (backwards ? nodes[at] < current : nodes[at] > current)) {
        ui_dialog_focus(state, b, nodes[at], 1);
        return nodes[at];
      }
    }
  }
  int at = backwards ? count - 1 : 0;
  ui_dialog_focus(state, b, nodes[at], 1);
  return nodes[at];
}

static int in_popover(const Bundle *b, int index) {
  for (int at = index; at >= 0; at = b->node[at].parent) {
    if (b->node[at].popover_open) {
      return 1;
    }
  }
  return 0;
}

static int autofocus_seen(const DialogState *state, const char *id) {
  for (size_t i = 0; i < state->autofocus_count; i++) {
    if (!strcmp(state->autofocused[i], id)) {
      return 1;
    }
  }
  return 0;
}

/* A field that takes typed text. */
static int text_field(const Node *n) {
  if (ui_node_tag(n, "textarea")) {
    return 1;
  }
  if (!ui_node_tag(n, "input")) {
    return 0;
  }
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_TYPE && n->sem[i].str) {
      static const char *const others[] = {"button", "checkbox", "color",
                                           "file",   "image",    "radio",
                                           "range",  "reset",    "submit"};
      for (size_t k = 0; k < sizeof others / sizeof *others; k++) {
        if (!strcmp(n->sem[i].str, others[k])) {
          return 0;
        }
      }
    }
  }
  return 1;
}

static int types_on_screen(const DialogState *state) {
#ifdef __ANDROID__
  (void)state;
  return 1;
#else
  return state->touch;
#endif
}

/* An open dialog focuses what the HTML standard says: itself with autofocus, else the
   element with autofocus, else its first one that takes the focus. A component can
   leave out that last step with initialFocus, so that no button answers to a key before
   anybody has read the dialog: "dialog" focuses the dialog itself, "field" its first
   text field, unless that would open the keyboard on the screen. */
static void focus_first(DialogState *state, const Bundle *b, int dialog, int visible) {
  const SemAttr *wish = ui_node_attribute(&b->node[dialog], SEM_INITIAL_FOCUS);
  int own = wish && wish->str, field = own && !strcmp(wish->str, "field");
  int first = -1;
  if (ui_node_flag(&b->node[dialog], SEM_AUTOFOCUS)) {
    ui_dialog_focus(state, b, dialog, 0);
    return;
  }
  for (int n = dialog + 1; n < b->nnode; n++) {
    if (!ui_node_contains(b, dialog, n) || !ui_dialog_focusable(b, n)) {
      continue;
    }
    if (ui_node_flag(&b->node[n], SEM_AUTOFOCUS)) {
      first = n;
      break;
    }
    if (first < 0 &&
        (!own || (field && !types_on_screen(state) && text_field(&b->node[n])))) {
      first = n;
    }
  }
  ui_dialog_focus(state, b, first >= 0 ? first : dialog, first >= 0 && visible);
}

int ui_dialog_key_spent(DialogState *state, unsigned long key, double now) {
  /* Longer than the usual delay before a held key repeats. */
  enum { SAME_PRESS_MS = 700 };

  int spent = state->moved && key == state->key && (key == 0xff0d || key == ' ') &&
              now - state->key_at < SAME_PRESS_MS;
  if (!spent) {
    state->moved = 0;
  }
  state->key = key;
  state->key_at = now;
  return spent;
}

int ui_dialog_sync(DialogState *state, Bundle *b) {
  static int nodes[BUNDLE_MAX_NODE];
  int count = 0;
  for (int i = 0; i < b->nnode; i++) {
    if (b->node[i].dialog_open && ui_node_visible(b, i)) {
      nodes[count++] = i;
    }
  }
  b->modal_root = count ? nodes[count - 1] + 1 : 0;
  size_t same = 0;
  while (same < state->count && same < (size_t)count &&
         !strcmp(state->layers[same].id, ui_node_id(&b->node[nodes[same]]))) {
    same++;
  }
  int changed = same != state->count || same != (size_t)count;
  state->moved |= changed;
  while (state->count > same) {
    DialogLayer *layer = &state->layers[--state->count];
    free(state->focus);
    state->focus = layer->restore;
    state->keyboard = state->keys;
    free(layer->id);
  }
  /* Focus that a dialog moves shows a ring only while the keyboard is in use. A dialog
     that opens before any input, or after a touch, has none. */
  int visible = state->keyboard;
  for (size_t i = same; i < (size_t)count; i++) {
    DialogLayer *p = realloc(state->layers, (state->count + 1) * sizeof *p);
    if (!p) {
      bundle_fatal("cannot allocate dialog layer");
    }
    state->layers = p;
    b->modal_root = nodes[i] + 1;
    state->layers[state->count++] = (DialogLayer){
        .id = copy(ui_node_id(&b->node[nodes[i]])), .restore = copy(state->focus)};
    focus_first(state, b, nodes[i], visible);
  }
  b->modal_root = count ? nodes[count - 1] + 1 : 0;
  char **seen = NULL;
  size_t seen_count = 0;
  int auto_target = -1;
  for (int n = 0; n < b->nnode; n++) {
    if (!ui_node_flag(&b->node[n], SEM_AUTOFOCUS) || !ui_dialog_focusable(b, n) ||
        in_popover(b, n)) {
      continue;
    }
    const char *id = ui_node_id(&b->node[n]);
    if (!*id) {
      continue;
    }
    if (auto_target < 0 && !autofocus_seen(state, id)) {
      auto_target = n;
    }
    char **grown = realloc(seen, (seen_count + 1) * sizeof *grown);
    if (!grown) {
      bundle_fatal("cannot allocate autofocus state");
    }
    seen = grown;
    seen[seen_count++] = copy(id);
  }
  for (size_t i = 0; i < state->autofocus_count; i++) {
    free(state->autofocused[i]);
  }
  free(state->autofocused);
  state->autofocused = seen;
  state->autofocus_count = seen_count;
  if (auto_target >= 0 && !changed) {
    ui_dialog_focus(state, b, auto_target, state->keys);
    changed = 1;
  }
  return changed;
}

int ui_dialog_refocus(DialogState *state, const Bundle *b) {
  if (!b->modal_root || !state->focus || !*state->focus) {
    return 0;
  }
  int focused = ui_dialog_focused(state, b);
  if (focused >= 0 && ui_node_visible(b, focused)) {
    return 0;
  }
  focus_first(state, b, b->modal_root - 1, state->keys);
  return 1;
}

void ui_dialog_layout(DialogState *state, Bundle *b, int document_scroll, int reveal) {
  for (size_t i = 0; i < state->count; i++) {
    DialogLayer *layer = &state->layers[i];
    int at = ui_node_find(b, layer->id);
    if (at < 0) {
      layer->laid_out = 0;
      continue;
    }
    unsigned backdrop = b->node[at].dialog_backdrop;
    layer->paint_from = layout_scene_mark(b);
    if (backdrop & 255) {
      if (b->scene.npaint >= MAX_PAINT) {
        bundle_fatal("too many paint commands");
      }
      app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
      b->scene.paint[b->scene.npaint++] =
          (AppPaint){.kind = PaintBackdrop, .index = (int)backdrop};
    }
    layer->backdrop = (backdrop & 255) ? 1 : 0;
    int focus = reveal && i == state->count - 1 ? ui_dialog_focused(state, b) : -1;
    layer->maximum =
        bundle_layout_overlay(b, at, &layer->scroll, document_scroll, focus);
    if (layer->scroll > layer->maximum) {
      layer->scroll = layer->maximum;
    }
    layer->paint_to = layout_scene_mark(b);
    layer->laid_out = 1;
  }
}

int ui_dialog_scroll(DialogState *state, int pixels) {
  if (!state->count) {
    return 0;
  }
  DialogLayer *layer = &state->layers[state->count - 1];
  double next = (double)layer->scroll + pixels;
  layer->scroll = next < 0 ? 0 : next > layer->maximum ? layer->maximum : (int)next;
  return 1;
}

void ui_dialog_focus_paint(const DialogState *state, Bundle *b) {
  int index = ui_dialog_focused(state, b);
  if (!state->keyboard || index < 0 || !ui_dialog_focusable(b, index)) {
    return;
  }
  Node *n = &b->node[index];
  const Style *style = &b->style[n->style_id];
  if (style->outline_css.set & 2) {
    return; /* Explicit outlines already paint with the node. */
  }
  int width = (style->outline_css.set & 1) ? style->outline_css.width
              : (style->flags & STYLE_OUTLINE) && !style->outline_css.set
                  ? style->outline
                  : 2;
  if (!width) {
    return;
  }
  int offset = (style->flags & STYLE_OUTLINE_OFFSET) ? style->outline_offset : 0;
  int outset = offset + width;
  int radius = style->radius + outset;
  if (radius < 0) {
    radius = 0;
  }
  if (radius > 255) {
    radius = 255;
  }
  AppClip ring = {n->x - outset, n->y - outset, n->w + outset * 2, n->h + outset * 2};
  /* A transformed element's clip belongs to the group around its ring. */
  int clipped = n->clipped && !n->transformed, whole = 1;
  if (clipped) {
    AppClip visible = app_clip_intersect(ring, n->clip);
    whole = !memcmp(&visible, &ring, sizeof ring);
    ring = visible;
  }
  if (ring.w <= 0 || ring.h <= 0) {
    return;
  }
  if (b->scene.nrect >= MAX_RECT || b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many focus rectangles");
  }
  app_room(&b->scene, APP_ROOM_RECT, b->scene.nrect + 1);
  int groups = ui_node_transform_open(b, index);
  int rect = b->scene.nrect++;
  b->scene.rect[rect] = (AppRect){
      .x = ring.x,
      .y = ring.y,
      .w = ring.w,
      .h = ring.h,
      .color = STYLE_TRANSPARENT,
      .radius = (unsigned char)radius,
      .border = (unsigned char)width,
      .outline = (unsigned char)(whole ? width : 0),
      .outline_offset = (short)offset,
      .border_color = (style->outline_css.set & 4) ? style->outline_color
                      : (style->flags & STYLE_OUTLINE) && !style->outline_css.set
                          ? style->outline_color
                          : 0x00864b};
  if (b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many focus rectangles");
  }
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  b->scene.paint[b->scene.npaint++] =
      (AppPaint){.kind = PaintRect, .index = rect, .clipped = clipped, .clip = n->clip};
  ui_node_transform_close(b, groups);
}

void ui_dialog_dispose(DialogState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->layers[i].id);
    free(state->layers[i].restore);
  }
  free(state->layers);
  for (size_t i = 0; i < state->autofocus_count; i++) {
    free(state->autofocused[i]);
  }
  free(state->autofocused);
  free(state->focus);
  *state = (DialogState){.touch = state->touch};
}
