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

static void pick_keys(Frontend *f, Node *use, Type *object, Type *keys, Type *out) {
  if (keys->kind == TYPE_UNION) {
    pick_keys(f, use, object, keys->element, out);
    pick_keys(f, use, object, keys->result, out);
    return;
  }
  if (keys->kind == TYPE_NEVER) {
    return;
  }
  if (keys->kind == TYPE_LITERAL) {
    for (Symbol *p = object->properties; p; p = p->next) {
      if (!strcmp(p->name, keys->name)) {
        property(f, out, p->name, p->type, p->optional)->declaration = p->declaration;
        return;
      }
    }
    Type *value = check_property(f, object, keys->name);
    if (value) {
      property(f, out, keys->name, value, 0);
      return;
    }
  } else if (keys->kind == ZX_STRING && object->element) {
    out->element = object->element;
    out->readonly_string_index = object->readonly_string_index;
    return;
  } else if (keys->kind == ZX_NUMBER && (object->number_index || object->element)) {
    out->number_index = object->number_index ? object->number_index : object->element;
    out->readonly_number_index = object->number_index ? object->readonly_number_index
                                                      : object->readonly_string_index;
    return;
  } else if (keys->kind == TYPE_SYMBOL && object->symbol_index) {
    out->symbol_index = object->symbol_index;
    out->readonly_symbol_index = object->readonly_symbol_index;
    return;
  }
  source_error(use->source, use->start, "TS2344: invalid Pick key %s",
               keys->name ? keys->name : "type");
}

static Type *utility_members(Frontend *f, Node *use, Type *base, Type *keys) {
  int partial = !strcmp(use->text, "Partial"),
      required = !strcmp(use->text, "Required");
  if (base->kind == TYPE_UNION && (partial || required)) {
    return frontend_union(f, utility_members(f, use, base->element, NULL),
                          utility_members(f, use, base->result, NULL));
  }
  if ((partial || required) && base->kind != ZX_OBJECT && base->kind != ZX_ARRAY) {
    return base;
  }
  Type *out = frontend_primitive(f, ZX_OBJECT);
  if (!strcmp(use->text, "Pick")) {
    pick_keys(f, use, base, keys, out);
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
      strcmp(name, "NonNullable") && strcmp(name, "ReturnType") &&
      strcmp(name, "Awaited")) {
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
    return result ? result : frontend_primitive(f, TYPE_NEVER);
  }
  return utility_members(f, use, base, keys);
}
