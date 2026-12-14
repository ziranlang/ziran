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

/* Keep the structural edge for recursive comparisons, and retain the
 * actual arguments so a property read can expand the next layer. */
typedef struct DeferredApplication {
  struct DeferredApplication *next;
  Type *type;
  Scope *scope;
} DeferredApplication;

/* A recursive object can point to the type currently being assembled. Keep
 * applications separate: Pair<A, B> and Pair<B, A> need distinct members. */
typedef struct GenericExpansion {
  struct GenericExpansion *previous;
  Node *declaration, *use;
  Scope *scope;
  Type *result;
  struct PendingConstraint *pending;
  DeferredApplication *deferred;
} GenericExpansion;

/* Both sides of a recursive constraint can still be under construction,
 * e.g. interface B extends A<A<B>>. Compare after its members are present. */
typedef struct PendingConstraint {
  struct PendingConstraint *next;
  Node *param, *arg;
  Type *value, *bound;
} PendingConstraint;

static int satisfies_constraint(Type *value, Type *bound) {
  /* The empty object constraint accepts every non-nullish primitive. */
  if (bound->kind == ZX_OBJECT && !bound->properties && !bound->name &&
      !bound->library_name && !bound->element && !bound->number_index &&
      !bound->symbol_index) {
    if (value->kind == TYPE_UNION) {
      return satisfies_constraint(value->element, bound) &&
             satisfies_constraint(value->result, bound);
    }
    if (value->syntax && value->syntax->kind == N_TYPE_PARAMETER) {
      return value->element && satisfies_constraint(value->element, bound);
    }
    return value->kind != ZX_VOID && value->kind != ZX_NULL &&
           value->kind != TYPE_UNKNOWN;
  }
  return check_assignable(value, bound, 0);
}

static void verify_constraint(Node *param, Node *arg, Type *value, Type *bound) {
  if (!satisfies_constraint(value, bound)) {
    source_diagnostic(arg->source, arg->start,
                      "TS2344: Type argument violates the constraint on '%s'.",
                      param->text);
  }
}

static void finish_expansion(Frontend *f, GenericExpansion *current) {
  f->expansions = current->previous;
  for (PendingConstraint *p = current->pending; p; p = p->next) {
    verify_constraint(p->param, p->arg, p->value, p->bound);
  }
}

void frontend_declare_type_parameters(Frontend *f, Scope *scope, Node *n) {
  GenericExpansion bounds = {.previous = f->expansions};
  f->expansions = &bounds;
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
  finish_expansion(f, &bounds);
}

/* Bind the complete argument list before evaluating constraints. A bound
 * can refer to the parameter itself or to a later parameter in the list. */
static void check_type_arguments(Frontend *f, Scope *scope, Node *params, Node *args) {
  for (; params && args; params = params->next, args = args->next) {
    if (!params->annotation) {
      continue;
    }
    Type *bound = frontend_type(f, scope, copy_type_syntax(f, params->annotation));
    Type *value = frontend_find(scope, params->text, 1)->type;
    GenericExpansion *outer = f->expansions;
    if (outer && (outer->previous || !outer->declaration)) {
      while (outer->previous) {
        outer = outer->previous;
      }
      PendingConstraint *pending = source_alloc(&f->arena, sizeof *pending);
      *pending = (PendingConstraint){outer->pending, params, args, value, bound};
      outer->pending = pending;
    } else {
      verify_constraint(params, args, value, bound);
    }
  }
}

static int check_type_arity(Node *decl, Node *use, Node *args) {
  size_t required = 0, total = 0, count = 0;
  for (Node *p = decl->type_parameters; p; p = p->next) {
    total++;
    if (!p->a) {
      required = total;
    }
  }
  for (Node *arg = args; arg; arg = arg->next) {
    count++;
  }
  if (count >= required && count <= total) {
    return 1;
  }
  if (use->kind == N_CALL) {
    source_diagnostic(args->source, args->start,
                      "TS2558: Expected %zu type arguments, but got %zu.", total,
                      count);
  } else if (total == required) {
    source_diagnostic(use->source, use->start,
                      "TS2314: Generic type '%s' requires %zu type argument(s).",
                      use->text, total);
  } else {
    source_diagnostic(
        use->source, use->start,
        "TS2707: Generic type '%s' requires between %zu and %zu type arguments.",
        use->text, required, total);
  }
  return 0;
}

