#include "pointer.h"
#include "choice.h"
#include "labels.h"
#include "range.h"
#include "scene3d.h"
#include "dialog.h"
#include "select.h"
#include "selection.h"
#include "tree.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Whether a press at a point in the coordinates of NODE belongs to it. */
static int pressed(const Node *n, double x, double y) {
  const short *slop = n->press_slop;
  return x >= (double)n->x - slop[3] && y >= (double)n->y - slop[0] &&
         x < (double)n->x + n->w + slop[1] && y < (double)n->y + n->h + slop[2];
}

/* Compare the two branches where they separate. Parents precede children in
 * the bundle. A raised tab bar carries its buttons above a later swipe area,
 * but a high z-index inside that area cannot escape its own branch. */
static int raised_above(const Bundle *b, int earlier, int later) {
  while (b->node[earlier].parent != b->node[later].parent) {
    if (b->node[earlier].parent > b->node[later].parent) {
      earlier = b->node[earlier].parent;
    } else {
      later = b->node[later].parent;
    }
  }
  const Style *a = &b->style[b->node[earlier].style_id];
  const Style *c = &b->style[b->node[later].style_id];
  return a->position != POSITION_STATIC && a->z_index_set &&
         (c->position == POSITION_STATIC || !c->z_index_set || a->z_index > c->z_index);
}

int ui_pointer_hit(const Bundle *b, int x, int y) {
  int popup = -1, order = 0, transformed = 0, stacked = 0, hit = -1;
  for (int i = 0; i < b->nnode; i++) {
    const Node *n = &b->node[i];
    transformed |= n->transformed;
    stacked |= b->style[n->style_id].z_index_set;
    if (n->popover_order > order && ui_dialog_pointer_allows(b, i) &&
        ui_node_box_hit(b, i, x, y) && ui_node_pointer_hit(b, i, x, y) >= 0) {
      popup = i;
      order = n->popover_order;
    }
  }
  for (int i = b->nnode - 1; i >= 0; i--) {
    const Node *n = &b->node[i];
    double px, py;
    /* Without transforms the window point is already local. Discard misses
     * before walking the ancestors of each row. Candidates still go through
     * the normal clip, shape, dialog and 3D checks. */
    if (b->style[n->style_id].pointer_events ||
        (!transformed && !pressed(n, x + 0.5, y + 0.5)) ||
        (hit >= 0 && !raised_above(b, i, hit)) ||
        !ui_node_hit_point(b, i, x, y, &px, &py)) {
      continue;
    }
    if ((!transformed || pressed(n, px, py)) && ui_dialog_pointer_allows(b, i) &&
        (popup < 0 || ui_node_contains(b, popup, i)) &&
        (!n->scene3d || scene3d_hit(b, i, (int)floor(px), (int)floor(py)))) {
      if (!stacked) {
        return i;
      }
      hit = i;
    }
  }
  return hit;
}

char *ui_capture_name(const Bundle *b, int index) {
  const char *id = ui_node_id(&b->node[index]);
  if (*id) {
    return strdup(id);
  }
  char place[24];
  snprintf(place, sizeof place, "#%d", index);
  return strdup(place);
}

int ui_capture_find(const Bundle *b, const char *capture) {
  if (capture && capture[0] == '#') {
    int index = atoi(capture + 1);
    return index >= 0 && index < b->nnode ? index : -1;
  }
  return ui_node_find(b, capture);
}

int ui_pointer_target(const UiPointer *p, const Bundle *b) {
  if (!p->valid) {
    return -1;
  }
  return p->capture ? ui_capture_find(b, p->capture) : ui_pointer_hit(b, p->x, p->y);
}

static void state_path(const Bundle *b, unsigned *states, int index, unsigned flags) {
  for (int at = index; at >= 0; at = b->node[at].parent) {
    states[at] |= flags;
  }
}

