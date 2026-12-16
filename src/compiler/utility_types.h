/* Utility types operate on resolved members. Never change the source type, which
 * may already be shared by a different instantiation or an imported alias. */
static Type *utility_select(Frontend *f, Node *use, Type *value, Type *constraint) {
  if (value->kind == TYPE_UNION) {
    return frontend_union(f, utility_select(f, use, value->element, constraint),
                          utility_select(f, use, value->result, constraint));
  }
  if (constraint) {
    if (value->kind == TYPE_ANY && constraint->kind != TYPE_ANY &&
        constraint->kind != TYPE_UNKNOWN) {
      return value;
    }
    /* An unresolved Extract still guarantees its filter. Keep the
     * parameter identity so the narrowed value can also flow back to T. */
    if (!strcmp(use->text, "Extract") && value->syntax &&
        value->syntax->kind == N_TYPE_PARAMETER && value->element &&
        !check_assignable(value, constraint, 0)) {
      Type *bound = value->element->kind == TYPE_UNKNOWN
                        ? constraint
                        : intersect_types(f, value->element, constraint, 0);
      if (bound->kind == TYPE_NEVER) {
        return NULL;
      }
      Type *view = frontend_primitive(f, value->kind);
      *view = *value;
      view->element = bound;
      return view;
    }
    int matches = check_assignable(value, constraint, 0) != 0;
    return matches == !strcmp(use->text, "Extract") ? value : NULL;
  }
  if (!strcmp(use->text, "NonNullable")) {
    return value->kind == ZX_NULL || value->kind == ZX_VOID ? NULL : value;
  }
  if (value->kind == TYPE_ANY || value->kind == TYPE_NEVER) {
    return value;
  }
  if (value->kind != ZX_FUNCTION) {
    source_error(use->source, use->start,
                 "TS2344: ReturnType requires a callable type");
  }
  return value->result;
}

static int utility_key(Type *keys, const char *name, int kind) {
  if (keys->kind == TYPE_UNION) {
    return utility_key(keys->element, name, kind) ||
           utility_key(keys->result, name, kind);
  }
  if (keys->kind == TYPE_LITERAL) {
    return name && !strcmp(keys->name, name);
  }
  return keys->kind == TYPE_ANY || keys->kind == kind;
}

/* In a generic declaration keyof T is symbolic. Extract and Exclude
 * can only narrow that key set, even if the filter is still unknown.
 * A concrete application resolves the copied syntax with its own keys. */
static int dependent_keys(Node *key, Type *object) {
  while (key && key->kind == N_TYPE_NAME && key->items &&
         (!strcmp(key->text, "Exclude") || !strcmp(key->text, "Extract"))) {
    key = key->items;
  }
  Type *bound = key ? key->type : NULL;
  if (bound && bound->syntax && bound->syntax->kind == N_TYPE_PARAMETER) {
    bound = bound->element;
  }
  return bound && bound->syntax && bound->syntax->kind == N_TYPE_KEYOF &&
         bound->syntax->a->type == object;
}

static int pick_keys(Frontend *f, Type *object, Type *keys, Type *out) {
  if (keys->kind == TYPE_UNION) {
    int left = pick_keys(f, object, keys->element, out);
    int right = pick_keys(f, object, keys->result, out);
    return left && right;
  }
  if (keys->kind == TYPE_NEVER) {
    return 1;
  }
  if (keys->kind == TYPE_LITERAL) {
    for (Symbol *p = object->properties; p; p = p->next) {
      if (!strcmp(p->name, keys->name)) {
        property(f, out, p->name, p->type, p->optional)->declaration = p->declaration;
        return 1;
      }
    }
    Type *value = check_property(f, object, keys->name);
    if (value) {
      property(f, out, keys->name, value, 0);
      return 1;
    }
  } else if (keys->kind == ZX_STRING && object->element) {
    out->element = object->element;
    out->readonly_string_index = object->readonly_string_index;
    return 1;
  } else if (keys->kind == ZX_NUMBER && (object->number_index || object->element)) {
    out->number_index = object->number_index ? object->number_index : object->element;
    out->readonly_number_index = object->number_index ? object->readonly_number_index
                                                      : object->readonly_string_index;
    return 1;
  } else if (keys->kind == TYPE_SYMBOL && object->symbol_index) {
    out->symbol_index = object->symbol_index;
    out->readonly_symbol_index = object->readonly_symbol_index;
    return 1;
  }
  return 0;
}

