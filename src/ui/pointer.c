#include "pointer.h"
#include "scene3d.h"
#include "dialog.h"
#include "select.h"
#include "tree.h"
#include <stdlib.h>
#include <string.h>

int ui_pointer_hit(const Bundle *b, int x, int y) {
  int popup = -1, order = 0;
  for (int i = 0; i < b->nnode; i++) {
    const Node *n = &b->node[i];
    if (n->popover_order > order && ui_dialog_allows(b, i) && n->w > 0 && n->h > 0 &&
        x >= n->x && y >= n->y && (double)x < (double)n->x + n->w &&
        (double)y < (double)n->y + n->h && ui_node_pointer_hit(b, i, x, y) >= 0) {
      popup = i;
      order = n->popover_order;
    }
  }
  for (int i = b->nnode - 1; i >= 0; i--) {
    const Node *n = &b->node[i];
    if (n->clipped && !app_clip_contains(n->clip, x, y)) {
      continue;
    }
    if (!b->style[n->style_id].pointer_events && ui_dialog_allows(b, i) &&
        (popup < 0 || ui_node_contains(b, popup, i)) && x >= n->x && y >= n->y &&
        (double)x < (double)n->x + n->w && (double)y < (double)n->y + n->h &&
        (!n->scene3d || scene3d_hit(b, i, x, y))) {
      return i;
    }
  }
  return -1;
}

int ui_pointer_sync(UiPointer *p, const Bundle *b, int focused, int keyboard) {
  unsigned states[BUNDLE_MAX_NODE] = {0};
  int hit = -1;
  if (p->valid) {
    hit = p->capture ? ui_node_find(b, p->capture) : ui_pointer_hit(b, p->x, p->y);
  }
  if (hit >= 0) {
    states[hit] |= CSS_HOVER | (p->down ? CSS_ACTIVE : 0);
  }
  if (p->down && p->capture) {
    for (int i = 0; i < b->nnode; i++) {
      const Node *n = &b->node[i];
      if (!strcmp(select_string(n, SEM_ID), p->capture) &&
          !select_flag(n, SEM_DISABLED) && !select_flag(n, SEM_ARIA_DISABLED)) {
        states[i] |= CSS_ACTIVE;
        break;
      }
    }
  }
  if (focused >= 0 && focused < b->nnode) {
    states[focused] |=
        CSS_FOCUS | CSS_FOCUS_WITHIN | (keyboard ? CSS_FOCUS_VISIBLE : 0);
  }
  for (int i = b->nnode - 1; i >= 0; i--) {
    for (int k = 0; k < b->node[i].nkids; k++) {
      states[i] |=
          states[b->node[i].kids[k]] & (CSS_HOVER | CSS_ACTIVE | CSS_FOCUS_WITHIN);
    }
  }
  int changed = memcmp(p->state, states, sizeof states) != 0;
  memcpy(p->state, states, sizeof states);
  return changed;
}

int ui_pointer_cursor(const UiPointer *p, const Bundle *b) {
  for (int i = b->nnode - 1; i >= 0; i--) {
    if (p->state[i] & CSS_HOVER) {
      const Style *s = &b->style[b->node[i].style_id];
      if (s->flags & STYLE_CURSOR) {
        return s->cursor;
      }
    }
  }
  return CURSOR_AUTO;
}

void ui_pointer_dispose(UiPointer *p) {
  free(p->capture);
  *p = (UiPointer){0};
}