static void bind_type_argument(Frontend *f, Scope *scope, Node *param, Type *value) {
  if (!value) {
    value = frontend_type(f, scope, copy_type_syntax(f, param->a));
  }
  frontend_declare(f, scope, param->text, param, 1)->type = value;
}

static void inherit_interface(Frontend *, Scope *, Node *, Type *, Node *, Symbol *,
                              int);

static Type *declaration_body(Frontend *f, Scope *scope, Node *decl, int copy) {
  Node *body = copy ? copy_type_syntax(f, decl->annotation) : decl->annotation;
  if (decl->kind == N_INTERFACE) {
    /* `this` inside a generic interface belongs to this application only. */
    Node *owner = decl;
    if (copy) {
      owner = source_alloc(&f->arena, sizeof *owner);
      *owner = *decl;
      owner->annotation = body;
    }
    scope = frontend_scope(f, scope, owner);
  }
  return frontend_type(f, scope, body);
}

/* The number of materialized members of a recursive application depends on
 * which properties have already been read. Equal arguments of the same
 * declaration still denote one type, independently of that history. */
typedef struct ArgumentPair {
  Type *left, *right;
  const struct ArgumentPair *previous;
} ArgumentPair;

static int identical_argument(Type *left, Type *right, const ArgumentPair *path) {
  if (left == right) {
    return 1;
  }
  if (!left || !right || left->kind != right->kind) {
    return 0;
  }
  if (left->kind == ZX_NUMBER || left->kind == ZX_BOOLEAN || left->kind == ZX_STRING ||
      left->kind == ZX_NULL) {
    return !left->syntax && !right->syntax;
  }
  if (left->kind == TYPE_LITERAL && !left->result && !right->result) {
    return left->element->kind == right->element->kind &&
           !strcmp(left->name, right->name);
  }
  Node *decl = left->scope ? left->scope->owner : NULL;
  if (!decl || !right->scope || right->scope->owner != decl ||
      (decl->kind != N_INTERFACE && decl->kind != N_TYPE) || !decl->type_parameters) {
    return 0;
  }
  for (const ArgumentPair *p = path; p; p = p->previous) {
    if (p->left == left && p->right == right) {
      return 1;
    }
  }
  ArgumentPair current = {left, right, path};
  for (Node *p = decl->type_parameters; p; p = p->next) {
    Symbol *a = frontend_find(left->scope, p->text, 1);
    Symbol *b = frontend_find(right->scope, p->text, 1);
    if (!a || !b || !identical_argument(a->type, b->type, &current)) {
      return 0;
    }
  }
  return 1;
}

int frontend_same_application(Type *left, Type *right) {
  return left->scope && right->scope && identical_argument(left, right, NULL);
}

/* A missing bound or default may be supplied by another declaration. When
 * both are written, compare their resolved types in the shared parameter
 * scope, including the arguments of a generic bound. */
static int same_parameter_type(Frontend *f, Scope *scope, Node *a, Node *b) {
  if (!a || !b || a == b) {
    return 1;
  }
  Type *left = frontend_type(f, scope, a), *right = frontend_type(f, scope, b);
  if (left == right) {
    return 1;
  }
  if (left->kind != right->kind) {
    return 0;
  }
  if (left->scope && right->scope && left->scope->owner == right->scope->owner &&
      left->scope->owner && left->scope->owner->type_parameters) {
    return identical_argument(left, right, NULL);
  }
  return check_assignable(left, right, 0) && check_assignable(right, left, 0);
}

static void check_merged_parameters(Frontend *f, Scope *scope, Node *decl) {
  for (Node *part = decl->c; part; part = part->next) {
    Node *a = decl->type_parameters, *b = part->type_parameters;
    while (a && b && !strcmp(a->text, b->text) &&
           same_parameter_type(f, scope, a->annotation, b->annotation) &&
           same_parameter_type(f, scope, a->a, b->a)) {
      a = a->next;
      b = b->next;
    }
    while (!b && a && a->a) {
      a = a->next;
    }
    if (!a && !b) {
      continue;
    }
    const char *short_name = strrchr(decl->text, '.');
    for (Node *site = decl->c; site; site = site->next) {
      source_diagnostic(
          site->source, site->start,
          "TS2428: All declarations of '%s' must have identical type parameters.",
          short_name ? short_name + 1 : decl->text);
    }
    return;
  }
}

