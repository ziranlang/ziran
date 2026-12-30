#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>

#include "accessibility.h"
#include "numeric_text.h"
#include "ui/tree.h"
#include "ui/select.h"
#include "ui/range.h"
#include "ui/gauge.h"
#include "ui/labels.h"
#include "ui/dialog.h"
#include "ui/scroll.h"

/* Allocated for the first tree. */
static A11yNode *tree;
static int tree_count;
static int tree_revision = 1;
static int focused_id;
static int document_mode;
static char (*valuepool)[32];
static char (*labelledpool)[256];
static char (*native_labelpool)[256];
static const Node **source_nodes;
static int *childpool;
static const char **base_names;

static const char *tag_name(int tag) {
  return bundle_tag_valid(tag) ? ui_elements[tag].name : "unknown";
}

static int sem_bool(const Node *n, int key, int dflt) {
  const SemAttr *a = ui_node_attribute(n, key);

  if (!a) {
    return dflt;
  }
  if (a->type == SEM_BOOL) {
    return a->int_value;
  }
  if (a->type == SEM_INT) {
    return a->int_value != 0;
  }
  /* React writes ARIA states as text. */
  if (a->type == SEM_STRING && a->str && !strcmp(a->str, "true")) {
    return 1;
  }
  return dflt;
}

static const char *sem_str(const Node *n, int key) {
  const SemAttr *a = ui_node_attribute(n, key);
  return a && a->type == SEM_STRING ? a->str : NULL;
}

static int sem_exists(const Node *n, int key) {
  return ui_node_attribute(n, key) != NULL;
}

static int sem_number(const Node *n, int key, double *out) {
  const SemAttr *a = ui_node_attribute(n, key);
  if (!a) {
    return 0;
  }
  if (a->type == SEM_STRING) {
    char *end;
    *out = ascii_strtod(a->str, &end);
    return end != a->str && !*end && isfinite(*out);
  }
  if (a->type != SEM_INT) {
    return 0;
  }
  *out = a->int_value;
  return 1;
}

static const char *default_role(const Node *n) {
  const char *tag = tag_name(n->tag);

  if (!strcmp(tag, "a")) {
    return "link";
  }
  if (!strcmp(tag, "button") || n->opener) {
    return "button";
  }
  if (!strcmp(tag, "label")) {
    return "label";
  }
  if (!strcmp(tag, "img")) {
    return "image";
  }
  if (!strcmp(tag, "input")) {
    const char *type = sem_str(n, SEM_TYPE);
    if (type && !strcasecmp(type, "checkbox")) {
      return "checkbox";
    }
    if (type && !strcasecmp(type, "radio")) {
      return "radio";
    }
    if (type && !strcasecmp(type, "range")) {
      return "slider";
    }
    if (type && (!strcasecmp(type, "submit") || !strcasecmp(type, "image"))) {
      return "button";
    }
    return "textbox";
  }
  if (!strcmp(tag, "textarea")) {
    return "textbox";
  }
  if (!strcmp(tag, "select")) {
    return n->select_rows ? "listbox" : "combobox";
  }
  if (!strcmp(tag, "option")) {
    return "option";
  }
  if (!strcmp(tag, "h1") || !strcmp(tag, "h2") || !strcmp(tag, "h3") ||
      !strcmp(tag, "h4") || !strcmp(tag, "h5") || !strcmp(tag, "h6")) {
    return "heading";
  }
  if (!strcmp(tag, "ul") || !strcmp(tag, "ol") || !strcmp(tag, "menu")) {
    return "list";
  }
  if (!strcmp(tag, "li")) {
    return "listitem";
  }
  if (!strcmp(tag, "table")) {
    return "table";
  }
  if (!strcmp(tag, "tr")) {
    return "row";
  }
  if (!strcmp(tag, "td") || !strcmp(tag, "th")) {
    return "cell";
  }
  if (!strcmp(tag, "progress")) {
    return "progressbar";
  }
  if (!strcmp(tag, "meter")) {
    return "meter";
  }
  if (!strcmp(tag, "nav")) {
    return "navigation";
  }
  if (!strcmp(tag, "main")) {
    return "main";
  }
  if (!strcmp(tag, "dialog")) {
    return "dialog";
  }
  return "group";
}

