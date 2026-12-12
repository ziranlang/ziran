/* The item list and the MIME type list are live views of one ordered store. */
static ZxValue transfer_type(ZxRuntime *r, ZxValue value) {
  char *text = zx_to_utf8(r, value);
  for (char *p = text; *p; p++) {
    *p = html_ascii_lower(*p);
  }
  ZxValue result = zx_utf8(r, !strcmp(text, "text")  ? "text/plain"
                              : !strcmp(text, "url") ? "text/uri-list"
                                                     : text);
  free(text);
  return result;
}

static ZxValue item_string(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  if (count && args[0].type == ZX_FUNCTION) {
    queue_task(r, args[0], zx_array(r, fn.heap->items, 1), 0, 0, 0);
  }
  return zx_void();
}

static ZxValue transfer_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue items = fn.heap->items[0];
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!strcmp(op, "clear") || (!strcmp(op, "clearData") && !count)) {
    items.heap->length = 0;
    return zx_void();
  }
  if (!count) {
    dom_exception(r, "TypeError", "missing data format");
  }
  if (!strcmp(op, "remove")) {
    if (args[0].number >= 0 && args[0].number < items.heap->length) {
      remove_index(items, (size_t)args[0].number);
    }
    return zx_void();
  }
  int add = !strcmp(op, "add");
  if ((add || !strcmp(op, "setData")) && count < 2) {
    dom_exception(r, "TypeError", "missing string data");
  }
  ZxValue type = transfer_type(r, args[add ? 1 : 0]);
  size_t index = 0;
  while (index < items.heap->length &&
         !zx_truth(zx_binary(r, 6, field(r, items.heap->items[index], "type"), type))) {
    index++;
  }
  if (!strcmp(op, "clearData")) {
    remove_index(items, index);
    return zx_void();
  }
  if (!strcmp(op, "getData")) {
    if (index == items.heap->length) {
      return zx_utf8(r, "");
    }
    ZxValue getter = field(r, items.heap->items[index], "getAsString");
    return getter.heap->items[0];
  }
  if (add && index < items.heap->length) {
    dom_exception(r, "NotSupportedError", "duplicate type");
  }
  ZxValue item = zx_object(r, NULL, NULL, 0), value = zx_text(r, args[add ? 0 : 1]);
  put(r, item, "kind", zx_utf8(r, "string"));
  put(r, item, "type", type);
  put(r, item, "getAsString", zx_native_closure(r, item_string, &value, 1));
  zx_set(r, items, zx_number(index), item);
  return add ? item : zx_void();
}

static ZxValue transfer_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue items = fn.heap->items[0], fields = fn.heap->items[1];
  int list = fields.type == ZX_VOID;
  if (list && args[1].type == ZX_NUMBER) {
    return zx_get(r, items, args[1]);
  }
  char name[64];
  member_name(args[1], name);
  if (list && !strcmp(name, "length")) {
    return zx_number(items.heap->length);
  }
  if (token_in(list ? "remove clear add" : "getData clearData setData", name)) {
    ZxValue pair[] = {items, args[1]};
    return zx_native_closure(r, transfer_action, pair, 2);
  }
  if (list) {
    return zx_void();
  }
  if (!strcmp(name, "types")) {
    ZxValue types = zx_array(r, NULL, 0);
    for (size_t i = 0; i < items.heap->length; i++) {
      push(r, types, field(r, items.heap->items[i], "type"));
    }
    return types;
  }
  if (count == 3 && token_in("dropEffect effectAllowed", name)) {
    zx_set(r, fields, args[1], args[2]);
  }
  return zx_get(r, fields, args[1]);
}

static ZxValue data_transfer(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  static const ZxClass list_class = {"DataTransferItemList", NULL, NULL},
                       transfer_class = {"DataTransfer", NULL, NULL};
  ZxValue captures[] = {zx_array(r, NULL, 0), zx_void()};
  ZxValue list = zx_userdata(r, &list_class, NULL,
                             zx_native_closure(r, transfer_access, captures, 2));
  ZxValue fields = captures[1] = zx_object(r, NULL, NULL, 0);
  put(r, fields, "items", list);
  put(r, fields, "files", zx_array(r, NULL, 0));
  put(r, fields, "dropEffect", zx_utf8(r, "none"));
  put(r, fields, "effectAllowed", zx_utf8(r, "none"));
  return zx_userdata(r, &transfer_class, NULL,
                     zx_native_closure(r, transfer_access, captures, 2));
}
