/* The item list and the MIME type list are live views of one ordered store. */
static ZxValue transfer_type(ZxRuntime *r, ZxValue value) {
  char *text = zx_to_utf8(r, zx_text(r, value));
  for (char *p = text; *p; p++) {
    *p = html_ascii_lower(*p);
  }
  ZxValue result = zx_utf8(r, !strcmp(text, "text")  ? "text/plain"
                              : !strcmp(text, "url") ? "text/uri-list"
                                                     : text);
  free(text);
  return result;
}

/* What a page may do with a transfer. One that a script made has no mode. That of a
 * drag loses its data after the event. */
enum { TRANSFER_CLOSED, TRANSFER_PROTECTED, TRANSFER_READ, TRANSFER_WRITE };

static int transfer_mode(ZxValue mode) {
  return mode.type == ZX_ARRAY ? (int)mode.heap->items[0].number : TRANSFER_WRITE;
}

/* Each store entry is a pair of MIME type and string or File. Neither the
 * indexed views nor the wrappers returned by add() expose the pair itself. */
static ZxValue item_string(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "missing callback");
  }
  if (args[0].type == ZX_FUNCTION && fn.heap->items[0].type == ZX_STRING &&
      transfer_mode(fn.heap->items[1]) >= TRANSFER_READ) {
    queue_task(r, args[0], zx_array(r, fn.heap->items, 1), 0, 0, 0);
  }
  return zx_void();
}

static ZxValue item_file(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return transfer_mode(fn.heap->items[1]) >= TRANSFER_READ ? fn.heap->items[0]
                                                           : zx_null();
}

static ZxValue transfer_item(ZxRuntime *r, ZxValue record, ZxValue fields,
                             ZxValue mode) {
  ZxValue item = zx_object(r, NULL, NULL, 0), value = record.heap->items[1];
  ZxValue text[] = {value, mode}, empty[] = {zx_null(), mode};
  ZxValue file[] = {value.type == ZX_STRING ? zx_null() : value, mode};
  link_parent(r, item, class_prototype(r, fields, "DataTransferItem"));
  define_hidden(r, item, "kind",
                zx_utf8(r, value.type == ZX_STRING ? "string" : "file"), 0);
  define_hidden(r, item, "type", record.heap->items[0], 0);
  put(r, item, "getAsString", zx_native_closure(r, item_string, text, 2));
  put(r, item, "getAsFile", zx_native_closure(r, item_file, file, 2));
  /* Synthetic transfers have no backing filesystem entry. */
  put(r, item, "webkitGetAsEntry", zx_native_closure(r, item_file, empty, 2));
  return item;
}

/* Filter by kind on each access, so retained FileLists and iterators are live. */
static ZxValue transfer_files(ZxValue items, double at) {
  size_t n = 0;
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue value = items.heap->items[i].heap->items[1];
    if (value.type != ZX_STRING && n++ == at) {
      return value;
    }
  }
  return at < 0 ? zx_number((double)n) : zx_void();
}

static ZxValue transfer_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue items = fn.heap->items[0], fields = fn.heap->items[2];
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!strcmp(op, "[symbol]")) {
    return zx_list_iterator(r, fn.heap->items[3], 0, 1);
  }
  int mode = transfer_mode(fn.heap->items[4]);
  if (mode != TRANSFER_WRITE) {
    if (!strcmp(op, "remove")) {
      dom_exception(r, "InvalidStateError", "the drag data store cannot change");
    }
    if (token_in("clear clearData setData setDragImage add", op)) {
      return !strcmp(op, "add") ? zx_null() : zx_void();
    }
    if (mode < TRANSFER_READ && !strcmp(op, "getData")) {
      return zx_utf8(r, "");
    }
    if (mode < TRANSFER_READ && !strcmp(op, "item")) {
      return zx_null();
    }
  }
  if (!strcmp(op, "clear")) {
    items.heap->length = 0;
    return zx_void();
  }
  if (!strcmp(op, "clearData") && (!count || args[0].type == ZX_VOID)) {
    size_t kept = 0;
    for (size_t i = 0; i < items.heap->length; i++) {
      ZxValue record = items.heap->items[i];
      if (record.heap->items[1].type != ZX_STRING) {
        items.heap->items[kept++] = record;
      }
    }
    items.heap->length = kept;
    return zx_void();
  }
  if (!count) {
    dom_exception(r, "TypeError", "missing transfer argument");
  }
  if (!strcmp(op, "item")) {
    ZxValue value = transfer_files(items, collection_index(r, args[0]));
    return value.type == ZX_VOID ? zx_null() : value;
  }
  if (!strcmp(op, "remove")) {
    remove_index(items, (size_t)collection_index(r, args[0]));
    return zx_void();
  }
  if (!strcmp(op, "setDragImage")) {
    Node *image = zx_userdata_data(args[0], &node_class);
    if (count < 3 || !image || image->html.type != HTML_ELEMENT) {
      dom_exception(r, "TypeError", "expected an element and its offset");
    }
    (void)webidl_uint32(r, args[1]);
    (void)webidl_uint32(r, args[2]);
    return zx_void(); /* No host draws what is being dragged. */
  }
  int add = !strcmp(op, "add");
  ZxValue pair[2];
  if (add && count == 1) {
    BlobData *blob = zx_userdata_data(args[0], &blob_class);
    if (!blob || !blob->file) {
      dom_exception(r, "TypeError", "expected a File");
    }
    pair[0] = field(r, args[0], "type");
    pair[1] = args[0];
  } else {
    if (!strcmp(op, "setData") && count < 2) {
      dom_exception(r, "TypeError", "missing string data");
    }
    pair[0] = add ? zx_text(r, args[1]) : transfer_type(r, args[0]);
    size_t index = 0;
    for (; index < items.heap->length; index++) {
      ZxValue *record = items.heap->items[index].heap->items;
      if (record[1].type == ZX_STRING && zx_same_value(record[0], pair[0])) {
        break;
      }
    }
    if (!strcmp(op, "getData")) {
      return index == items.heap->length ? zx_utf8(r, "")
                                         : items.heap->items[index].heap->items[1];
    }
    if (!strcmp(op, "clearData")) {
      remove_index(items, index);
      return zx_void();
    }
    if (add && index < items.heap->length) {
      dom_exception(r, "NotSupportedError", "duplicate type");
    }
    pair[1] = zx_text(r, args[add ? 0 : 1]);
    remove_index(items, index);
  }
  ZxValue record = zx_array(r, pair, 2);
  push(r, items, record);
  return add ? transfer_item(r, record, fields, fn.heap->items[4]) : zx_void();
}

