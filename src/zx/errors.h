/* The error brand is separate from 'name', which is a writable property.
 * Keep the constructor order in sync with the builtin ABI. */
#define ZX_ERROR_NAME(id, name) #name,
static const char *const error_names[] = {ZX_ERROR_CLASSES(ZX_ERROR_NAME)};
#undef ZX_ERROR_NAME

static int error_kind(ZxValue value) {
  int id = value.type == ZX_OBJECT ? value.heap->builtin : 0;
  return ZX_ERROR_CONSTRUCTOR(id) ? id : 0;
}

static ZxValue error_text(ZxRuntime *r, ZxValue error) {
  ZxValue name = zx_get(r, error, zx_utf8(r, "name"));
  ZxValue message = zx_get(r, error, zx_utf8(r, "message"));
  name = name.type == ZX_VOID ? zx_utf8(r, "Error") : zx_text(r, name);
  message = message.type == ZX_VOID ? zx_utf8(r, "") : zx_text(r, message);
  if (!name.heap->length) {
    return message;
  }
  if (!message.heap->length) {
    return name;
  }
  return zx_binary(r, 0, zx_binary(r, 0, name, zx_utf8(r, ": ")), message);
}

static ZxValue error_string_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)args;
  (void)count;
  return error_text(r, fn.heap->items[0]);
}

static ZxValue error_stack(ZxRuntime *r, ZxValue error) {
  ZxValue text = error_text(r, error);
  unsigned depth = 0;
  for (ZxFrame *frame = r->frame; frame && depth < 32; frame = frame->parent, depth++) {
    char where[512];
    if (!zx_location(r, depth, where, sizeof where)) {
      continue;
    }
    size_t n = strlen(where);
    if (n && where[n - 1] == ':') {
      where[n - 1] = 0;
    }
    ZxFunction *f = &r->program.functions[frame->closure.heap->function];
    ZxValue name = r->program.strings[f->name];
    text = zx_binary(r, 0, text, zx_utf8(r, "\n    at "));
    text = zx_binary(r, 0, text, name);
    text = zx_binary(r, 0, text, zx_utf8(r, " ("));
    text = zx_binary(r, 0, text, zx_utf8(r, where));
    text = zx_binary(r, 0, text, zx_utf8(r, ")"));
  }
  return text;
}

static ZxValue error_new(ZxRuntime *r, int id, const ZxValue *args, size_t count) {
  size_t index = id == ZX_BUILTIN_AGGREGATE_ERROR    ? 1
                 : id == ZX_BUILTIN_SUPPRESSED_ERROR ? 2
                                                     : 0;
  ZxValue errors = zx_void();
  if (id == ZX_BUILTIN_AGGREGATE_ERROR) {
    ZxValue iterable = count ? args[0] : zx_void();
    errors = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &iterable, 1);
  }
  ZxValue result = zx_object(r, NULL, NULL, 0);
  result.heap->builtin = id;
  zx_set(r, result, zx_utf8(r, "name"), zx_utf8(r, error_names[id - ZX_BUILTIN_ERROR]));
  ZxValue message = count > index && args[index].type != ZX_VOID
                        ? zx_text(r, args[index])
                        : zx_utf8(r, "");
  zx_set(r, result, zx_utf8(r, "message"), message);
  if (id == ZX_BUILTIN_SUPPRESSED_ERROR) {
    zx_set(r, result, zx_utf8(r, "error"), count ? args[0] : zx_void());
    zx_set(r, result, zx_utf8(r, "suppressed"), count > 1 ? args[1] : zx_void());
  } else if (count > index + 1 && args[index + 1].type == ZX_OBJECT) {
    ZxValue key = zx_utf8(r, "cause");
    if (zx_has(r, args[index + 1], key)) {
      zx_set(r, result, key, zx_get(r, args[index + 1], key));
    }
  }
  if (id == ZX_BUILTIN_AGGREGATE_ERROR) {
    zx_set(r, result, zx_utf8(r, "errors"), errors);
  }
  zx_set(r, result, zx_utf8(r, "stack"), error_stack(r, result));
  return result;
}
