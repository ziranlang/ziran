#include "scroll.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int clamp(double value, int maximum) {
  return value < 0 ? 0 : value > maximum ? maximum : (int)value;
}

static char *identity(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  char *prefix = n->parent < 0 ? strdup("") : identity(b, n->parent);
  if (!prefix) {
    bundle_fatal("cannot allocate scroll ancestry");
  }
  const char *key = n->key ? n->key : "";
  int ordinal = 0;
  if (!*key) {
    const uint16_t *siblings = n->parent < 0 ? b->rootkids : b->node[n->parent].kids;
    int count = n->parent < 0 ? b->nrootkids : b->node[n->parent].nkids;
    for (int i = 0; i < count && siblings[i] != index; i++) {
      const Node *s = &b->node[siblings[i]];
      if (s->tag == n->tag && s->mount == n->mount && (!s->key || !*s->key)) {
        ordinal++;
      }
    }
  }
  size_t size = strlen(prefix) + strlen(key) + 100;
  char *result = malloc(size);
  if (!result) {
    bundle_fatal("cannot allocate scroll identity");
  }
  snprintf(result, size, "%s/%d:%zu:%s:%d:%.0f", prefix, n->tag, strlen(key), key,
           ordinal, n->mount);
  free(prefix);
  return result;
}

void ui_scroll_sync(UiScroll *state, Bundle *b) {
  for (ScrollBox *s = state->first; s; s = s->next) {
    s->seen = 0;
  }
  for (int i = 0; i < b->nnode; i++) {
    Node *n = &b->node[i];
    const Style *style = &b->style[n->style_id];
    if (style->overflow_x < OVERFLOW_HIDDEN && style->overflow_y < OVERFLOW_HIDDEN) {
      continue;
    }
    char *key = identity(b, i);
    ScrollBox *s = state->first;
    while (s && strcmp(s->identity, key)) {
      s = s->next;
    }
    if (!s) {
      s = calloc(1, sizeof *s);
      if (!s) {
        bundle_fatal("cannot allocate scroll box");
      }
      s->identity = key;
      s->next = state->first;
      state->first = s;
    } else {
      free(key);
    }
    if (s->seen) {
      bundle_fatal("duplicate scroll element key");
    }
    n->scroll = s;
    s->seen = 1;
    s->index = i;
    s->max_x = s->max_y = 0;
    s->measured = 0;
    s->retained = s->slides = 0;
  }
  ScrollBox **at = &state->first;
  while (*at) {
    ScrollBox *s = *at;
    if (s->seen) {
      at = &s->next;
    } else {
      *at = s->next;
      free(s->clips);
      free(s->identity);
      free(s->held);
      free(s);
    }
  }
}

void ui_scroll_commit(UiScroll *state) {
  for (ScrollBox *s = state->first; s; s = s->next) {
    s->x = clamp(s->x, s->max_x);
    s->y = clamp(s->y, s->max_y);
    s->measured = 1;
  }
}

int ui_scroll_mirrored(const Bundle *b, int index, int vertical) {
  int result = 0;
  for (int at = index; at >= 0; at = b->node[at].parent) {
    const Style *style = &b->style[b->node[at].style_id];
    result ^= style->transform_set && style->transform[vertical ? 3 : 0] < 0;
  }
  return result;
}

static int scrolls(const Bundle *b, const Node *n, int vertical) {
  const Style *style = &b->style[n->style_id];
  return !n->scroll_locked &&
         (vertical ? style->overflow_y : style->overflow_x) >= OVERFLOW_AUTO;
}

/* The contents move the way the finger and the wheel ask for, also in a mirrored list,
 * whose offset then runs against them. */
void ui_scroll_wheel(Bundle *b, int index, int *x, int *y) {
  for (int i = index; i >= 0; i = b->node[i].parent) {
    Node *n = &b->node[i];
    ScrollBox *s = n->scroll;
    if (!s) {
      if (n->dialog_open || n->popover_open) {
        break;
      }
      continue;
    }
    if (scrolls(b, n, 0)) {
      int way = ui_scroll_mirrored(b, i, 0) ? -1 : 1;
      int next = clamp((double)s->x + way * *x, s->max_x);
      *x -= way * (next - s->x);
      s->x = next;
    }
    if (scrolls(b, n, 1)) {
      int way = ui_scroll_mirrored(b, i, 1) ? -1 : 1;
      int next = clamp((double)s->y + way * *y, s->max_y);
      *y -= way * (next - s->y);
      s->y = next;
    }
    if ((!*x && !*y) || n->dialog_open || n->popover_open) {
      break;
    }
  }
}

int ui_scroll_room(Bundle *b, const ScrollBox *s, int vertical, int pixels) {
  int way = ui_scroll_mirrored(b, s->index, vertical) ? -1 : 1;
  int at = vertical ? s->y : s->x;
  return way * (clamp((double)at + way * pixels, vertical ? s->max_y : s->max_x) - at);
}

ScrollBox *ui_scroll_mover(Bundle *b, int index, int vertical, int pixels) {
  for (int i = index; i >= 0; i = b->node[i].parent) {
    const Node *n = &b->node[i];
    if (n->scroll && scrolls(b, n, vertical) &&
        ui_scroll_room(b, n->scroll, vertical, pixels)) {
      return n->scroll;
    }
    if (n->dialog_open || n->popover_open) {
      break;
    }
  }
  return NULL;
}

ScrollBox *ui_scroll_owner(Bundle *b, int index, int vertical) {
  ScrollBox *owner = NULL;
  for (int i = index; i >= 0; i = b->node[i].parent) {
    const Node *n = &b->node[i];
    ScrollBox *s = n->scroll;
    /* A short list can be pulled down, too. */
    if (s && scrolls(b, n, vertical) &&
        ((vertical ? s->max_y : s->max_x) > 0 || (vertical && n->scroll_pulls))) {
      owner = s;
      if (!n->scroll_yields) {
        break;
      }
    }
    if (n->dialog_open || n->popover_open) {
      break;
    }
  }
  return owner;
}

int ui_scroll_axis(Bundle *b, int index) {
  const Node *n = &b->node[index];
  for (int down = 1; n->scroll && down >= 0; down--) {
    if (scrolls(b, n, down) && (down ? n->scroll->max_y : n->scroll->max_x) > 0) {
      return down;
    }
  }
  return -1;
}

void ui_scroll_dispose(UiScroll *state) {
  while (state->first) {
    ScrollBox *s = state->first;
    state->first = s->next;
    free(s->clips);
    free(s->identity);
    free(s->held);
    free(s);
  }
}
