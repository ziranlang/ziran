#include "dialog.h"
#include "tree.h"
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
  const Style *s = &b->style[n->style_id];
  int order = 0, explicit = tabindex(n, &order);
  if (ui_node_tag(n, "input")) {
    for (int i = 0; i < n->nsem; i++) {
      if (n->sem[i].key == SEM_TYPE && n->sem[i].str &&
          !strcmp(n->sem[i].str, "hidden")) {
        return 0;
      }
    }
  }
  int visible = 0;
  for (int i = 0; i < b->nrootkids; i++) {
    if (ui_node_visible(b, b->rootkids[i], index)) {
      visible = 1;
      break;
    }
  }
  return visible && ui_dialog_allows(b, index) && !ui_node_flag(n, SEM_DISABLED) &&
         !((s->flags & STYLE_DISPLAY) && s->display == STYLE_DISPLAY_NONE) &&
         (explicit || ui_node_tag(n, "button") || ui_node_tag(n, "input") ||
          ui_node_tag(n, "textarea") || ui_node_tag(n, "select") ||
          (n->svg && n->event != 0xffff) ||
          (ui_node_tag(n, "a") && n->event != 0xffff));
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
  int current = ui_dialog_focused(state, b), nodes[BUNDLE_MAX_NODE],
      orders[BUNDLE_MAX_NODE], count = 0;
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

int ui_dialog_sync(DialogState *state, Bundle *b) {
  int nodes[BUNDLE_MAX_NODE], count = 0;
  for (int i = 0; i < b->nnode; i++) {
    if (b->node[i].dialog_open) {
      for (int k = 0; k < b->nrootkids; k++) {
        if (ui_node_visible(b, b->rootkids[k], i)) {
          nodes[count++] = i;
          break;
        }
      }
    }
  }
  b->modal_root = count ? nodes[count - 1] + 1 : 0;
  size_t same = 0;
  while (same < state->count && same < (size_t)count &&
         !strcmp(state->layers[same].id, ui_node_id(&b->node[nodes[same]]))) {
    same++;
  }
  int changed = same != state->count || same != (size_t)count;
  while (state->count > same) {
    DialogLayer *layer = &state->layers[--state->count];
    free(state->focus);
    state->focus = layer->restore;
    free(layer->id);
    state->keyboard = 1;
  }
  for (size_t i = same; i < (size_t)count; i++) {
    DialogLayer *p = realloc(state->layers, (state->count + 1) * sizeof *p);
    if (!p) {
      bundle_fatal("cannot allocate dialog layer");
    }
    state->layers = p;
    b->modal_root = nodes[i] + 1;
    state->layers[state->count++] = (DialogLayer){
        .id = copy(ui_node_id(&b->node[nodes[i]])), .restore = copy(state->focus)};
    int first = -1;
    for (int n = nodes[i] + 1; n < b->nnode; n++) {
      if (ui_node_contains(b, nodes[i], n) && ui_dialog_focusable(b, n)) {
        if (first < 0) {
          first = n;
        }
        if (ui_node_flag(&b->node[n], SEM_AUTOFOCUS)) {
          first = n;
          break;
        }
      }
    }
    ui_dialog_focus(state, b, first >= 0 ? first : nodes[i], 1);
  }
  b->modal_root = count ? nodes[count - 1] + 1 : 0;
  return changed;
}

void ui_dialog_layout(DialogState *state, Bundle *b, int document_scroll, int reveal) {
  for (size_t i = 0; i < state->count; i++) {
    DialogLayer *layer = &state->layers[i];
    int at = ui_node_find(b, layer->id);
    if (at < 0) {
      continue;
    }
    unsigned backdrop = b->node[at].dialog_backdrop;
    if (backdrop & 255) {
      if (b->scene.npaint >= MAX_PAINT) {
        bundle_fatal("too many paint commands");
      }
      b->scene.paint[b->scene.npaint++] =
          (AppPaint){.kind = PaintBackdrop, .index = (int)backdrop};
    }
    int focus = reveal && i == state->count - 1 ? ui_dialog_focused(state, b) : -1;
    layer->maximum =
        bundle_layout_overlay(b, at, &layer->scroll, document_scroll, focus);
    if (layer->scroll > layer->maximum) {
      layer->scroll = layer->maximum;
    }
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
  if (n->clipped) {
    ring = app_clip_intersect(ring, n->clip);
  }
  if (ring.w <= 0 || ring.h <= 0) {
    return;
  }
  if (b->scene.nrect >= MAX_RECT || b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many focus rectangles");
  }
  int rect = b->scene.nrect++;
  b->scene.rect[rect] = (AppRect){
      .x = ring.x,
      .y = ring.y,
      .w = ring.w,
      .h = ring.h,
      .color = STYLE_TRANSPARENT,
      .radius = (unsigned char)radius,
      .border = (unsigned char)width,
      .border_color = (style->outline_css.set & 4) ? style->outline_color
                      : (style->flags & STYLE_OUTLINE) && !style->outline_css.set
                          ? style->outline_color
                          : 0x00864b};
  b->scene.paint[b->scene.npaint++] = (AppPaint){
      .kind = PaintRect, .index = rect, .clipped = n->clipped, .clip = n->clip};
}

void ui_dialog_dispose(DialogState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->layers[i].id);
    free(state->layers[i].restore);
  }
  free(state->layers);
  free(state->focus);
  *state = (DialogState){0};
}