static int intrinsic_text_node(const Node *n) {
  int kind = ui_elements[n->tag].kind;
  return kind == ELEM_INLINE || kind == ELEM_BUTTON || kind == ELEM_INPUT ||
         n->tag == UI_TAG_meter || n->tag == UI_TAG_progress;
}

static int visible(Bundle *b, const Node *n) {
  const Style *st = &b->style[n->style_id];

  if (!bundle_tag_valid(n->tag)) {
    return 0;
  }
  if (ui_elements[n->tag].kind == ELEM_NONE && !n->select_visible &&
      !n->select_listed && !document_mode) {
    return 0;
  }
  if (ui_elements[n->tag].kind == ELEM_OBJECT3D || n->tag == UI_TAG_br) {
    return 0;
  }
  if (sem_bool(n, SEM_ARIA_HIDDEN, 0) && !document_mode) {
    return 0;
  }
  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE &&
      !document_mode) {
    return 0;
  }
  return 1;
}

static int add_node(int parent, int x, int y, int w, int h) {
  A11yNode *n;

  if (tree_count > BUNDLE_MAX_NODE) {
    return -1;
  }
  n = &tree[tree_count];
  memset(n, 0, sizeof *n);
  n->id = tree_count;
  n->parent = parent;
  n->source = -1;
  n->x = x;
  n->y = y;
  n->w = w;
  n->h = h;
  if (parent >= 0 && parent < tree_count) {
    tree[parent].nkids++;
  }
  return tree_count++;
}

static unsigned scroll_flags(Bundle *b, int index) {
  int down = ui_scroll_axis(b, index);
  if (down < 0) {
    return 0;
  }
  const ScrollBox *box = b->node[index].scroll;
  int at = down ? box->y : box->x, most = down ? box->max_y : box->max_x;
  return (at > 0 ? A11Y_SCROLL_BACK : 0) | (at < most ? A11Y_SCROLL_ON : 0) |
         (down ? A11Y_SCROLL_DOWN : 0);
}

static int password_field(const Node *src) {
  const char *type = sem_str(src, SEM_TYPE);
  return type && !strcasecmp(type, "password");
}

