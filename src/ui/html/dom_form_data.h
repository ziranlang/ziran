/* FormData and URLSearchParams both preserve duplicate names and entry order. */
static const ZxClass form_data_class = {"FormData", NULL, NULL};
static const ZxClass params_class = {"URLSearchParams", NULL, NULL};

static ZxValue well_known(ZxRuntime *, const char *);

static void add_pair(ZxRuntime *r, ZxValue list, ZxValue key, ZxValue value) {
  ZxValue pair[] = {zx_text(r, key), zx_text(r, value)};
  push(r, list, zx_array(r, pair, 2));
}

static ZxValue form_component(ZxRuntime *r, ZxValue value) {
  static const char hex[] = "0123456789ABCDEF";
  size_t length;
  char *text = zx_to_utf8_bytes(r, value, &length);
  if (length > (SIZE_MAX - 1) / 3) {
    free(text);
    zx_error("form data too large");
  }
  char *out = malloc(length * 3 + 1);
  if (!out) {
    free(text);
    zx_error("out of memory");
  }
  size_t n = 0;
  for (size_t i = 0; i < length; i++) {
    unsigned char byte = text[i];
    if (byte == ' ') {
      out[n++] = '+';
    } else if (byte && byte < 128 && (isalnum(byte) || strchr("*-._", byte))) {
      out[n++] = byte;
    } else {
      out[n++] = '%';
      out[n++] = hex[byte >> 4];
      out[n++] = hex[byte & 15];
    }
  }
  ZxValue result = zx_utf8_bytes(r, out, n);
  free(text);
  free(out);
  return result;
}

static ZxValue encode_pairs(ZxRuntime *r, ZxValue list) {
  ZxValue text = zx_utf8(r, "");
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *pair = list.heap->items[i].heap->items;
    if (i) {
      text = zx_join_strings(r, text, zx_utf8(r, "&"));
    }
    text = zx_join_strings(r, text, form_component(r, pair[0]));
    text = zx_join_strings(r, text, zx_utf8(r, "="));
    text = zx_join_strings(r, text, form_component(r, pair[1]));
  }
  return text;
}

static void decode_pairs(ZxRuntime *r, ZxValue list, ZxValue input) {
  char *text = zx_to_utf8(r, input), *p = text + (*text == '?');
  while (*p) {
    char *segment = p;
    p += strcspn(p, "&");
    if (*p) {
      *p++ = 0;
    }
    if (!*segment) {
      continue;
    }
    for (char *q = segment; *q; q++) {
      if (*q == '+') {
        *q = ' ';
      }
    }
    char *value = segment + strcspn(segment, "=");
    if (*value) {
      *value++ = 0;
    }
    size_t nk = decode_percent(segment), nv = decode_percent(value);
    add_pair(r, list, zx_utf8_bytes(r, segment, nk), zx_utf8_bytes(r, value, nv));
  }
  free(text);
}

/* The pairs as iterators see them: by position, each time the present ones, and never
 * the lists that hold them here. */
static const ZxClass pair_view_class = {"Object", NULL, NULL};

enum { VIEW_NAMES, VIEW_VALUES, VIEW_PAIRS };

static ZxValue view_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)count;
  ZxValue list = fn.heap->items[0];
  if (args[1].type != ZX_NUMBER) {
    char name[64];
    member_name(args[1], name);
    return strcmp(name, "length") ? zx_void() : zx_number((double)list.heap->length);
  }
  double index = args[1].number;
  if (!(index >= 0 && index < (double)list.heap->length)) {
    return zx_void();
  }
  ZxValue *pair = list.heap->items[(size_t)index].heap->items;
  int what = (int)fn.heap->items[1].number;
  return what == VIEW_PAIRS ? zx_array(r, pair, 2) : pair[what];
}

static ZxValue pair_iterator(ZxRuntime *r, ZxValue list, int what) {
  ZxValue data[] = {list, zx_number(what)};
  ZxValue view = zx_userdata(r, &pair_view_class, NULL,
                             zx_native_closure(r, view_access, data, 2));
  return zx_list_iterator(r, view, 0, 1);
}

/* Calls the program with the value, the name and SELF for each pair. */
static void pair_each(ZxRuntime *r, ZxValue self, ZxValue list, const ZxValue *args,
                      size_t count) {
  if (!count || args[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "forEach needs a function");
  }
  ZxValue live[] = {self, list, args[0], count > 1 ? args[1] : zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *pair = list.heap->items[i].heap->items;
    ZxValue given[] = {pair[1], pair[0], self};
    zx_call_this(r, live[2], live[3], given, 3);
  }
  r->roots = roots.parent;
}

