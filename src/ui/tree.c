#include "tree.h"
#include "css/border.h"
#include <math.h>
#include <string.h>
#if defined(__linux__) && !defined(__ANDROID__)
#include <strings.h>
#endif

const UiElement ui_elements[UI_TAG_LIMIT] = {
#define X(n, k, m, p, s) [UI_TAG_##n] = {#n, sizeof(#n) - 1, k, m, p, s},
    ELEMENTS(X)
#undef X
};

int bundle_tag_valid(int tag) {
  return tag > UI_TAG_INVALID && tag < UI_TAG_LIMIT;
}

int ui_node_tag(const Node *n, const char *name) {
  return bundle_tag_valid(n->tag) && !strcmp(ui_elements[n->tag].name, name);
}

const SemAttr *ui_node_attribute(const Node *n, int key) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == key) {
      return &n->sem[i];
    }
  }
  return NULL;
}

int ui_node_flag(const Node *n, int key) {
  const SemAttr *a = ui_node_attribute(n, key);
  return a && (a->type == SEM_STRING || a->int_value != 0);
}

/* A desktop link has an external HTTP(S) destination. Fragment links and
 * other schemes are left to the application's own click handler. */
const char *ui_node_web_link(const Node *n) {
#if defined(__linux__) && !defined(__ANDROID__)
  const SemAttr *a = n->tag == UI_TAG_a ? ui_node_attribute(n, SEM_HREF) : NULL;
  if (!a || a->type != SEM_STRING || !a->str) {
    return NULL;
  }
  const char *url = a->str;
  size_t prefix = !strncasecmp(url, "https://", 8)  ? 8
                  : !strncasecmp(url, "http://", 7) ? 7
                                                    : 0;
  return prefix && strcspn(url + prefix, "/?# \t\r\n") ? url : NULL;
#else
  (void)n;
  return NULL;
#endif
}

const char *ui_node_id(const Node *n) {
  const SemAttr *id = ui_node_attribute(n, SEM_ID);
  return id && id->type == SEM_STRING ? id->str : "";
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
  for (int at = index; at >= 0 && at < b->nnode; at = b->node[at].parent) {
    if (at == root) {
      return 1;
    }
  }
  return 0;
}

static int visible(const Bundle *b, int index, int accessible) {
  /* Walk the ancestor chain once, even when a window has many roots. */
  for (int at = index; at >= 0 && at < b->nnode; at = b->node[at].parent) {
    const Node *n = &b->node[at];
    const Style *style = &b->style[n->style_id];
    if ((accessible && ui_node_flag(n, SEM_ARIA_HIDDEN)) ||
        ((style->flags & STYLE_DISPLAY) && style->display == STYLE_DISPLAY_NONE)) {
      return 0;
    }
    if (n->parent < 0) {
      for (int i = 0; i < b->nrootkids; i++) {
        if (b->rootkids[i] == at) {
          return 1;
        }
      }
      return 0;
    }
  }
  return 0;
}

int ui_node_visible(const Bundle *b, int index) {
  return visible(b, index, 1);
}

int ui_node_rendered(const Bundle *b, int index) {
  return visible(b, index, 0);
}

int ui_form_control(const Node *n) {
  return n->tag == UI_TAG_button || n->tag == UI_TAG_input || n->tag == UI_TAG_select ||
         n->tag == UI_TAG_textarea;
}

int ui_form_disabled_by_fieldset(const Bundle *b, int index) {
  int child = index;
  for (int at = b->node[child].parent; at >= 0; at = b->node[child].parent) {
    const Node *fieldset = &b->node[at];
    if (ui_node_tag(fieldset, "fieldset") && ui_node_flag(fieldset, SEM_DISABLED)) {
      if (!ui_node_tag(&b->node[child], "legend")) {
        return 1;
      }
      /* Semantics are also assigned while the tree is being built, before
         bundle_link_children populates kids. Siblings are linked in node order,
         so an earlier direct legend is enough to exclude this legend. */
      for (int i = 0; i < child; i++) {
        if (b->node[i].parent == at && ui_node_tag(&b->node[i], "legend")) {
          return 1;
        }
      }
    }
    child = at;
  }
  return 0;
}

