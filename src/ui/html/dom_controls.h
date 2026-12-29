#include "dom_input.h"
#include <regex.h>

static Node *ancestor(Node *node, const char *names) {
  while ((node = parent(node))) {
    if (element_in(node, names)) {
      return node;
    }
  }
  return NULL;
}

static Node *target_element(Node *node, const char *name) {
  ZxValue ref = !strcmp(name, "commandfor")      ? node->command_target
                : !strcmp(name, "popovertarget") ? node->popover_target
                                                 : zx_void();
  if (ref.type == ZX_USERDATA) {
    Node *target = unwrap(ref), *scope = tree_root(target);
    for (Node *root = tree_root(node); root;
         root = root->shadow_host.type == ZX_USERDATA
                    ? tree_root(unwrap(root->shadow_host))
                    : NULL) {
      if (scope == root) {
        return target;
      }
    }
    return NULL;
  }
  const char *id = attribute(node, name);
  if (!id || !*id) {
    return NULL;
  }
  Node *root = tree_root(node);
  for (Node *n = root; n; n = following(root, n)) {
    if (has_id(n, id)) {
      return n;
    }
  }
  return NULL;
}

static int labelable(Node *node) {
  return node && (node->form_associated ||
                  element_in(node, "button meter output progress select textarea") ||
                  (element_in(node, "input") && strcmp(input_type(node), "hidden")));
}

static Node *label_control(Node *node) {
  if (attribute(node, "for")) {
    Node *control = target_element(node, "for");
    return labelable(control) ? control : NULL;
  }
  for (Node *n = first(node); n; n = following(node, n)) {
    if (labelable(n)) {
      return n;
    }
  }
  return NULL;
}

static Node *form_owner(Node *node) {
  if (attribute(node, "form") && tree_root(node)->html.type == HTML_DOCUMENT) {
    Node *form = target_element(node, "form");
    return element_in(form, "form") ? form : NULL;
  }
  return ancestor(node, "form");
}

/* The next radio button after AFTER, or the first, that is in one group with NODE. */
static Node *radio_rival(Node *node, Node *after) {
  const char *name = attribute(node, "name");
  Node *root = tree_root(node), *form = form_owner(node);
  for (Node *n = after ? following(root, after) : root; name && *name && n;
       n = following(root, n)) {
    if (n != node && element_in(n, "input") && !strcmp(input_type(n), "radio") &&
        attribute(n, "name") && !strcmp(attribute(n, "name"), name) &&
        form_owner(n) == form) {
      return n;
    }
  }
  return NULL;
}

/* Checks or unchecks a control. Of a group of radio buttons only one stays checked. */
static void set_checked(Node *node, int on) {
  node->checked = zx_boolean(on);
  if (on && !strcmp(input_type(node), "radio")) {
    for (Node *n = NULL; (n = radio_rival(node, n));) {
      n->checked = zx_boolean(0);
    }
  }
}

static int listed(Node *node) {
  if (node->form_associated) {
    return 1;
  }
  return element_in(node, "button fieldset input object output select textarea") &&
         !(element_in(node, "input") && !strcmp(input_type(node), "image"));
}

typedef enum {
  /* The state of controls decides these too. */
  FORM_ELEMENTS,
  FIELDSET_ELEMENTS,
  SELECTED_OPTIONS,
  LABELS,
  /* These depend on the tree alone. */
  OPTIONS,
  ALL_ELEMENTS,
  AREAS,
  ROWS,
  TABLE_BODIES,
  CELLS,
  CHILD_ELEMENTS,
  CHILD_NODES,
  EMBEDS,
  FORMS,
  IMAGES,
  LINKS,
  SCRIPTS,
  ANCHORS,
  APPLETS,
  /* These depend on a name as well. */
  TAGGED,
  TAGGED_IN_SPACE,
  CLASSED,
  NAMED,
  NAMED_CONTROLS,
  FORM_IMAGES,
  NAMED_IN_ALL,
  WORDS, /* of an attribute */
  FOUND  /* and never changing */
} CollectionKind;

/* Option descendants may have wrappers, but never cross another select,
 * option, datalist, or a second optgroup. */
