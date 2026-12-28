/* A read retains the original immutable Blob until its document task runs.
 * Aborting or starting another read invalidates the old callback by identity. */
enum {
  READER_STATE,
  READER_RESULT,
  READER_ERROR,
  READER_TASK,
  READER_HANDLERS,
  READER_SLOTS = READER_HANDLERS + 6
};

enum { READ_ABORT = READER_SLOTS, READ_TEXT, READ_BINARY, READ_URL, READ_BUFFER };

static const char *const reader_events[] = {"loadstart", "progress", "load",
                                            "abort",     "error",    "loadend"};

static ZxValue *reader_slots(ZxRuntime *r, ZxValue target) {
  ZxValue keys[] = {hidden_state(r, target),
                    host_state(r).heap->items[HOST_READER_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal FileReader invocation");
  }
  return state.heap->items;
}

static void reader_event(ZxRuntime *r, ZxValue reader, const char *type, int known,
                         size_t loaded, size_t total) {
  ZxValue init = own_fields(r);
  put(r, init, "lengthComputable", zx_boolean(known));
  put(r, init, "loaded", zx_number(loaded));
  put(r, init, "total", zx_number(total));
  dispatch_event(
      r, reader,
      make_event(r, event_class_named("ProgressEvent"), zx_utf8(r, type), init, 1));
}

enum { READER_UTF8, READER_WINDOWS, READER_LE, READER_BE, READER_BYTES };

static int reader_encoding(ZxRuntime *r, ZxValue label) {
  if (label.type == ZX_VOID) {
    return READER_UTF8;
  }
  char *s = zx_to_utf8(r, zx_text(r, label));
  char *name = s + strspn(s, " \t\n\r\f");
  size_t n = strlen(name);
  while (n && strchr(" \t\n\r\f", name[n - 1])) {
    name[--n] = 0;
  }
  int result = READER_UTF8;
  if (!strcasecmp(name, "utf-16le") || !strcasecmp(name, "utf-16") ||
      !strcasecmp(name, "unicode") || !strcasecmp(name, "ucs-2") ||
      !strcasecmp(name, "unicodefeff") || !strcasecmp(name, "csunicode") ||
      !strcasecmp(name, "iso-10646-ucs-2")) {
    result = READER_LE;
  } else if (!strcasecmp(name, "utf-16be") || !strcasecmp(name, "unicodefffe")) {
    result = READER_BE;
  } else if (encoding_label(name) == 2 || !strcasecmp(name, "ascii") ||
             !strcasecmp(name, "cp1252") || !strcasecmp(name, "iso8859-1") ||
             !strcasecmp(name, "latin-1")) {
    result = READER_WINDOWS;
  }
  free(s);
  return result;
}

static ZxValue reader_text(ZxRuntime *r, const BlobData *blob, int encoding) {
  const unsigned char *s = (const unsigned char *)blob->bytes;
  size_t n = blob->size;
  if (encoding != READER_BYTES) {
    if (n >= 3 && !memcmp(s, "\xef\xbb\xbf", 3)) {
      encoding = READER_UTF8;
      s += 3;
      n -= 3;
    } else if (n >= 2 &&
               ((s[0] == 255 && s[1] == 254) || (s[0] == 254 && s[1] == 255))) {
      encoding = s[0] == 255 ? READER_LE : READER_BE;
      s += 2;
      n -= 2;
    }
  }
  if (encoding == READER_UTF8) {
    return zx_utf8_bytes(r, (const char *)s, n);
  }
  if (n > SIZE_MAX / sizeof(uint16_t)) {
    zx_error("FileReader input too large");
  }
  uint16_t *units = malloc((n ? n : 1) * sizeof *units);
  if (!units) {
    zx_error("out of memory");
  }
  size_t out = 0;
  if (encoding == READER_LE || encoding == READER_BE) {
    for (size_t i = 0; i + 1 < n; i += 2) {
      unsigned u = encoding == READER_LE ? s[i] | s[i + 1] << 8 : s[i] << 8 | s[i + 1];
      if (out && units[out - 1] >= 0xd800 && units[out - 1] <= 0xdbff) {
        if (u >= 0xdc00 && u <= 0xdfff) {
          units[out++] = u;
          continue;
        }
        units[out - 1] = 0xfffd;
      }
      units[out++] = u >= 0xdc00 && u <= 0xdfff ? 0xfffd : u;
    }
    if (out && units[out - 1] >= 0xd800 && units[out - 1] <= 0xdbff) {
      units[out - 1] = 0xfffd;
    }
  } else {
    for (size_t i = 0; i < n; i++) {
      units[out++] = encoding == READER_BYTES ? s[i] : html_windows_1252(s[i]);
    }
  }
  ZxValue text = zx_string(r, units, out);
  free(units);
  return text;
}

static ZxValue reader_content(ZxRuntime *r, ZxValue source, int mode, int encoding) {
  BlobData *blob = zx_userdata_data(source, &blob_class);
  if (mode == READ_BUFFER) {
    return blob_content(r, source, BLOB_BUFFER);
  }
  if (mode == READ_URL) {
    ZxValue type = field(r, source, "type");
    if (type.type != ZX_STRING || !type.heap->length) {
      type = zx_utf8(r, "application/octet-stream");
    }
    ZxValue header = zx_join_strings(r, zx_utf8(r, "data:"), type);
    header = zx_join_strings(r, header, zx_utf8(r, ";base64,"));
    return zx_join_strings(r, header,
                           zx_view_base64(r, blob_content(r, source, BLOB_BYTES)));
  }
  return reader_text(r, blob, mode == READ_BINARY ? READER_BYTES : encoding);
}

static ZxValue reader_finish(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue *saved = fn.heap->items, reader = saved[0], source = saved[1],
          *slots = reader_slots(r, reader);
  if (!zx_same_value(fn, slots[READER_TASK])) {
    return zx_void();
  }
  BlobData *blob = zx_userdata_data(source, &blob_class);
  size_t n = blob->size;
  reader_event(r, reader, "loadstart", 1, 0, n);
  if (!zx_same_value(fn, slots[READER_TASK])) {
    return zx_void();
  }
  ZxValue result =
      reader_content(r, source, (int)saved[2].number, (int)saved[3].number);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  /* A final progress notification is issued after all bytes have arrived. */
  slots[READER_TASK] = zx_void();
  if (n) {
    reader_event(r, reader, "progress", 1, n, n);
  }
  slots[READER_RESULT] = result;
  slots[READER_STATE] = zx_number(2);
  r->roots = roots.parent;
  reader_event(r, reader, "load", 1, n, n);
  if (slots[READER_STATE].number != 1) {
    reader_event(r, reader, "loadend", 1, n, n);
  }
  return zx_void();
}

static ZxValue reader_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *call = args[1].heap->items, reader = call[0],
          *slots = reader_slots(r, reader);
  size_t argc = args[1].heap->length - 1;
  if (op < 0) {
    int key = -op;
    ZxValue v = argc ? handler_value(call[1]) : zx_null();
    slots[key] = v;
    place_handler(r, hidden_state(r, reader),
                  zx_utf8(r, reader_events[key - READER_HANDLERS]), v.type != ZX_NULL,
                  0);
    return zx_void();
  }
  if (op < READER_SLOTS) {
    return slots[op];
  }
  if (op == READ_ABORT) {
    if (slots[READER_TASK].type == ZX_FUNCTION) {
      slots[READER_TASK] = zx_void();
      slots[READER_STATE] = zx_number(2);
      slots[READER_ERROR] = dom_error(r, "AbortError", "The read was aborted.");
      put(r, slots[READER_ERROR], "code", zx_number(20));
      reader_event(r, reader, "abort", 0, 0, 0);
      if (slots[READER_STATE].number != 1) {
        reader_event(r, reader, "loadend", 0, 0, 0);
      }
    }
    return zx_void();
  }
  if (!argc || !zx_userdata_data(call[1], &blob_class)) {
    dom_exception(r, "TypeError", "Expected a Blob");
  }
  int encoding =
      op == READ_TEXT && argc > 1 ? reader_encoding(r, call[2]) : READER_UTF8;
  if (slots[READER_STATE].number == 1) {
    dom_exception_code(r, "InvalidStateError", 11, "A read is already in progress.");
  }
  ZxValue captures[] = {reader, call[1], zx_number(op), zx_number(encoding)};
  slots[READER_STATE] = zx_number(1);
  slots[READER_ERROR] = slots[READER_RESULT] = zx_null();
  slots[READER_TASK] = zx_native_closure(r, reader_finish, captures, 4);
  queue_task(r, slots[READER_TASK], zx_array(r, NULL, 0), 0, 0, 0);
  return zx_void();
}

