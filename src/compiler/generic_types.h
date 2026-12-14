/* A union does not break a constraint cycle. Crossing a property, array
 * or function boundary does, as in T extends { next?: T }. */
typedef struct ConstraintPath {
  Type *type;
  const struct ConstraintPath *previous;
} ConstraintPath;

static void check_constraint_path(Frontend *f, Type *type, const ConstraintPath *path) {
  if (!type) {
    return;
  }
  if (type->kind == TYPE_UNION) {
    check_constraint_path(f, type->element, path);
    check_constraint_path(f, type->result, path);
    return;
  }
  if (!type->syntax || type->syntax->kind != N_TYPE_PARAMETER) {
    return;
  }
  if (type->constraint_state == CONSTRAINT_CHECKED) {
    return;
  }
  if (type->constraint_state == CONSTRAINT_ACTIVE) {
    for (; path; path = path->previous) {
      Node *member = path->type->syntax;
      source_diagnostic(member->source, member->annotation->start,
                        "TS2313: Type parameter '%s' has a circular constraint.",
                        member->text);
      path->type->element = frontend_primitive(f, TYPE_UNKNOWN);
      if (path->type == type) {
        break;
      }
    }
    return;
  }
  ConstraintPath current = {type, path};
  type->constraint_state = CONSTRAINT_ACTIVE;
  check_constraint_path(f, type->element, &current);
  type->constraint_state = CONSTRAINT_CHECKED;
}