int ui_pointer_sync_target(UiPointer *p, const Bundle *b, int target, int focused,
                           int keyboard) {
  static unsigned states[BUNDLE_MAX_NODE];
  int count = b->nnode > p->state_count ? b->nnode : p->state_count;
  size_t bytes = (size_t)count * sizeof *states;
  memset(states, 0, bytes);
  int hover = target, active = p->down ? target : -1;
  if (p->consumed && target != (p->pressed ? ui_capture_find(b, p->pressed) : -1)) {
    active = -1;
    if (!p->moved) {
      hover = -1;
    }
  }
  state_path(b, states, hover, CSS_HOVER);
  state_path(b, states, active, CSS_ACTIVE);
  if (p->down && p->capture) {
    for (int i = 0; i < b->nnode; i++) {
      const Node *n = &b->node[i];
      if (!strcmp(select_string(n, SEM_ID), p->capture) &&
          !select_flag(n, SEM_DISABLED) && !select_flag(n, SEM_ARIA_DISABLED)) {
        state_path(b, states, i, CSS_ACTIVE);
        break;
      }
    }
  }
  if (focused >= 0 && focused < b->nnode) {
    states[focused] |= CSS_FOCUS | (keyboard ? CSS_FOCUS_VISIBLE : 0);
    state_path(b, states, focused, CSS_FOCUS_WITHIN);
  }
  int changed = memcmp(p->state, states, bytes) != 0;
  memcpy(p->state, states, bytes);
  p->state_count = b->nnode;
  return changed;
}

int ui_pointer_sync(UiPointer *p, const Bundle *b, int focused, int keyboard) {
  return ui_pointer_sync_target(p, b, ui_pointer_target(p, b), focused, keyboard);
}

int ui_pointer_cursor(const UiPointer *p, const Bundle *b) {
  int deepest = -1;
  for (int i = b->nnode - 1; i >= 0; i--) {
    if (p->state[i] & CSS_HOVER) {
      const Style *s = &b->style[b->node[i].style_id];
      deepest = deepest < 0 ? i : deepest;
      if (s->flags & STYLE_CURSOR) {
        return s->cursor;
      }
    }
  }
  /* Follow the same hit path as click bubbling, after inherited cursor styles.
   * A disabled control or editor inside a clickable card owns its own cursor. */
  for (int i = deepest; i >= 0; i = b->node[i].parent) {
    const Node *n = &b->node[i];
    if (ui_node_flag(n, SEM_DISABLED) || ui_node_flag(n, SEM_ARIA_DISABLED) ||
        !ui_dialog_pointer_allows(b, i)) {
      return CURSOR_AUTO;
    }
    if (n->tag == UI_TAG_textarea || (n->tag == UI_TAG_input && !choice_kind(n) &&
                                      !range_kind(n) && !ui_form_submit_button(b, i))) {
      return CURSOR_TEXT;
    }
    /* Swipes and activity listeners also observe presses on entire pages. */
    if (n->event != EVENT_ENTRY || n->opener || ui_form_control(n) ||
        ui_node_web_link(n) ||
        (n->pointer_event[0] != EVENT_ENTRY &&
         !strcmp(select_string(n, SEM_ROLE), "button"))) {
      return CURSOR_POINTER;
    }
    int control = label_target(b, i);
    if (control >= 0 && ui_dialog_focusable(b, control) &&
        !ui_node_flag(&b->node[control], SEM_ARIA_DISABLED)) {
      return CURSOR_POINTER;
    }
  }
  return deepest >= 0 && ui_selectable(b, deepest) && b->node[deepest].text_length
             ? CURSOR_TEXT
             : CURSOR_AUTO;
}

int ui_pointer_repeat(const UiPointer *p, const Bundle *b, int index, int x, int y,
                      double time, int slop) {
  return p->click_count && time >= p->click_time && time - p->click_time <= 500 &&
         x - p->click_x >= -slop && x - p->click_x <= slop && y - p->click_y >= -slop &&
         y - p->click_y <= slop && ui_capture_find(b, p->click_target) == index;
}

int ui_pointer_click(UiPointer *p, const Bundle *b, int index, int x, int y,
                     double time, int slop) {
  int count = ui_pointer_repeat(p, b, index, x, y, time, slop) ? p->click_count + 1 : 1;
  free(p->click_target);
  p->click_target = ui_capture_name(b, index);
  p->click_x = x;
  p->click_y = y;
  p->click_time = time;
  p->click_count = count < 3 ? count : 3;
  return p->click_count;
}

void ui_pointer_dispose(UiPointer *p) {
  free(p->capture);
  free(p->pressed);
  free(p->click_target);
  *p = (UiPointer){0};
}