static ZxValue reader_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "FileReader requires new");
}

static ZxValue construct_reader(ZxRuntime *r, ZxValue ctor) {
  ZxValue listeners = own_fields(r), state = zx_array(r, NULL, READER_SLOTS);
  for (int i = 0; i < READER_SLOTS; i++) {
    state.heap->items[i] = zx_null();
  }
  state.heap->items[READER_STATE] = zx_number(0);
  ZxValue keys[] = {listeners, host_state(r).heap->items[HOST_READER_KEY],
                    zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), keys, 4);
  return with_state(r, "FileReader", listeners, field(r, ctor, "prototype"));
}

static void reader_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue ctor = zx_native_closure(r, reader_constructor, NULL, 0);
  put(r, fields, "FileReader", ctor);
  give_prototype(r, ctor, zx_utf8(r, "FileReader"));
  ZxValue proto = field(r, ctor, "prototype");
  const char *constants[] = {"EMPTY", "LOADING", "DONE"};
  const char *props[] = {"readyState", "result", "error"};
  for (int i = 0; i < 3; i++) {
    webidl_getter(r, proto, props[i], reader_member, i);
    ZxValue desc = property_of(r, zx_number(i), 0, 1);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, proto, zx_utf8(r, constants[i]), desc);
    define_with(r, ctor, zx_utf8(r, constants[i]), desc);
  }
  const char *methods[] = {"abort", "readAsText", "readAsBinaryString", "readAsDataURL",
                           "readAsArrayBuffer"};
  for (int i = 0; i < 5; i++) {
    put(r, proto, methods[i],
        receiver_function(r, reader_member, zx_number(READ_ABORT + i), methods[i],
                          i != 0));
  }
  for (int i = 0; i < 6; i++) {
    char name[32], get[40], set[40];
    snprintf(name, sizeof name, "on%s", reader_events[i]);
    snprintf(get, sizeof get, "get %s", name);
    snprintf(set, sizeof set, "set %s", name);
    ZxValue desc = own_fields(r);
    put(r, desc, "get",
        receiver_function(r, reader_member, zx_number(READER_HANDLERS + i), get, 0));
    put(r, desc, "set",
        receiver_function(r, reader_member, zx_number(-READER_HANDLERS - i), set, 1));
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, name), desc);
  }
}