int ui_form_owner(const Bundle *b, int index) {
  const Node *control = &b->node[index];
  if (!ui_form_control(control) && !ui_node_tag(control, "fieldset") &&
      !ui_node_tag(control, "object") && !ui_node_tag(control, "output")) {
    return -1;
  }
  const SemAttr *explicit_form = ui_node_attribute(control, SEM_FORM);
  if (explicit_form) {
    int target =
        explicit_form->type == SEM_STRING ? ui_node_find(b, explicit_form->str) : -1;
    return target >= 0 && ui_node_tag(&b->node[target], "form") ? target : -1;
  }
  for (int at = control->parent; at >= 0; at = b->node[at].parent) {
    if (ui_node_tag(&b->node[at], "form")) {
      return at;
    }
  }
  return -1;
}

static int keyword(const char *text, const char *expected) {
  for (; *expected; text++, expected++) {
    char c = *text;
    if ((c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c) != *expected) {
      return 0;
    }
  }
  return !*text;
}

static const char *control_type(const Node *n) {
  const SemAttr *a = ui_node_attribute(n, SEM_TYPE);
  return a && a->type == SEM_STRING ? a->str : "";
}

int ui_form_submit_button(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  const char *type = control_type(n);
  if (ui_node_tag(n, "input")) {
    return keyword(type, "submit") || keyword(type, "image");
  }
  return ui_node_tag(n, "button") &&
         (keyword(type, "submit") ||
          (!keyword(type, "button") && !keyword(type, "reset") &&
           !ui_node_flag(n, SEM_COMMAND) && !ui_node_flag(n, SEM_COMMANDFOR) &&
           (n->parent < 0 || !ui_node_tag(&b->node[n->parent], "select"))));
}

static int blocks_implicit_submit(const Node *n) {
  if (!ui_node_tag(n, "input")) {
    return 0;
  }
  /* Unrecognized and omitted types both use the text state. */
  static const char *const nonblocking[] = {"hidden", "checkbox", "radio",  "range",
                                            "color",  "file",     "submit", "image",
                                            "reset",  "button"};
  const char *type = control_type(n);
  for (size_t i = 0; i < sizeof nonblocking / sizeof *nonblocking; i++) {
    if (keyword(type, nonblocking[i])) {
      return 0;
    }
  }
  return 1;
}

/* Return the default submitter or the form itself when it can self-submit. */
int ui_form_implicit_target(const Bundle *b, int index) {
  const Node *field = &b->node[index];
  if (!blocks_implicit_submit(field) || ui_node_flag(field, SEM_DISABLED) ||
      ui_form_disabled_by_fieldset(b, index)) {
    return UI_FORM_ENTER_IGNORED;
  }
  int form = ui_form_owner(b, index), fields = 0;
  if (form < 0) {
    /* A modal may designate an accept button without wrapping its contents
     * in a form. Never infer it from button order (Close often comes first). */
    int modal = b->modal_root - 1;
    if (modal >= 0 && ui_node_contains(b, modal, index)) {
      for (int i = modal + 1; i < b->nnode; i++) {
        const Node *button = &b->node[i];
        if (ui_node_tag(button, "button") && keyword(control_type(button), "submit") &&
            ui_node_contains(b, modal, i) && ui_node_visible(b, i) &&
            ui_form_owner(b, i) < 0) {
          return ui_node_flag(button, SEM_DISABLED) ||
                         ui_form_disabled_by_fieldset(b, i)
                     ? UI_FORM_ENTER_BLOCKED
                     : i;
        }
      }
    }
    return UI_FORM_ENTER_IGNORED;
  }
  for (int i = 0; i < b->nnode; i++) {
    if (ui_form_owner(b, i) != form) {
      continue;
    }
    const Node *candidate = &b->node[i];
    if (ui_form_submit_button(b, i)) {
      return ui_node_flag(candidate, SEM_DISABLED) || ui_form_disabled_by_fieldset(b, i)
                 ? UI_FORM_ENTER_BLOCKED
                 : i;
    }
    fields += blocks_implicit_submit(candidate);
  }
  return fields <= 1 ? form : UI_FORM_ENTER_BLOCKED;
}