/* By the UTF-16 units of the names. Pairs with one name keep their order. */
static void sort_pairs(ZxValue list) {
  for (size_t i = 1; i < list.heap->length; i++) {
    ZxValue moved = list.heap->items[i];
    const ZxHeap *name = moved.heap->items[0].heap;
    size_t at = i;
    for (; at; at--) {
      const ZxHeap *before = list.heap->items[at - 1].heap->items[0].heap;
      size_t n = 0;
      while (n < name->length && n < before->length &&
             name->text[n] == before->text[n]) {
        n++;
      }
      if (n == before->length ||
          (n < name->length && name->text[n] > before->text[n])) {
        break;
      }
      list.heap->items[at] = list.heap->items[at - 1];
    }
    list.heap->items[at] = moved;
  }
}

/* Each URL retains one live parameter list. A standalone URLSearchParams
 * has no owner, including one constructed from an existing list. */
static void update_url_query(ZxRuntime *r, ZxValue fn, ZxValue list) {
  ZxValue owner = fn.heap->items[3];
  if (owner.type == ZX_ARRAY) {
    owner.heap->items[0] = url_query(r, owner.heap->items[0], encode_pairs(r, list));
  }
}

static ZxValue pair_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue list = fn.heap->items[0];
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!strcmp(op, "toString")) {
    return encode_pairs(r, list);
  }
  if (!strcmp(op, "[symbol]") || !strcmp(op, "entries")) {
    return pair_iterator(r, list, VIEW_PAIRS);
  }
  if (token_in("keys values", op)) {
    return pair_iterator(r, list, *op == 'k' ? VIEW_NAMES : VIEW_VALUES);
  }
  if (!strcmp(op, "forEach")) {
    pair_each(r, fn.heap->items[2], list, args, count);
    return zx_void();
  }
  if (!strcmp(op, "sort")) {
    sort_pairs(list);
    update_url_query(r, fn, list);
    return zx_void();
  }
  int set = !strcmp(op, "set"), append_value = !strcmp(op, "append"),
      remove = !strcmp(op, "delete");
  if (count < (size_t)(set || append_value ? 2 : 1)) {
    dom_exception(r, "TypeError", "missing form data arguments");
  }
  ZxValue key = zx_text(r, args[0]);
  if (append_value) {
    add_pair(r, list, key, args[1]);
    update_url_query(r, fn, list);
    return zx_void();
  }
  ZxValue result = zx_array(r, NULL, 0), only = zx_void();
  if (fn.heap->items[3].type != ZX_VOID && token_in("delete has", op) && count > 1 &&
      args[1].type != ZX_VOID) {
    only = zx_text(r, args[1]); /* Only pairs with this value. */
  }
  int found = 0;
  for (size_t i = 0; i < list.heap->length;) {
    ZxValue *pair = list.heap->items[i].heap->items;
    if (!zx_same_value(pair[0], key) ||
        (only.type != ZX_VOID && !zx_same_value(pair[1], only))) {
      i++;
      continue;
    }
    if (!strcmp(op, "get")) {
      return pair[1];
    }
    if (!strcmp(op, "has")) {
      return zx_boolean(1);
    }
    if (remove || (set && found)) {
      remove_index(list, i);
      continue;
    }
    if (set) {
      pair[1] = zx_text(r, args[1]);
    } else {
      push(r, result, pair[1]);
    }
    i++;
    found = 1;
  }
  if (set && !found) {
    add_pair(r, list, key, args[1]);
  }
  if (set || remove) {
    update_url_query(r, fn, list);
  }
  if (!strcmp(op, "get")) {
    return zx_null();
  }
  if (!strcmp(op, "has")) {
    return zx_boolean(0);
  }
  return !strcmp(op, "getAll") ? result : zx_void();
}

static ZxValue pair_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue list = fn.heap->items[0];
  if (count == 3) {
    write_own(r, &fn.heap->items[1], args[1], args[2]);
    return zx_void();
  }
  char name[64];
  member_name(args[1], name);
  int params = args[0].heap->userdata_class == &params_class;
  if (params && !strcmp(name, "size")) {
    return zx_number(list.heap->length);
  }
  if (token_in("append set delete get getAll has keys values entries forEach", name) ||
      (params && token_in("toString sort", name)) ||
      (zx_is_symbol(args[1]) && zx_same_value(args[1], well_known(r, "iterator")))) {
    ZxValue state[] = {list, args[1], args[0], params ? fn.heap->items[2] : zx_void()};
    return zx_native_closure(r, pair_action, state, 4);
  }
  return read_own(r, fn.heap->items[1], args[1]);
}