static Node *option_owner(Node *node) {
  int group = 0;
  for (Node *p = parent(node); p; p = parent(p)) {
    if (element_in(p, "select")) {
      return p;
    }
    if (element_in(p, "option datalist selectedcontent hr")) {
      break;
    }
    if (element_in(p, "optgroup")) {
      if (group) {
        break;
      }
      group = 1;
    }
  }
  return NULL;
}

static void options_changed(Node *owner, Node *child) {
  if (child->html.type != HTML_ELEMENT) {
    return;
  }
  if (element_in(owner, "select")) {
    owner->selection_cleared = 0;
  } else if (element_in(child, "option optgroup")) {
    Node *select = option_owner(child);
    if (select) {
      select->selection_cleared = 0;
    }
  }
}

static int belongs(Node *node, Node *owner, CollectionKind kind) {
  switch (kind) {
  case FORM_ELEMENTS:
    return listed(node) && form_owner(node) == owner;
  case FORM_IMAGES:
    return element_in(node, "img") && ancestor(node, "form") == owner;
  case FIELDSET_ELEMENTS:
    return listed(node);
  case ALL_ELEMENTS:
    return node->html.type == HTML_ELEMENT;
  case SELECTED_OPTIONS:
  case OPTIONS:
    return element_in(node, "option") &&
           (element_in(owner, "datalist") || option_owner(node) == owner);
  case AREAS:
    return element_in(node, "area");
  case ROWS:
    return element_in(node, "tr") && parent(node) == owner;
  case TABLE_BODIES:
    return element_in(node, "tbody") && parent(node) == owner;
  case CELLS:
    return element_in(node, "td th") && parent(node) == owner;
  case LABELS:
    return element_in(node, "label") && label_control(node) == owner;
  case CHILD_ELEMENTS:
    return node->html.type == HTML_ELEMENT && parent(node) == owner;
  case CHILD_NODES:
    return parent(node) == owner;
  case EMBEDS:
    return element_in(node, "embed");
  case FORMS:
    return element_in(node, "form");
  case IMAGES:
    return element_in(node, "img");
  case LINKS:
    return element_in(node, "a area") && attribute(node, "href");
  case SCRIPTS:
    return element_in(node, "script");
  case ANCHORS:
    return element_in(node, "a") && attribute(node, "name");
  default:
    break;
  }
  return 0;
}

static int selected_option(Node *item) {
  return item->checked.type == ZX_BOOLEAN ? zx_truth(item->checked)
                                          : attribute(item, "selected") != NULL;
}

/* A single-line select defaults to its first enabled option. The last
 * selected attribute wins when parsing a non-multiple select. */
static Node *single_selection(Node *owner) {
  Node *initial = NULL, *selected = NULL;
  for (Node *n = first(owner); n; n = following(owner, n)) {
    if (!belongs(n, owner, OPTIONS)) {
      continue;
    }
    if (!initial && !disabled(n)) {
      initial = n;
    }
    if (selected_option(n)) {
      selected = n;
    }
  }
  const char *size = attribute(owner, "size");
  return selected || owner->selection_cleared || (size && strtol(size, NULL, 10) > 1)
             ? selected
             : initial;
}

static int option_state(Node *node) {
  Node *owner = option_owner(node);
  return !owner || attribute(owner, "multiple") ? selected_option(node)
                                                : single_selection(owner) == node;
}

static void set_option_state(Node *node, int value) {
  Node *owner = option_owner(node);
  if (owner) {
    owner->selection_cleared = 0;
  }
  if (owner && value && !attribute(owner, "multiple")) {
    for (Node *n = first(owner); n; n = following(owner, n)) {
      if (belongs(n, owner, OPTIONS)) {
        n->checked = zx_boolean(n == node);
      }
    }
  }
  node->checked = zx_boolean(value);
}

static void select_attribute_changed(Node *node, const char *key) {
  if (element_in(node, "option") && !strcasecmp(key, "selected") &&
      !node->option_dirty) {
    set_option_state(node, attribute(node, "selected") != NULL);
  } else if (element_in(node, "select") &&
             (!strcasecmp(key, "multiple") || !strcasecmp(key, "size"))) {
    node->selection_cleared = 0;
  }
}

