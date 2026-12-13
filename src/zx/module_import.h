/* ImportCall converts the specifier after both operands have been evaluated.
 * The document host and linked-image loader share this observable part. */
ZxValue zx_import_request(ZxRuntime *r, ZxValue specifier, ZxValue options, int *json) {
  ZxValue live[] = {zx_text(r, specifier), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (options.type != ZX_VOID) {
    if (!proxy_object(options)) {
      property_error(r, "invalid import options");
    }
    live[1] = read_field(r, options, "with");
    if (live[1].type != ZX_VOID) {
      if (!proxy_object(live[1])) {
        property_error(r, "invalid import attributes");
      }
      ZxValue entries = object_list(r, live[1], ZX_BUILTIN_OBJECT_ENTRIES);
      for (size_t i = 0; i < entries.heap->length; i++) {
        ZxValue *pair = entries.heap->items[i].heap->items;
        if (pair[1].type != ZX_STRING) {
          property_error(r, "import attribute values must be strings");
        }
        if (!json || entries.heap->length != 1 || !named(pair[0], "type") ||
            !named(pair[1], "json")) {
          property_error(r, "unsupported import attribute");
        }
        *json = 1;
      }
    }
  }
  r->roots = roots.parent;
  return live[0];
}

#ifndef ZX_NO_ASYNC
/* Module IDs use slash-separated paths relative to the image entry. Resolve
 * dot segments without consulting a filesystem or a browser global. */
static ZxValue module_path(ZxRuntime *r, ZxValue base, ZxValue request) {
  const uint16_t *s = request.heap->text;
  size_t n = request.heap->length;
  if (n < 2 || s[0] != '.' ||
      (s[1] != '/' && !(n >= 3 && s[1] == '.' && s[2] == '/'))) {
    return request;
  }
  size_t length = base.heap->length;
  while (length && base.heap->text[length - 1] != '/') {
    length--;
  }
  ZxValue out = heap(r, ZX_STRING, length + n);
  uint16_t *path = out.heap->text;
  if (length) {
    memcpy(path, base.heap->text, length * sizeof *path);
  }
  for (size_t i = 0; i < n;) {
    size_t start = i;
    while (i < n && s[i] != '/') {
      i++;
    }
    size_t size = i - start;
    if (size == 2 && s[start] == '.' && s[start + 1] == '.') {
      if (!length) {
        property_error(r, "import leaves the image root");
      }
      length--;
      while (length && path[length - 1] != '/') {
        length--;
      }
    } else if (size && !(size == 1 && s[start] == '.')) {
      memcpy(path + length, s + start, size * sizeof *path);
      length += size;
      if (i < n) {
        path[length++] = '/';
      }
    }
    i++;
  }
  out.heap->length = length;
  return out;
}

static ZxValue module_binding(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  return *zx_global(r, (uint32_t)fn.heap->items[0].number,
                    (uint32_t)fn.heap->items[1].number);
}

static ZxValue module_namespace(ZxRuntime *r, uint32_t index) {
  if (r->active_realm.type == ZX_VOID) {
    r->active_realm = heap(r, ZX_ARRAY, REALM_SIZE);
  }
  ZxValue *cache = &r->active_realm.heap->items[REALM_MODULES];
  if (cache->type == ZX_VOID) {
    *cache = heap(r, ZX_ARRAY, r->program.module_count);
  }
  ZxValue *slot = &cache->heap->items[index];
  if (slot->type != ZX_VOID) {
    return *slot;
  }
  ZxModule *module = &r->program.modules[index];
  ZxValue value = *slot = zx_object(r, NULL, NULL, 0);
  value.heap->builtin = ZX_NULL_PROTOTYPE;
  ZxValue *strings = r->program.strings;
  ZxValue order = heap(r, ZX_ARRAY, module->export_count);
  ZxRoots roots = {r->roots, &order, 1};
  r->roots = &roots;
  for (uint32_t i = 0; i < module->export_count; i++) {
    uint32_t j = i;
    ZxValue name = strings[module->exports[i].name];
    while (j) {
      uint32_t prev = (uint32_t)order.heap->items[j - 1].number;
      if (!zx_truth(zx_binary(r, 8, name, strings[module->exports[prev].name]))) {
        break;
      }
      order.heap->items[j] = order.heap->items[j - 1];
      j--;
    }
    order.heap->items[j] = zx_number(i);
  }
  for (uint32_t i = 0; i < module->export_count; i++) {
    ZxExport item = module->exports[(uint32_t)order.heap->items[i].number];
    if (named(strings[item.name], "[[evaluate]]")) {
      continue;
    }
    ZxValue binding[] = {zx_number(index), zx_number(item.slot)};
    ZxValue keys[] = {zx_utf8(r, "get"), zx_utf8(r, "enumerable")};
    ZxValue fields[] = {zx_native_closure(r, module_binding, binding, 2),
                        zx_boolean(1)};
    apply_descriptor(r, value, strings[item.name], zx_object(r, keys, fields, 2));
  }
  ZxValue key = zx_utf8(r, "value"), tag = zx_utf8(r, "Module");
  apply_descriptor(r, value, well_known_key(r, "toStringTag"),
                   zx_object(r, &key, &tag, 1));
  prevent_extensions(r, value);
  r->roots = roots.parent;
  return value;
}

static ZxValue linked_module(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  (void)n;
  ZxValue specifier = zx_import_request(r, args[1], args[2], NULL);
  ZxProgram *p = &r->program;
  ZxValue base = p->strings[p->modules[(uint32_t)args[0].number].id];
  ZxValue name = module_path(r, base, specifier);
  for (uint32_t i = 0; i < p->module_count; i++) {
    if (equal(name, p->strings[p->modules[i].id])) {
      return module_namespace(r, i);
    }
  }
  property_error(r, "module is not linked in this image");
  return zx_void();
}

static ZxValue import_call(ZxRuntime *r, const ZxValue *args, size_t n) {
  if (n != 3 || args[0].type != ZX_NUMBER ||
      !(args[0].number >= 0 && args[0].number < r->program.module_count) ||
      floor(args[0].number) != args[0].number) {
    zx_error("invalid dynamic import");
  }
  ZxValue document = r->builtins[ZX_BUILTIN_DOCUMENT];
  if (document.type == ZX_FUNCTION && document.heap->builtin == ZX_HEAP_NATIVE) {
    ZxValue doc = zx_call(r, document, NULL, 0);
    ZxValue window = read_field(r, doc, "defaultView");
    return zx_call(r, read_field(r, window, "import"), args + 1, 2);
  }
  ZxValue result, loader = zx_native_closure(r, linked_module, NULL, 0);
  int ok = zx_protected_call(r, loader, args, n, &result);
  ZxValue promise = zx_promise_new(r);
  return ok ? zx_promise_resolve(r, promise, result)
            : zx_promise_reject(r, promise, result);
}
#endif
