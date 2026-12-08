#include "tree.h"
#include "../elements.h"
#include <string.h>

static const char *const tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

int ui_node_tag(const Node *n, const char *name) {
  return bundle_tag_valid(n->tag) && !strcmp(tags[n->tag - 1], name);
}

int ui_node_flag(const Node *n, int key) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == key) {
      return n->sem[i].type == SEM_BOOL || n->sem[i].type == SEM_INT
                 ? n->sem[i].int_value != 0
                 : 1;
    }
  }
  return 0;
}

const char *ui_node_id(const Node *n) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_ID && n->sem[i].type == SEM_STRING) {
      return n->sem[i].str;
    }
  }
  return "";
}

int ui_node_find(const Bundle *b, const char *value) {
  if (value && *value) {
    for (int i = 0; i < b->nnode; i++) {
      if (!strcmp(ui_node_id(&b->node[i]), value)) {
        return i;
      }
    }
  }
  return -1;
}

int ui_node_contains(const Bundle *b, int root, int index) {
  if (root == index) {
    return 1;
  }
  const Node *n = &b->node[root];
  for (int i = 0; i < n->nkids; i++) {
    if (ui_node_contains(b, n->kids[i], index)) {
      return 1;
    }
  }
  return 0;
}

static int visible(const Bundle *b, int root, int index, int accessible) {
  const Node *n = &b->node[root];
  const Style *style = &b->style[n->style_id];
  if ((accessible && ui_node_flag(n, SEM_ARIA_HIDDEN)) ||
      ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE)) {
    return 0;
  }
  if (root == index) {
    return 1;
  }
  for (int i = 0; i < n->nkids; i++) {
    if (visible(b, n->kids[i], index, accessible)) {
      return 1;
    }
  }
  return 0;
}

int ui_node_visible(const Bundle *b, int root, int index) {
  return visible(b, root, index, 1);
}

int ui_node_rendered(const Bundle *b, int root, int index) {
  return visible(b, root, index, 0);
}

/* Hit descendants before the surface itself. pointer-events is inherited, but
 * a child may explicitly restore auto inside a non-interactive parent. */
int ui_node_pointer_hit(const Bundle *b, int root, int x, int y) {
  const Node *n = &b->node[root];
  if (n->clipped && !app_clip_contains(n->clip, x, y)) {
    return -1;
  }
  for (int i = n->nkids - 1; i >= 0; i--) {
    int hit = ui_node_pointer_hit(b, n->kids[i], x, y);
    if (hit >= 0) {
      return hit;
    }
  }
  return !b->style[n->style_id].pointer_events && n->w > 0 && n->h > 0 && x >= n->x &&
                 y >= n->y && (double)x < (double)n->x + n->w &&
                 (double)y < (double)n->y + n->h
             ? root
             : -1;
}