static ZxValue option_value(ZxRuntime *r, Node *node) {
  const char *value = attribute(node, "value");
  return value ? zx_utf8(r, value) : collapsed_text(r, node);
}

/* Table rows are grouped by section type, not simply in document order.
 * Direct rows and body sections share the middle group. Never descend into
 * cells, where another table can have rows of its own. */
static ZxValue collect_table_rows(ZxRuntime *r, Node *table) {
  ZxValue rows = zx_array(r, NULL, 0);
  const char *sections[] = {"thead", "tbody", "tfoot"};
  for (int group = 0; group < 3; group++) {
    for (Node *part = first(table); part; part = next(part)) {
      if (group == 1 && element_in(part, "tr")) {
        push(r, rows, part->self);
      } else if (element_in(part, sections[group])) {
        for (Node *row = first(part); row; row = next(row)) {
          if (element_in(row, "tr")) {
            push(r, rows, row->self);
          }
        }
      }
    }
  }
  return rows;
}

static ZxValue collect(ZxRuntime *r, Node *owner, CollectionKind kind,
                       const char *name) {
  Node *root = kind == FORM_ELEMENTS || kind == LABELS ? tree_root(owner) : owner;
  /* A live labels list searches the document or shadow tree. A detached
   * subtree has no labels in that scope until it is inserted. */
  if (kind == LABELS && root->html.type != HTML_DOCUMENT &&
      root->shadow_host.type != ZX_USERDATA) {
    return zx_array(r, NULL, 0);
  }
  int single = kind == SELECTED_OPTIONS && !attribute(owner, "multiple");
  Node *selected = single ? single_selection(owner) : NULL;
  if (kind == ROWS && element_in(owner, "table")) {
    return collect_table_rows(r, owner);
  }
  int children = kind == CHILD_ELEMENTS || kind == CHILD_NODES ||
                 kind == TABLE_BODIES || kind == ROWS || kind == CELLS;
  ZxValue items = zx_array(r, NULL, 0);
  for (Node *n = root == owner ? first(root) : root; n;
       n = children ? next(n) : following(root, n)) {
    if (!belongs(n, owner, kind)) {
      continue;
    }
    if (kind == SELECTED_OPTIONS && (single ? n != selected : !selected_option(n))) {
      continue;
    }
    if (name) {
      const char *key = attribute(n, "name");
      if (kind == ALL_ELEMENTS &&
          !element_in(n, "a button embed form frame frameset iframe img input map meta "
                         "object select textarea")) {
        key = NULL;
      }
      if (!*name || (!has_id(n, name) && (!key || strcmp(key, name)))) {
        continue;
      }
    }
    push(r, items, n->self);
  }
  return items;
}

static double option_index(Node *select, Node *option) {
  if (!select) {
    return 0;
  }
  double index = 0;
  for (Node *n = first(select); n; n = following(select, n)) {
    if (belongs(n, select, OPTIONS)) {
      if (n == option) {
        return index;
      }
      index++;
    }
  }
  return -1;
}

static Node *first_selected(Node *select) {
  if (!attribute(select, "multiple")) {
    return single_selection(select);
  }
  for (Node *n = first(select); n; n = following(select, n)) {
    if (belongs(n, select, OPTIONS) && selected_option(n)) {
      return n;
    }
  }
  return NULL;
}

static double collection_index(ZxRuntime *r, ZxValue value) {
  double n = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  if (!isfinite(n)) {
    return 0;
  }
  double index = fmod(trunc(n), 4294967296.0);
  return index < 0 ? index + 4294967296.0 : index;
}

/* Signed Web IDL long for row, cell and range arguments. */
static double signed_long(ZxRuntime *r, ZxValue value) {
  double n = collection_index(r, value);
  return n >= 2147483648.0 ? n - 4294967296.0 : n;
}

static Node *option_at(ZxRuntime *r, Node *select, ZxValue value) {
  double index = collection_index(r, value);
  for (Node *n = first(select); n; n = following(select, n)) {
    if (belongs(n, select, OPTIONS)) {
      if (!index) {
        return n;
      }
      index--;
    }
  }
  return NULL;
}

