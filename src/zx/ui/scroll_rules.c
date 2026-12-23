#include "internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What the rules of a scroll view say about its place, by React Native's names. */
static ZxValue rule(const ScrollBox *box, const char *name) {
  const Node *node = &zx_ui.bundle->node[box->index];
  return node->scroll_rules == EVENT_ENTRY
             ? zx_void()
             : zx_ui_evaluate(
                   zx_ui_get(zx_ui.events.heap->items[node->scroll_rules], name));
}

static int coordinate(ZxValue point, const char *name) {
  ZxValue value = zx_ui_evaluate(zx_ui_get(point, name));
  return value.type == ZX_NUMBER && value.number > 0
             ? (int)lround(fmin(value.number, INT32_MAX))
             : 0;
}

void zx_ui_scroll_start(void) {
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    ZxValue place = rule(box, "contentOffset");
    if (place.type != ZX_OBJECT) {
      continue;
    }
    int x = coordinate(place, "x"), y = coordinate(place, "y");
    if (!box->started || box->start_x != x || box->start_y != y) {
      box->started = 1;
      box->x = box->start_x = x;
      box->y = box->start_y = y;
      zx_ui_pan_stop(box);
    }
  }
}

int zx_ui_scroll_silent(ScrollBox *box, double now) {
  ZxValue least = rule(box, "eventThrottle");
  /* Below a frame of 60 Hz it means every event. */
  if (least.type == ZX_NUMBER && least.number >= 17 &&
      now - box->told_at <= least.number) {
    return 1;
  }
  box->told_at = now;
  return 0;
}

/* The rows of a scroll view are the elements in its one container. */
static const Node *rows(const ScrollBox *box) {
  const Node *node = &zx_ui.bundle->node[box->index];
  return node->nkids == 1 ? &zx_ui.bundle->node[node->kids[0]] : NULL;
}

/* A component is known by its mounting, any other element by its key. */
static char *row_name(const Node *node) {
  const char *key = node->key ? node->key : "";
  if (!*key && !node->mount) {
    return NULL;
  }
  size_t size = strlen(key) + 40;
  char *name = malloc(size);
  if (!name) {
    zx_error("out of memory");
  }
  snprintf(name, size, "%.0f:%s", node->mount, key);
  return name;
}

static int is_row(const Node *node, const char *name) {
  char *own = row_name(node);
  int same = own && !strcmp(own, name);
  free(own);
  return same;
}

static int row_edge(const ScrollBox *box, const Node *row, int down) {
  const Node *node = &zx_ui.bundle->node[box->index];
  return down ? row->y - node->y + box->layout_y : row->x - node->x + box->layout_x;
}

static void forget_row(ScrollBox *box) {
  free(box->held);
  box->held = NULL;
}

/* Remembers the first row in sight. */
static void hold_row(ScrollBox *box, int first, int down) {
  const Node *content = rows(box);
  forget_row(box);
  for (int i = first; content && i < content->nkids; i++) {
    const Node *row = &zx_ui.bundle->node[content->kids[i]];
    int edge = row_edge(box, row, down);
    int seen = edge + (down ? row->h : row->w) > (down ? box->y : box->x);
    if ((seen || i == content->nkids - 1) && (box->held = row_name(row))) {
      box->held_at = edge;
      return;
    }
  }
}

static int across(ZxValue hold) {
  return zx_truth(zx_ui_evaluate(zx_ui_get(hold, "across")));
}

void zx_ui_scroll_note(void) {
  for (ScrollBox *box = zx_ui.scrolling.first; box; box = box->next) {
    ZxValue hold = box->measured ? rule(box, "holdVisible") : zx_void();
    if (hold.type == ZX_OBJECT) {
      hold_row(box, coordinate(hold, "first"), !across(hold));
    } else {
      forget_row(box);
    }
  }
}

int zx_ui_scroll_hold(ScrollBox *box) {
  ZxValue hold = rule(box, "holdVisible");
  if (!box->held || hold.type != ZX_OBJECT) {
    return 0;
  }
  int down = !across(hold);
  const Node *content = rows(box);
  for (int i = 0; content && i < content->nkids; i++) {
    const Node *row = &zx_ui.bundle->node[content->kids[i]];
    if (!is_row(row, box->held)) {
      continue;
    }
    int *place = down ? &box->y : &box->x, limit = down ? box->max_y : box->max_x,
        before = *place, edge = row_edge(box, row, down),
        wanted = before + edge - box->held_at;
    box->held_at = edge;
    wanted = wanted < 0 ? 0 : wanted > limit ? limit : wanted;
    if (wanted == before) {
      return 0;
    }
    ZxValue top = zx_ui_evaluate(zx_ui_get(hold, "top"));
    *place = wanted;
    if (top.type == ZX_NUMBER && before <= top.number) {
      zx_ui_pan_move(box, down, 0);
    }
    return 1;
  }
  return 0;
}