static void fill_node(Bundle *b, A11yNode *out, const Node *src) {
  const char *name;

  out->role = sem_str(src, SEM_ROLE);
  if (!out->role) {
    out->role = default_role(src);
  }
  out->id_attr = sem_str(src, SEM_ID);
  out->value = sem_str(src, SEM_VALUE);
  if (out->role && (!strcmp(out->role, "progressbar") || !strcmp(out->role, "meter") ||
                    !strcmp(out->role, "slider"))) {
    const char *value_text = sem_str(src, SEM_VALUETEXT);
    if (value_text) {
      out->value = value_text;
    } else if (sem_str(src, SEM_VALUENOW)) {
      out->value = sem_str(src, SEM_VALUENOW);
    }
  }
  out->placeholder = sem_str(src, SEM_PLACEHOLDER);
  out->labelledby = sem_str(src, SEM_ARIA_LABELLEDBY);
  out->describedby = sem_str(src, SEM_ARIA_DESCRIBEDBY);
  out->controls = sem_str(src, SEM_ARIA_CONTROLS);
  out->owns = sem_str(src, SEM_ARIA_OWNS);
  out->for_id = sem_str(src, SEM_FOR);
  out->live = sem_str(src, SEM_LIVE);
  out->current = sem_str(src, SEM_CURRENT);
  out->orientation = sem_str(src, SEM_ORIENTATION);
  out->haspopup = sem_str(src, SEM_HASPOPUP);
  out->description = sem_str(src, SEM_ARIA_DESCRIPTION);

  name = sem_str(src, SEM_ARIA_LABEL);
  if (!name) {
    name = sem_str(src, SEM_ALT);
  }
  if (!name) {
    name = sem_str(src, SEM_TITLE);
  }
  if (!name && !password_field(src) && (intrinsic_text_node(src) || !src->nkids)) {
    name = src->text;
  }
  if (src->select_prepared) {
    out->value = select_label(b, src);
    if (name && !*name) {
      name = NULL;
    }
    out->flags |=
        A11Y_FOCUSABLE | A11Y_CLICKABLE | (src->select_rows ? 0 : A11Y_EXPANDABLE);
    if (src->select_open) {
      out->flags |= A11Y_EXPANDED;
    }
  }
  if (src->select_visible || src->select_listed) {
    if (select_tag(src, "option")) {
      name = src->option_label;
      out->value = src->option_value;
      out->flags |= A11Y_FOCUSABLE | A11Y_CLICKABLE;
      if (src->select_picked) {
        out->flags |= A11Y_SELECTED;
      }
    } else if (select_tag(src, "optgroup")) {
      name = select_string(src, SEM_LABEL);
    }
  }
  out->name = name;
  if (src->range) {
    out->flags |= A11Y_RANGE | A11Y_FOCUSABLE;
    out->range_min = src->range->min;
    out->range_max = src->range->max;
    out->range_value = src->range->value;
  }
  GaugeKind kind = ui_gauge_kind(src);
  if (kind) {
    GaugeModel gauge = ui_gauge_model(src, kind);
    out->flags |= A11Y_READONLY;
    out->value = sem_str(src, SEM_VALUETEXT);
    if (gauge.position >= 0) {
      out->flags |= A11Y_RANGE;
      out->range_min = gauge.min;
      out->range_max = gauge.max;
      out->range_value = gauge.value;
      if (!out->value) {
        ascii_snprintf(valuepool[out->id], sizeof valuepool[0], "%.17g", gauge.value);
        out->value = valuepool[out->id];
      }
    }
  } else if (!strcmp(out->role, "progressbar") || !strcmp(out->role, "meter")) {
    double min, max, now;
    if (sem_number(src, SEM_VALUEMIN, &min) && sem_number(src, SEM_VALUEMAX, &max) &&
        sem_number(src, SEM_VALUENOW, &now) && min < max && now >= min && now <= max) {
      out->flags |= A11Y_RANGE | A11Y_READONLY;
      out->range_min = min;
      out->range_max = max;
      out->range_value = now;
      if (!out->value) {
        ascii_snprintf(valuepool[out->id], sizeof valuepool[0], "%.17g", now);
        out->value = valuepool[out->id];
      }
    }
  }

  /* No platform bridge should receive the contents of a secure input. */
  if (password_field(src)) {
    out->flags |= A11Y_PASSWORD;
    out->value = NULL;
  }
  if (src->select_disabled || sem_bool(src, SEM_ARIA_DISABLED, 0) ||
      sem_bool(src, SEM_DISABLED, 0)) {
    out->flags |= A11Y_DISABLED;
  }
  if (sem_bool(src, SEM_ARIA_CHECKED, 0) || sem_bool(src, SEM_CHECKED, 0)) {
    out->flags |= A11Y_CHECKED;
  }
  const char *checked_text = sem_str(src, SEM_ARIA_CHECKED);
  if ((src->indeterminate || (checked_text && !strcmp(checked_text, "mixed"))) &&
      (!strcmp(out->role, "checkbox") || !strcmp(out->role, "menuitemcheckbox"))) {
    out->flags = (out->flags & ~A11Y_CHECKED) | A11Y_MIXED;
  }
  if (sem_bool(src, SEM_ARIA_EXPANDED, 0)) {
    out->flags |= A11Y_EXPANDED;
  }
  if (sem_exists(src, SEM_ARIA_EXPANDED)) {
    out->flags |= A11Y_EXPANDABLE;
  }
  if (sem_bool(src, SEM_ARIA_SELECTED, 0)) {
    out->flags |= A11Y_SELECTED;
  }
  if (sem_exists(src, SEM_PRESSED)) {
    out->flags |= A11Y_TOGGLE | (sem_bool(src, SEM_PRESSED, 0) ? A11Y_PRESSED : 0);
  }
  if (sem_bool(src, SEM_ARIA_REQUIRED, 0) || sem_bool(src, SEM_REQUIRED, 0)) {
    out->flags |= A11Y_REQUIRED;
  }
  if (sem_bool(src, SEM_READONLY, 0)) {
    out->flags |= A11Y_READONLY;
  }
  if (sem_bool(src, SEM_ARIA_BUSY, 0)) {
    out->flags |= A11Y_BUSY;
  }
  if (sem_bool(src, SEM_ACCESSIBLE, 0)) {
    out->flags |= A11Y_FOCUSABLE;
  }
  out->flags |= scroll_flags(b, out->source);
  if (out->live) {
    out->flags |= A11Y_LIVE;
  }
  if (out->click_event != 0xFFFF) {
    out->flags |= A11Y_CLICKABLE | A11Y_FOCUSABLE;
  }
  if (sem_exists(src, SEM_TABINDEX)) {
    out->flags |= A11Y_FOCUSABLE;
  }
  if (out->role && (!strcmp(out->role, "checkbox") || !strcmp(out->role, "radio") ||
                    !strcmp(out->role, "switch"))) {
    out->flags |= A11Y_CLICKABLE | A11Y_FOCUSABLE;
  }
  if (out->role && (!strcmp(out->role, "button") || !strcmp(out->role, "link") ||
                    !strcmp(out->role, "textbox") || !strcmp(out->role, "slider"))) {
    out->flags |= A11Y_FOCUSABLE;
  }
  if (out->id == focused_id && (out->flags & A11Y_FOCUSABLE)) {
    out->flags |= A11Y_FOCUSED;
  }
}