static void add_option(ZxRuntime *r, Node *select, ZxValue value, ZxValue reference) {
  Node *child = zx_userdata_data(value, &node_class);
  if (!element_in(child, "option optgroup")) {
    dom_exception(r, "TypeError", "add requires an option or optgroup");
  }
  Node *before = NULL;
  if (reference.type == ZX_USERDATA) {
    before = unwrap(reference);
    Node *p = parent(before);
    while (p && p != select) {
      p = parent(p);
    }
    if (!p) {
      dom_exception(r, "NotFoundError", "reference is not inside this select");
    }
  } else if (reference.type != ZX_NULL && reference.type != ZX_VOID) {
    before = option_at(r, select, reference);
  }
  if (child == before) {
    return;
  }
  Node *owner = before ? parent(before) : select;
  for (Node *p = owner; p; p = parent_or_host(p)) {
    if (p == child) {
      dom_exception(r, "HierarchyRequestError", "cyclic option insertion");
    }
  }
  Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
  append(r, fragment, child);
  insert_fragment(r, owner, before, fragment);
  if (element_in(child, "option") && selected_option(child)) {
    set_option_state(child, 1);
  }
  custom_tree(r, child, 0);
}

static void remove_option(ZxRuntime *r, Node *select, ZxValue value) {
  Node *node = option_at(r, select, value);
  if (node) {
    detach(r, node);
    custom_tree(r, node, 0);
  }
}

static void set_select(ZxRuntime *r, Node *select, const char *name, ZxValue value) {
  int by_value = !strcmp(name, "value");
  double index = by_value ? 0 : collection_index(r, value);
  if (!strcmp(name, "length")) {
    ZxValue items = collect(r, select, OPTIONS, NULL);
    if (index > 100000 && index > (double)items.heap->length) {
      dom_exception(r, "IndexSizeError", "too many options");
    }
    size_t length = (size_t)index;
    for (size_t i = items.heap->length; i > length; i--) {
      detach(r, unwrap(items.heap->items[i - 1]));
    }
    for (size_t i = items.heap->length; i < length; i++) {
      append(r, select, create_element(r, zx_utf8(r, "option")));
    }
    return;
  }
  if (by_value) {
    value = zx_text(r, value);
  }
  Node *match = NULL;
  double position = 0;
  for (Node *n = first(select); n; n = following(select, n)) {
    if (!belongs(n, select, OPTIONS)) {
      continue;
    }
    if (!match &&
        (by_value ? zx_same_value(option_value(r, n), value) : index == position)) {
      match = n;
      n->option_dirty = 1;
    }
    n->checked = zx_boolean(n == match);
    position++;
  }
  /* Unlike deselecting a single option, a missing value or an out-of-range
   * index must leave even a one-row select without a selection. */
  select->selection_cleared = !match;
}

/* Canonical array-index strings take precedence over names. */
static double named_index(const char *name) {
  if (!*name || (*name == '0' && name[1])) {
    return -1;
  }
  double index = 0;
  for (; *name; name++) {
    if (*name < '0' || *name > '9') {
      return -1;
    }
    index = index * 10 + (*name - '0');
    if (index >= UINT32_MAX) {
      return -1;
    }
  }
  return index;
}

#include "dom_lists.h"
#include "dom_form_controls.h"
#include "dom_dataset.h"

static int will_validate(Node *node) {
  if (disabled(node) || ancestor(node, "datalist") ||
      (accepts_readonly(node) && attribute(node, "readonly"))) {
    return 0;
  }
  if (element_in(node, "input")) {
    return !token_in("hidden reset button", input_type(node));
  }
  if (element_in(node, "button")) {
    const char *type = attribute(node, "type");
    return !type || (strcasecmp(type, "reset") && strcasecmp(type, "button"));
  }
  if (node->form_associated) {
    return !attribute(node, "readonly");
  }
  return element_in(node, "select textarea");
}

