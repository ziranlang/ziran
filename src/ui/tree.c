#include "tree.h"
#include <string.h>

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
      int legend = -1;
      for (int i = 0; i < fieldset->nkids; i++) {
        int candidate = fieldset->kids[i];
        if (ui_node_tag(&b->node[candidate], "legend")) {
          legend = candidate;
          break;
        }
      }
      if (legend != child) {
        return 1;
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
