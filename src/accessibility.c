#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <math.h>

#include "accessibility.h"
#include "elements.h"
#include "ui/select.h"
#include "ui/range.h"
#include "ui/labels.h"

static const char *const tag_names[] = {
#define X(name, kind, margin, padding, size) #name,
    ELEMENTS(X)
#undef X
};

static const unsigned char elem_kinds[] = {
#define X(name, kind, margin, padding, size) kind,
    ELEMENTS(X)
#undef X
};

static A11yNode tree[BUNDLE_MAX_NODE + 1];
static int tree_count;
static int tree_revision = 1;
static int focused_id;
static char valuepool[BUNDLE_MAX_NODE + 1][32];
static char textpool[BUNDLE_MAX_NODE + 1][256];
static char labelledpool[BUNDLE_MAX_NODE + 1][256];
static char native_labelpool[BUNDLE_MAX_NODE + 1][256];
static const Node *source_nodes[BUNDLE_MAX_NODE + 1];
static const char *base_names[BUNDLE_MAX_NODE + 1];

static const char *tag_name(int tag) {
  return tag >= 1 && tag <= (int)(sizeof tag_names / sizeof tag_names[0])
             ? tag_names[tag - 1]
             : "unknown";
}

static const SemAttr *sem_find(const Node *n, int key) {
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == key) {
      return &n->sem[i];
    }
  }
  return NULL;
}

static int sem_bool(Bundle *b, const Node *n, int key, int dflt) {
  const SemAttr *a = sem_find(n, key);

  if (!a) {
    return dflt;
  }
  if (a->type == SEM_BOOL) {
    return a->int_value;
  }
  if (a->type == SEM_INT) {
    return a->int_value != 0;
  }
  if (a->type == SEM_CODE) {
    return bundle_eval(b, b->whenpool + a->code_off, a->code_len);
  }
  return dflt;
}

static long sem_int(Bundle *b, const Node *n, int key, long dflt) {
  const SemAttr *a = sem_find(n, key);

  if (!a) {
    return dflt;
  }
  if (a->type == SEM_INT || a->type == SEM_BOOL) {
    return a->int_value;
  }
  if (a->type == SEM_CODE) {
    return bundle_eval(b, b->whenpool + a->code_off, a->code_len);
  }
  return dflt;
}

static const char *sem_str(const Node *n, int key) {
  const SemAttr *a = sem_find(n, key);
  return a && a->type == SEM_STRING ? a->str : NULL;
}

static int sem_exists(const Node *n, int key) {
  return sem_find(n, key) != NULL;
}

static int sem_number(Bundle *b, const Node *n, int key, double *out) {
  const SemAttr *a = sem_find(n, key);
  if (!a) {
    return 0;
  }
  if (a->type == SEM_STRING) {
    char *end;
    *out = strtod(a->str, &end);
    return end != a->str && !*end && isfinite(*out);
  }
  if (a->type != SEM_INT && a->type != SEM_CODE) {
    return 0;
  }
  *out = sem_int(b, n, key, 0);
  return 1;
}

static const char *default_role(const Node *n) {
  const char *tag = tag_name(n->tag);

  if (n->kind == NODE_TEXT) {
    return "text";
  }
  if (!strcmp(tag, "a")) {
    return "link";
  }
  if (!strcmp(tag, "button")) {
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
    return "textbox";
  }
  if (!strcmp(tag, "textarea")) {
    return "textbox";
  }
  if (!strcmp(tag, "select")) {
    return "combobox";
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
  const char *tag = tag_name(n->tag);

  return n->kind != NODE_TEXT && (elem_kinds[n->tag - 1] == ELEM_INLINE ||
                                  elem_kinds[n->tag - 1] == ELEM_BUTTON ||
                                  elem_kinds[n->tag - 1] == ELEM_INPUT ||
                                  !strcmp(tag, "meter") || !strcmp(tag, "progress"));
}

static int visible(Bundle *b, const Node *n) {
  const Style *st = &b->style[n->style_id];

  if (n->kind == NODE_TEXT) {
    return 1;
  }
  if (!bundle_tag_valid(n->tag)) {
    return 0;
  }
  if (elem_kinds[n->tag - 1] == ELEM_NONE && !n->select_visible) {
    return 0;
  }
  if (elem_kinds[n->tag - 1] == ELEM_OBJECT3D) {
    return 0;
  }
  if (sem_bool(b, n, SEM_ARIA_HIDDEN, 0)) {
    return 0;
  }
  if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE) {
    return 0;
  }
  if (n->when_len && !bundle_eval(b, b->whenpool + n->when_off, n->when_len)) {
    return 0;
  }
  return 1;
}