/* What SOURCE gives when it is walked. */
static ZxValue walked(ZxRuntime *r, ZxValue source) {
  ZxValue entry[] = {source, zx_boolean(1)};
  return zx_spread_array(r, entry, 2);
}

/* Whether SOURCE has a method that walks it. */
static int walks(ZxRuntime *r, ZxValue source) {
  if (source.type == ZX_ARRAY) {
    return 1;
  }
  if (source.type != ZX_OBJECT && source.type != ZX_USERDATA) {
    return 0;
  }
  ZxValue method = zx_get(r, source, well_known(r, "iterator"));
  return method.type != ZX_VOID && method.type != ZX_NULL;
}

static ZxValue search_params(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  ZxValue list = zx_array(r, NULL, 0), source = count ? args[0] : zx_void();
  if (source.type == ZX_USERDATA && (source.heap->userdata_class == &form_data_class ||
                                     source.heap->userdata_class == &params_class)) {
    source = source.heap->items[0].heap->items[0];
  }
  ZxValue live[] = {list, source, zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (walks(r, source)) {
    live[1] = walked(r, source);
    for (size_t i = 0; i < live[1].heap->length; i++) {
      ZxValue pair = live[1].heap->items[i];
      live[2] = walks(r, pair) ? walked(r, pair) : zx_void();
      if (live[2].type != ZX_ARRAY || live[2].heap->length != 2) {
        dom_exception(r, "TypeError", "expected key-value pairs");
      }
      add_pair(r, list, live[2].heap->items[0], live[2].heap->items[1]);
    }
  } else if (source.type == ZX_OBJECT) {
    for (size_t i = 0; i < source.heap->length; i++) {
      add_pair(r, list, source.heap->keys[i], source.heap->items[i]);
    }
  } else if (source.type != ZX_VOID) {
    decode_pairs(r, list, zx_text(r, source));
  }
  r->roots = roots.parent;
  ZxValue data[] = {list, zx_void(), zx_boolean(1)};
  return zx_userdata(r, &params_class, NULL,
                     zx_native_closure(r, pair_access, data, 3));
}

static ZxValue url_params(ZxRuntime *r, ZxValue state) {
  if (state.heap->length == 1) {
    ZxValue query = url_part(r, state.heap->items[0], "search");
    ZxValue params = search_params(r, zx_void(), &query, 1);
    params.heap->items[0].heap->items[2] = state;
    push(r, state, params);
  }
  return state.heap->items[1];
}

static void refresh_url_params(ZxRuntime *r, ZxValue state) {
  if (state.heap->length > 1) {
    ZxValue params = state.heap->items[1];
    ZxValue list = params.heap->items[0].heap->items[0];
    while (list.heap->length) {
      remove_index(list, list.heap->length - 1);
    }
    decode_pairs(r, list, url_part(r, state.heap->items[0], "search"));
  }
}

static void select_values(ZxRuntime *r, Node *select, ZxValue list, ZxValue name) {
  ZxValue options = collect(r, select, SELECTED_OPTIONS, NULL);
  for (size_t i = 0; i < options.heap->length; i++) {
    Node *item = unwrap(options.heap->items[i]);
    if (!disabled(item)) {
      add_pair(r, list, name, field(r, item->self, "value"));
    }
  }
}

static ZxValue form_data(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  ZxValue list = zx_array(r, NULL, 0), data[] = {list, zx_void()};
  ZxValue result = zx_userdata(r, &form_data_class, NULL,
                               zx_native_closure(r, pair_access, data, 2));
  if (!count || args[0].type == ZX_VOID) {
    return result;
  }
  Node *form = zx_userdata_data(args[0], &node_class);
  if (!element_in(form, "form")) {
    dom_exception(r, "TypeError", "form element required");
  }
  Node *submitter = count > 1 ? zx_userdata_data(args[1], &node_class) : NULL;
  if (count > 1 && args[1].type != ZX_NULL && args[1].type != ZX_VOID &&
      !submit_button(submitter)) {
    dom_exception(r, "TypeError", "expected a submit button");
  }
  if (submitter && form_owner(submitter) != form) {
    dom_exception(r, "NotFoundError", "submitter belongs to another form");
  }
  ZxValue controls = collect(r, form, FORM_ELEMENTS, NULL);
  for (size_t i = 0; i < controls.heap->length; i++) {
    Node *node = unwrap(controls.heap->items[i]);
    const char *name = attribute(node, "name");
    if (!name || !*name || disabled(node) || ancestor(node, "datalist") ||
        (!node->form_associated && !element_in(node, "input button select textarea"))) {
      continue;
    }
    ZxValue key = zx_utf8(r, name);
    if (node->form_associated) {
      if (node->form_value.type == ZX_STRING) {
        add_pair(r, list, key, node->form_value);
      }
      continue;
    }
    if (element_in(node, "select")) {
      select_values(r, node, list, key);
      continue;
    }
    const char *type = element_in(node, "input")    ? input_type(node)
                       : element_in(node, "button") ? "submit"
                                                    : "textarea";
    if (token_in("button reset", type) ||
        (!strcmp(type, "submit") && node != submitter) ||
        (token_in("checkbox radio", type) && !is_checked(node))) {
      continue;
    }
    if (!strcmp(type, "file")) {
      zx_error("file controls require File support");
    }
    ZxValue value = !strcmp(type, "hidden") && !strcasecmp(name, "_charset_")
                        ? zx_utf8(r, "UTF-8")
                        : control_value(r, node);
    add_pair(r, list, key, value);
    const char *dir = attribute(node, "dirname");
    if (dir && *dir && token_in("text search tel url email textarea hidden", type)) {
      add_pair(r, list, zx_utf8(r, dir), zx_utf8(r, direction_of(r, node)));
    }
  }
  ZxValue event = new_event(r, "FormDataEvent", "formdata");
  set_part(r, event, "formData", result);
  set_part(r, event, "bubbles", zx_boolean(1));
  dispatch_event(r, form->self, event);
  return result;
}

static ZxValue submit_form(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  Node *form = unwrap(args[0]);
  Node *button = count > 1 ? unwrap(args[1]) : NULL;
  if (!zx_truth(fn.heap->items[0])) {
    if (!attribute(form, "novalidate") &&
        !(button && attribute(button, "formnovalidate")) &&
        !zx_truth(zx_call(r, read_control(r, form, "checkValidity"), NULL, 0))) {
      return zx_void();
    }
    ZxValue event = new_event(r, "SubmitEvent", "submit");
    set_part(r, event, "bubbles", zx_boolean(1));
    set_part(r, event, "cancelable", zx_boolean(1));
    set_part(r, event, "submitter", handle(button));
    if (!dispatch_event(r, form->self, event) ||
        tree_root(form)->html.type != HTML_DOCUMENT) {
      return zx_void();
    }
  }
  const char *method = button ? attribute(button, "formmethod") : NULL;
  if (!method) {
    method = attribute(form, "method");
  }
  if (method && !strcasecmp(method, "dialog")) {
    Node *dialog = ancestor(form, "dialog");
    if (dialog && attribute(dialog, "open")) {
      close_overlay(r, dialog, button, 1,
                    button ? field(r, button->self, "value") : zx_void());
    }
    return zx_void();
  }
  form_data(r, zx_void(), args, count);
  dom_exception(r, "NotSupportedError", "form navigation is unavailable on this host");
}

static ZxValue request_submit(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *form = unwrap(fn.heap->items[0]);
  ZxValue direct = zx_boolean(fn.heap->length > 1 && zx_truth(fn.heap->items[1]));
  Node *button = NULL;
  if (!zx_truth(direct) && count && args[0].type != ZX_NULL &&
      args[0].type != ZX_VOID) {
    button = zx_userdata_data(args[0], &node_class);
    if (!submit_button(button)) {
      dom_exception(r, "TypeError", "expected a submit button");
    }
    if (form_owner(button) != form) {
      dom_exception(r, "NotFoundError", "submitter belongs to another form");
    }
  }
  if (form->submitting || tree_root(form)->html.type != HTML_DOCUMENT) {
    return zx_void();
  }
  form->submitting = 1;
  ZxValue inputs[] = {form->self, handle(button)}, result;
  int ok = zx_protected_call(r, zx_native_closure(r, submit_form, &direct, 1), inputs,
                             button ? 2 : 1, &result);
  form->submitting = 0;
  if (!ok) {
    zx_throw(r, result);
  }
  return result;
}
