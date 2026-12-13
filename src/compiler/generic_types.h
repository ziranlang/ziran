void frontend_declare_type_parameters(Frontend *f, Scope *scope, Node *n) {
  for (Node *param = n->type_parameters; param; param = param->next) {
    Symbol *previous = frontend_find(scope, param->text, 1);
    if (previous && previous->scope == scope && previous->declaration == param) {
      continue;
    }
    Type *type = frontend_primitive(f, TYPE_UNKNOWN);
    type->syntax = param;
    type->element = frontend_type(f, scope, param->annotation);
    frontend_declare(f, scope, param->text, param, 1)->type = type;
  }
}

/* A use of a generic declaration has its own type environment. Resolve fresh
 * syntax so the first application's cached types cannot leak into later uses. */
static void bind_type_argument(Frontend *f, Scope *scope, Node *param, Type *value,
                               Node *use) {
  Type *bound = param->annotation
                    ? frontend_type(f, scope, copy_type_syntax(f, param->annotation))
                    : NULL;
  if (!value && param->a) {
    value = frontend_type(f, scope, copy_type_syntax(f, param->a));
  }
  if (!value) {
    source_error(use->source, use->start, "TS2314: missing type argument for %s",
                 param->text);
  }
  if (bound && !check_assignable(value, bound, 0)) {
    source_error(use->source, use->start,
                 "TS2344: type argument violates the constraint on %s", param->text);
  }
  frontend_declare(f, scope, param->text, param, 1)->type = value;
}

static Type *instantiate_alias(Frontend *f, Scope *scope, Symbol *s, Node *use) {
  Node *decl = s->declaration;
  Scope *local = frontend_scope(f, s->scope, decl);
  Node *arg = use->items;
  for (Node *param = decl->type_parameters; param; param = param->next) {
    bind_type_argument(f, local, param, arg ? frontend_type(f, scope, arg) : NULL, use);
    if (arg) {
      arg = arg->next;
    }
  }
  if (arg) {
    source_error(use->source, use->start, "TS2314: too many type arguments");
  }
  if (s->checking) {
    source_error(use->source, use->start, "TS2589: recursive generic instantiation");
  }
  s->checking = 1;
  Type *result = frontend_type(f, local, copy_type_syntax(f, decl->annotation));
  if (decl->kind == N_INTERFACE && decl->a) {
    Type *base = frontend_type(f, local, copy_type_syntax(f, decl->a));
    result = intersect_types(f, base, result, 0);
  }
  s->checking = 0;
  return result;
}

static int match_constraint(Frontend *f, Scope *scope, Node *pattern, Type *value) {
  if (pattern->kind == N_TYPE_INFER) {
    frontend_declare(f, scope, pattern->text, pattern, 1)->type = value;
    return 1;
  }
  if (pattern->kind == N_TYPE_ARRAY) {
    return value->kind == ZX_ARRAY &&
           match_constraint(f, scope, pattern->a, value->element);
  }
  return check_assignable(value, frontend_type(f, scope, pattern), 0);
}

static Type *infer_argument(Frontend *f, Node *pattern, const char *param,
                            Type *value) {
  if (!pattern || !value) {
    return NULL;
  }
  if (pattern->kind == N_TYPE_UNION) {
    // A structured alternative such as () => T provides more information
    // than matching the entire initializer against a bare T.
    Node *first = pattern->a, *second = pattern->b;
    if (first->kind == N_TYPE_NAME && !strcmp(first->text, param)) {
      first = pattern->b;
      second = pattern->a;
    }
    Type *candidate = infer_argument(f, first, param, value);
    return candidate ? candidate : infer_argument(f, second, param, value);
  }
  if (pattern->kind == N_TYPE_FUNCTION && value->kind == ZX_FUNCTION) {
    return infer_argument(f, pattern->a, param, value->result);
  }
  if (pattern->kind == N_TYPE_NAME && value->kind == TYPE_PROMISE &&
      !strcmp(pattern->text, "Promise")) {
    return infer_argument(f, pattern->items, param, value->element);
  }
  // An array union, including arrays from distinct JSON records, contributes
  // the element types of every alternative to the callback signature.
  if (pattern->kind == N_TYPE_ARRAY ||
      (pattern->kind == N_TYPE_NAME && pattern->items &&
       (!strcmp(pattern->text, "Array") || !strcmp(pattern->text, "ReadonlyArray")))) {
    return infer_argument(f,
                          pattern->kind == N_TYPE_ARRAY ? pattern->a : pattern->items,
                          param, frontend_element(f, value));
  }
  if (pattern->kind == N_TYPE_OBJECT && value->kind == ZX_OBJECT) {
    for (Node *field = pattern->items; field; field = field->next) {
      for (Symbol *actual = value->properties; actual; actual = actual->next) {
        if (field->text && !strcmp(field->text, actual->name)) {
          Type *candidate = infer_argument(f, field->annotation, param, actual->type);
          if (candidate) {
            return candidate;
          }
        }
      }
    }
  }
  if (pattern->kind == N_TYPE_NAME && !strcmp(pattern->text, param)) {
    return value;
  }
  return NULL;
}

/* An inferred result has no annotation to instantiate. Substitute inside
 * containers and unions, keeping the polymorphic declaration unchanged. */
typedef struct ResultPath {
  Type *type;
  const struct ResultPath *parent;
} ResultPath;