static const char *format_a11y_text(Bundle *b, const Node *src, int id) {
  char *out = textpool[id];
  size_t used = 0;
  int slot = 0;

  for (const char *s = src->text; *s && used < sizeof textpool[0] - 1; s++) {
    if (*s != '%') {
      out[used++] = *s;
      continue;
    }
    if (s[1] == '%') {
      out[used++] = '%';
      s++;
      continue;
    }
    if (s[1] == 'd' && slot < src->nslots) {
      int width = snprintf(out + used, sizeof textpool[0] - used, "%d",
                           b->state[src->slots[slot++]]);
      if (width < 0) {
        return src->text;
      }
      if ((size_t)width >= sizeof textpool[0] - used) {
        used = sizeof textpool[0] - 1;
      } else {
        used += (size_t)width;
      }
      s++;
      continue;
    }
    out[used++] = '%';
  }
  out[used] = 0;
  return out;
}

static int add_node(int parent, int x, int y, int w, int h) {
  A11yNode *n;

  if (tree_count >= (int)(sizeof tree / sizeof tree[0])) {
    return -1;
  }
  n = &tree[tree_count];
  memset(n, 0, sizeof *n);
  n->id = tree_count;
  n->parent = parent;
  n->x = x;
  n->y = y;
  n->w = w;
  n->h = h;
  if (parent >= 0 && parent < tree_count && tree[parent].nkids < BUNDLE_MAX_KIDS) {
    tree[parent].kids[tree[parent].nkids++] = tree_count;
  }
  return tree_count++;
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

  name = sem_str(src, SEM_ARIA_LABEL);
  if (!name) {
    name = sem_str(src, SEM_ALT);
  }
  if (!name) {
    name = sem_str(src, SEM_TITLE);
  }
  if (!name && src->text &&
      (src->kind == NODE_TEXT || intrinsic_text_node(src) || !src->nkids ||
       src->nslots)) {
    name = src->kind == NODE_TEXT || src->nslots ? format_a11y_text(b, src, out->id)
                                                 : src->text;
  }
  if (!name && src->kind == NODE_TEXT) {
    name = src->text;
  }
  if (src->select_prepared) {
    out->value = select_label(b, src);
    if (name && !*name) {
      name = NULL;
    }
    out->flags |= A11Y_FOCUSABLE | A11Y_CLICKABLE | A11Y_EXPANDABLE;
    if (src->select_open) {
      out->flags |= A11Y_EXPANDED;
    }
  }
  if (src->select_visible) {
    if (select_tag(src, "option")) {
      name = src->option_label;
      out->value = src->option_value;
      out->flags |= A11Y_FOCUSABLE | A11Y_CLICKABLE;
      for (int i = 0; i < b->nnode; i++) {
        if (b->node[i].select_prepared && b->node[i].select_choice == src - b->node) {
          out->flags |= A11Y_SELECTED;
        }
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
  if (!strcmp(out->role, "progressbar") || !strcmp(out->role, "meter")) {
    double min, max, now;
    if (sem_number(b, src, SEM_VALUEMIN, &min) &&
        sem_number(b, src, SEM_VALUEMAX, &max) &&
        sem_number(b, src, SEM_VALUENOW, &now) && min < max && now >= min &&
        now <= max) {
      out->flags |= A11Y_RANGE | A11Y_READONLY;
      out->range_min = min;
      out->range_max = max;
      out->range_value = now;
      if (!out->value) {
        snprintf(valuepool[out->id], sizeof valuepool[0], "%.17g", now);
        out->value = valuepool[out->id];
      }
    }
  }

  if (src->select_disabled || sem_bool(b, src, SEM_ARIA_DISABLED, 0) ||
      sem_bool(b, src, SEM_DISABLED, 0)) {
    out->flags |= A11Y_DISABLED;
  }
  if (sem_bool(b, src, SEM_ARIA_CHECKED, 0) || sem_bool(b, src, SEM_CHECKED, 0)) {
    out->flags |= A11Y_CHECKED;
  }
  const char *checked_text = sem_str(src, SEM_ARIA_CHECKED);
  if ((src->indeterminate || (checked_text && !strcmp(checked_text, "mixed"))) &&
      (!strcmp(out->role, "checkbox") || !strcmp(out->role, "menuitemcheckbox"))) {
    out->flags = (out->flags & ~A11Y_CHECKED) | A11Y_MIXED;
  }
  if (sem_bool(b, src, SEM_ARIA_EXPANDED, 0)) {
    out->flags |= A11Y_EXPANDED;
  }
  if (sem_exists(src, SEM_ARIA_EXPANDED)) {
    out->flags |= A11Y_EXPANDABLE;
  }
  if (sem_bool(b, src, SEM_ARIA_SELECTED, 0)) {
    out->flags |= A11Y_SELECTED;
  }
  if (sem_bool(b, src, SEM_ARIA_REQUIRED, 0) || sem_bool(b, src, SEM_REQUIRED, 0)) {
    out->flags |= A11Y_REQUIRED;
  }
  if (sem_bool(b, src, SEM_READONLY, 0)) {
    out->flags |= A11Y_READONLY;
  }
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

static int name_space(unsigned char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static int has_name(const char *name) {
  while (name && name_space((unsigned char)*name)) {
    name++;
  }
  return name && *name;
}

/* Keep composed names flat, and never cut a UTF-8 code point at the buffer end. */
static void append_name(char *out, size_t size, size_t *used, const char *name) {
  int space = *used != 0;

  while (name && *name) {
    unsigned char first = (unsigned char)*name;
    if (name_space(first)) {
      space = *used != 0;
      name++;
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
  int targets[BUNDLE_MAX_NODE + 1];
  unsigned char has_labels[BUNDLE_MAX_NODE] = {0};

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
    unsigned char seen[BUNDLE_MAX_NODE + 1] = {0};
    size_t used = 0;
    int valid = 0;
    labelledpool[i][0] = 0;
    while (ref && *ref) {
      while (name_space((unsigned char)*ref)) {
        ref++;
      }
      const char *start = ref;
      while (*ref && !name_space((unsigned char)*ref)) {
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

static void build_node(Bundle *b, int idx, int parent, int ax, int ay, int aw, int ah) {
  Node *src = &b->node[idx];
  int id;
  int x = ax, y = ay, w = aw, h = ah;

  if (!visible(b, src)) {
    return;
  }
  if (src->kind == NODE_ELEMENT) {
    x = src->x;
    y = src->y;
    w = src->w;
    h = src->h;
    if (w <= 0 || h <= 0) {
      x = ax;
      y = ay;
      w = aw;
      h = ah;
    }
  }
  id = add_node(parent, x, y, w, h);
  if (id < 0) {
    return;
  }
  tree[id].click_event = src->event;
  tree[id].click_arg = src->arg;
  source_nodes[id] = src;
  fill_node(b, &tree[id], src);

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

int a11y_build(Bundle *b) {
  int requested_focus = focused_id;

  if (!b || !b->has_window) {
    return -1;
  }
  tree_count = 0;
  add_node(-1, 0, 0, b->scene.w, b->scene.h);
  source_nodes[0] = NULL;
  tree[0].role = "window";
  tree[0].name = b->scene.title;
  tree[0].flags = A11Y_FOCUSED | A11Y_FOCUSABLE;
  if (b->modal_root) {
    build_node(b, b->modal_root - 1, 0, 0, 0, b->scene.w, b->scene.h);
  } else {
    for (int i = 0; i < b->nrootkids; i++) {
      build_node(b, b->rootkids[i], 0, 0, 0, b->scene.w, b->scene.h);
    }
  }

  resolve_names(b);
  focused_id =
      requested_focus >= 0 && requested_focus < tree_count ? requested_focus : 0;
  if (!(tree[focused_id].flags & A11Y_FOCUSABLE)) {
    focused_id = 0;
  }
  return 0;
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