static int valid_email(const char *s, size_t length) {
  size_t at = strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
                        ".!#$%&'*+/=?^_`{|}~-");
  if (!at || at >= length || s[at] != '@') {
    return 0;
  }
  size_t label = 0;
  for (size_t i = at + 1; i < length; i++) {
    if (s[i] == '.') {
      if (!label || s[i - 1] == '-') {
        return 0;
      }
      label = 0;
    } else if ((!isalnum((unsigned char)s[i]) && !(s[i] == '-' && label)) ||
               ++label > 63) {
      return 0;
    }
  }
  return label && s[length - 1] != '-';
}

static ZxValue live_validity(ZxRuntime *, Node *);
static void focus_node(ZxRuntime *, Node *, int);
static int focusable(Node *);

/* A control keeps one ValidityState. Read each flag from the current input or
 * the most recent setValidity dictionary, including through a retained reference. */
static ZxValue validity_flag(ZxRuntime *r, Node *node, const char *name) {
  if (node->custom_validity.type == ZX_OBJECT) {
    return field(r, node->custom_validity, name);
  }
  int missing = 0, mismatch = 0, under = 0, over = 0, step = 0, pattern_mismatch = 0;
  int custom = node->custom_error.type == ZX_STRING && node->custom_error.heap->length;
  if (element_in(node, "select") && attribute(node, "required")) {
    Node *selected = first_selected(node);
    const char *size = attribute(node, "size");
    long rows = size ? strtol(size, NULL, 10) : 0;
    int single_row = rows > 0 ? rows == 1 : !attribute(node, "multiple");
    missing = !selected || (single_row && parent(selected) == node &&
                            option_index(node, selected) == 0 &&
                            !option_value(r, selected).heap->length &&
                            collect(r, node, SELECTED_OPTIONS, NULL).heap->length == 1);
  }
  if (element_in(node, "input textarea")) {
    const char *type = element_in(node, "input") ? input_type(node) : "textarea";
    char *text = zx_to_utf8(r, control_value(r, node));
    if (attribute(node, "required") &&
        !token_in("hidden button submit reset image range color", type)) {
      missing = token_in("checkbox radio", type) ? !is_checked(node) : !*text;
    }
    const char *pattern = attribute(node, "pattern");
    if (*text && pattern && token_in("text search tel url email password", type)) {
      /* Require a match over the entire field. An invalid pattern imposes no
       * constraint. The native regular expression engine supports ERE syntax. */
      regex_t expression;
      if (!regcomp(&expression, pattern, REG_EXTENDED)) {
        regmatch_t match;
        pattern_mismatch = regexec(&expression, text, 1, &match, 0) || match.rm_so ||
                           (size_t)match.rm_eo != strlen(text);
        regfree(&expression);
      }
    }
    if (*text && !strcmp(type, "email")) {
      int multiple = attribute(node, "multiple") != NULL;
      const char *p = text;
      for (;;) {
        size_t n = multiple ? strcspn(p, ",") : strlen(p);
        if (!valid_email(p, n)) {
          mismatch = 1;
          break;
        }
        if (!p[n]) {
          break;
        }
        p += n + 1;
      }
    }
    if (*text && token_in("number range", type)) {
      double value = input_number(text, NAN);
      under = value < number_attr(node, "min", -INFINITY);
      over = value > number_attr(node, "max", INFINITY);
      double size = step_size(node);
      if (size) {
        double steps = (value - step_base(node)) / size;
        step = fabs(steps - round(steps)) > 1e-8;
      }
    }
    free(text);
  }
  int valid =
      !(missing || under || over || mismatch || custom || step || pattern_mismatch);
  if (!strcmp(name, "valid")) {
    return zx_boolean(valid);
  }
  return zx_boolean(!strcmp(name, "valueMissing")      ? missing
                    : !strcmp(name, "typeMismatch")    ? mismatch
                    : !strcmp(name, "rangeUnderflow")  ? under
                    : !strcmp(name, "rangeOverflow")   ? over
                    : !strcmp(name, "stepMismatch")    ? step
                    : !strcmp(name, "customError")     ? custom
                    : !strcmp(name, "patternMismatch") ? pattern_mismatch
                                                       : 0);
}

