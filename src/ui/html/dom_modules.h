/* Each active Window owns its import map and module namespace cache. The
 * compiler resolves lexical bindings, the document host resolves URLs. */
static int register_import_map(ZxRuntime *r, Node *doc, ZxValue text) {
  ZxValue parsed = zx_json_parse(r, text, 1);
  ZxValue map = field(r, parsed, "value");
  if (!zx_truth(field(r, parsed, "ok")) || map.type != ZX_OBJECT) {
    return 0;
  }
  ZxValue items = field(r, map, "imports");
  if (items.type == ZX_VOID) {
    return 1;
  }
  if (items.type != ZX_OBJECT) {
    return 0;
  }
  ZxValue imports = doc->window.heap->items[0].heap->items[4];
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue key = items.heap->keys[i], value = items.heap->items[i];
    if (key.heap->length && zx_get(r, imports, key).type == ZX_VOID) {
      zx_set(r, imports, key, value.type == ZX_STRING ? value : zx_null());
    }
  }
  return 1;
}

static int run_document_module(ZxRuntime *r, Node *doc, ZxValue address, ZxValue source,
                               ZxValue *result) {
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  ZxValue meta = zx_object(r, NULL, NULL, 0);
  ZxValue exports = zx_object(r, NULL, NULL, 0);
  ZxValue saved[] = {field(r, fields, "import.meta"),
                     field(r, fields, "[[ModuleExports]]"), fields};
  ZxRoots roots = {r->roots, saved, 3};
  r->roots = &roots;
  put(r, meta, "url", address);
  put(r, fields, "import.meta", meta);
  put(r, fields, "[[ModuleExports]]", exports);
  int ok = run_window_script(r, doc->window, source, 1, result);
  put(r, fields, "import.meta", saved[0]);
  put(r, fields, "[[ModuleExports]]", saved[1]);
  r->roots = roots.parent;
  if (ok) {
    *result = exports;
  }
  return ok;
}

static ZxValue module_load(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  if (!count || args[0].type != ZX_STRING) {
    dom_exception(r, "TypeError", "expected a module specifier");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue mapped = zx_get(r, fn.heap->items[1], args[0]);
  ZxValue address = mapped.type == ZX_VOID ? args[0] : mapped;
  if (address.type != ZX_STRING) {
    dom_exception(r, "TypeError", "unmapped module specifier");
  }
  int json = 0;
  if (count > 1 && args[1].type == ZX_OBJECT) {
    ZxValue attributes = field(r, args[1], "with");
    if (attributes.type == ZX_OBJECT && attributes.heap->length) {
      ZxValue type = field(r, attributes, "type");
      char *name = type.type == ZX_STRING ? zx_to_utf8(r, type) : NULL;
      json = name && !strcmp(name, "json") && attributes.heap->length == 1;
      free(name);
      if (!json) {
        dom_exception(r, "TypeError", "unsupported import attribute");
      }
    }
  }
  ZxValue cache = fn.heap->items[json ? 3 : 2];
  ZxValue result = zx_get(r, cache, address);
  if (result.type == ZX_OBJECT) {
    return result;
  }
  if (result.type == ZX_NULL) {
    dom_exception(r, "TypeError", "cyclic module dependency");
  }
  if (json) {
    char *url = zx_to_utf8(r, address);
    HttpResponse response = {0};
    int ok = !strncasecmp(url, "data:application/json", 21) &&
             (url[21] == ',' || url[21] == ';') && http_request(&response, url, NULL);
    free(url);
    ZxValue text =
        ok ? zx_utf8_bytes(r, response.body.data, response.body.size) : zx_void();
    http_dispose(&response);
    if (!ok) {
      dom_exception(r, "TypeError", "expected a JSON module");
    }
    ZxValue parsed = zx_json_parse(r, text, 1);
    if (!zx_truth(field(r, parsed, "ok"))) {
      dom_exception(r, "SyntaxError", "invalid JSON module");
    }
    result = zx_object(r, NULL, NULL, 0);
    put(r, result, "default", field(r, parsed, "value"));
  } else {
    ZxValue source = script_source(r, address);
    if (source.type != ZX_STRING) {
      dom_exception(r, "TypeError", "cannot load JavaScript module");
    }
    zx_set(r, cache, address, zx_null());
    if (!run_document_module(r, doc, address, source, &result)) {
      zx_set(r, cache, address, zx_void());
      zx_throw(r, result);
    }
  }
  zx_set(r, cache, address, result);
  return result;
}

static ZxValue dynamic_import(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  ZxValue value;
  int ok = zx_protected_call(r, fn.heap->items[0], args, count, &value);
  ZxValue promise = zx_promise_new(r);
  return ok ? zx_promise_resolve(r, promise, value)
            : zx_promise_reject(r, promise, value);
}

static void module_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  ZxValue imports = doc->window.heap->items[0].heap->items[4];
  ZxValue state[] = {doc->self, imports, zx_object(r, NULL, NULL, 0),
                     zx_object(r, NULL, NULL, 0)};
  ZxValue loader = zx_native_closure(r, module_load, state, 4);
  put(r, fields, "[[ImportSync]]", loader);
  put(r, fields, "import", zx_native_closure(r, dynamic_import, &loader, 1));
}