static int same_type_arguments(GenericExpansion *expansion, Node *args) {
  Node *previous = expansion->use->items;
  for (Node *p = expansion->declaration->type_parameters; p; p = p->next) {
    if (!args) {
      return !previous; /* Both uses omitted the remaining defaults. */
    }
    Symbol *bound = frontend_find(expansion->scope, p->text, 1);
    if (!bound || bound->scope != expansion->scope ||
        !identical_argument(bound->type, args->type, NULL)) {
      return 0;
    }
    args = args->next;
    if (previous) {
      previous = previous->next;
    }
  }
  return !args;
}

static int direct_alias(Type *, Type *);

static Type *instantiate_alias(Frontend *f, Scope *scope, Symbol *s, Node *use) {
  /* Nested uses such as Box<Box<T>> are finite. Resolve their arguments
   * before guarding expansion of the bounds, defaults and alias body. */
  for (Node *arg = use->items; arg; arg = arg->next) {
    frontend_type(f, scope, arg);
  }
  Node *decl = s->declaration;
  if (!check_type_arity(decl, use, use->items)) {
    return frontend_primitive(f, TYPE_ANY);
  }
  GenericExpansion *growing = NULL;
  for (GenericExpansion *p = f->expansions; p; p = p->previous) {
    if (p->declaration != decl) {
      continue;
    }
    if (same_type_arguments(p, use->items)) {
      if (!p->result) {
        p->result = frontend_primitive(f, TYPE_UNKNOWN);
      }
      return p->result;
    }
    if (!growing && p->use->source == use->source && p->use->start == use->start) {
      growing = p;
    }
  }
  if (growing) {
    /* Nest<Nest<T>> reaches the same member with a different argument on
     * every step. A finite access only needs to expand the steps it reads. */
    DeferredApplication *edge = source_alloc(&f->arena, sizeof *edge);
    use->symbol = s;
    edge->scope = frontend_scope(f, scope, use);
    edge->type = frontend_primitive(f, TYPE_UNKNOWN);
    edge->next = growing->deferred;
    growing->deferred = edge;
    return edge->type;
  }
  Scope *parent = (decl->flags & F_NAMESPACE) && decl->annotation->scope
                      ? decl->annotation->scope
                      : s->scope;
  Scope *local = frontend_scope(f, parent, decl);
  GenericExpansion current = {
      .previous = f->expansions, .declaration = decl, .use = use, .scope = local};
  f->expansions = &current;
  Node *arg = use->items;
  for (Node *param = decl->type_parameters; param; param = param->next) {
    bind_type_argument(f, local, param, arg ? arg->type : NULL);
    if (arg) {
      arg = arg->next;
    }
  }
  Type *result = declaration_body(f, local, decl, 1);
  if (decl->kind == N_INTERFACE && (result->kind != ZX_FUNCTION || !result->syntax)) {
    result->syntax = decl;
  }
  if (decl->a && (decl->kind == N_INTERFACE || (decl->flags & F_TEMPLATE))) {
    inherit_interface(f, local, decl, result, copy_type_syntax(f, decl->a),
                      result->properties, 0);
  }
  if (decl->kind == N_INTERFACE ||
      (decl->annotation && decl->annotation->kind == N_TYPE_OBJECT)) {
    result->scope = local;
  }
  if (current.result) {
    if (direct_alias(result, current.result)) {
      source_error(decl->source, decl->start, "TS2456: circular type alias %s",
                   s->name);
    }
    *current.result = *result;
    result = current.result;
    /* Recursive edges in exported signatures need the applied arguments. */
    result->scope = local;
  }
  current.result = result;
  check_type_arguments(f, local, decl->type_parameters, use->items);
  for (DeferredApplication *edge = current.deferred; edge; edge = edge->next) {
    if (direct_alias(result, edge->type)) {
      source_error(decl->source, decl->start, "TS2456: circular type alias %s",
                   s->name);
    }
    *edge->type = *result;
    edge->type->scope = edge->scope;
  }
  finish_expansion(f, &current);
  return result;
}

