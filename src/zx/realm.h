/* Realms share the heap, symbol registry and well-known symbols of their
 * agent. Build fresh intrinsic caches without invoking user code, then pin
 * each constructor's prototype explicitly before restoring the parent. */
static ZxValue initialize_realm(ZxRuntime *r, ZxValue *snapshot) {
  ZxValue parent[ZX_BUILTIN_COUNT + 1];
  memcpy(parent, r->builtins, sizeof r->builtins);
  parent[ZX_BUILTIN_COUNT] = r->prototypes;
  ZxRoots roots = {r->roots, parent, ZX_BUILTIN_COUNT + 1};
  r->roots = &roots;
  memset(r->builtins, 0, sizeof r->builtins);
  r->prototypes = zx_void();
  ZxValue global = zx_object(r, NULL, NULL, 0);
  ZxRoots child = {r->roots, &global, 1};
  r->roots = &child;
  const int method = PROP_WRITE | PROP_CONFIG;
  ZxValue object = intrinsic_prototype(r, zx_utf8(r, "Object"));
  object_info(r, global)->prototype = object;
  builtin_field(r, global, "globalThis", global, method);
  ZxValue proxy = zx_builtin(r, ZX_BUILTIN_PROXY);
  builtin_field(r, function_fields(r, proxy, 1), "revocable",
                zx_builtin(r, ZX_BUILTIN_REVOCABLE), method);
  builtin_field(r, global, "Proxy", proxy, method);
  for (size_t i = 0; i < sizeof constructors / sizeof *constructors; i++) {
    const char *label = constructors[i].name;
    ZxValue name = zx_utf8(r, label);
    ZxValue proto = intrinsic_prototype(r, name);
    ZxValue ctor = constructors[i].id == ZX_BUILTIN_PROMISE
                       ? known_prototype(r, "PromiseConstructor")
                       : zx_builtin(r, constructors[i].id);
    ZxValue fields = function_fields(r, ctor, 1);
    builtin_field(r, fields, "prototype", proto, 0);
    if (proto.type == ZX_OBJECT && !equal(proto, object)) {
      object_info(r, proto)->prototype =
          ZX_ERROR_CONSTRUCTOR(constructors[i].id) &&
                  constructors[i].id != ZX_BUILTIN_ERROR
              ? intrinsic_prototype(r, zx_utf8(r, "Error"))
              : object;
    } else if (proto.type == ZX_ARRAY) {
      proto.heap->array_prototype = object.heap;
      builtin_field(r, array_fields(r, proto, 1), "constructor", ctor, method);
    }
    builtin_field(r, global, label, ctor, method);
  }
  for (int i = 0; i < ZX_TA_COUNT; i++) {
    const char *label = i ? zx_view_names[i] : "Function";
    ZxValue proto = intrinsic_prototype(r, zx_utf8(r, label));
    if (i) {
      object_info(r, proto)->prototype = object;
    }
    builtin_field(r, global, label, read_field(r, proto, "constructor"), method);
  }
  ZxValue symbol = function_fields(r, zx_builtin(r, ZX_BUILTIN_SYMBOL), 1);
  static const char *const keys[] = {
      "asyncDispose", "asyncIterator", "dispose",  "hasInstance", "isConcatSpreadable",
      "iterator",     "match",         "matchAll", "metadata",    "replace",
      "search",       "species",       "split",    "toPrimitive", "toStringTag",
      "unscopables"};
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    builtin_field(r, symbol, keys[i], well_known_key(r, keys[i]), 0);
  }
  builtin_field(r, symbol, "for", zx_builtin(r, ZX_BUILTIN_SYMBOL_FOR), method);
  builtin_field(r, symbol, "keyFor", zx_builtin(r, ZX_BUILTIN_SYMBOL_KEY_FOR), method);
  builtin_field(r, function_fields(r, zx_builtin(r, ZX_BUILTIN_REGEXP), 1), "escape",
                zx_builtin(r, ZX_BUILTIN_REGEXP_ESCAPE), method);
  ZxValue array = function_fields(r, zx_builtin(r, ZX_BUILTIN_ARRAY), 1);
  builtin_field(r, array, "of", zx_builtin(r, ZX_BUILTIN_ARRAY_OF), method);
  builtin_field(r, array, "from", zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), method);
  builtin_field(r, global, "Iterator",
                intrinsic_prototype(r, zx_utf8(r, "IteratorConstructor")), method);
  builtin_field(r, global, "Reflect", intrinsic_prototype(r, zx_utf8(r, "Reflect")),
                method);
  builtin_field(r, global, "Math", intrinsic_prototype(r, zx_utf8(r, "Math")), method);
  builtin_field(r, global, "JSON", intrinsic_prototype(r, zx_utf8(r, "JSON")), method);
  builtin_field(r, global, "ShadowRealm",
                intrinsic_prototype(r, zx_utf8(r, "ShadowRealmConstructor")), method);
  if (snapshot) {
    memcpy(snapshot, r->builtins, sizeof r->builtins);
    snapshot[ZX_BUILTIN_COUNT] = r->prototypes;
  }
  r->prototypes = parent[ZX_BUILTIN_COUNT];
  memcpy(r->builtins, parent, sizeof r->builtins);
  r->roots = roots.parent;
  return global;
}

static ZxValue create_realm(ZxRuntime *r) {
  return initialize_realm(r, NULL);
}
