#include "popover.h"
#include "tree.h"
#include <stdlib.h>
#include <string.h>

static char *copy(const char *s) {
  char *p = strdup(s ? s : "");
  if (!p) {
    bundle_fatal("cannot allocate popover state");
  }
  return p;
}

int ui_popover_sync(PopoverState *state, DialogState *focus, Bundle *b) {
  static int nodes[BUNDLE_MAX_NODE];
  int count = 0, changed = 0;
  for (int n = 0; n < b->nnode; n++) {
    if (b->node[n].popover_open && ui_dialog_pointer_allows(b, n) &&
        ui_node_visible(b, n)) {
      nodes[count++] = n;
    }
  }
  for (size_t i = state->count; i > 0; i--) {
    PopoverLayer *layer = &state->layers[i - 1];
    int present = 0;
    for (int k = 0; k < count; k++) {
      if (!strcmp(layer->id, ui_node_id(&b->node[nodes[k]]))) {
        present = 1;
      }
    }
    if (present) {
      continue;
    }
    int current = ui_dialog_focused(focus, b), root = ui_node_find(b, layer->id);
    if (current < 0 || (root >= 0 && ui_node_contains(b, root, current))) {
      int restore = ui_node_find(b, layer->restore);
      if (ui_dialog_focusable(b, restore)) {
        ui_dialog_focus(focus, b, restore, focus->keys);
        changed = 1;
      }
    }
    free(layer->id);
    free(layer->restore);
    memmove(layer, layer + 1, (state->count - i) * sizeof *layer);
    state->count--;
  }
  for (int i = 0; i < count; i++) {
    int present = 0;
    for (size_t k = 0; k < state->count; k++) {
      if (!strcmp(state->layers[k].id, ui_node_id(&b->node[nodes[i]]))) {
        present = 1;
      }
    }
    if (present) {
      continue;
    }
    PopoverLayer *layers = realloc(state->layers, (state->count + 1) * sizeof *layers);
    if (!layers) {
      bundle_fatal("cannot allocate popover layer");
    }
    state->layers = layers;
    state->layers[state->count++] = (PopoverLayer){
        .id = copy(ui_node_id(&b->node[nodes[i]])), .restore = copy(focus->focus)};
    for (int n = nodes[i]; n < b->nnode; n++) {
      if (ui_node_contains(b, nodes[i], n) &&
          ui_node_flag(&b->node[n], SEM_AUTOFOCUS) && ui_dialog_focusable(b, n)) {
        ui_dialog_focus(focus, b, n, focus->keys);
        changed = 1;
        break;
      }
    }
  }
  // Stable partition: transient menus keep their opening order; floating
  // players paint last even when a dialog or another menu opens later.
  for (size_t i = 1; i < state->count; i++) {
    PopoverLayer layer = state->layers[i];
    int at = ui_node_find(b, layer.id);
    if (at < 0 || b->node[at].popover_persistent) {
      continue;
    }
    size_t j = i;
    while (j > 0) {
      int previous = ui_node_find(b, state->layers[j - 1].id);
      if (previous < 0 || !b->node[previous].popover_persistent) {
        break;
      }
      state->layers[j] = state->layers[j - 1];
      j--;
    }
    state->layers[j] = layer;
  }
  for (size_t i = 0; i < state->count; i++) {
    int at = ui_node_find(b, state->layers[i].id);
    if (at >= 0) {
      b->node[at].popover_order = (int)i + 1;
    }
  }
  return changed;
}

void ui_popover_layout(PopoverState *state, DialogState *focus, Bundle *b,
                       int document_scroll, int reveal, int editor) {
  /* Both the scene and platform editors use this boundary. A field in a
   * popover sits above its own surface, but below any higher popovers. */
  b->scene.picture = (AppPicture){0};
  state->first_above_editor = 0;
  b->scene.editor.paint_after = b->scene.npaint;
  for (size_t i = 0; i < state->count; i++) {
    PopoverLayer *layer = &state->layers[i];
    int at = ui_node_find(b, layer->id);
    layer->node = at;
    if (at < 0) {
      continue;
    }
    int anchor = ui_node_find(b, b->node[at].popover_anchor);
    if (anchor < 0 && !b->node[at].popover_point) {
      bundle_fatal("popover %s has no anchor %s", layer->id,
                   b->node[at].popover_anchor);
    }
    int target = reveal && i == state->count - 1 ? ui_dialog_focused(focus, b) : -1;
    if (target >= 0 && !ui_node_contains(b, at, target)) {
      target = -1;
    }
    Node *node = &b->node[at];
    int picture = state->picture_id && node->popover_persistent &&
                  !strcmp(state->picture_id, layer->id);
    int from = b->scene.npaint;
    if (picture) {
      /* Keep the main window interactive even under the detached layer. */
      node->popover_point = 1;
      node->popover_x = b->scene.w + 64;
      node->popover_y = 0;
    }
    layer->maximum =
        bundle_layout_popover(b, at, anchor, &layer->scroll, document_scroll, target);
    if (picture && node->w > 0 && node->h > 0) {
      b->scene.picture =
          (AppPicture){{node->popover_x, 0, node->w, node->h}, from, b->scene.npaint};
    }
    if (ui_node_contains(b, at, editor)) {
      state->first_above_editor = i + 1;
      b->scene.editor.paint_after = b->scene.npaint;
    }
  }
}

int ui_popover_owns(const PopoverState *state, const Bundle *b, int index) {
  if (index < 0) {
    return 0;
  }
  for (size_t i = 0; i < state->count; i++) {
    int at = ui_node_find(b, state->layers[i].id);
    if (at >= 0 && ui_node_contains(b, at, index)) {
      return 1;
    }
  }
  return 0;
}

int ui_popover_hit(const PopoverState *state, const Bundle *b, int x, int y) {
  for (size_t i = state->count; i > 0; i--) {
    int at = ui_node_find(b, state->layers[i - 1].id);
    if (at < 0) {
      continue;
    }
    if (ui_node_box_hit(b, at, x, y) && ui_node_pointer_hit(b, at, x, y) >= 0) {
      return at;
    }
  }
  return -1;
}

int ui_popover_scroll(PopoverState *state, const Bundle *b, int x, int y, int pixels) {
  int at = ui_popover_hit(state, b, x, y);
  if (at < 0) {
    return 0;
  }
  for (size_t i = 0; i < state->count; i++) {
    if (!strcmp(state->layers[i].id, ui_node_id(&b->node[at]))) {
      PopoverLayer *layer = &state->layers[i];
      double next = (double)layer->scroll + pixels;
      layer->scroll = next < 0 ? 0 : next > layer->maximum ? layer->maximum : (int)next;
      return 1;
    }
  }
  return 0;
}

void ui_popover_dispose(PopoverState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->layers[i].id);
    free(state->layers[i].restore);
  }
  free(state->picture_id);
  free(state->picture_handle);
  free(state->layers);
  *state = (PopoverState){0};
}
