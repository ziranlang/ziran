#ifndef ZIRAN_UI_TREE_H
#define ZIRAN_UI_TREE_H
#include "../bundle_internal.h"
#include "../elements.h"

/* The bundle format numbers element names from one in ELEMENTS order. */
#define UI_TAG_ID(name, kind, margin, padding, size) UI_TAG_##name,

enum { UI_TAG_INVALID, ELEMENTS(UI_TAG_ID) UI_TAG_LIMIT };

#undef UI_TAG_ID

typedef struct {
  const char *name;
  unsigned char length, kind;
  short margin, padding, size;
} UiElement;

extern const UiElement ui_elements[UI_TAG_LIMIT];

/* Paint and hit testing both resolve clip:rect() before the local transform. */
static inline int ui_node_clip_rect(const Node *node, const Style *s, AppClip *out) {
  unsigned mask = s->clip_rect;
  if (!mask || (s->position != POSITION_ABSOLUTE && s->position != POSITION_FIXED)) {
    return 0;
  }
  int top = mask & 1 ? s->clip_edge[0] : 0;
  int right = mask & 2 ? s->clip_edge[1] : node->w;
  int bottom = mask & 4 ? s->clip_edge[2] : node->h;
  int left = mask & 8 ? s->clip_edge[3] : 0;
  *out = (AppClip){node->x + left, node->y + top, right > left ? right - left : 0,
                   bottom > top ? bottom - top : 0};
  return 1;
}

int ui_node_tag(const Node *, const char *);
const SemAttr *ui_node_attribute(const Node *, int key);
int ui_node_flag(const Node *, int key);
const char *ui_node_id(const Node *);
const char *ui_node_web_link(const Node *);
int ui_node_find(const Bundle *, const char *id);
int ui_node_contains(const Bundle *, int root, int index);
int ui_node_pointer_hit(const Bundle *, int root, int x, int y);
/* The center of window pixel (x, y) in the coordinates of node INDEX's box,
 * through every transformed element above it. Fails when a clip or shape
 * on the way, or the node's own, excludes it. */
int ui_node_hit_point(const Bundle *, int index, int x, int y, double *out_x,
                      double *out_y);
/* Window pixel (x, y) in node INDEX's coordinates regardless of clips, for
 * gestures that keep tracking outside the element. */
int ui_node_local_point(const Bundle *, int index, int x, int y, int *out_x,
                        int *out_y);
/* Whether window pixel (x, y) falls on node INDEX's box inside its clips. */
int ui_node_box_hit(const Bundle *, int index, int x, int y);
int ui_node_window_transform(const Bundle *, int index, float matrix[6]);
/* Window bounds of node INDEX's box through its transformed ancestors. */
AppClip ui_node_window_box(const Bundle *, int index);
/* Opens a transform group for each transformed element from the root down
 * to node INDEX, so later commands in its coordinates paint where it does.
 * Returns the number of groups ui_node_transform_close must end. */
int ui_node_transform_open(Bundle *, int index);
void ui_node_transform_close(Bundle *, int count);
int ui_node_visible(const Bundle *, int index);
int ui_node_rendered(const Bundle *, int index);
int ui_form_control(const Node *);
int ui_form_disabled_by_fieldset(const Bundle *, int index);
int ui_form_owner(const Bundle *, int index);
int ui_form_submit_button(const Bundle *, int index);

enum { UI_FORM_ENTER_IGNORED = -2, UI_FORM_ENTER_BLOCKED = -1 };

int ui_form_implicit_target(const Bundle *, int index);
#endif
