/* Headers keep a live, sorted list, separate from the methods of the object.
 * Only Set-Cookie has an entry per value during iteration. */
static const ZxClass headers_class = {"Headers", NULL, NULL};

static ZxValue header_key(ZxRuntime *r, ZxValue input) {
  ZxValue text = zx_text(r, input);
  size_t n = text.heap->length;
  if (!n) {
    dom_exception(r, "TypeError", "empty header name");
  }
  for (size_t i = 0; i < n; i++) {
    unsigned c = text.heap->text[i];
    if (!c || c > 127 || !(isalnum(c) || strchr("!#$%&'*+-.^_`|~", c))) {
      dom_exception(r, "TypeError", "invalid header name");
    }
  }
  char *name = zx_to_utf8(r, text);
  for (size_t i = 0; i < n; i++) {
    name[i] = html_ascii_lower(name[i]);
  }
  ZxValue key = zx_utf8(r, name);
  free(name);
  return key;
}

static int header_space(unsigned c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static ZxValue header_value(ZxRuntime *r, ZxValue input) {
  ZxValue text = zx_text(r, input);
  size_t begin = 0, end = text.heap->length;
  while (begin < end && header_space(text.heap->text[begin])) {
    begin++;
  }
  while (end > begin && header_space(text.heap->text[end - 1])) {
    end--;
  }
  for (size_t i = begin; i < end; i++) {
    unsigned c = text.heap->text[i];
    if (!c || c > 255 || c == '\r' || c == '\n') {
      dom_exception(r, "TypeError", "invalid header value");
    }
  }
  return begin || end != text.heap->length
             ? zx_string(r, text.heap->text + begin, end - begin)
             : text;
}

static ZxValue header_join(ZxRuntime *r, ZxValue first, ZxValue next) {
  return zx_join_strings(r, zx_join_strings(r, first, zx_utf8(r, ", ")), next);
}

static ZxValue header_lookup(ZxRuntime *r, ZxValue list, ZxValue key) {
  ZxValue result = zx_null();
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *pair = list.heap->items[i].heap->items;
    if (zx_same_value(key, pair[0])) {
      result = result.type == ZX_NULL ? pair[1] : header_join(r, result, pair[1]);
    }
  }
  return result;
}

static void header_append(ZxRuntime *r, ZxValue list, ZxValue key, ZxValue value) {
  if (!zx_same_value(key, zx_utf8(r, "set-cookie"))) {
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue *pair = list.heap->items[i].heap->items;
      if (zx_same_value(key, pair[0])) {
        pair[1] = header_join(r, pair[1], value);
        return;
      }
    }
  }
  add_pair(r, list, key, value);
  sort_pairs(list);
}

static ZxValue header_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue list = fn.heap->items[0];
  char op[64];
  member_name(fn.heap->items[1], op);
  if (token_in("entries [symbol] keys values forEach", op)) {
    return pair_action(r, fn, args, count);
  }
  if (!strcmp(op, "getSetCookie")) {
    ZxValue result = zx_array(r, NULL, 0), key = zx_utf8(r, "set-cookie");
    for (size_t i = 0; i < list.heap->length; i++) {
      ZxValue *pair = list.heap->items[i].heap->items;
      if (zx_same_value(key, pair[0])) {
        push(r, result, pair[1]);
      }
    }
    return result;
  }
  int write = token_in("append set", op);
  if (count < (write ? 2u : 1u)) {
    dom_exception(r, "TypeError", "missing header argument");
  }
  ZxValue key = header_key(r, args[0]);
  if (token_in("has get", op)) {
    ZxValue value = header_lookup(r, list, key);
    return *op == 'h' ? zx_boolean(value.type != ZX_NULL) : value;
  }
  if (zx_truth(fn.heap->items[3])) {
    dom_exception(r, "TypeError", "immutable response headers");
  }
  ZxValue value = write ? header_value(r, args[1]) : zx_void();
  if (*op != 'a') {
    for (size_t i = list.heap->length; i > 0; i--) {
      if (zx_same_value(key, list.heap->items[i - 1].heap->items[0])) {
        remove_index(list, i - 1);
      }
    }
  }
  if (write) {
    header_append(r, list, key, value);
  }
  return zx_void();
}

static ZxValue headers_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  if (count == 3) {
    write_own(r, &fn.heap->items[1], args[1], args[2]);
    return zx_void();
  }
  char name[64];
  member_name(args[1], name);
  if (token_in("append set delete get getSetCookie has keys values entries forEach",
               name) ||
      (zx_is_symbol(args[1]) && zx_same_value(args[1], well_known(r, "iterator")))) {
    ZxValue data[] = {fn.heap->items[0], args[1], args[0], fn.heap->items[2]};
    return zx_native_closure(r, header_action, data, 4);
  }
  return read_own(r, fn.heap->items[1], args[1]);
}

static ZxValue header_list(ZxValue headers) {
  return headers.heap->items[0].heap->items[0];
}

static ZxValue new_headers(ZxRuntime *r, ZxValue source, int immutable) {
  ZxValue list = zx_array(r, NULL, 0);
  ZxValue live[] = {list, source, zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (source.type == ZX_USERDATA && source.heap->userdata_class == &headers_class) {
    source = header_list(source);
  }
  if (walks(r, source)) {
    live[1] = walked(r, source);
    for (size_t i = 0; i < live[1].heap->length; i++) {
      ZxValue pair = live[1].heap->items[i];
      live[2] = walks(r, pair) ? walked(r, pair) : zx_void();
      if (live[2].type != ZX_ARRAY || live[2].heap->length != 2) {
        dom_exception(r, "TypeError", "expected a header pair");
      }
      header_append(r, list, header_key(r, live[2].heap->items[0]),
                    header_value(r, live[2].heap->items[1]));
    }
  } else if (source.type == ZX_OBJECT) {
    for (size_t i = 0; i < source.heap->length; i++) {
      header_append(r, list, header_key(r, source.heap->keys[i]),
                    header_value(r, source.heap->items[i]));
    }
  } else if (source.type != ZX_VOID) {
    dom_exception(r, "TypeError", "expected headers");
  }
  r->roots = roots.parent;
  ZxValue data[] = {list, zx_void(), zx_boolean(immutable)};
  return zx_userdata(r, &headers_class, NULL,
                     zx_native_closure(r, headers_access, data, 3));
}

static ZxValue headers_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  return new_headers(r, count ? args[0] : zx_void(), 0);
}