void frontend_declare_type_parameters(Frontend *f, Scope *scope, Node *n) {
  for (Node *param = n->type_parameters; param; param = param->next) {
    Symbol *previous = frontend_find(scope, param->text, 1);
    if (previous && previous->scope == scope && previous->declaration == param) {
      continue;
    }
    Type *type = frontend_primitive(f, TYPE_UNKNOWN);
    type->syntax = param;
    type->element = frontend_primitive(f, TYPE_UNKNOWN);
    frontend_declare(f, scope, param->text, param, 1)->type = type;
  }
  /* All names are visible in every constraint, including <T extends U, U>. */
  for (Node *param = n->type_parameters; param; param = param->next) {
    Type *type = frontend_find(scope, param->text, 1)->type;
    type->constraint_state = CONSTRAINT_UNCHECKED;
    if (param->annotation) {
      type->element = frontend_type(f, scope, param->annotation);
    }
  }
  for (Node *param = n->type_parameters; param; param = param->next) {
    check_constraint_path(f, frontend_find(scope, param->text, 1)->type, NULL);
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
  /* Nested uses such as Box<Box<T>> are finite. Resolve their arguments
   * before guarding expansion of the bounds, defaults and alias body. */
  for (Node *arg = use->items; arg; arg = arg->next) {
    frontend_type(f, scope, arg);
  }
  if (s->checking) {
    source_error(use->source, use->start, "TS2589: recursive generic instantiation");
  }
  s->checking = 1;
  Node *decl = s->declaration;
  Scope *local = frontend_scope(f, s->scope, decl);
  Node *arg = use->items;
  for (Node *param = decl->type_parameters; param; param = param->next) {
    bind_type_argument(f, local, param, arg ? arg->type : NULL, use);
    if (arg) {
      arg = arg->next;
    }
  }
  if (arg) {
    source_error(use->source, use->start, "TS2314: too many type arguments");
  }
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

/* The scope resolves generic aliases named inside the pattern. */
static Type *infer_argument(Frontend *f, Scope *scope, Node *pattern, const char *param,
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
    Type *candidate = infer_argument(f, scope, first, param, value);
    return candidate ? candidate : infer_argument(f, scope, second, param, value);
  }
  if (pattern->kind == N_TYPE_FUNCTION && value->kind == ZX_FUNCTION) {
    /* A callback argument supplies its result and each parameter it declares. */
    Type *candidate = infer_argument(f, scope, pattern->a, param, value->result);
    size_t index = 0;
    for (Node *p = pattern->items; p && !candidate && index < value->arity;
         p = p->next, index++) {
      candidate =
          infer_argument(f, scope, p->annotation, param, value->parameters[index]);
    }
    return candidate;
  }
  if (pattern->kind == N_TYPE_NAME && value->kind == TYPE_PROMISE &&
      !strcmp(pattern->text, "Promise")) {
    return infer_argument(f, scope, pattern->items, param, value->element);
  }
  // An array union, including arrays from distinct JSON records, contributes
  // the element types of every alternative to the callback signature.
  if (pattern->kind == N_TYPE_ARRAY ||
      (pattern->kind == N_TYPE_NAME && pattern->items &&
       (!strcmp(pattern->text, "Array") || !strcmp(pattern->text, "ReadonlyArray")))) {
    return infer_argument(f, scope,
                          pattern->kind == N_TYPE_ARRAY ? pattern->a : pattern->items,
                          param, frontend_element(f, value));
  }
  if (pattern->kind == N_TYPE_OBJECT &&
      (value->kind == ZX_OBJECT || value->kind == ZX_FUNCTION)) {
    for (Node *field = pattern->items; field; field = field->next) {
      for (Symbol *actual = value->properties; actual; actual = actual->next) {
        if (field->text && !strcmp(field->text, actual->name)) {
          Type *candidate =
              infer_argument(f, scope, field->annotation, param, actual->type);
          if (candidate) {
            return candidate;
          }
        }
      }
    }
  }
  if (pattern->kind == N_TYPE_NAME && pattern->items && scope) {
    /* Callback<R> infers R wherever the alias body uses its own parameter. */
    Symbol *alias = frontend_resolve(frontend_find(scope, pattern->text, 1));
    Node *declaration = alias ? alias->declaration : NULL;
    if (declaration && declaration->kind == N_TYPE && declaration->type_parameters) {
      Node *formal = declaration->type_parameters;
      for (Node *actual = pattern->items; actual && formal;
           actual = actual->next, formal = formal->next) {
        if (actual->kind == N_TYPE_NAME && !actual->items &&
            !strcmp(actual->text, param)) {
          Type *candidate = infer_argument(f, alias->scope, declaration->annotation,
                                           formal->text, value);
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

/* A generic signature is bound after selection. Before that only the kind of
 * an argument and the parameter count of a function can rule it out. */
static int overload_shape(Type *value, Type *parameter) {
  if (parameter->syntax && parameter->syntax->kind == N_TYPE_PARAMETER) {
    return 1;
  }
  int from = frontend_kind(value), to = frontend_kind(parameter);
  if (from == TYPE_UNKNOWN || to == TYPE_UNKNOWN) {
    return 1;
  }
  if (from != to) {
    /* A function can carry the members an object parameter requires. */
    if (value->kind != ZX_FUNCTION || parameter->kind != ZX_OBJECT) {
      return 0;
    }
    for (Symbol *member = parameter->properties; member; member = member->next) {
      Symbol *own = value->properties;
      while (own && strcmp(own->name, member->name)) {
        own = own->next;
      }
      if (!own && !member->optional) {
        return 0;
      }
    }
    return 1;
  }
  if (value->kind == ZX_FUNCTION && parameter->kind == ZX_FUNCTION) {
    return parameter->rest || value->required <= parameter->arity;
  }
  return 1;
}

/* Literals and references have a type before a signature is chosen. Function,
 * object and array arguments take theirs from the selected parameter, so only
 * their kind can rule a signature out. */
static int overload_accepts(Frontend *f, Scope *scope, Node *call, Type *signature) {
  int generic = signature->syntax && signature->syntax->type_parameters;
  size_t index = 0;
  for (Node *arg = call->items; arg; arg = arg->next, index++) {
    Type *parameter = index < signature->arity ? signature->parameters[index]
                      : signature->rest ? signature->parameters[signature->arity - 1]
                                        : NULL;
    if (!parameter) {
      continue;
    }
    Type *value = NULL;
    int kind = 0;
    switch (arg->kind) {
    case N_STRING:
      value = frontend_literal(f, arg, ZX_STRING);
      break;
    case N_NUMBER:
      value = frontend_literal(f, arg, ZX_NUMBER);
      break;
    case N_BOOL:
      value = frontend_literal(f, arg, ZX_BOOLEAN);
      break;
    case N_NULL:
    case N_UNDEFINED:
    case N_NAME:
    case N_GET:
    case N_INDEX:
    case N_CALL:
    case N_CAST:
    case N_NON_NULL:
      value = frontend_infer(f, scope, arg);
      break;
    case N_OBJECT:
      kind = ZX_OBJECT;
      break;
    case N_ARRAY:
      kind = ZX_ARRAY;
      break;
    case N_FUNCTION:
      kind = ZX_FUNCTION;
      break;
    default:
      break;
    }
    if (value && !(generic ? overload_shape(value, parameter)
                           : check_assignable(value, parameter, 0))) {
      return 0;
    }
    /* An array literal also fits an object type such as ArrayLike. */
    int target = frontend_kind(parameter);
    if (kind && target != kind && target != TYPE_UNKNOWN &&
        !(kind == ZX_ARRAY && target == ZX_OBJECT)) {
      return 0;
    }
  }
  return 1;
}

Type *frontend_instantiate_call(Frontend *f, Scope *scope, Node *call, Type *fn) {
  /* Overloaded signatures are tried in declaration order. The first one that
   * accepts the argument count and the already typed arguments is selected
   * before binding generics. Without such a match the arity alone decides. */
  if (fn && fn->kind == ZX_FUNCTION && fn->next) {
    size_t count = 0;
    int spread = 0;
    for (Node *arg = call->items; arg; arg = arg->next) {
      count++;
      spread |= !!(arg->flags & F_SPREAD);
    }
    Type *by_arity = NULL, *selected = NULL;
    for (Type *signature = fn; signature && !selected; signature = signature->next) {
      if (count < signature->required ||
          (!signature->rest && count > signature->arity)) {
        continue;
      }
      if (!by_arity) {
        by_arity = signature;
      }
      if (spread || overload_accepts(f, scope, call, signature)) {
        selected = signature;
      }
    }
    if (selected || by_arity) {
      fn = selected ? selected : by_arity;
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
                f, decl->scope, p->annotation, param->text,
                array(f, element ? element : frontend_primitive(f, TYPE_UNKNOWN)));
          }
          break;
        }
        if (!actual) {
          break;
        }
        value = infer_argument(f, decl->scope, p->annotation, param->text,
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