static int legacy_clip(const Node *node, const Style *s, AppClip *out) {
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

/* CSS Transforms 1 §6. For CSS layout boxes fill-box uses the content
 * edges. Stroke-box and view-box both use the outer border edges. */
AppClip ui_reference_box(const Node *n, const Style *style, int box) {
  AppClip rect = {n->x, n->y, n->w, n->h};
  int content = box == CSS_BOX_CONTENT || box == CSS_BOX_FILL;
  if (content || box == CSS_BOX_PADDING || box == CSS_BOX_MARGIN) {
    int edge[4];
    for (int i = 0; i < 4; i++) {
      edge[i] = box == CSS_BOX_MARGIN ? -style->margin[i] : css_border_width(style, i);
      if (content && (style->flags & STYLE_PADDING) && style->padding[i] > 0) {
        edge[i] += style->padding[i];
      }
    }
    rect.x += edge[3];
    rect.y += edge[0];
    rect.w -= edge[3] + edge[1];
    rect.h -= edge[0] + edge[2];
    if (rect.w < 0) {
      rect.w = 0;
    }
    if (rect.h < 0) {
      rect.h = 0;
    }
  }
  return rect;
}

/* CSS Shapes 1 §3.1. Reduce overlapping insets proportionally. Restrict
 * extreme coordinates before rounding to the scene's integer pixel grid. */
static int clip_pixel(double x) {
  const int limit = 1 << 28;
  return x < -limit ? -limit : x > limit ? limit : (int)round(x);
}

static void clip_axis(const CssClipPath *path, int axis, int size, int *offset,
                      int *span) {
  int xywh = path->kind == CSS_CLIP_XYWH;
  int a = xywh ? axis : axis ? 0 : 3;
  int b = xywh ? axis + 2 : axis + 1;
  double start = path->data.value[a], end = path->data.value[b];
  if (path->percent & (1u << a)) {
    start = start * size / 100.0;
  }
  if (path->percent & (1u << b)) {
    end = end * size / 100.0;
  }
  if (xywh) {
    end += start;
  } else if (path->kind == CSS_CLIP_INSET) {
    end = size - end;
  }
  if (start > end) {
    start *= size / (start + size - end);
    end = start;
  }
  *offset = clip_pixel(start);
  *span = clip_pixel(end) - *offset;
}

AppClip ui_path_rect(const Node *node, const Style *s) {
  const CssClipPath *path = &s->clip_path;
  AppClip ref = ui_reference_box(node, s, path->box), rect;
  if (path->kind == CSS_CLIP_BOX) {
    return ref;
  }
  clip_axis(path, 0, ref.w, &rect.x, &rect.w);
  clip_axis(path, 1, ref.h, &rect.y, &rect.h);
  rect.x += ref.x;
  rect.y += ref.y;
  return rect;
}

int ui_node_clip_rect(const Node *node, const Style *s, AppClip *out) {
  int legacy = legacy_clip(node, s, out);
  const CssClipPath *path = &s->clip_path;
  if (path->kind < CSS_CLIP_INSET) {
    return legacy;
  }
  AppClip rect = ui_path_rect(node, s);
  *out = legacy ? app_clip_intersect(*out, rect) : rect;
  return 1;
}

typedef enum { LocalPoint, ClippedPoint, BoxPoint } PointMode;

/* Window coordinates reach an element's own through every transformed
 * element from the root down. Each one's clip and outer shape apply first,
 * in its parent's coordinates. */
static int map_into(const Bundle *b, int index, PointMode mode, double *x, double *y) {
  if (index < 0) {
    return 1;
  }
  const Node *n = &b->node[index];
  int clipped = mode != LocalPoint;
  /* Ancestors may have visible overflow. Only the target box limits a hit. */
  if (n->parent >= 0 &&
      !map_into(b, n->parent, clipped ? ClippedPoint : LocalPoint, x, y)) {
    return 0;
  }
  if (n->transformed) {
    if (clipped && n->clipped &&
        !(*x >= n->clip.x && *y >= n->clip.y && *x < (double)n->clip.x + n->clip.w &&
          *y < (double)n->clip.y + n->clip.h)) {
      return 0;
    }
    if (clipped && n->outer_shape_count &&
        !app_shape_contains(&n->outer_shape, (float)*x, (float)*y)) {
      return 0;
    }
    if (!app_transform_inverse_point(n->transform, *x, *y, x, y)) {
      return 0;
    }
  }
  /* Reject misses in local coordinates before resolving CSS clip geometry. */
  if (mode == BoxPoint && !(*x >= n->x && *y >= n->y && *x < (double)n->x + n->w &&
                            *y < (double)n->y + n->h)) {
    return 0;
  }
  AppClip rect;
  return !clipped || !ui_node_clip_rect(n, &b->style[n->style_id], &rect) ||
         (*x >= rect.x && *x < (double)rect.x + rect.w && *y >= rect.y &&
          *y < (double)rect.y + rect.h);
}

int ui_node_local_point(const Bundle *b, int index, int x, int y, int *out_x,
                        int *out_y) {
  double px = x + 0.5, py = y + 0.5;
  if (!map_into(b, index, LocalPoint, &px, &py)) {
    return 0;
  }
  if (!(fabs(px) < (1 << 29) && fabs(py) < (1 << 29))) {
    return 0;
  }
  *out_x = (int)floor(px);
  *out_y = (int)floor(py);
  return 1;
}

static int hit_point(const Bundle *b, int index, int x, int y, PointMode mode,
                     double *out_x, double *out_y) {
  double px = x + 0.5, py = y + 0.5;
  if (!map_into(b, index, mode, &px, &py)) {
    return 0;
  }
  const Node *n = &b->node[index];
  if (n->clipped && !n->transformed &&
      !(px >= n->clip.x && py >= n->clip.y && px < (double)n->clip.x + n->clip.w &&
        py < (double)n->clip.y + n->clip.h)) {
    return 0;
  }
  if (n->shape_count && !app_shape_contains(&n->shape, (float)px, (float)py)) {
    return 0;
  }
  *out_x = px;
  *out_y = py;
  return 1;
}

int ui_node_hit_point(const Bundle *b, int index, int x, int y, double *out_x,
                      double *out_y) {
  return hit_point(b, index, x, y, ClippedPoint, out_x, out_y);
}

int ui_node_box_hit(const Bundle *b, int index, int x, int y) {
  const Node *n = &b->node[index];
  if (n->w <= 0 || n->h <= 0) {
    return 0;
  }
  /* Most pointer candidates miss. With no transform on the path, the
   * window point can rule them out before evaluating any ancestor clips. */
  if ((unsigned)x - (unsigned)n->x >= (unsigned)n->w ||
      (unsigned)y - (unsigned)n->y >= (unsigned)n->h) {
    const Node *at = n;
    while (!at->transformed) {
      if (at->parent < 0) {
        return 0;
      }
      at = &b->node[at->parent];
    }
  }
  double px, py;
  return hit_point(b, index, x, y, BoxPoint, &px, &py);
}

int ui_node_window_transform(const Bundle *b, int index, float matrix[6]) {
  memcpy(matrix, (float[6]){1, 0, 0, 1, 0, 0}, 6 * sizeof(float));
  int mapped = 0;
  for (int at = index; at >= 0; at = b->node[at].parent) {
    if (b->node[at].transformed) {
      app_transform_multiply(b->node[at].transform, matrix, matrix);
      mapped = 1;
    }
  }
  return mapped;
}

AppClip ui_node_window_box(const Bundle *b, int index) {
  const Node *n = &b->node[index];
  AppClip box = {n->x, n->y, n->w, n->h};
  float matrix[6];
  return ui_node_window_transform(b, index, matrix)
             ? app_transform_extent(matrix, box, 0)
             : box;
}

int ui_node_transform_open(Bundle *b, int index) {
  if (index < 0) {
    return 0;
  }
  const Node *n = &b->node[index];
  int count = ui_node_transform_open(b, n->parent);
  if (!n->transformed) {
    return count;
  }
  if (b->scene.npaint >= MAX_PAINT) {
    bundle_fatal("too many paint commands");
  }
  app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
  AppPaint open = {.kind = PaintTransformBegin,
                   .index = 1,
                   .clipped = n->clipped,
                   .clip = n->clip,
                   .shape_count = n->outer_shape_count,
                   .shape = n->outer_shape};
  memcpy(open.transform, n->transform, sizeof open.transform);
  b->scene.paint[b->scene.npaint++] = open;
  return count + 1;
}

void ui_node_transform_close(Bundle *b, int count) {
  while (count-- > 0) {
    if (b->scene.npaint >= MAX_PAINT) {
      bundle_fatal("too many paint commands");
    }
    app_room(&b->scene, APP_ROOM_PAINT, b->scene.npaint + 1);
    b->scene.paint[b->scene.npaint++] =
        (AppPaint){.kind = PaintTransformEnd, .index = 1};
  }
}

/* Hit descendants before the surface itself. pointer-events is inherited, but
 * a child may explicitly restore auto inside a non-interactive parent. */
int ui_node_pointer_hit(const Bundle *b, int root, int x, int y) {
  const Node *n = &b->node[root];
  double px, py;
  if (!ui_node_hit_point(b, root, x, y, &px, &py)) {
    return -1;
  }
  for (int i = n->nkids - 1; i >= 0; i--) {
    int hit = ui_node_pointer_hit(b, n->kids[i], x, y);
    if (hit >= 0) {
      return hit;
    }
  }
  return !b->style[n->style_id].pointer_events && n->w > 0 && n->h > 0 && px >= n->x &&
                 py >= n->y && px < (double)n->x + n->w && py < (double)n->y + n->h
             ? root
             : -1;
}