static Type *instantiate_inferred_result(Frontend *f, Scope *local, Type *result,
                                         unsigned depth, const ResultPath *path) {
  if (!result || depth > 64) {
    return result;
  }
  if (result->syntax && result->syntax->kind == N_TYPE_PARAMETER) {
    Symbol *param = frontend_find(local, result->syntax->text, 1);
    return param && param->declaration == result->syntax ? param->type : result;
  }
  for (const ResultPath *p = path; p; p = p->parent) {
    if (p->type == result) {
      return result;
    }
  }
  ResultPath current = {result, path};
  if (result->kind == ZX_OBJECT && !result->name) {
    Type *copy = frontend_primitive(f, ZX_OBJECT);
    *copy = *result;
    copy->element =
        instantiate_inferred_result(f, local, result->element, depth + 1, &current);
    copy->present_element = instantiate_inferred_result(
        f, local, result->present_element, depth + 1, &current);
    int changed = copy->element != result->element ||
                  copy->present_element != result->present_element;
    Symbol **tail = &copy->properties;
    for (Symbol *field = result->properties; field; field = field->next) {
      *tail = source_alloc(&f->arena, sizeof **tail);
      **tail = *field;
      (*tail)->type =
          instantiate_inferred_result(f, local, field->type, depth + 1, &current);
      changed |= (*tail)->type != field->type;
      tail = &(*tail)->next;
    }
    return changed ? copy : result;
  }
  if (result->kind == TYPE_UNION || result->kind == ZX_ARRAY ||
      result->kind == TYPE_PROMISE) {
    Type *element =
        instantiate_inferred_result(f, local, result->element, depth + 1, &current);
    Type *other =
        result->kind == TYPE_UNION
            ? instantiate_inferred_result(f, local, result->result, depth + 1, &current)
            : result->result;
    if (element != result->element || other != result->result) {
      if (result->kind == TYPE_UNION) {
        return frontend_union(f, element, other);
      }
      Type *copy = frontend_primitive(f, result->kind);
      *copy = *result;
      copy->element = element;
      return copy;
    }
  }
  return result;
}

Type *frontend_instantiate_call(Frontend *f, Scope *scope, Node *call, Type *fn) {
  /* Callable object types can declare separate signatures for absent and
   * supplied arguments. Select the matching arity before binding generics. */
  if (fn && fn->kind == ZX_FUNCTION && fn->next) {
    size_t count = 0;
    for (Node *arg = call->items; arg; arg = arg->next) {
      count++;
    }
    for (Type *signature = fn; signature; signature = signature->next) {
      if (count >= signature->required &&
          (signature->rest || count <= signature->arity)) {
        fn = signature;
        break;
      }
    }
  }
  if (!fn || fn->kind != ZX_FUNCTION || !fn->syntax ||
      (fn->syntax->kind != N_FUNCTION && fn->syntax->kind != N_TYPE_FUNCTION) ||
      !fn->syntax->type_parameters) {
    return fn;
  }
  Node *decl = fn->syntax;
  Scope *local = frontend_scope(f, decl->scope, decl);
  Node *argument = call->a->annotation;
  for (Node *param = decl->type_parameters; param; param = param->next) {
    Type *value = NULL;
    if (argument) {
      value = frontend_type(f, scope, argument);
      argument = argument->next;
    } else {
      Node *actual = call->items;
      Node *first = fn->receiver ? decl->items->next : decl->items;
      for (Node *p = first; p; p = p->next, actual = actual->next) {
        if (p->flags & F_REST) {
          /* Infer against the array formed by the remaining arguments. A
           * spread contributes its iterator element, not its container. */
          Type *element = NULL;
          for (; actual; actual = actual->next) {
            Type *item = frontend_infer(f, scope, actual);
            element = element ? frontend_union(f, element, item) : item;
          }
          if (element || !param->a) {
            value = infer_argument(
                f, p->annotation, param->text,
                array(f, element ? element : frontend_primitive(f, TYPE_UNKNOWN)));
          }
          break;
        }
        if (!actual) {
          break;
        }
        value = infer_argument(f, p->annotation, param->text,
                               frontend_infer(f, scope, actual));
        if (value) {
          break;
        }
      }
      /* An inferred type outside its constraint is checked as a value
       * argument against the bound. Explicit type arguments use TS2344. */
      if (param->annotation && (value || !param->a)) {
        Type *bound = frontend_type(f, local, copy_type_syntax(f, param->annotation));
        if (!value || !check_assignable(value, bound, 0)) {
          value = bound;
        }
      }
    }
    /* With no inference candidates an unconstrained parameter is unknown.
     * Explicit lists still require the full set of non-defaulted arguments. */
    if (!value && !param->a && !call->a->annotation) {
      value = frontend_primitive(f, TYPE_UNKNOWN);
    }
    bind_type_argument(f, local, param, value, call);
  }
  if (argument) {
    source_error(call->source, call->start, "TS2558: too many type arguments");
  }
  Type *t = frontend_primitive(f, ZX_FUNCTION);
  *t = *fn;
  t->syntax = NULL;
  t->parameters = source_alloc(&f->arena, t->arity * sizeof *t->parameters);
  size_t index = 0;
  for (Node *p = decl->items; p && index < t->arity; p = p->next) {
    if (fn->receiver && p == decl->items) {
      continue;
    }
    t->parameters[index] =
        p->annotation ? frontend_type(f, local, copy_type_syntax(f, p->annotation))
                      : fn->parameters[index];
    if ((p->flags & F_REST) && t->parameters[index]->kind == ZX_ARRAY) {
      t->parameters[index] = t->parameters[index]->element;
    } else if (p->flags & F_OPTIONAL) {
      t->parameters[index] =
          frontend_union(f, t->parameters[index], frontend_undefined(f));
    }
    index++;
  }
  Node *result = decl->kind == N_TYPE_FUNCTION ? decl->a : decl->annotation;
  if (result) {
    t->result = frontend_type(f, local, copy_type_syntax(f, result));
  } else {
    t->result = instantiate_inferred_result(f, local, fn->result, 0, NULL);
  }
  return t;
}