static ZxValue validity(ZxRuntime *r, Node *node, int object) {
  return object ? live_validity(r, node) : validity_flag(r, node, "valid");
}

static int fire_event(ZxRuntime *, Node *, const char *, int, int);

enum { FORM_CHECK, FORM_RESET, FORM_SET_ERROR, FORM_REPORT };

static ZxValue form_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  int op = (int)fn.heap->items[1].number;
  if (op == FORM_SET_ERROR) {
    if (!count) {
      zx_error("setCustomValidity requires a message");
    }
    node->custom_error = zx_text(r, args[0]);
    return zx_void();
  }
  if (element_in(node, "form")) {
    if (op == FORM_RESET &&
        (node->resetting || !fire_event(r, node, "onreset", 1, 1))) {
      return zx_void();
    }
    ZxValue controls = collect(r, node, FORM_ELEMENTS, NULL);
    ZxRoots roots = {r->roots, &controls, 1};
    r->roots = &roots;
    int valid = 1;
    Node *report = NULL;
    for (size_t i = 0; i < controls.heap->length; i++) {
      Node *item = unwrap(controls.heap->items[i]);
      if (op == FORM_RESET) {
        if (element_in(item, "output") && item->value.type != ZX_VOID) {
          replace_content(r, item, item->value, 0);
        }
        item->value = zx_void();
        item->checked = zx_void();
        if (element_in(item, "select")) {
          item->selection_cleared = 0;
          for (Node *n = first(item); n; n = following(item, n)) {
            if (belongs(n, item, OPTIONS)) {
              n->checked = zx_void();
              n->option_dirty = 0;
            }
          }
        }
        item->selection_start = item->selection_end = 0;
        item->selection_direction = 0;
        if (item->form_associated) {
          custom_callback(r, item, "formResetCallback", NULL, 0);
        }
      } else if (will_validate(item) && !zx_truth(validity(r, item, 0))) {
        valid = 0;
        if (fire_event(r, item, "oninvalid", 0, 1) && op == FORM_REPORT && !report &&
            focusable(item)) {
          report = item;
        }
      }
    }
    if (report) {
      focus_node(r, report, 1);
    }
    r->roots = roots.parent;
    return op == FORM_RESET ? zx_void() : zx_boolean(valid);
  }
  int valid = !will_validate(node) || zx_truth(validity(r, node, 0));
  if (!valid && fire_event(r, node, "oninvalid", 0, 1) && op == FORM_REPORT) {
    focus_node(r, node, 1);
  }
  return zx_boolean(valid);
}

/* Meter and progress attributes consume a decimal prefix. This differs from
 * the strict value syntax of an input of type number. */
static double gauge_number(Node *node, const char *key, double missing) {
  const char *s = attribute(node, key);
  if (!s) {
    return missing;
  }
  s += strspn(s, " \t\r\n\f");
  const char *digits = s + (*s == '-' || *s == '+');
  if (*digits == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
    return 0;
  }
  if (!isdigit((unsigned char)*digits) && *digits != '.') {
    return missing;
  }
  char *end;
  double value = ascii_strtod(s, &end);
  return end != s && isfinite(value) ? value : missing;
}

static int gauge_property(Node *node, const char *name) {
  return (element_in(node, "meter") &&
          token_in("value min max low high optimum", name)) ||
         (element_in(node, "progress") && token_in("value max", name));
}

static ZxValue gauge_value(Node *node, const char *name) {
  int progress = element_in(node, "progress");
  double min = progress ? 0 : gauge_number(node, "min", 0);
  double max = fmax(min, gauge_number(node, "max", 1));
  if (progress && max <= 0) {
    max = 1;
  }
  if (!strcmp(name, "min")) {
    return zx_number(min);
  }
  if (!strcmp(name, "max")) {
    return zx_number(max);
  }
  if (!strcmp(name, "position")) {
    if (!attribute(node, "value")) {
      return zx_number(-1);
    }
    return zx_number(fmax(0, fmin(max, gauge_number(node, "value", 0))) / max);
  }
  double initial = 0;
  if (!strcmp(name, "low")) {
    initial = min;
  }
  if (!strcmp(name, "high")) {
    initial = max;
    min = fmax(min, fmin(max, gauge_number(node, "low", min)));
  }
  if (!strcmp(name, "optimum")) {
    initial = min / 2 + max / 2;
  }
  return zx_number(fmax(min, fmin(max, gauge_number(node, name, initial))));
}

