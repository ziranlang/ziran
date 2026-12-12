/* FormData and URLSearchParams both preserve duplicate names and entry order. */
static const ZxClass form_data_class = {"FormData", NULL, NULL};
static const ZxClass params_class = {"URLSearchParams", NULL, NULL};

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
      text = zx_binary(r, 0, text, zx_utf8(r, "&"));
    }
    text = zx_binary(r, 0, text, form_component(r, pair[0]));
    text = zx_binary(r, 0, text, zx_utf8(r, "="));
    text = zx_binary(r, 0, text, form_component(r, pair[1]));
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

static ZxValue pair_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue list = fn.heap->items[0];
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!strcmp(op, "toString")) {
    return encode_pairs(r, list);
  }
  int set = !strcmp(op, "set"), append_value = !strcmp(op, "append"),
      remove = !strcmp(op, "delete");
  if (count < (size_t)(set || append_value ? 2 : 1)) {
    dom_exception(r, "TypeError", "missing form data arguments");
  }
  ZxValue key = zx_text(r, args[0]);
  if (append_value) {
    add_pair(r, list, key, args[1]);
    return zx_void();
  }
  ZxValue result = zx_array(r, NULL, 0);
  int found = 0;
  for (size_t i = 0; i < list.heap->length;) {
    ZxValue *pair = list.heap->items[i].heap->items;
    if (!zx_truth(zx_binary(r, 6, pair[0], key))) {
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
  (void)count;
  ZxValue list = fn.heap->items[0];
  char name[64];
  member_name(args[1], name);
  int params = args[0].heap->userdata_class == &params_class;
  if (params && !strcmp(name, "size")) {
    return zx_number(list.heap->length);
  }
  if (token_in("append set delete get getAll has", name) ||
      (params && !strcmp(name, "toString"))) {
    ZxValue pair[] = {list, args[1]};
    return zx_native_closure(r, pair_action, pair, 2);
  }
  return zx_void();
}

static ZxValue search_params(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  ZxValue list = zx_array(r, NULL, 0), source = count ? args[0] : zx_void();
  if (source.type == ZX_USERDATA && (source.heap->userdata_class == &form_data_class ||
                                     source.heap->userdata_class == &params_class)) {
    source = source.heap->items[0].heap->items[0];
  }
  if (source.type == ZX_ARRAY) {
    for (size_t i = 0; i < source.heap->length; i++) {
      ZxValue pair = source.heap->items[i];
      if (pair.type != ZX_ARRAY || pair.heap->length != 2) {
        dom_exception(r, "TypeError", "expected key-value pairs");
      }
      add_pair(r, list, pair.heap->items[0], pair.heap->items[1]);
    }
  } else if (source.type == ZX_OBJECT) {
    for (size_t i = 0; i < source.heap->length; i++) {
      add_pair(r, list, source.heap->keys[i], source.heap->items[i]);
    }
  } else if (source.type != ZX_VOID) {
    decode_pairs(r, list, zx_text(r, source));
  }
  return zx_userdata(r, &params_class, NULL,
                     zx_native_closure(r, pair_access, &list, 1));
}

static void select_values(ZxRuntime *r, Node *select, ZxValue list, ZxValue name) {
  ZxValue options = collect(r, select, OPTIONS, NULL);
  int multiple = attribute(select, "multiple") != NULL;
  Node *selected = NULL, *initial = NULL;
  for (size_t i = 0; i < options.heap->length; i++) {
    Node *item = unwrap(options.heap->items[i]);
    if (!initial && !disabled(item)) {
      initial = item;
    }
    if (!(item->checked.type == ZX_BOOLEAN ? zx_truth(item->checked)
                                           : attribute(item, "selected") != NULL)) {
      continue;
    }
    selected = item;
    if (multiple && !disabled(item)) {
      add_pair(r, list, name, field(r, item->self, "value"));
    }
  }
  if (!multiple) {
    if (!selected &&
        (!attribute(select, "size") || atoi(attribute(select, "size")) <= 1)) {
      selected = initial;
    }
    if (selected && !disabled(selected)) {
      add_pair(r, list, name, field(r, selected->self, "value"));
    }
  }
}

static ZxValue form_data(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  ZxValue list = zx_array(r, NULL, 0);
  ZxValue result = zx_userdata(r, &form_data_class, NULL,
                               zx_native_closure(r, pair_access, &list, 1));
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
  ZxValue event = new_event(r, "Event", zx_utf8(r, "formdata"), zx_void());
  put(r, event, "formData", result);
  put(r, event, "bubbles", zx_boolean(1));
  dispatch_event(r, form->self, form->listeners, event);
  return result;
}

static ZxValue submit_form(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  Node *form = unwrap(args[0]);
  Node *button = count > 1 ? unwrap(args[1]) : NULL;
  if (!attribute(form, "novalidate") &&
      !(button && attribute(button, "formnovalidate")) &&
      !zx_truth(zx_call(r, read_control(r, form, "checkValidity"), NULL, 0))) {
    return zx_void();
  }
  ZxValue event = new_event(r, "SubmitEvent", zx_utf8(r, "submit"), zx_void());
  put(r, event, "bubbles", zx_boolean(1));
  put(r, event, "cancelable", zx_boolean(1));
  put(r, event, "submitter", handle(button));
  if (!dispatch_event(r, form->self, form->listeners, event) ||
      tree_root(form)->html.type != HTML_DOCUMENT) {
    return zx_void();
  }
  const char *method = button ? attribute(button, "formmethod") : NULL;
  if (!method) {
    method = attribute(form, "method");
  }
  if (method && !strcasecmp(method, "dialog")) {
    Node *dialog = ancestor(form, "dialog");
    if (dialog && attribute(dialog, "open")) {
      write_attribute(r, dialog, "open", zx_void(), 1);
      fire_event(r, dialog, "onclose", 0, 0);
    }
    return zx_void();
  }
  form_data(r, zx_void(), args, count);
  dom_exception(r, "NotSupportedError", "form navigation is unavailable on this host");
}

static ZxValue request_submit(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *form = unwrap(fn.heap->items[0]);
  Node *button = NULL;
  if (count && args[0].type != ZX_NULL && args[0].type != ZX_VOID) {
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
  int ok = zx_protected_call(r, zx_native_closure(r, submit_form, NULL, 0), inputs,
                             button ? 2 : 1, &result);
  form->submitting = 0;
  if (!ok) {
    zx_throw(r, result);
  }
  return result;
}
