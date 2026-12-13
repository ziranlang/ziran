// Give iterable-producing calls such as array.map separate key and value
// positions. Unspecified positions are inferred from the checked callback.
static Type *entry_context(Check *c, Node *arg, Type *key, Type *value) {
  if (arg->kind != N_CALL) {
    return NULL;
  }
  Node *pair = source_node(arg->source, N_TYPE_TUPLE, arg->start);
  pair->items = source_node(arg->source, N_TYPE_NAME, arg->start);
  pair->items->type = key ? key : primitive(c, TYPE_UNKNOWN);
  pair->items->next = source_node(arg->source, N_TYPE_NAME, arg->start);
  pair->items->next->type = value ? value : primitive(c, TYPE_UNKNOWN);
  Type *entries = primitive(c, ZX_ARRAY);
  entries->element = frontend_type(c->frontend, c->scope, pair);
  return entries;
}

static Type *collection_call(Check *c, Node *n, int id) {
  Frontend *f = c->frontend;
  Node *arg = n->items, *annotation = n->a->annotation;
  int map = id == ZX_BUILTIN_MAP || id == ZX_BUILTIN_WEAK_MAP;
  int weak = id == ZX_BUILTIN_WEAK_MAP || id == ZX_BUILTIN_WEAK_SET;
  int group = id == ZX_BUILTIN_MAP_GROUP_BY || id == ZX_BUILTIN_OBJECT_GROUP_BY;
  int ref = id == ZX_BUILTIN_WEAK_REF,
      registry = id == ZX_BUILTIN_FINALIZATION_REGISTRY;
  if (group ? ((n->flags & F_CONSTRUCT) || !arg || !arg->next || arg->next->next)
            : (!(n->flags & F_CONSTRUCT) || (arg && arg->next) ||
               ((ref || registry) && !arg))) {
    source_error(n->source, n->start,
                 "TS2554: invalid collection constructor arguments");
  }
  if (annotation && !group &&
      (map ? (!annotation->next || annotation->next->next)
           : annotation->next != NULL)) {
    source_error(n->source, n->start,
                 "TS2558: wrong number of collection type arguments");
  }
  Type *key = annotation ? frontend_type(f, c->scope, annotation) : NULL;
  Type *value = annotation && annotation->next
                    ? frontend_type(f, c->scope, annotation->next)
                    : NULL;
  if (group) {
    Type *item = frontend_from_element(f, check_expression(c, arg, NULL));
    if (!item) {
      source_error(arg->source, arg->start, "TS2345: expected an iterable");
    }
    Type *callback = primitive(c, ZX_FUNCTION);
    callback->arity = 2;
    callback->parameters = source_alloc(&f->arena, 2 * sizeof *callback->parameters);
    callback->parameters[0] = item;
    callback->parameters[1] = primitive(c, ZX_NUMBER);
    callback->result = key ? key : primitive(c, TYPE_UNKNOWN);
    Type *select = check_expression(c, arg->next, callback);
    require_type(arg->next, select, callback);
    Type *bucket = primitive(c, ZX_ARRAY);
    bucket->element = item;
    if (id == ZX_BUILTIN_OBJECT_GROUP_BY) {
      Type *keys = check_union(
          f, check_union(f, primitive(c, ZX_STRING), primitive(c, ZX_NUMBER)),
          primitive(c, TYPE_SYMBOL));
      require_type(arg->next, select->result, keys);
      Type *record = primitive(c, ZX_OBJECT);
      record->element = check_union(f, bucket, frontend_undefined(f));
      return record;
    }
    return frontend_collection(f, "Map", key ? key : widen(select->result), bucket);
  }
  if (registry) {
    Type *callback = primitive(c, ZX_FUNCTION);
    callback->arity = 1;
    callback->parameters = source_alloc(&f->arena, sizeof *callback->parameters);
    callback->parameters[0] = key ? key : primitive(c, TYPE_UNKNOWN);
    callback->result = primitive(c, ZX_VOID);
    require_type(arg, check_expression(c, arg, callback), callback);
  } else if (ref) {
    Type *target = check_expression(c, arg, key);
    require_type(arg, target, key);
    if (!key) {
      key = target;
    }
  } else if (arg && arg->kind != N_NULL) {
    Type *context = map ? entry_context(c, arg, key, value) : NULL;
    Type *source = check_expression(c, arg, context);
    Type *item = frontend_from_element(f, source);
    if (!item) {
      source_error(arg->source, arg->start, "TS2769: expected an iterable");
    }
    if (map && arg->kind == N_ARRAY) {
      Type *keys = NULL, *values = NULL;
      for (Node *pair = arg->items; pair; pair = pair->next) {
        if (pair->kind != N_ARRAY || argument_count(pair->items) != 2) {
          source_error(pair->source, pair->start, "TS2769: expected a key-value pair");
        }
        Type *k = widen(pair->items->type), *v = widen(pair->items->next->type);
        require_type(pair, k, key);
        require_type(pair, v, value);
        keys = check_union(f, keys, k);
        values = check_union(f, values, v);
      }
      if (!key) {
        key = keys;
      }
      if (!value) {
        value = values;
      }
    } else if (map) {
      Type *k = frontend_index_type(f, item, 0), *v = frontend_index_type(f, item, 1);
      if (!k || !v) {
        source_error(arg->source, arg->start, "TS2769: expected key-value pairs");
      }
      require_type(arg, k, key);
      require_type(arg, v, value);
      if (!key) {
        key = k;
      }
      if (!value) {
        value = v;
      }
    } else {
      require_type(arg, item, key);
      if (!key) {
        key = item;
      }
    }
  }
  if ((ref || weak) && key) {
    require_type(
        n, key,
        check_union(f, primitive(c, TYPE_NON_PRIMITIVE), primitive(c, TYPE_SYMBOL)));
  }
  return frontend_collection(f, n->a->text, key, value);
}