/* The bytes of the space that a name starts with. A br separates words too. */
static size_t name_space(const char *name) {
  const size_t separator = strlen(TEXT_LINE_BREAK);
  return !strncmp(name, TEXT_LINE_BREAK, separator)
             ? separator
             : *name == ' ' || *name == '\t' || *name == '\n' || *name == '\r' ||
                   *name == '\f';
}

static int has_name(const char *name) {
  while (name && name_space(name)) {
    name += name_space(name);
  }
  return name && *name;
}

/* Keep composed names flat, and never cut a UTF-8 code point at the buffer end. */
static void append_name(char *out, size_t size, size_t *used, const char *name) {
  int space = *used != 0;

  while (name && *name) {
    unsigned char first = (unsigned char)*name;
    if (name_space(name)) {
      space = *used != 0;
      name += name_space(name);
      continue;
    }
    size_t width = first < 0x80 ? 1 : first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    for (size_t i = 1; i < width; i++) {
      if (((unsigned char)name[i] & 0xc0) != 0x80) {
        width = 1;
        break;
      }
    }
    if (*used + (size_t)space + width >= size) {
      break;
    }
    if (space) {
      out[(*used)++] = ' ';
      space = 0;
    }
    memcpy(out + *used, name, width);
    *used += width;
    name += width;
  }
  out[*used] = 0;
}

/* The child lists follow each other in one table, in creation order. */
static void link_children(void) {
  int *next = childpool;
  for (int i = 0; i < tree_count; i++) {
    tree[i].kids = next;
    next += tree[i].nkids;
    tree[i].nkids = 0;
  }
  for (int i = 1; i < tree_count; i++) {
    A11yNode *parent = &tree[tree[i].parent];
    childpool[parent->kids - childpool + parent->nkids++] = i;
  }
}

static void collect_label(int id, int skip, char *out, size_t size, size_t *used) {
  if (id == skip) {
    return;
  }
  if (has_name(base_names[id])) {
    append_name(out, size, used, base_names[id]);
    return;
  }
  for (int i = 0; i < tree[id].nkids; i++) {
    collect_label(tree[id].kids[i], skip, out, size, used);
  }
}

static void resolve_names(Bundle *b) {
  static int targets[BUNDLE_MAX_NODE + 1];
  static unsigned char has_labels[BUNDLE_MAX_NODE];
  memset(has_labels, 0, (size_t)b->nnode);

  for (int i = 0; i < tree_count; i++) {
    base_names[i] = tree[i].name;
    targets[i] =
        source_nodes[i] ? label_target(b, (int)(source_nodes[i] - b->node)) : -1;
    if (targets[i] >= 0) {
      has_labels[targets[i]] = 1;
    }
  }
  /* Resolve native labels before ARIA references, without consuming the names
   * of other controls being resolved in this pass. */
  for (int i = 1; i < tree_count; i++) {
    int source = (int)(source_nodes[i] - b->node);
    if (!has_labels[source] || has_name(sem_str(source_nodes[i], SEM_ARIA_LABEL))) {
      continue;
    }
    size_t used = 0;
    native_labelpool[i][0] = 0;
    for (int j = 1; j < tree_count; j++) {
      if (targets[j] == source) {
        collect_label(j, i, native_labelpool[i], sizeof native_labelpool[0], &used);
      }
    }
    if (used) {
      tree[i].name = native_labelpool[i];
    }
  }
  for (int i = 0; i < tree_count; i++) {
    base_names[i] = tree[i].name;
  }
  /* Referenced names stay at their pre-ARIA values: labelledby is not chained,
   * and a self reference still sees its own aria-label or native label. */
  for (int i = 1; i < tree_count; i++) {
    const char *ref = tree[i].labelledby;
    if (!ref || !*ref) {
      continue;
    }
    static unsigned char seen[BUNDLE_MAX_NODE + 1];
    memset(seen, 0, (size_t)tree_count);
    size_t used = 0;
    int valid = 0;
    labelledpool[i][0] = 0;
    while (ref && *ref) {
      while (name_space(ref)) {
        ref++;
      }
      const char *start = ref;
      while (*ref && !name_space(ref)) {
        ref++;
      }
      size_t length = (size_t)(ref - start);
      if (!length) {
        break;
      }
      for (int j = 1; j < tree_count; j++) {
        const char *id = tree[j].id_attr;
        if (id && strlen(id) == length && !memcmp(start, id, length)) {
          valid = 1;
          if (!seen[j]) {
            seen[j] = 1;
            collect_label(j, -1, labelledpool[i], sizeof labelledpool[0], &used);
          }
          break;
        }
      }
    }
    if (valid) {
      tree[i].name = labelledpool[i];
    }
  }
}