/* Output text follows its children until the first assignment to value.
 * Its saved default then remains independent of all child mutations. */
static void set_output(ZxRuntime *r, Node *node, const char *name, ZxValue value) {
  ZxValue text = zx_text(r, value);
  if (!strcmp(name, "value")) {
    if (node->value.type == ZX_VOID) {
      node->value = text_content(r, node);
    }
  } else if (node->value.type != ZX_VOID) {
    node->value = text;
    return;
  }
  replace_content(r, node, text, 0);
}

static const char *button_type(Node *node) {
  const char *type = attribute(node, "type");
  if (type && !strcasecmp(type, "reset")) {
    return "reset";
  }
  if (type && !strcasecmp(type, "submit")) {
    return "submit";
  }
  if ((type && !strcasecmp(type, "button")) || attribute(node, "command") ||
      attribute(node, "commandfor") || element_in(parent(node), "select")) {
    return "button";
  }
  return "submit";
}

static ZxValue read_control(ZxRuntime *r, Node *node, const char *name) {
  if (!strcmp(name, "type") && element_in(node, "button")) {
    return zx_utf8(r, button_type(node));
  }
  if (!strcmp(name, "type") && element_in(node, "fieldset output")) {
    return zx_utf8(r, node->html.name);
  }
  if (!strcmp(name, "form") && element_in(node, "legend")) {
    Node *fieldset = parent(node);
    return element_in(fieldset, "fieldset") ? handle(form_owner(fieldset)) : zx_null();
  }
  if (!strcmp(name, "control") && element_in(node, "label")) {
    return handle(label_control(node));
  }
  if (!strcmp(name, "labels") && labelable(node)) {
    return collection(r, node, LABELS);
  }
  if (!strcmp(name, "list") && element_in(node, "input")) {
    Node *target = target_element(node, "list");
    return element_in(target, "datalist") &&
                   !token_in(
                       "hidden password checkbox radio file submit image reset button",
                       input_type(node))
               ? handle(target)
               : zx_null();
  }
  if (!strcmp(name, "commandForElement") && element_in(node, "button")) {
    return handle(target_element(node, "commandfor"));
  }
  if (!strcmp(name, "command") && element_in(node, "button")) {
    const char *value = attribute(node, "command");
    if (value && !strncmp(value, "--", 2)) {
      return zx_utf8(r, value);
    }
    const char *commands[] = {"show-modal",     "close",        "request-close",
                              "toggle-popover", "show-popover", "hide-popover"};
    for (size_t i = 0; value && i < sizeof(commands) / sizeof(*commands); i++) {
      if (!strcasecmp(value, commands[i])) {
        return zx_utf8(r, commands[i]);
      }
    }
    return zx_utf8(r, "");
  }
  if (!strcmp(name, "popoverTargetElement") && element_in(node, "input button")) {
    return handle(target_element(node, "popovertarget"));
  }
  if (!strcmp(name, "form") &&
      element_in(node, "button fieldset input label object output select textarea")) {
    if (element_in(node, "label")) {
      node = label_control(node);
    }
    return node ? handle(form_owner(node)) : zx_null();
  }
  if (!strcmp(name, "length") && element_in(node, "form")) {
    return zx_number(list_items(r, collection(r, node, FORM_ELEMENTS)).heap->length);
  }
  if (!strcmp(name, "elements") && element_in(node, "form fieldset")) {
    return collection(r, node,
                      element_in(node, "form") ? FORM_ELEMENTS : FIELDSET_ELEMENTS);
  }
  if (element_in(node, "select")) {
    if (!strcmp(name, "selectedOptions")) {
      return collection(r, node, SELECTED_OPTIONS);
    }
    if (!strcmp(name, "type")) {
      return zx_utf8(r, attribute(node, "multiple") ? "select-multiple" : "select-one");
    }
    if (!strcmp(name, "value")) {
      Node *selected = first_selected(node);
      return selected ? option_value(r, selected) : zx_utf8(r, "");
    }
    if (token_in("length selectedIndex", name)) {
      return field(r, collection(r, node, OPTIONS), name);
    }
  }
  if (element_in(node, "option")) {
    if (!strcmp(name, "selected")) {
      return zx_boolean(option_state(node));
    }
    if (!strcmp(name, "label")) {
      const char *value = attribute(node, name);
      return value ? zx_utf8(r, value) : collapsed_text(r, node);
    }
    if (!strcmp(name, "value")) {
      return option_value(r, node);
    }
    if (!strcmp(name, "text")) {
      return collapsed_text(r, node);
    }
    if (!strcmp(name, "index")) {
      return zx_number(option_index(option_owner(node), node));
    }
    if (!strcmp(name, "form")) {
      Node *select = option_owner(node);
      return select ? handle(form_owner(select)) : zx_null();
    }
  }
  if (!strcmp(name, "options") && element_in(node, "select datalist")) {
    return collection(r, node, OPTIONS);
  }
  if (!strcmp(name, "areas") && element_in(node, "map")) {
    return collection(r, node, AREAS);
  }
  if (!strcmp(name, "rows") && element_in(node, "table thead tbody tfoot")) {
    return collection(r, node, ROWS);
  }
  if (!strcmp(name, "cells") && element_in(node, "tr")) {
    return collection(r, node, CELLS);
  }
  if (element_in(node, "textarea")) {
    if (!strcmp(name, "defaultValue")) {
      return text_content(r, node);
    }
    if (!strcmp(name, "textLength")) {
      return zx_number((double)control_value(r, node).heap->length);
    }
    if (!strcmp(name, "type")) {
      return zx_utf8(r, "textarea");
    }
  }
  if (!strcmp(name, "indeterminate") && element_in(node, "input")) {
    return zx_boolean(node->indeterminate);
  }
  if (!strcmp(name, "checked") && element_in(node, "input")) {
    return zx_boolean(is_checked(node));
  }
  if (!strcmp(name, "type") && element_in(node, "input")) {
    return zx_utf8(r, input_type(node));
  }
  if (!strcmp(name, "value") && element_in(node, "input textarea")) {
    return control_value(r, node);
  }
  if (!strcmp(name, "valueAsNumber") && element_in(node, "input") &&
      token_in("number range", input_type(node))) {
    char *text = zx_to_utf8(r, control_value(r, node));
    double number = input_number(text, NAN);
    free(text);
    return zx_number(number);
  }
  if (gauge_property(node, name) ||
      (element_in(node, "progress") && !strcmp(name, "position"))) {
    return gauge_value(node, name);
  }
  if (element_in(node, "output") && token_in("value defaultValue", name)) {
    return !strcmp(name, "defaultValue") && node->value.type != ZX_VOID
               ? node->value
               : text_content(r, node);
  }
  int form = element_in(node, "form");
  if (form || listed(node)) {
    if ((!strcmp(name, "reset") && form) ||
        token_in("checkValidity reportValidity", name) ||
        (!strcmp(name, "setCustomValidity") && !form)) {
      int op = !strcmp(name, "reset")               ? FORM_RESET
               : !strcmp(name, "setCustomValidity") ? FORM_SET_ERROR
               : !strcmp(name, "reportValidity")    ? FORM_REPORT
                                                    : FORM_CHECK;
      ZxValue captures[] = {node->self, zx_number(op)};
      return zx_native_closure(r, form_action, captures, 2);
    }
    if (!form && !strcmp(name, "willValidate")) {
      return zx_boolean(will_validate(node));
    }
    if (!form && !strcmp(name, "validity")) {
      return validity(r, node, 1);
    }
    if (!form && !strcmp(name, "validationMessage") &&
        (!will_validate(node) || node->custom_error.type == ZX_STRING ||
         zx_truth(validity(r, node, 0)))) {
      return will_validate(node) && node->custom_error.type == ZX_STRING
                 ? node->custom_error
                 : zx_utf8(r, "");
    }
  }
  return zx_void();
}