Type *frontend_expand_application(Frontend *f, Type *type) {
  Node *use = type && type->scope ? type->scope->owner : NULL;
  if (use && use->kind == N_TYPE_NAME) {
    Type *expanded = instantiate_alias(f, type->scope->parent, use->symbol, use);
    *type = *expanded;
  }
  return type;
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

/* Matching a recursive structure can revisit the same alias and value
 * before reaching the field that provides the inference candidate. */
typedef struct InferencePath {
  Node *declaration;
  Type *value;
  const struct InferencePath *previous;
} InferencePath;

static Type *infer_argument_path(Frontend *f, Scope *scope, Node *pattern,
                                 const char *param, Type *value,
                                 const InferencePath *path) {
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
    Type *candidate = infer_argument_path(f, scope, first, param, value, path);
    return candidate ? candidate
                     : infer_argument_path(f, scope, second, param, value, path);
  }
  if (pattern->kind == N_TYPE_TUPLE && value->kind == ZX_ARRAY) {
    size_t index = 0;
    for (Node *item = pattern->items; item; item = item->next, index++) {
      Type *candidate = infer_argument_path(f, scope, item, param,
                                            frontend_index_type(f, value, index), path);
      if (candidate) {
        return candidate;
      }
    }
    return NULL;
  }
  if (pattern->kind == N_TYPE_FUNCTION && value->kind == ZX_FUNCTION) {
    /* A callback argument supplies its result and each parameter it declares. */
    Type *candidate =
        infer_argument_path(f, scope, pattern->a, param, value->result, path);
    size_t index = 0;
    for (Node *p = pattern->items; p && !candidate && index < value->arity;
         p = p->next, index++) {
      candidate = infer_argument_path(f, scope, p->annotation, param,
                                      value->parameters[index], path);
    }
    return candidate;
  }
  if (pattern->kind == N_TYPE_NAME && value->kind == TYPE_PROMISE &&
      !strcmp(pattern->text, "Promise")) {
    return infer_argument_path(f, scope, pattern->items, param, value->element, path);
  }
  // An array union, including arrays from distinct JSON records, contributes
  // the element types of every alternative to the callback signature.
  if (pattern->kind == N_TYPE_ARRAY ||
      (pattern->kind == N_TYPE_NAME && pattern->items &&
       (!strcmp(pattern->text, "Array") || !strcmp(pattern->text, "ReadonlyArray")))) {
    return infer_argument_path(
        f, scope, pattern->kind == N_TYPE_ARRAY ? pattern->a : pattern->items, param,
        frontend_element(f, value), path);
  }
  if (pattern->kind == N_TYPE_OBJECT &&
      (value->kind == ZX_OBJECT || value->kind == ZX_FUNCTION)) {
    for (Node *field = pattern->items; field; field = field->next) {
      for (Symbol *actual = value->properties; actual; actual = actual->next) {
        if (field->text && !strcmp(field->text, actual->name)) {
          Type *candidate = infer_argument_path(f, scope, field->annotation, param,
                                                actual->type, path);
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
    if (declaration &&
        (declaration->kind == N_TYPE || declaration->kind == N_INTERFACE) &&
        declaration->type_parameters) {
      for (const InferencePath *p = path; p; p = p->previous) {
        if (p->declaration == declaration && p->value == value) {
          return NULL;
        }
      }
      InferencePath current = {declaration, value, path};
      Node *formal = declaration->type_parameters;
      for (Node *actual = pattern->items; actual && formal;
           actual = actual->next, formal = formal->next) {
        if (actual->kind == N_TYPE_NAME && !actual->items &&
            !strcmp(actual->text, param)) {
          if (value->scope && value->scope->owner == declaration) {
            return frontend_find(value->scope, formal->text, 1)->type;
          }
          Type *candidate = infer_argument_path(
              f, alias->scope, declaration->annotation, formal->text, value, &current);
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

static Type *infer_argument(Frontend *f, Scope *scope, Node *pattern, const char *param,
                            Type *value) {
  return infer_argument_path(f, scope, pattern, param,
                             value ? frontend_expand_application(f, value) : NULL,
                             NULL);
}

/* Instantiate each generic candidate in the context of one required
 * overload. The same variable may occur in several parameter positions,
 * inside a callback, or only in the return type. Infer parameters first so
 * a return type cannot erase a conflicting inference from an argument. */
static Type *align_signature(Frontend *f, Type *from, Type *to) {
  Node *a = from->syntax;
  if (!a || a->kind != N_TYPE_FUNCTION || !a->type_parameters) {
    return from;
  }
  Scope *local = frontend_scope(f, a->scope, a);
  for (Node *p = a->type_parameters; p; p = p->next) {
    Type *candidate = NULL;
    size_t i = 0;
    Node *first = from->receiver ? a->items->next : a->items;
    for (Node *arg = first; arg && i < to->arity; arg = arg->next, i++) {
      Type *actual = to->parameters[i];
      if ((arg->flags & F_OPTIONAL) && i >= to->required) {
        /* Optionality contributes undefined outside T in (x?: T). */
        actual = check_without(f, actual, ZX_VOID);
      }
      if (arg->flags & F_REST) {
        actual = array(f, actual);
      }
      Type *inferred = infer_argument(f, a->scope, arg->annotation, p->text, actual);
      if (inferred && (!candidate || check_assignable(candidate, inferred, 0))) {
        candidate = inferred;
      }
    }
    if (!candidate && to->result->kind != ZX_VOID) {
      candidate = infer_argument(f, a->scope, a->a, p->text, to->result);
    }
    if (!candidate && !p->a) {
      candidate = frontend_primitive(f, TYPE_UNKNOWN);
    }
    bind_type_argument(f, local, p, candidate);
  }
  for (Node *p = a->type_parameters; p; p = p->next) {
    if (p->annotation) {
      Symbol *parameter = frontend_find(local, p->text, 1);
      Type *bound = frontend_type(f, local, copy_type_syntax(f, p->annotation));
      if (!satisfies_constraint(parameter->type, bound)) {
        parameter->type = bound;
      }
    }
  }
  Node single = *a;
  single.next = single.type_parameters = NULL;
  Node *signature = copy_type_syntax(f, &single);
  return frontend_type(f, local, signature);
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
  /* An instantiated callable interface can retain its generic declaration
   * for identity without being a generic signature itself. */
  Node *syntax = signature->syntax;
  int generic = syntax &&
                (syntax->kind == N_FUNCTION || syntax->kind == N_TYPE_FUNCTION) &&
                syntax->type_parameters;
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
    if (fn->constructor && fn->syntax && fn->syntax->kind == N_FUNCTION &&
        fn->syntax->c) {
      fn = fn->next;
    }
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
  if (argument && !check_type_arity(decl, call, argument)) {
    return frontend_primitive(f, TYPE_ANY);
  }
  for (Node *param = decl->type_parameters; param; param = param->next) {
    Type *value = NULL;
    if (argument) {
      value = frontend_type(f, scope, argument);
      argument = argument->next;
    } else if (!call->a->annotation) {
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
    }
    /* With no inference candidates an unconstrained parameter is unknown.
     * Explicit lists still require the full set of non-defaulted arguments. */
    if (!value && !param->a && !call->a->annotation) {
      value = frontend_primitive(f, TYPE_UNKNOWN);
    }
    bind_type_argument(f, local, param, value);
  }
  if (call->a->annotation) {
    check_type_arguments(f, local, decl->type_parameters, call->a->annotation);
  } else {
    /* Infer all arguments before checking self and forward references in
     * their constraints. An invalid candidate is checked against the bound
     * as a value argument, at the call site. */
    for (Node *param = decl->type_parameters; param; param = param->next) {
      if (param->annotation) {
        Symbol *binding = frontend_find(local, param->text, 1);
        Type *bound = frontend_type(f, local, copy_type_syntax(f, param->annotation));
        if (!satisfies_constraint(binding->type, bound)) {
          binding->type = bound;
        }
      }
    }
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