static const ZxClass transfer_list_class = {"DataTransferItemList", NULL, NULL};
static const ZxClass file_list_class = {"FileList", NULL, NULL};
static const ZxClass transfer_class = {"DataTransfer", NULL, NULL};

static ZxValue transfer_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue items = fn.heap->items[0], fields = fn.heap->items[1], key = args[1];
  const ZxClass *cls = args[0].heap->userdata_class;
  ZxValue phase = fn.heap->items[3];
  int mode = transfer_mode(phase);
  int files = cls == &file_list_class, list = cls == &transfer_list_class;
  char name[64] = "";
  double index = key.type == ZX_NUMBER ? key.number : -1;
  if (key.type != ZX_NUMBER) {
    member_name(key, name);
    index = named_index(name);
  }
  if (count == 3) {
    /* The effects of a transfer that a script made stay as they are. */
    if (phase.type == ZX_ARRAY && token_in("dropEffect effectAllowed", name)) {
      char value[32] = "";
      if (args[2].type == ZX_STRING && args[2].heap->length < sizeof value) {
        member_name(args[2], value);
      }
      int effect = !strcmp(name, "dropEffect");
      if (*value && (effect || mode == TRANSFER_WRITE) &&
          token_in(effect ? "none copy link move"
                          : "none copy copyLink copyMove link linkMove move all "
                            "uninitialized",
                   value)) {
        zx_set(r, fn.heap->items[2], key, args[2]);
      }
      return zx_void();
    }
    if (!list && !files &&
        !token_in("dropEffect effectAllowed files items types", name)) {
      zx_set(r, fn.heap->items[2], key, args[2]);
    }
    return zx_void();
  }
  if (mode == TRANSFER_CLOSED || (files && mode < TRANSFER_READ)) {
    if ((files || list) && index >= 0) {
      return zx_void();
    }
    if ((files || list) && !strcmp(name, "length")) {
      return zx_number(0);
    }
    if (!strcmp(name, "types")) {
      return frozen_list(r, zx_array(r, NULL, 0));
    }
  }
  if ((list || files) && index >= 0) {
    if (files) {
      return transfer_files(items, index);
    }
    return index < items.heap->length && index == trunc(index)
               ? transfer_item(r, items.heap->items[(size_t)index], fields, phase)
               : zx_void();
  }
  if ((files || list) && !strcmp(name, "length")) {
    return files ? transfer_files(items, -1) : zx_number(items.heap->length);
  }
  if (token_in(files  ? "item"
               : list ? "remove clear add"
                      : "getData clearData setData setDragImage",
               name) ||
      ((list || files) && zx_is_symbol(key) &&
       zx_same_value(key, well_known(r, "iterator")))) {
    ZxValue data[] = {items, key, fields, args[0], phase};
    return zx_native_closure(r, transfer_action, data, 5);
  }
  if (list || files) {
    return zx_void();
  }
  if (!strcmp(name, "items")) {
    ZxValue view = zx_userdata(r, &transfer_list_class, NULL, fn);
    link_parent(r, view, class_prototype(r, fields, "DataTransferItemList"));
    return view;
  }
  if (!strcmp(name, "types")) {
    ZxValue types = zx_array(r, NULL, 0);
    int has_files = 0;
    for (size_t i = 0; i < items.heap->length; i++) {
      ZxValue *record = items.heap->items[i].heap->items;
      if (record[1].type == ZX_STRING) {
        push(r, types, record[0]);
      } else {
        has_files = 1;
      }
    }
    if (has_files) {
      push(r, types, zx_utf8(r, "Files"));
    }
    return frozen_list(r, types);
  }
  return zx_get(r, fn.heap->items[2], key);
}

static ZxValue transfer_new(ZxRuntime *r, ZxValue fields, ZxValue items, ZxValue mode) {
  ZxValue own = own_fields(r);
  ZxValue captures[] = {items, fields, own, mode};
  ZxValue access = zx_native_closure(r, transfer_access, captures, 4);
  ZxValue files = zx_userdata(r, &file_list_class, NULL, access);
  link_parent(r, files, class_prototype(r, fields, "FileList"));
  put(r, own, "files", files);
  put(r, own, "dropEffect", zx_utf8(r, "none"));
  put(r, own, "effectAllowed", zx_utf8(r, "none"));
  ZxValue transfer = zx_userdata(r, &transfer_class, NULL, access);
  link_parent(r, transfer, class_prototype(r, fields, "DataTransfer"));
  return transfer;
}

static ZxValue data_transfer(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  return transfer_new(r, fn.heap->items[0], zx_array(r, NULL, 0), zx_void());
}