static Type *utility_members(Frontend *f, Node *use, Type *base, Type *keys) {
  int partial = !strcmp(use->text, "Partial"),
      required = !strcmp(use->text, "Required"),
      readonly = !strcmp(use->text, "Readonly");
  if (base->kind == TYPE_UNION && (partial || required || readonly)) {
    return frontend_union(f, utility_members(f, use, base->element, NULL),
                          utility_members(f, use, base->result, NULL));
  }
  if ((partial || required || readonly) && base->syntax &&
      base->syntax->kind == N_TYPE_PARAMETER) {
    Type *view = frontend_primitive(f, base->kind);
    *view = *base;
    if (readonly) {
      view->mapped_readonly = use;
    } else {
      view->mapped_presence = use;
    }
    view->element = utility_members(f, use, base->element, NULL);
    return view;
  }
  if ((partial || required || readonly) && base->kind != ZX_OBJECT &&
      base->kind != ZX_ARRAY) {
    return base;
  }
  Type *out = frontend_primitive(f, ZX_OBJECT);
  if (readonly) {
    /* A shallow mapped view retains tuple slots and array element types.
     * Clone declarations so that writes through the original remain legal. */
    *out = *base;
    out->properties = NULL;
    out->readonly_array |= base->kind == ZX_ARRAY;
    out->readonly_number_index |= base->number_index != NULL;
    out->readonly_string_index |= base->kind == ZX_OBJECT && base->element != NULL;
    out->readonly_symbol_index |= base->symbol_index != NULL;
    for (Symbol *p = base->properties; p; p = p->next) {
      Node *decl = source_node(use->source, N_PROPERTY, use->start);
      if (p->declaration) {
        *decl = *p->declaration;
      }
      decl->flags |= F_READONLY;
      property(f, out, p->name, p->type, p->optional)->declaration = decl;
    }
    return out;
  }
  if (!strcmp(use->text, "Pick")) {
    if (base->syntax && base->syntax->kind == N_TYPE_PARAMETER) {
      if (dependent_keys(use->items->next, base)) {
        out->syntax = use;
        return out;
      }
      /* The element of a type parameter is its constraint, not a string
       * index signature. Only its declared members can justify other keys. */
      base = base->element;
    }
    if (!pick_keys(f, base, keys, out)) {
      Node *arg = use->items->next;
      source_diagnostic(arg->source, arg->start,
                        "TS2344: Key type does not satisfy the constraint of Pick.");
    }
    return out;
  }
  if (base->kind == ZX_ARRAY && !keys) {
    out->kind = ZX_ARRAY;
    out->readonly_array = base->readonly_array;
  }
  if (!keys || !utility_key(keys, NULL, ZX_STRING)) {
    out->element = base->element;
    out->readonly_string_index = base->readonly_string_index;
    out->present_element = base->present_element;
    if (partial && out->element && !out->present_element) {
      out->present_element = out->element;
      out->element = frontend_union(f, out->element, frontend_undefined(f));
    } else if (required && out->present_element) {
      out->element = out->present_element;
      out->present_element = NULL;
    }
  }
  if (!keys || !utility_key(keys, NULL, ZX_NUMBER)) {
    out->number_index = base->number_index;
    out->readonly_number_index = base->readonly_number_index;
  }
  if (!keys || !utility_key(keys, NULL, TYPE_SYMBOL)) {
    out->symbol_index = base->symbol_index;
    out->readonly_symbol_index = base->readonly_symbol_index;
  }
  for (Symbol *p = base->properties; p; p = p->next) {
    if (keys && utility_key(keys, p->name, ZX_STRING)) {
      continue;
    }
    Type *value = p->type;
    if (required && p->optional) {
      value = check_without(f, value, ZX_VOID);
      if (!value) {
        value = frontend_primitive(f, TYPE_NEVER);
      }
    }
    property(f, out, p->name, value, partial || (p->optional && !required))
        ->declaration = p->declaration;
  }
  return out;
}

static Type *utility_type(Frontend *f, Scope *scope, Node *use) {
  const char *name = use->text;
  int pair = !strcmp(name, "Pick") || !strcmp(name, "Omit") ||
             !strcmp(name, "Extract") || !strcmp(name, "Exclude");
  if (!pair && strcmp(name, "Partial") && strcmp(name, "Required") &&
      strcmp(name, "Readonly") && strcmp(name, "NonNullable") &&
      strcmp(name, "ReturnType") && strcmp(name, "Awaited")) {
    return NULL;
  }
  Node *args = use->items;
  if (!args || (pair ? !args->next || args->next->next : args->next != NULL)) {
    source_error(use->source, use->start, "TS2314: %s requires %d type argument(s)",
                 name, 1 + pair);
  }
  Type *base = frontend_type(f, scope, args);
  Type *keys = pair ? frontend_type(f, scope, args->next) : NULL;
  if (!strcmp(name, "Awaited")) {
    return frontend_awaited(f, base);
  }
  if (!strcmp(name, "Extract") || !strcmp(name, "Exclude") ||
      !strcmp(name, "NonNullable") || !strcmp(name, "ReturnType")) {
    Type *result = utility_select(f, use, base, keys);
    if (result && base->syntax && base->syntax->kind == N_TYPE_KEYOF &&
        !strcmp(name, "Extract") && keys && keys->kind == ZX_STRING &&
        result->kind == ZX_STRING) {
      Type *filtered = frontend_primitive(f, ZX_STRING);
      filtered->syntax = base->syntax;
      return filtered;
    }
    return result ? result : frontend_primitive(f, TYPE_NEVER);
  }
  return utility_members(f, use, base, keys);
}
