/* The type and runtime use the same distinctions between mutable, readonly
 * and weak collections. Methods that return this share the receiver type. */
static Type *library_function(Frontend *f, Type *result, int required, Type *first,
                              Type *second, Type *third) {
  Type *fn = frontend_primitive(f, ZX_FUNCTION);
  /* An implicit method receiver affects dispatch, never the structural
   * signature. A mutable collection remains assignable to its readonly view. */
  fn->implicit_receiver = 1;
  fn->result = result;
  fn->required = required;
  fn->arity = third ? 3 : second ? 2 : first ? 1 : 0;
  if (fn->arity) {
    fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
    fn->parameters[0] = first;
    if (second) {
      fn->parameters[1] = second;
    }
    if (third) {
      fn->parameters[2] = third;
    }
  }
  return fn;
}

static int collection_id(const char *name) {
  static const char *const names[] = {"Map",     "Set",     "WeakMap",
                                      "WeakSet", "WeakRef", "FinalizationRegistry"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcmp(name, names[i])) {
      return ZX_BUILTIN_MAP + (int)i;
    }
  }
  if (!strcmp(name, "ReadonlyMap")) {
    return ZX_BUILTIN_MAP;
  }
  if (!strcmp(name, "ReadonlySet") || !strcmp(name, "ReadonlySetLike")) {
    return ZX_BUILTIN_SET;
  }
  return 0;
}

Type *frontend_collection(Frontend *f, const char *name, Type *key, Type *value) {
  int kind = collection_id(name);
  int map = kind == ZX_BUILTIN_MAP || kind == ZX_BUILTIN_WEAK_MAP;
  int weak = kind == ZX_BUILTIN_WEAK_MAP || kind == ZX_BUILTIN_WEAK_SET;
  int readonly = !strncmp(name, "Readonly", 8);
  Type *t = frontend_primitive(f, ZX_OBJECT),
       *boolean = frontend_primitive(f, ZX_BOOLEAN),
       *nothing = frontend_primitive(f, ZX_VOID),
       *object = frontend_union(f, frontend_primitive(f, TYPE_NON_PRIMITIVE),
                                frontend_primitive(f, TYPE_SYMBOL));
  t->name = name;
  if (!key) {
    key = weak || kind == ZX_BUILTIN_WEAK_REF ? object
                                              : frontend_primitive(f, TYPE_UNKNOWN);
  }
  if (!map) {
    value = key;
  }
  if (!value) {
    value = frontend_primitive(f, TYPE_UNKNOWN);
  }
  // Preserve the generic arguments for exported signatures. Walking the
  // methods structurally would recurse into the receiver of set/add/forEach.
  t->collection_arguments = source_alloc(&f->arena, 2 * sizeof(Type *));
  t->collection_arguments[0] = key;
  t->collection_arguments[1] = map ? value : NULL;
  if (kind == ZX_BUILTIN_WEAK_REF) {
    property(f, t, "deref",
             library_function(f, frontend_union(f, key, frontend_undefined(f)), 0, NULL,
                              NULL, NULL),
             0);
    return t;
  }
  if (kind == ZX_BUILTIN_FINALIZATION_REGISTRY) {
    property(f, t, "register", library_function(f, nothing, 2, object, value, object),
             0);
    property(f, t, "unregister", library_function(f, boolean, 1, object, NULL, NULL),
             0);
    return t;
  }
  property(f, t, "has", library_function(f, boolean, 1, key, NULL, NULL), 0);
  if (map) {
    property(f, t, "get",
             library_function(f, frontend_union(f, value, frontend_undefined(f)), 1,
                              key, NULL, NULL),
             0);
  }
  if (!readonly) {
    property(f, t, "delete", library_function(f, boolean, 1, key, NULL, NULL), 0);
    if (map) {
      property(f, t, "set", library_function(f, t, 2, key, value, NULL), 0);
      property(f, t, "getOrInsert", library_function(f, value, 2, key, value, NULL), 0);
      Type *create = library_function(f, value, 1, key, NULL, NULL);
      property(f, t, "getOrInsertComputed",
               library_function(f, value, 2, key, create, NULL), 0);
    } else {
      property(f, t, "add", library_function(f, t, 1, key, NULL, NULL), 0);
    }
  }
  if (weak) {
    return t;
  }
  Type *pair = array(f, frontend_union(f, key, value));
  property(f, pair, "0", key, 0);
  property(f, pair, "1", value, 0);
  t->result = map ? pair : value;
  property(f, t, "size", frontend_primitive(f, ZX_NUMBER), 0);
  property(f, t, "keys",
           library_function(f, frontend_iterator(f, key), 0, NULL, NULL, NULL), 0);
  if (!strcmp(name, "ReadonlySetLike")) {
    return t;
  }
  property(f, t, "values",
           library_function(f, frontend_iterator(f, value), 0, NULL, NULL, NULL), 0);
  property(f, t, "entries",
           library_function(f, frontend_iterator(f, pair), 0, NULL, NULL, NULL), 0);
  Type *callback = library_function(f, nothing, 3, value, key, t);
  property(f, t, "forEach",
           library_function(f, nothing, 1, callback,
                            frontend_primitive(f, TYPE_UNKNOWN), NULL),
           0);
  if (!readonly) {
    property(f, t, "clear", library_function(f, nothing, 0, NULL, NULL, NULL), 0);
  }
  if (!map) {
    Type *like = frontend_collection(f, "ReadonlySetLike", value, NULL);
    Type *out = readonly ? frontend_collection(f, "Set", value, NULL) : t;
    static const char *const names[] = {
        "union",          "difference", "intersection", "symmetricDifference",
        "isDisjointFrom", "isSubsetOf", "isSupersetOf"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
      property(f, t, names[i],
               library_function(f, i < 4 ? out : boolean, 1, like, NULL, NULL), 0);
    }
  }
  return t;
}