/* Whether a screen reader stops at an element that lies in one which stands for its
 * contents, as at a button on a card that is a button, too. */
static int stands_alone(const Node *n) {
  int kind = bundle_tag_valid(n->tag) ? ui_elements[n->tag].kind : ELEM_NONE;
  return sem_bool(n, SEM_ACCESSIBLE, 0) || sem_exists(n, SEM_TABINDEX) ||
         n->event != 0xFFFF || kind == ELEM_BUTTON || kind == ELEM_INPUT;
}

/* The names of everything inside, for an element that stands for its contents. */
static void collect_contents(Bundle *b, const Node *src, char *out, size_t *used) {
  for (int i = 0; i < src->nkids; i++) {
    const Node *kid = &b->node[src->kids[i]];
    if (kid->portal_body || !visible(b, kid) || stands_alone(kid)) {
      continue;
    }
    const char *name = sem_str(kid, SEM_ARIA_LABEL);
    if (!name) {
      name = sem_str(kid, SEM_ALT);
    }
    if (!name && !kid->nkids && !password_field(kid)) {
      name = kid->text;
    }
    if (has_name(name)) {
      append_name(out, sizeof native_labelpool[0], used, name);
    } else {
      collect_contents(b, kid, out, used);
    }
  }
}

static void build_node(Bundle *b, int idx, int parent, int ax, int ay, int aw, int ah);

/* Only the elements inside that a screen reader stops at by themselves. */
static void build_alone(Bundle *b, const Node *src, int parent, AppClip box) {
  for (int i = 0; i < src->nkids; i++) {
    const Node *kid = &b->node[src->kids[i]];
    if (stands_alone(kid)) {
      build_node(b, src->kids[i], parent, box.x, box.y, box.w, box.h);
    } else if (visible(b, kid) && !kid->portal_body) {
      build_alone(b, kid, parent, box);
    }
  }
}

static void build_node(Bundle *b, int idx, int parent, int ax, int ay, int aw, int ah) {
  Node *src = &b->node[idx];
  int id;
  AppClip window = ui_node_window_box(b, idx);
  int x = window.x, y = window.y, w = window.w, h = window.h;

  /* Elements marked portal="body" surface at the document root; the walk
   * below reaches them again from there. */
  if (src->portal_body && parent != 0) {
    return;
  }

  /* The portal wrapper itself is not content: its children hang directly
   * off the portal target, as they would off a document body. */
  if (src->portal_body) {
    for (int i = 0; i < src->nkids; i++) {
      build_node(b, src->kids[i], parent, ax, ay, aw, ah);
    }
    return;
  }

  if (!visible(b, src)) {
    return;
  }
  if (w <= 0 || h <= 0) {
    x = ax;
    y = ay;
    w = aw;
    h = ah;
  }
  id = add_node(parent, x, y, w, h);
  if (id < 0) {
    return;
  }
  tree[id].source = idx;
  tree[id].click_event = src->event;
  tree[id].click_arg = src->arg;
  source_nodes[id] = src;
  fill_node(b, &tree[id], src);

  if (sem_bool(src, SEM_ACCESSIBLE, 0) && !document_mode) {
    if (!has_name(tree[id].name) && !sem_str(src, SEM_VALUETEXT)) {
      size_t used = 0;
      native_labelpool[id][0] = 0;
      collect_contents(b, src, native_labelpool[id], &used);
      tree[id].name = native_labelpool[id];
    }
    build_alone(b, src, id, (AppClip){x, y, w, h});
    return;
  }
  for (int i = 0; i < src->nkids; i++) {
    build_node(b, src->kids[i], id, x, y, w, h);
  }
}

