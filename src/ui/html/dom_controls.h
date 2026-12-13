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
  const char *id = attribute(node, name);
  if (!id || !*id) {
    return NULL;
  }
  Node *root = tree_root(node);
  for (Node *n = root; n; n = following(root, n)) {
    if (matches(n, id, 1)) {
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

static int listed(Node *node) {
  if (node->form_associated) {
    return 1;
  }
  return element_in(node, "button fieldset input object output select textarea") &&
         !(element_in(node, "input") && !strcmp(input_type(node), "image"));
}

typedef enum {
  FORM_ELEMENTS,
  FIELDSET_ELEMENTS,
  OPTIONS,
  SELECTED_OPTIONS,
  ALL_ELEMENTS,
  AREAS,
  ROWS,
  CELLS,
  LABELS,
  CHILD_ELEMENTS,
  CHILD_NODES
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
    return element_in(node, "tr") &&
           (parent(node) == owner || (element_in(parent(node), "thead tbody tfoot") &&
                                      parent(parent(node)) == owner));
  case CELLS:
    return element_in(node, "td th") && parent(node) == owner;
  case LABELS:
    return element_in(node, "label") && label_control(node) == owner;
  case CHILD_ELEMENTS:
    return node->html.type == HTML_ELEMENT && parent(node) == owner;
  case CHILD_NODES:
    return parent(node) == owner;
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

static ZxValue collect(ZxRuntime *r, Node *owner, CollectionKind kind,
                       const char *name) {
  Node *root = kind == FORM_ELEMENTS || kind == LABELS ? tree_root(owner) : owner;
  int single = kind == SELECTED_OPTIONS && !attribute(owner, "multiple");
  Node *selected = single ? single_selection(owner) : NULL;
  ZxValue items = zx_array(r, NULL, 0);
  for (Node *n = root == owner ? first(root) : root; n; n = following(root, n)) {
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
      if (!*name || (!matches(n, name, 1) && (!key || strcmp(key, name)))) {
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
    if (!match && (by_value ? zx_truth(zx_binary(r, 6, option_value(r, n), value))
                            : index == position)) {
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

/* Resolve each access against the current tree. A retained collection tracks
 * children being detached, reparented, or replaced by an innerHTML write. */
static ZxValue collection_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  Node *owner = unwrap(fn.heap->items[0]);
  CollectionKind kind = (CollectionKind)fn.heap->items[1].number;
  int op = (int)fn.heap->items[2].number;
  if (!count) {
    if (kind == ALL_ELEMENTS && !op) {
      return zx_null();
    }
    dom_exception(r, "TypeError", "collection method requires an argument");
  }
  if (op == 3) {
    add_option(r, owner, args[0], count > 1 ? args[1] : zx_null());
    return zx_void();
  }
  if (op == 2) {
    remove_option(r, owner, args[0]);
    return zx_void();
  }
  if (op == 1 || kind == ALL_ELEMENTS) {
    char *name = zx_to_utf8(r, zx_text(r, args[0]));
    double index = named_index(name);
    if (op == 0 && index >= 0) {
      free(name);
      ZxValue list = collect(r, owner, kind, NULL);
      return index < (double)list.heap->length ? list.heap->items[(size_t)index]
                                               : zx_null();
    }
    ZxValue list = collect(r, owner, kind, name);
    free(name);
    if ((kind == FORM_ELEMENTS || kind == ALL_ELEMENTS) && list.heap->length > 1) {
      return list;
    }
    return list.heap->length ? list.heap->items[0] : zx_null();
  }
  double index = collection_index(r, args[0]);
  ZxValue list = collect(r, owner, kind, NULL);
  return index < (double)list.heap->length ? list.heap->items[(size_t)index]
                                           : zx_null();
}

static ZxValue collection_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  Node *owner = unwrap(fn.heap->items[0]);
  CollectionKind kind = (CollectionKind)fn.heap->items[1].number;
  if (count == 3 && kind == OPTIONS && element_in(owner, "select") &&
      args[1].type == ZX_STRING) {
    char name[64];
    member_name(args[1], name);
    if (token_in("length selectedIndex", name)) {
      set_select(r, owner, name, args[2]);
      return zx_void();
    }
  }
  if (count != 2) {
    zx_error("collection is read only");
  }
  if (args[1].type == ZX_NUMBER) {
    return zx_get(r, collect(r, owner, kind, NULL), args[1]);
  }
  char *key = zx_to_utf8(r, args[1]);
  int options = kind == OPTIONS && element_in(owner, "select");
  int op = !strcmp(key, "item")                ? 0
           : !strcmp(key, "namedItem")         ? 1
           : options && !strcmp(key, "remove") ? 2
           : options && !strcmp(key, "add")    ? 3
                                               : -1;
  ZxValue result = zx_void();
  double index = named_index(key);
  if (index >= 0) {
    result = zx_get(r, collect(r, owner, kind, NULL), zx_number(index));
  } else if (op >= 0) {
    ZxValue captures[] = {owner->self, zx_number(kind), zx_number(op)};
    result = zx_native_closure(r, collection_method, captures, 3);
  } else if (options && !strcmp(key, "selectedIndex")) {
    result = zx_number(option_index(owner, first_selected(owner)));
  } else if (!strcmp(key, "length")) {
    result = zx_number((double)collect(r, owner, kind, NULL).heap->length);
  } else {
    ZxValue list = collect(r, owner, kind, key);
    if (list.heap->length) {
      result = (kind == FORM_ELEMENTS || kind == ALL_ELEMENTS) && list.heap->length > 1
                   ? list
                   : list.heap->items[0];
    }
  }
  free(key);
  return result;
}

static ZxValue collection(ZxRuntime *r, Node *owner, CollectionKind kind) {
  static const ZxClass cls = {"HTMLCollection", NULL, NULL},
                       list = {"NodeList", NULL, NULL};
  if (owner->collections.type == ZX_VOID) {
    ZxValue empty[CHILD_NODES + 1] = {0};
    owner->collections = zx_array(r, empty, CHILD_NODES + 1);
  }
  ZxValue key = zx_number(kind);
  ZxValue current = zx_get(r, owner->collections, key);
  if (current.type == ZX_VOID) {
    ZxValue captures[] = {owner->self, key};
    current = zx_userdata(r, kind == CHILD_NODES ? &list : &cls, NULL,
                          zx_native_closure(r, collection_access, captures, 2));
    zx_set(r, owner->collections, key, current);
  }
  return current;
}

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

static ZxValue validity(ZxRuntime *r, Node *node, int object) {
  if (node->custom_validity.type == ZX_OBJECT) {
    return object ? node->custom_validity : field(r, node->custom_validity, "valid");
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
  if (!object) {
    return zx_boolean(valid);
  }
  ZxValue keys[] = {zx_utf8(r, "valid"),         zx_utf8(r, "valueMissing"),
                    zx_utf8(r, "typeMismatch"),  zx_utf8(r, "rangeUnderflow"),
                    zx_utf8(r, "rangeOverflow"), zx_utf8(r, "stepMismatch"),
                    zx_utf8(r, "customError"),   zx_utf8(r, "patternMismatch")};
  ZxValue values[] = {zx_boolean(valid),    zx_boolean(missing),
                      zx_boolean(mismatch), zx_boolean(under),
                      zx_boolean(over),     zx_boolean(step),
                      zx_boolean(custom),   zx_boolean(pattern_mismatch)};
  return zx_object(r, keys, values, sizeof values / sizeof *values);
}

static int fire_event(ZxRuntime *, Node *, const char *, int, int);

static ZxValue form_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  int op = (int)fn.heap->items[1].number;
  if (op == 2) {
    if (!count) {
      zx_error("setCustomValidity requires a message");
    }
    node->custom_error = zx_text(r, args[0]);
    return zx_void();
  }
  if (element_in(node, "form")) {
    if (op == 1 && (node->resetting || !fire_event(r, node, "onreset", 1, 1))) {
      return zx_void();
    }
    ZxValue controls = collect(r, node, FORM_ELEMENTS, NULL);
    ZxRoots roots = {r->roots, &controls, 1};
    r->roots = &roots;
    int valid = 1;
    for (size_t i = 0; i < controls.heap->length; i++) {
      Node *item = unwrap(controls.heap->items[i]);
      if (op == 1) {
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
        fire_event(r, item, "oninvalid", 0, 1);
      }
    }
    r->roots = roots.parent;
    return op == 1 ? zx_void() : zx_boolean(valid);
  }
  int valid = !will_validate(node) || zx_truth(validity(r, node, 0));
  if (!valid) {
    fire_event(r, node, "oninvalid", 0, 1);
  }
  return zx_boolean(valid);
}

static ZxValue read_control(ZxRuntime *r, Node *node, const char *name) {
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
    if (token_in("length selectedIndex item namedItem add", name)) {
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
  if (!strcmp(name, "value") && element_in(node, "meter progress")) {
    double min = element_in(node, "meter") ? number_attr(node, "min", 0) : 0;
    double max = number_attr(node, "max", 1);
    if (element_in(node, "progress") && max <= 0) {
      max = 1;
    }
    return zx_number(fmax(min, fmin(max, number_attr(node, "value", 0))));
  }
  int form = element_in(node, "form");
  if (form || listed(node)) {
    if ((!strcmp(name, "reset") && form) || !strcmp(name, "checkValidity") ||
        (!strcmp(name, "setCustomValidity") && !form)) {
      int op = !strcmp(name, "reset") ? 1 : !strcmp(name, "setCustomValidity") ? 2 : 0;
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