void a11y_layout_changed(void) {
  tree_revision++;
}

int a11y_revision(void) {
  return tree_revision;
}

static int persistent_layer(const Bundle *b, int index) {
  if (ui_dialog_allows(b, index)) {
    return 0;
  }
  int layer = 0;
  for (int at = index; at >= 0; at = b->node[at].parent) {
    if (b->node[at].popover_open && b->node[at].popover_persistent) {
      if (at != index) {
        return 0;
      }
      layer = 1;
    }
  }
  return layer;
}

static int contains_allowed(const Bundle *b, int ancestor) {
  if (b->modal_root && ui_node_contains(b, ancestor, b->modal_root - 1)) {
    return 1;
  }
  for (int i = 0; i < b->nnode; i++) {
    if (persistent_layer(b, i) && ui_node_contains(b, ancestor, i)) {
      return 1;
    }
  }
  return 0;
}

static void *table(size_t size) {
  void *entries = calloc(BUNDLE_MAX_NODE + 1, size);
  if (!entries) {
    bundle_fatal("cannot allocate the accessibility tree");
  }
  return entries;
}

static int build(Bundle *b, int inert) {
  int requested_focus = focused_id;
  document_mode = inert;

  if (!b || !b->has_window) {
    return -1;
  }
  if (!base_names) {
    tree = table(sizeof *tree);
    valuepool = table(sizeof *valuepool);
    labelledpool = table(sizeof *labelledpool);
    native_labelpool = table(sizeof *native_labelpool);
    source_nodes = table(sizeof *source_nodes);
    childpool = table(sizeof *childpool);
    base_names = table(sizeof *base_names);
  }
  tree_count = 0;
  add_node(-1, 0, 0, b->scene.w, b->scene.h);
  source_nodes[0] = NULL;
  tree[0].role = "window";
  tree[0].name = b->scene.title;
  tree[0].flags = A11Y_FOCUSED | A11Y_FOCUSABLE;
  if (b->modal_root && !inert) {
    build_node(b, b->modal_root - 1, 0, 0, 0, b->scene.w, b->scene.h);
    for (int i = 0; i < b->nnode; i++) {
      if (persistent_layer(b, i)) {
        build_node(b, i, 0, 0, 0, b->scene.w, b->scene.h);
      }
    }
  } else {
    for (int i = 0; i < b->nrootkids; i++) {
      build_node(b, b->rootkids[i], 0, 0, 0, b->scene.w, b->scene.h);
    }
  }
  for (int i = 0; i < b->nnode; i++) {
    if (b->node[i].portal_body && b->node[i].parent >= 0) {
      build_node(b, i, 0, 0, 0, b->scene.w, b->scene.h);
    }
  }

  for (int i = 1; inert && b->modal_root && i < tree_count; i++) {
    if (!ui_dialog_pointer_allows(b, tree[i].source) &&
        !contains_allowed(b, tree[i].source)) {
      tree[i].flags |= A11Y_INERT;
    }
  }
  link_children();
  resolve_names(b);
  focused_id =
      requested_focus >= 0 && requested_focus < tree_count ? requested_focus : 0;
  if (!(tree[focused_id].flags & A11Y_FOCUSABLE)) {
    focused_id = 0;
  }
  return 0;
}

int a11y_build(Bundle *b) {
  return build(b, 0);
}

int a11y_build_document(Bundle *b) {
  return build(b, 1);
}

int a11y_count(void) {
  return tree_count;
}

const A11yNode *a11y_node(int id) {
  return id >= 0 && id < tree_count ? &tree[id] : NULL;
}

int a11y_focus(void) {
  return focused_id;
}

int a11y_set_focus(int id) {
  if (id < 0 || id >= tree_count) {
    return 0;
  }
  if (!(tree[id].flags & A11Y_FOCUSABLE)) {
    return 0;
  }
  focused_id = id;
  tree_revision++;
  return 1;
}

int a11y_clear_focus(void) {
  focused_id = 0;
  tree_revision++;
  return 1;
}
