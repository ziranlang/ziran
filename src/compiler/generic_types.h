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

static int verify_constraint(Node *param, Node *arg, Type *value, Type *bound) {
  if (satisfies_constraint(value, bound)) {
    return 1;
  }
  if (!check_missing_properties(arg, value, bound)) {
    source_diagnostic(arg->source, arg->start,
                      "TS2344: Type argument violates the constraint on '%s'.",
                      param->text);
  }
  return 0;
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

typedef enum {
  TYPE_USE,
  CALL_ARGUMENTS,
  PROBE_ARGUMENTS,
  SHARED_ARGUMENTS
} ArgumentCheck;

/* Bind the complete argument list before evaluating constraints. A bound
 * can refer to the parameter itself or to a later parameter in the list. */
static int check_type_arguments(Frontend *f, Scope *scope, Node *params, Node *args,
                                ArgumentCheck mode) {
  for (; params && args; params = params->next, args = args->next) {
    if (!params->annotation) {
      continue;
    }
    Type *bound = frontend_type(f, scope, copy_type_syntax(f, params->annotation));
    Type *value = frontend_find(scope, params->text, 1)->type;
    if (mode == PROBE_ARGUMENTS) {
      if (!satisfies_constraint(value, bound)) {
        return 0;
      }
      continue;
    }
    GenericExpansion *outer = f->expansions;
    if (outer && (outer->previous || !outer->declaration)) {
      while (outer->previous) {
        outer = outer->previous;
      }
      PendingConstraint *pending = source_alloc(&f->arena, sizeof *pending);
      *pending = (PendingConstraint){outer->pending, params, args, value, bound};
      outer->pending = pending;
    } else if (!verify_constraint(params, args, value, bound) &&
               mode == CALL_ARGUMENTS) {
      /* A call reports the first failed bound before comparing values. */
      return 0;
    }
  }
  return 1;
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
  if (!use) {
    return 0;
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

/* Global wrapper declarations augment the standard shape. Resolve built-in
 * members without looking up this same interface while it is being built. */
static void augment_wrapper(Frontend *f, Type *shape, const char *name) {
  int kind = !strcmp(name, "Boolean")  ? ZX_BOOLEAN
             : !strcmp(name, "Number") ? ZX_NUMBER
             : !strcmp(name, "String") ? ZX_STRING
                                       : 0;
  if (!kind || shape->kind != ZX_OBJECT) {
    return;
  }
  Type *scalar = frontend_primitive(f, kind);
  static const char *const numeric[] = {"valueOf", "toString", "toFixed", "toPrecision",
                                        "toExponential"};
  size_t count = kind == ZX_STRING   ? sizeof zx_string_api / sizeof *zx_string_api
                 : kind == ZX_NUMBER ? sizeof numeric / sizeof *numeric
                                     : 2;
  for (size_t i = 0; i < count; i++) {
    const char *key = kind == ZX_STRING ? zx_string_api[i].name : numeric[i];
    if (!check_declared_member(shape, key)) {
      Type *member = frontend_primitive_member(f, NULL, scalar, key);
      if (member) {
        property(f, shape, key, member, 0);
      }
    }
  }
  if (kind == ZX_STRING) {
    if (!check_declared_member(shape, "length")) {
      property(f, shape, "length", frontend_primitive(f, ZX_NUMBER), 0);
    }
    if (!shape->number_index) {
      shape->number_index = scalar;
      shape->readonly_number_index = 1;
    }
  }
}

static Type *declaration_body(Frontend *f, Scope *scope, Node *decl, int copy) {
  Node *body = copy ? copy_type_syntax(f, decl->annotation) : decl->annotation;
  if (decl->kind == N_INTERFACE ||
      (decl->kind == N_TYPE && body && (body->flags & F_CLASS))) {
    /* `this` inside a generic interface belongs to this application only. */
    Node *owner = decl;
    if (copy) {
      owner = source_alloc(&f->arena, sizeof *owner);
      *owner = *decl;
      owner->annotation = body;
    }
    scope = frontend_scope(f, scope, owner);
  }
  Type *result = frontend_type(f, scope, body);
  if (decl->kind == N_INTERFACE && !copy && !(decl->flags & (F_NAMESPACE | F_EXPORT)) &&
      scope->parent && !scope->parent->owner && !scope->parent->external_module) {
    augment_wrapper(f, result, decl->text);
  }
  return result;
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

/* Re-entering the same use site is finite when a conditional alias peels
 * a tuple. Compare against the prior actual arguments before deferring it. */
static int consumes_tuple(Node *prior, Node *next) {
  for (; prior && next; prior = prior->next, next = next->next) {
    Type *a = prior->type, *b = next->type;
    if (a && b && a->kind == ZX_ARRAY && b->kind == ZX_ARRAY && !a->rest && !b->rest &&
        a->syntax && a->syntax->kind == N_TYPE_TUPLE && b->syntax &&
        b->syntax->kind == N_TYPE_TUPLE && b->arity < a->arity) {
      return 1;
    }
  }
  return 0;
}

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
    if (!growing && p->use->source == use->source && p->use->start == use->start &&
        !consumes_tuple(p->use->items, use->items)) {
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
  check_type_arguments(f, local, decl->type_parameters, use->items, TYPE_USE);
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

/* Matching a recursive structure can revisit the same alias and value
 * before reaching the field that provides the inference candidate. */
typedef struct InferencePath {
  Node *declaration;
  Type *value;
  const struct InferencePath *previous;
} InferencePath;

/* A fixed alternative consumes the source members that already match it.
 * Infer T from the remainder of T | null or T | "failure", rather than
 * putting that fixed alternative back into T. */
static Type *inference_remainder(Frontend *f, Type *value, Type *fixed) {
  if (value->kind == TYPE_UNION) {
    return frontend_union(f, inference_remainder(f, value->element, fixed),
                          inference_remainder(f, value->result, fixed));
  }
  return check_assignable(value, fixed, 0) ? NULL : value;
}

/* A variadic callback supplies a tuple of parameter types, including the
 * optional suffix. A homogeneous rest array remains open at the end. */
static Type *parameter_tuple(Frontend *f, Node *pattern, Type *fn, size_t start) {
  Node *tuple = source_node(pattern->source, N_TYPE_TUPLE, pattern->start);
  Node **tail = &tuple->items;
  for (size_t i = start; i < fn->arity; i++) {
    int rest = fn->rest && i + 1 == fn->arity;
    Node *slot =
        source_node(pattern->source, i < fn->required ? N_TYPE_NAME : N_TYPE_TUPLE_ITEM,
                    pattern->start);
    slot->type = fn->parameters[i];
    if (i >= fn->required) {
      slot->flags |= rest ? F_REST : F_OPTIONAL;
    }
    *tail = slot;
    tail = &slot->next;
  }
  return frontend_type(f, NULL, tuple);
}

static void expand_tuple_parameters(Frontend *f, Type *fn, size_t prefix, Type *tuple) {
  size_t count = prefix + tuple->arity;
  Type **parameters = source_alloc(&f->arena, count * sizeof *parameters);
  for (size_t i = 0; i < prefix; i++) {
    parameters[i] = fn->parameters[i];
  }
  for (size_t i = 0; i < tuple->arity; i++) {
    parameters[prefix + i] = frontend_index_type(f, tuple, i);
  }
  fn->parameters = parameters;
  fn->arity = count;
  if (tuple->required) {
    fn->required = prefix + tuple->required;
  }
  fn->rest = tuple->rest;
}

/* A fresh literal contributes all matching property values. A computed key
 * alone does not describe the literal's named or numeric properties. */
static Type *infer_index_value(Frontend *f, Type *value, const char *key) {
  int numbers = !strcmp(key, "number"), strings = !strcmp(key, "string");
  if (!numbers && !strings) {
    return !strcmp(key, "symbol") ? value->symbol_index : NULL;
  }
  if (!value->syntax || value->syntax->kind != N_OBJECT) {
    return numbers && value->number_index ? value->number_index : value->element;
  }
  Type *result = NULL;
  for (Node *entry = value->syntax->items; entry; entry = entry->next) {
    if (!entry->a || (entry->flags & F_SPREAD)) {
      continue;
    }
    Type *computed = entry->b ? entry->b->type : NULL;
    if (computed && computed->kind == TYPE_SYMBOL) {
      continue;
    }
    if (strings || (computed && frontend_kind(computed) == ZX_NUMBER) ||
        (entry->text && frontend_numeric_member_name(entry->text))) {
      result = frontend_union(f, result, entry->a->type);
    }
  }
  return result;
}

/* The variadic part of a tuple excludes both fixed ends. Retain flags on
 * the captured positions, without linking the synthetic type to the suffix. */
static Type *tuple_middle(Frontend *f, Type *value, Node *rest, size_t prefix) {
  if (!value->syntax || value->syntax->kind != N_TYPE_TUPLE) {
    return value;
  }
  size_t suffix = 0;
  for (Node *p = rest->next; p; p = p->next) {
    suffix++;
  }
  if (suffix > value->arity) {
    suffix = value->arity;
  }
  Node *tuple = source_node(rest->source, N_TYPE_TUPLE, rest->start);
  Node **tail = &tuple->items;
  size_t i = 0;
  for (Node *p = value->syntax->items; p && i < value->arity - suffix;
       p = p->next, i++) {
    if (i >= prefix) {
      *tail = source_node(rest->source, p->kind, p->start);
      **tail = *p;
      tail = &(*tail)->next;
    }
  }
  *tail = NULL;
  return frontend_type(f, NULL, tuple);
}

static int bare_parameter(Node *type, const char *name) {
  return type && type->kind == N_TYPE_NAME && !type->items && !strcmp(type->text, name);
}

/* Matching the known constituent of an intersection leaves only the other
 * constituent to infer. Anonymous structural compatibility alone is not
 * identity: an object literal can supply additional properties. */
static int same_constituent(Type *a, Type *b) {
  if (!a || !b || a->kind != b->kind) {
    return 0;
  }
  if (a->kind == ZX_ARRAY && !a->syntax && !b->syntax && !a->properties &&
      !b->properties && a->readonly_array == b->readonly_array &&
      a->numeric_view == b->numeric_view) {
    return identical_argument(a->element, b->element, NULL);
  }
  return a->kind == ZX_OBJECT && identical_argument(a, b, NULL);
}

/* Context-dependent functions do not fix a type variable ahead of an
 * independent argument. A conditional is dependent if either arm is. */
static int needs_callback_context(Node *arg) {
  if (arg->kind == N_CONDITIONAL) {
    return needs_callback_context(arg->b) || needs_callback_context(arg->c);
  }
  if (arg->kind == N_FUNCTION && !arg->type_parameters) {
    for (Node *p = arg->items; p; p = p->next) {
      if (!p->annotation && !p->b) {
        return 1;
      }
    }
  }
  return 0;
}

static int signature_variable(Type *fn, Type *candidate) {
  if (fn->kind != ZX_FUNCTION || !fn->syntax || !candidate || !candidate->syntax) {
    return 0;
  }
  for (Node *p = fn->syntax->type_parameters; p; p = p->next) {
    if (p == candidate->syntax) {
      return 1;
    }
  }
  return 0;
}

/* A returned callback parameter has the type supplied by its context.
 * The binding must already have an independent candidate in this call.
 * Unresolved inputs and a callback's own binders are not outer candidates. */
static Type *callback_result(Scope *local, Node *pattern, Type *fn) {
  Type *result = fn->result;
  if (!result || result->kind != TYPE_UNKNOWN ||
      (result->syntax && !signature_variable(fn, result))) {
    return result;
  }
  size_t i = 0;
  for (Node *p = pattern->items; p && i < fn->arity; p = p->next, i++) {
    if (fn->parameters[i] != result) {
      continue;
    }
    Node *input = p->annotation;
    if (input && input->kind == N_TYPE_NAME && !input->items && local) {
      Symbol *fixed = frontend_find(local, input->text, 1);
      if (fixed && fixed->scope == local) {
        return fixed->type;
      }
    }
    return NULL;
  }
  return signature_variable(fn, result) ? NULL : result;
}

static Type *infer_argument_path(Frontend *f, Scope *scope, Node *pattern,
                                 const char *param, Type *value,
                                 const InferencePath *path) {
  if (!pattern || !value) {
    return NULL;
  }
  if (pattern->kind == N_TYPE_INFER && !strcmp(pattern->text, param)) {
    return value;
  }
  if (pattern->kind == N_TYPE_INTERSECTION) {
    Node *fixed = bare_parameter(pattern->a, param)   ? pattern->b
                  : bare_parameter(pattern->b, param) ? pattern->a
                                                      : NULL;
    if (fixed && fixed->type) {
      if (same_constituent(fixed->type, value)) {
        return NULL;
      }
      Node *source = value->syntax;
      if (source && source->kind == N_TYPE_INTERSECTION) {
        if (same_constituent(fixed->type, source->a->type)) {
          return source->b->type;
        }
        if (same_constituent(fixed->type, source->b->type)) {
          return source->a->type;
        }
      }
    }
    /* An argument must satisfy every constituent, so each one can supply
     * candidates. Check the combined parameter after instantiation. */
    Type *candidate = infer_argument_path(f, scope, pattern->a, param, value, path);
    return candidate ? candidate
                     : infer_argument_path(f, scope, pattern->b, param, value, path);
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
    if (!candidate && value->kind == TYPE_UNION && second->kind == N_TYPE_NAME &&
        !strcmp(second->text, param) && !second->items &&
        (first->kind == N_TYPE_LITERAL ||
         (first->kind == N_TYPE_NAME && !first->items && strcmp(first->text, param)))) {
      Type *remaining = inference_remainder(f, value, frontend_type(f, scope, first));
      if (remaining) {
        value = remaining;
      }
    }
    return candidate ? candidate
                     : infer_argument_path(f, scope, second, param, value, path);
  }
  /* A bare variable captures the whole union. Structured patterns instead
   * collect candidates from the alternatives they can actually match. */
  if (value->kind == TYPE_UNION &&
      (pattern->kind == N_TYPE_OBJECT || pattern->kind == N_TYPE_FUNCTION)) {
    Type *a = infer_argument_path(f, scope, pattern, param, value->element, path);
    Type *b = infer_argument_path(f, scope, pattern, param, value->result, path);
    return frontend_union(f, a, b);
  }
  if (pattern->kind == N_TYPE_NAME && pattern->items &&
      !strcmp(pattern->text, "Iterable")) {
    Type *item = frontend_iteration_element(f, value);
    return infer_argument_path(f, scope, pattern->items, param, item, path);
  }
  if (pattern->kind == N_TYPE_TUPLE && value->kind == ZX_ARRAY) {
    size_t index = 0;
    for (Node *item = pattern->items; item; item = item->next) {
      int rest = item->kind == N_TYPE_TUPLE_ITEM && (item->flags & F_REST);
      Type *part = rest ? tuple_middle(f, value, item, index)
                        : frontend_index_type(f, value, index);
      Node *inner = item->kind == N_TYPE_TUPLE_ITEM ? item->a : item;
      Type *candidate = infer_argument_path(f, scope, inner, param, part, path);
      index += rest && part != value ? part->arity : 1;
      if (candidate) {
        return candidate;
      }
    }
    return NULL;
  }
  if (pattern->kind == N_TYPE_FUNCTION && value->kind == ZX_FUNCTION) {
    /* Inference uses the last public signature of an overloaded callback.
     * The complete overload set is checked against the inferred type later. */
    while (value->next) {
      value = value->next;
    }
    /* In a type guard signature the candidate comes from the asserted
     * type. Its runtime boolean result contains no generic information. */
    int guard = pattern->a && pattern->a->kind == N_TYPE_PREDICATE;
    Type *candidate =
        infer_argument_path(f, scope, guard ? pattern->a->a : pattern->a, param,
                            guard ? value->predicate : value->result, path);
    size_t index = 0;
    for (Node *p = pattern->items; p && !candidate; p = p->next) {
      if (p->a && p->a->kind == N_NAME && !strcmp(p->a->text, "this")) {
        candidate =
            infer_argument_path(f, scope, p->annotation, param, value->receiver, path);
      } else if ((p->flags & F_REST) && p->annotation &&
                 p->annotation->kind == N_TYPE_NAME &&
                 !strcmp(p->annotation->text, param)) {
        candidate = parameter_tuple(f, p, value, index);
      } else if (index < value->arity) {
        candidate = infer_argument_path(f, scope, p->annotation, param,
                                        value->parameters[index++], path);
      }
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
    /* A literal discriminant selects the applicable union alternative
     * before its payload contributes an inference candidate. */
    for (Node *field = pattern->items; field; field = field->next) {
      if (field->text && field->annotation &&
          field->annotation->kind == N_TYPE_LITERAL) {
        Type *actual = check_property(f, value, field->text);
        if (value->syntax && value->syntax->kind == N_OBJECT) {
          for (Node *entry = value->syntax->items; entry; entry = entry->next) {
            if (!entry->text || strcmp(entry->text, field->text) || !entry->a ||
                entry->b || (entry->flags & F_SPREAD)) {
              continue;
            }
            int kind = entry->a->kind == N_STRING   ? ZX_STRING
                       : entry->a->kind == N_NUMBER ? ZX_NUMBER
                       : entry->a->kind == N_BOOL   ? ZX_BOOLEAN
                                                    : 0;
            if (kind) {
              actual = frontend_literal(f, entry->a, kind);
            }
            break;
          }
        }
        if (actual && actual->kind == TYPE_LITERAL &&
            !check_assignable(actual, frontend_type(f, scope, field->annotation), 0)) {
          return NULL;
        }
      }
    }
    /* The identity mapping { [K in keyof T]: T[K] } supplies the same
     * inference candidate as a direct T parameter. */
    Node *item = pattern->items;
    /* Reverse a homomorphic mapping of callback results. A non-callable
     * member contributes an unknown result, preserving its key so the
     * instantiated callback requirement is checked at that member. */
    if (item && !item->next && (item->flags & F_MAPPED) && !item->d &&
        item->a->kind == N_TYPE_KEYOF && bare_parameter(item->a->a, param) &&
        item->annotation && item->annotation->kind == N_TYPE_FUNCTION &&
        item->annotation->a && item->annotation->a->kind == N_TYPE_INDEX &&
        bare_parameter(item->annotation->a->a, param) &&
        bare_parameter(item->annotation->a->b, item->text) && value->properties) {
      Type *results = frontend_primitive(f, ZX_OBJECT);
      for (Symbol *p = value->properties; p; p = p->next) {
        Type *result = p->type->kind == ZX_FUNCTION && p->type->result
                           ? p->type->result
                           : frontend_primitive(f, TYPE_UNKNOWN);
        property(f, results, p->name, result, p->optional);
      }
      return results;
    }
    if (item && !item->next && (item->flags & F_MAPPED) &&
        !(item->flags & (F_OPTIONAL | F_READONLY)) && item->a->kind == N_TYPE_KEYOF &&
        item->a->a->kind == N_TYPE_NAME && !strcmp(item->a->a->text, param) &&
        item->annotation && item->annotation->kind == N_TYPE_INDEX &&
        item->annotation->a->kind == N_TYPE_NAME &&
        !strcmp(item->annotation->a->text, param) &&
        item->annotation->b->kind == N_TYPE_NAME &&
        !strcmp(item->annotation->b->text, item->text)) {
      return value;
    }
    for (Node *field = pattern->items; field; field = field->next) {
      if (field->text && !strcmp(field->text, "[]") && field->a &&
          field->a->kind == N_TYPE_NAME && !(field->flags & F_MAPPED)) {
        /* A string index also covers numeric property names, whereas a
         * numeric index gives no information about arbitrary string keys. */
        Type *indexed = infer_index_value(f, value, field->a->text);
        Type *candidate =
            infer_argument_path(f, scope, field->annotation, param, indexed, path);
        if (candidate) {
          return candidate;
        }
      }
      for (Symbol *actual = value->properties; actual; actual = actual->next) {
        if (field->text && !strcmp(field->text, actual->name)) {
          Node *member = field->annotation;
          Type *source = actual->type;
          if (member && member->kind == N_TYPE_FUNCTION &&
              source->kind == ZX_FUNCTION && value->syntax &&
              value->syntax->kind == N_OBJECT) {
            for (Node *entry = value->syntax->items; entry; entry = entry->next) {
              if (entry->text && !strcmp(entry->text, field->text) && entry->a &&
                  entry->a->kind == N_FUNCTION && needs_callback_context(entry->a)) {
                /* Inputs of a contextually typed method cannot fix a variable
                 * ahead of a sibling method that produces it. */
                source = callback_result(scope, member, source);
                member = member->a;
                break;
              }
            }
          }
          Type *candidate = infer_argument_path(f, scope, member, param, source, path);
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
        if ((actual->kind == N_TYPE_NAME || actual->kind == N_TYPE_INFER) &&
            !actual->items && !strcmp(actual->text, param)) {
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

/* Infer variables belong to this extends pattern. Resolve their candidates
 * through the same structural paths as generic calls before checking the
 * instantiated constraint; nested conditional types create their own scope. */
static int infer_constraint_variables(Frontend *f, Scope *scope, Node *root, Node *node,
                                      Type *value, unsigned depth) {
  if (!node || node->kind == N_TYPE_CONDITIONAL || depth > 128) {
    return 1;
  }
  if (node->kind == N_TYPE_INFER) {
    Type *candidate = infer_argument(f, scope, root, node->text, value);
    if (!candidate) {
      candidate = frontend_primitive(f, TYPE_UNKNOWN);
    }
    /* Sibling infer bindings are only visible in the true branch. */
    Type *bound =
        node->annotation ? frontend_type(f, scope->parent, node->annotation) : NULL;
    Symbol *binding = frontend_find(scope, node->text, 1);
    if (!binding || binding->scope != scope) {
      binding = frontend_declare(f, scope, node->text, node, 1);
    } else if (binding->declaration && binding->declaration->kind == N_TYPE_INFER &&
               !same_parameter_type(f, scope->parent, binding->declaration->annotation,
                                    node->annotation)) {
      Node *first = binding->declaration;
      const char *message =
          "TS2838: All declarations of '%s' must have identical constraints.";
      source_diagnostic(first->source, first->name_start, message, first->text);
      source_diagnostic(node->source, node->name_start, message, node->text);
    }
    node->type = binding->type = candidate;
    return !bound || check_assignable(candidate, bound, 0);
  }
  /* Check every declaration even when a previous bound ruled out a match. */
  int matches = 1;
  Node *children[] = {node->a, node->b, node->c, node->d, node->annotation};
  for (size_t i = 0; i < sizeof children / sizeof *children; i++) {
    matches &=
        infer_constraint_variables(f, scope, root, children[i], value, depth + 1);
  }
  for (Node *item = node->items; item; item = item->next) {
    matches &= infer_constraint_variables(f, scope, root, item, value, depth + 1);
  }
  return matches;
}

static int match_constraint(Frontend *f, Scope *scope, Node *pattern, Type *value) {
  return infer_constraint_variables(f, scope, pattern, pattern, value, 0) &&
         check_assignable(value, frontend_type(f, scope, pattern), 0);
}

/* A naked type parameter distributes a conditional over its actual union.
 * Each arm needs its own substitution and syntax caches, including the false
 * branch and any infer bindings introduced by the extends pattern. */
static Type *distribute_conditional(Frontend *f, Scope *scope, Node *conditional,
                                    Node *parameter, Type *value) {
  if (value->kind == TYPE_NEVER) {
    return value;
  }
  if (value->kind == TYPE_UNION) {
    return frontend_union(
        f, distribute_conditional(f, scope, conditional, parameter, value->element),
        distribute_conditional(f, scope, conditional, parameter, value->result));
  }
  Scope *substitution = frontend_scope(f, scope, conditional);
  frontend_declare(f, substitution, parameter->text, parameter, 1)->type = value;
  Scope *match = frontend_scope(f, substitution, conditional);
  Node *pattern = copy_type_syntax(f, conditional->b);
  int fits = match_constraint(f, match, pattern, value);
  return frontend_type(f, fits ? match : substitution,
                       copy_type_syntax(f, fits ? conditional->c : conditional->d));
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

/* A nested signature is called after the enclosing generic call has returned.
 * Preserve its lexical scope, adding only arguments whose declaration is still
 * visible there. An inner <T> must shadow an outer <T> of the same name. */
static Node *capture_signature(Frontend *f, Scope *local, Node *decl) {
  if (!decl || (decl->kind != N_FUNCTION && decl->kind != N_TYPE_FUNCTION) ||
      !decl->type_parameters) {
    return decl;
  }
  /* Applied class bodies add a scope for this inside the scope that
   * holds the class arguments. Its methods close over those arguments. */
  if (local->owner && local->owner->kind == N_TYPE && local->parent &&
      local->parent->owner && local->owner->type_parameters &&
      local->owner->type_parameters == local->parent->owner->type_parameters) {
    local = local->parent;
  }
  Node *copy = decl;
  for (Symbol *arg = local->symbols; arg; arg = arg->next) {
    if (!arg->is_type || !arg->declaration ||
        arg->declaration->kind != N_TYPE_PARAMETER) {
      continue;
    }
    Symbol *visible = frontend_find(decl->scope, arg->name, 1);
    if (!visible || visible->declaration != arg->declaration ||
        visible->type == arg->type) {
      continue;
    }
    if (copy == decl) {
      copy = source_alloc(&f->arena, sizeof *copy);
      *copy = *decl;
      copy->scope = frontend_scope(f, decl->scope, copy);
    }
    bind_type_argument(f, copy->scope, arg->declaration, arg->type);
  }
  return copy;
}

static Type *utility_members(Frontend *, Node *, Type *, Type *);

/* An inferred result has no annotation to instantiate. Reuse each substituted
 * node throughout one application, including recursive edges back to a shape
 * that is still being assembled. The declaration's types stay unchanged. */
typedef struct ResultBinding {
  Type *original, *applied;
  struct ResultBinding *next;
} ResultBinding;

static Type *substitute_result(Frontend *f, Scope *local, Type *result, unsigned depth,
                               ResultBinding **bindings) {
  if (!result || depth > 64) {
    return result;
  }
  if (result->syntax && result->syntax->kind == N_TYPE_PARAMETER) {
    Symbol *param = frontend_find(local, result->syntax->text, 1);
    if (!param || param->declaration != result->syntax) {
      return result;
    }
    Type *type = param->type;
    if (result->mapped_presence) {
      type = utility_members(f, result->mapped_presence, type, NULL);
    }
    if (result->mapped_readonly) {
      type = utility_members(f, result->mapped_readonly, type, NULL);
    }
    return type;
  }
  if (result->kind == TYPE_INDEXED) {
    Type *object = substitute_result(f, local, result->element, depth + 1, bindings);
    Type *key = substitute_result(f, local, result->result, depth + 1, bindings);
    Type *read = frontend_indexed(f, object, key);
    return read ? read : result;
  }
  if (result->kind != ZX_FUNCTION && !(result->kind == ZX_OBJECT && !result->name) &&
      result->kind != TYPE_UNION && result->kind != ZX_ARRAY &&
      result->kind != TYPE_PROMISE) {
    return result;
  }
  for (ResultBinding *p = *bindings; p; p = p->next) {
    if (p->original == result) {
      return p->applied;
    }
  }
  Type *copy = frontend_primitive(f, result->kind);
  *copy = *result;
  ResultBinding *entry = source_alloc(&f->arena, sizeof *entry);
  *entry = (ResultBinding){result, copy, *bindings};
  *bindings = entry;
  /* Reapply a named generic with the new arguments. Its own method bounds
   * and deferred recursive members refer to its parameters, not to the
   * enclosing call's parameters, even when their names happen to match. */
  Node *owner = result->scope ? result->scope->owner : NULL;
  if (owner && (owner->kind == N_INTERFACE || owner->kind == N_TYPE) &&
      owner->type_parameters && owner->text) {
    Symbol *symbol =
        frontend_resolve(frontend_find(result->scope->parent, owner->text, 1));
    if (symbol && symbol->declaration == owner) {
      Node *args = NULL, **tail = &args;
      int reapply = 0;
      for (Node *p = owner->type_parameters; p; p = p->next) {
        Symbol *arg = frontend_find(result->scope, p->text, 1);
        if (!arg || arg->declaration != p) {
          reapply = 0;
          break;
        }
        *tail = source_node(p->source, N_TYPE_NAME, p->start);
        (*tail)->type = substitute_result(f, local, arg->type, depth + 1, bindings);
        reapply |= (*tail)->type != arg->type;
        tail = &(*tail)->next;
      }
      if (reapply) {
        Node *use = source_node(owner->source, N_TYPE_NAME, owner->start);
        use->text = owner->text;
        use->items = args;
        return entry->applied = instantiate_alias(f, local, symbol, use);
      }
    }
  }
  int changed = 0;
  if (result->kind == ZX_FUNCTION) {
    copy->syntax = capture_signature(f, local, result->syntax);
    for (size_t i = 0; i < result->arity; i++) {
      Type *parameter =
          substitute_result(f, local, result->parameters[i], depth + 1, bindings);
      if (parameter != result->parameters[i]) {
        if (copy->parameters == result->parameters) {
          size_t bytes = result->arity * sizeof *copy->parameters;
          copy->parameters = source_alloc(&f->arena, bytes);
          memcpy(copy->parameters, result->parameters, bytes);
        }
        copy->parameters[i] = parameter;
      }
    }
    copy->result = substitute_result(f, local, result->result, depth + 1, bindings);
    copy->receiver = substitute_result(f, local, result->receiver, depth + 1, bindings);
    copy->predicate =
        substitute_result(f, local, result->predicate, depth + 1, bindings);
    copy->next = substitute_result(f, local, result->next, depth + 1, bindings);
    changed = copy->syntax != result->syntax ||
              copy->parameters != result->parameters ||
              copy->result != result->result || copy->receiver != result->receiver ||
              copy->predicate != result->predicate || copy->next != result->next;
  } else {
    copy->element = substitute_result(f, local, result->element, depth + 1, bindings);
    changed = copy->element != result->element;
    if (result->kind == TYPE_UNION) {
      copy->result = substitute_result(f, local, result->result, depth + 1, bindings);
      changed |= copy->result != result->result;
      if (changed) {
        copy = frontend_union(f, copy->element, copy->result);
      }
    }
  }
  if (result->kind == ZX_OBJECT || result->kind == ZX_FUNCTION) {
    copy->present_element =
        substitute_result(f, local, result->present_element, depth + 1, bindings);
    copy->number_index =
        substitute_result(f, local, result->number_index, depth + 1, bindings);
    copy->symbol_index =
        substitute_result(f, local, result->symbol_index, depth + 1, bindings);
    changed |= copy->present_element != result->present_element ||
               copy->number_index != result->number_index ||
               copy->symbol_index != result->symbol_index;
    Symbol **tail = &copy->properties;
    for (Symbol *field = result->properties; field; field = field->next) {
      *tail = source_alloc(&f->arena, sizeof **tail);
      **tail = *field;
      (*tail)->type = substitute_result(f, local, field->type, depth + 1, bindings);
      changed |= (*tail)->type != field->type;
      tail = &(*tail)->next;
    }
  }
  /* A mixin class checked against a constructor constraint acquires the
   * actual base's instance and static members at each application. */
  Node *factory = result->constructor ? result->syntax : NULL;
  Node *shape = factory && factory->kind == N_FUNCTION ? factory->annotation : NULL;
  Node *heritage = shape && shape->kind == N_TYPE_OBJECT ? shape->c : NULL;
  if (heritage && heritage->kind == N_TYPE_INITIALIZER &&
      (heritage->flags & F_CONSTRUCT)) {
    Type *parameter = heritage->a->type;
    if (parameter && parameter->syntax && parameter->syntax->kind == N_TYPE_PARAMETER) {
      Type *actual = substitute_result(f, local, parameter, depth + 1, bindings);
      if (actual != parameter && actual->constructor && actual->result &&
          copy->result) {
        Type *instance = frontend_primitive(f, ZX_OBJECT);
        *instance = *copy->result;
        copy->result = instance;
        for (int side = 0; side < 2; side++) {
          Type *source = side ? actual : actual->result;
          Type *dest = side ? copy : instance;
          for (Symbol *member = source->properties; member; member = member->next) {
            Symbol *own = dest->properties;
            while (own && strcmp(own->name, member->name)) {
              own = own->next;
            }
            if (!own) {
              property(f, dest, member->name, member->type, member->optional)
                  ->declaration = member->declaration;
            }
          }
        }
        if (copy->rest && copy->arity == 1 && copy->parameters[0]->kind == TYPE_ANY) {
          copy->parameters = actual->parameters;
          copy->arity = actual->arity;
          copy->required = actual->required;
          copy->rest = actual->rest;
        }
        changed = 1;
      }
    }
  }
  return entry->applied = changed ? copy : result;
}

static Type *instantiate_inferred_result(Frontend *f, Scope *local, Type *result) {
  ResultBinding *bindings = NULL;
  return substitute_result(f, local, result, 0, &bindings);
}

/* A generic signature is bound after selection. Before that only the kind of
 * an argument and the parameter count of a function can rule it out. */
static int overload_shape(Type *value, Type *parameter) {
  if (parameter->syntax && parameter->syntax->kind == N_TYPE_PARAMETER) {
    /* A primitive bound is already known before inference. A dependent
     * constraint must wait until all of the type arguments are available. */
    Type *bound = parameter->element;
    return !bound ||
           (bound->kind != ZX_STRING && bound->kind != ZX_NUMBER &&
            bound->kind != ZX_BOOLEAN && bound->kind != TYPE_LITERAL) ||
           satisfies_constraint(value, bound);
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

Type *frontend_call_receiver(Frontend *f, Scope *scope, Node *call) {
  Node *member = frontend_reference(call->a);
  if (member->kind != N_GET && member->kind != N_INDEX) {
    return NULL;
  }
  Type *receiver = frontend_infer(f, scope, member->a);
  if (member->flags & F_OPTIONAL) {
    receiver = check_without(f, check_without(f, receiver, ZX_VOID), ZX_NULL);
  }
  return receiver;
}

/* Check arguments whose types are already known. An unannotated callback
 * or an array literal still needs the selected parameter's context. */
static int overload_accepts(Frontend *f, Scope *scope, Node *call, Type *signature,
                            int *assignable_only) {
  /* An instantiated callable interface can retain its generic declaration
   * for identity without being a generic signature itself. */
  Node *syntax = signature->syntax;
  int generic = syntax &&
                (syntax->kind == N_FUNCTION || syntax->kind == N_TYPE_FUNCTION) &&
                syntax->type_parameters;
  if (!generic && signature->receiver && !signature->implicit_receiver &&
      signature->receiver->kind != ZX_VOID && !(call->flags & F_CONSTRUCT)) {
    Type *receiver = frontend_call_receiver(f, scope, call);
    if (!check_assignable(receiver ? receiver : frontend_primitive(f, ZX_VOID),
                          signature->receiver, 0)) {
      return 0;
    }
  }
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
    case N_BIGINT:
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
      value = frontend_infer(f, scope, arg);
      break;
    case N_ARRAY:
      if (arg->a) {
        value = frontend_infer(f, scope, arg);
        break;
      }
      kind = ZX_ARRAY;
      /* Context supplies the element types, but cannot add required own
       * members such as the raw property of a template string array. */
      for (Symbol *member = parameter->properties; member; member = member->next) {
        if (!member->optional &&
            !check_property(f, frontend_primitive(f, ZX_ARRAY), member->name)) {
          return 0;
        }
      }
      break;
    case N_FUNCTION: {
      /* A parameter without a declared type still needs contextual typing.
       * A fully annotated callback can already rule out an overload. */
      Node *p = arg->items;
      while (p && (p->annotation || p->b)) {
        p = p->next;
      }
      if (!p) {
        value = frontend_infer(f, scope, arg);
      } else {
        kind = ZX_FUNCTION;
      }
      break;
    }
    default:
      break;
    }
    /* An outer type parameter is fixed for this call. Only the parameters
     * declared by this overload can be inferred from the argument. */
    int infer = generic;
    if (infer && parameter->syntax && parameter->syntax->kind == N_TYPE_PARAMETER) {
      Node *local = syntax->type_parameters;
      while (local && local != parameter->syntax) {
        local = local->next;
      }
      infer = local != NULL;
    }
    if (value && !(infer ? overload_shape(value, parameter)
                         : check_assignable(value, parameter, 0))) {
      return 0;
    }
    /* An any argument is assignable to concrete parameters, but is only a
     * subtype of any and unknown. Prefer the first subtype match. */
    if (value && value->kind == TYPE_ANY && !infer && parameter->kind != TYPE_ANY &&
        !(parameter->kind == TYPE_UNKNOWN && !parameter->syntax)) {
      *assignable_only = 1;
    }
    /* An array literal also fits an object type such as ArrayLike. */
    int target = frontend_kind(parameter);
    if (kind && target != kind && target != TYPE_UNKNOWN && target != TYPE_ANY &&
        !(kind == ZX_ARRAY && target == ZX_OBJECT)) {
      return 0;
    }
  }
  return 1;
}

/* A primitive constraint keeps a direct literal candidate narrow. Resolve
 * the bound first, since it may itself be a captured type argument. */
static int primitive_constraint(Type *bound, unsigned depth) {
  if (!bound || depth > 64) {
    return 0;
  }
  if (bound->kind == TYPE_UNION) {
    return primitive_constraint(bound->element, depth + 1) ||
           primitive_constraint(bound->result, depth + 1);
  }
  if (bound->syntax && bound->syntax->kind == N_TYPE_PARAMETER) {
    return primitive_constraint(bound->element, depth + 1);
  }
  return bound->kind == TYPE_LITERAL || bound->kind == ZX_STRING ||
         bound->kind == ZX_NUMBER || bound->kind == ZX_BOOLEAN;
}

static int inference_primitive(Type *type) {
  if (type->kind == TYPE_UNION) {
    int left = inference_primitive(type->element);
    return left == inference_primitive(type->result) ? left : 0;
  }
  if (type->kind == TYPE_LITERAL) {
    type = type->element;
  }
  return type->kind == ZX_STRING || type->kind == ZX_NUMBER ||
                 type->kind == ZX_BOOLEAN || type->kind == TYPE_SYMBOL ||
                 type->kind == TYPE_BIGINT
             ? type->kind
             : 0;
}

static int direct_rest_parameter(Node *pattern, const char *name) {
  if (!pattern) {
    return 0;
  }
  if (pattern->kind == N_TYPE_ARRAY) {
    pattern = pattern->a;
  } else if (pattern->kind == N_TYPE_NAME &&
             (!strcmp(pattern->text, "Array") ||
              !strcmp(pattern->text, "ReadonlyArray"))) {
    pattern = pattern->items;
  } else {
    return 0;
  }
  return pattern && pattern->kind == N_TYPE_NAME && !pattern->items &&
         !strcmp(pattern->text, name);
}

/* Repeated direct occurrences contribute together, e.g. (x: T, y: T)
 * infers 1 | 2 for (1, 2) when T extends number. */
static Type *literal_candidates(Frontend *f, Scope *scope, Node *formal, Node *arg,
                                Node *param, Type *inferred) {
  Type *values = NULL;
  for (; formal && arg; formal = formal->next, arg = arg->next) {
    Node *pattern = formal->annotation;
    if (!pattern || pattern->kind != N_TYPE_NAME || pattern->items ||
        strcmp(pattern->text, param->text) || (arg->flags & F_SPREAD)) {
      continue;
    }
    Type *value = frontend_infer(f, scope, arg);
    if (!values && value != inferred) {
      return inferred;
    }
    if (arg->kind == N_STRING || arg->kind == N_NUMBER || arg->kind == N_BOOL) {
      value = frontend_literal(f, arg,
                               arg->kind == N_STRING   ? ZX_STRING
                               : arg->kind == N_NUMBER ? ZX_NUMBER
                                                       : ZX_BOOLEAN);
    }
    /* Different primitive families have no common literal base. Leave
     * the incompatible argument for the normal call-site diagnostic. */
    if (values && frontend_kind(values) != frontend_kind(value)) {
      continue;
    }
    if (!values || !check_assignable(value, values, 0)) {
      values = values && !check_assignable(values, value, 0)
                   ? frontend_union(f, values, value)
                   : value;
    }
  }
  return values ? values : inferred;
}

/* Direct keyof T arguments infer an intersection of records. Contextual
 * results and values of type T have priority over these key-only records. */
static void infer_record_keys(Frontend *f, Type *record, Type *key) {
  if (key->kind == TYPE_UNION) {
    infer_record_keys(f, record, key->element);
    infer_record_keys(f, record, key->result);
    return;
  }
  Type *field = frontend_primitive(f, TYPE_UNKNOWN);
  if (key->kind == TYPE_LITERAL) {
    Symbol *member = property(f, record, key->name, field, 0);
    member->numeric_key = key->element->kind == ZX_NUMBER;
  } else if (key->kind == ZX_STRING) {
    record->element = field;
  } else if (key->kind == ZX_NUMBER) {
    record->number_index = field;
  } else if (key->kind == TYPE_SYMBOL) {
    record->symbol_index = field;
  }
}

static Type *infer_key_record(Frontend *f, Scope *scope, Node *formal, Node *arg,
                              Node *param) {
  Type *record = NULL;
  for (; formal && arg; formal = formal->next, arg = arg->next) {
    Node *key = formal->annotation;
    if (!key || key->kind != N_TYPE_KEYOF || key->a->kind != N_TYPE_NAME ||
        strcmp(key->a->text, param->text) || (arg->flags & F_SPREAD)) {
      continue;
    }
    Type *actual = arg->kind == N_STRING   ? frontend_literal(f, arg, ZX_STRING)
                   : arg->kind == N_NUMBER ? frontend_literal(f, arg, ZX_NUMBER)
                                           : frontend_infer(f, scope, arg);
    if (!actual || !frontend_property_key(actual)) {
      continue;
    }
    if (!record) {
      record = frontend_primitive(f, ZX_OBJECT);
    }
    infer_record_keys(f, record, actual);
  }
  return record;
}

/* When arguments give no candidate, the expected result takes precedence
 * over a default. An inferred return such as U | undefined has no syntax to
 * match, so peel its containers and compare the original parameter itself. */
static Type *contextual_argument(Frontend *f, Type *fn, Node *param, Type *context) {
  Node *decl = fn->syntax;
  Node *annotation = decl->kind == N_TYPE_FUNCTION ? decl->a : decl->annotation;
  if (annotation) {
    return infer_argument(f, decl->scope, annotation, param->text, context);
  }
  Type *result = fn->result;
  for (unsigned depth = 0; result && context && depth < 64; depth++) {
    if (result->syntax == param) {
      return context;
    }
    if ((result->kind == ZX_ARRAY || result->kind == TYPE_PROMISE) &&
        result->kind == context->kind) {
      result = result->element;
      context = context->element;
    } else if (result->kind == TYPE_UNION &&
               (result->result->kind == ZX_VOID || result->result->kind == ZX_NULL)) {
      context = check_without(f, context, result->result->kind);
      result = result->element;
    } else if (result->kind == TYPE_UNION &&
               (result->element->kind == ZX_VOID || result->element->kind == ZX_NULL)) {
      context = check_without(f, context, result->element->kind);
      result = result->result;
    } else {
      break;
    }
  }
  return NULL;
}

/* A signature with a stricter minimum can supply the common call shape
 * when every one of its positions is accepted by the other signature.
 * In particular, a rest parameter on the more permissive side does not
 * grant the fixed-arity side additional arguments. */
static int common_call_shape(Type *candidate, Type *other) {
  if (candidate->required <= other->required || candidate->rest ||
      (!other->rest && candidate->arity > other->arity)) {
    return 0;
  }
  for (size_t i = 0; i < candidate->arity; i++) {
    Type *accepted = other->parameters[i < other->arity ? i : other->arity - 1];
    if (!check_assignable(candidate->parameters[i], accepted, 0)) {
      return 0;
    }
  }
  return 1;
}

/* Every selected signature has to accept the same arguments and receiver.
 * The result can come from either side. */
static Type *combine_signatures(Frontend *f, Type *left, Type *right) {
  Type *fn = frontend_primitive(f, ZX_FUNCTION);
  fn->result = frontend_union(f, left->result, right->result);
  fn->constructor = left->constructor && right->constructor;
  fn->callable_constructor = left->callable_constructor && right->callable_constructor;
  fn->abstract_constructor = left->abstract_constructor || right->abstract_constructor;
  fn->receiver = left->receiver && right->receiver
                     ? intersect_types(f, left->receiver, right->receiver, 0)
                 : left->receiver ? left->receiver
                                  : right->receiver;
  fn->intersection_receiver =
      fn->receiver && fn->receiver != left->receiver && fn->receiver != right->receiver;
  Type *common = common_call_shape(left, right)   ? left
                 : common_call_shape(right, left) ? right
                                                  : NULL;
  if (common) {
    fn->required = common->required;
    fn->arity = common->arity;
    fn->parameters = common->parameters;
    return fn;
  }
  fn->required = left->required > right->required ? left->required : right->required;
  size_t l = left->arity - left->rest, r = right->arity - right->rest;
  fn->rest = left->rest || right->rest;
  fn->arity = (l > r ? l : r) + fn->rest;
  fn->parameters = source_alloc(&f->arena, fn->arity * sizeof *fn->parameters);
  for (size_t i = 0; i < fn->arity; i++) {
    Type *a = i < l ? left->parameters[i] : left->rest ? left->parameters[l] : NULL;
    Type *b = i < r ? right->parameters[i] : right->rest ? right->parameters[r] : NULL;
    fn->parameters[i] = a && b ? intersect_types(f, a, b, 0) : a ? a : b;
  }
  return fn;
}

static int same_input(Type *a, Type *b) {
  if (a == b) {
    return 1;
  }
  return a && b && check_assignable(a, b, 0) && check_assignable(b, a, 0);
}

static int same_signature_inputs(Type *a, Type *b) {
  if (a->arity != b->arity || a->required != b->required || a->rest != b->rest ||
      !same_input(a->receiver, b->receiver)) {
    return 0;
  }
  for (size_t i = 0; i < a->arity; i++) {
    if (!same_input(a->parameters[i], b->parameters[i])) {
      return 0;
    }
  }
  return 1;
}

/* Prefer the overloads shared by both alternatives. If only one side has
 * overloads and none coincide, pair each with the other side's signature. */
static Type *union_signature(Frontend *f, Type *type, int construct, unsigned depth) {
  if (!type || depth > 64) {
    return NULL;
  }
  if (type->kind != TYPE_UNION) {
    if (type->kind != ZX_FUNCTION) {
      return NULL;
    }
    if (type->next && type->syntax && type->syntax->kind == N_FUNCTION &&
        type->syntax->c) {
      type = type->next;
    }
    for (Type *part = type; part; part = part->next) {
      if (!part->result ||
          (construct ? !part->constructor
                     : part->constructor && !part->callable_constructor) ||
          (part->rest && !part->arity) ||
          (part->syntax && part->syntax->type_parameters)) {
        return NULL;
      }
    }
    return type;
  }
  Type *left = union_signature(f, type->element, construct, depth + 1);
  Type *right = union_signature(f, type->result, construct, depth + 1);
  if (!left || !right) {
    return NULL;
  }
  if (!left->next && !right->next) {
    return combine_signatures(f, left, right);
  }
  Type *head = NULL, **tail = &head;
  for (Type *a = left; a; a = a->next) {
    for (Type *b = right; b; b = b->next) {
      if (same_signature_inputs(a, b)) {
        *tail = combine_signatures(f, a, b);
        tail = &(*tail)->next;
        break;
      }
    }
  }
  if (head || (left->next && right->next)) {
    return head;
  }
  Type *single = left->next ? right : left;
  for (Type *part = left->next ? left : right; part; part = part->next) {
    *tail = combine_signatures(f, part, single);
    tail = &(*tail)->next;
  }
  return head;
}

Type *frontend_call_signatures(Frontend *f, Node *call, Type *target) {
  /* An implicit derived constructor forwards a rest array at runtime. Its
   * callers see the public signatures of the captured superclass, each
   * returning the derived instance. Keep the allocation function unchanged. */
  Node *decl = target && target->constructor ? target->syntax : NULL;
  Node *shape = decl && decl->kind == N_FUNCTION ? decl->annotation : NULL;
  Node *heritage = shape && shape->kind == N_TYPE_OBJECT ? shape->c : NULL;
  if (heritage && (heritage->flags & F_FORWARD_CONSTRUCTOR)) {
    Type *base = heritage->a->type;
    if (base && base->constructor) {
      if (base->next && base->syntax && base->syntax->kind == N_FUNCTION &&
          base->syntax->c) {
        base = base->next;
      }
      Type *signatures = NULL, **tail = &signatures;
      for (; base; base = base->next) {
        Type *signature = frontend_primitive(f, ZX_FUNCTION);
        *signature = *target;
        signature->syntax = NULL;
        signature->parameters = base->parameters;
        signature->arity = base->arity;
        signature->required = base->required;
        signature->rest = base->rest;
        *tail = signature;
        tail = &signature->next;
      }
      return signatures;
    }
  }
  /* A rest binding is one array in the function body. Its tuple positions
   * become separate arguments only while checking calls to that function. */
  if (target && target->kind == ZX_FUNCTION && target->rest && target->arity &&
      target->syntax && target->syntax->kind == N_FUNCTION && !target->next &&
      !target->syntax->type_parameters) {
    Node *rest = target->syntax->items;
    while (rest && rest->next) {
      rest = rest->next;
    }
    if (rest && (rest->flags & F_REST) && rest->type && rest->type->syntax &&
        rest->type->syntax->kind == N_TYPE_TUPLE) {
      Type *signature = frontend_primitive(f, ZX_FUNCTION);
      *signature = *target;
      signature->syntax = NULL; /* Already expanded when instantiating this call. */
      expand_tuple_parameters(f, signature, target->arity - 1, rest->type);
      return signature;
    }
  }
  if (target && target->kind == TYPE_UNION) {
    Type *combined = union_signature(f, target, call->flags & F_CONSTRUCT, 0);
    if (combined) {
      return combined;
    }
  }
  return target;
}

static Type *argument_tuple(Frontend *f, Scope *scope, Node *origin, Node *items) {
  Node *tuple = source_node(origin->source, N_TYPE_TUPLE, origin->start);
  Node **tail = &tuple->items;
  for (Node *item = items; item; item = item->next) {
    if (item->flags & F_SPREAD) {
      return NULL;
    }
    int kind = item->kind == N_STRING   ? ZX_STRING
               : item->kind == N_NUMBER ? ZX_NUMBER
               : item->kind == N_BOOL   ? ZX_BOOLEAN
                                        : 0;
    *tail = source_node(origin->source, N_TYPE_NAME, item->start);
    (*tail)->type =
        kind ? frontend_literal(f, item, kind) : frontend_infer(f, scope, item);
    tail = &(*tail)->next;
  }
  return frontend_type(f, scope, tuple);
}

/* A tuple union describes correlated argument lists. Select a complete
 * alternative before expanding positions, so the call cannot mix arms. */
static Type *rest_alternative(Type *rest, Type *args) {
  if (rest->kind == TYPE_UNION) {
    Type *left = rest_alternative(rest->element, args);
    return left ? left : rest_alternative(rest->result, args);
  }
  return check_assignable(args, rest, 0) ? rest : NULL;
}

static Type *call_rest(Frontend *f, Scope *scope, Node *call, size_t prefix,
                       Type *rest) {
  Node *item = call->items;
  while (item && prefix) {
    item = item->next;
    prefix--;
  }
  Type *args = item && !item->next && (item->flags & F_SPREAD)
                   ? frontend_infer(f, scope, item->a)
                   : argument_tuple(f, scope, call, item);
  Type *selected = args ? rest_alternative(rest, args) : NULL;
  if (!selected && !prefix && !item && call->kind == N_CALL && f->checking) {
    /* No argument node exists for the ordinary argument comparison. */
    source_diagnostic(
        call->source, call->start,
        "TS2345: Empty argument list is not assignable to the rest parameter.");
  }
  return selected;
}

/* Const parameters infer a finite tuple from an array literal or a list
 * of rest arguments. Preserve each element's literal type until the full
 * tuple has been compared with its constraint. */
static Type *infer_const_argument(Frontend *f, Scope *scope, Node *formal, Node *param,
                                  Node *actual) {
  Node *pattern = formal->annotation;
  if (!pattern || (!(formal->flags & F_REST) &&
                   (!actual || actual->kind != N_ARRAY || actual->b))) {
    return NULL;
  }
  if (pattern->kind != N_TYPE_TUPLE &&
      (pattern->kind != N_TYPE_NAME || strcmp(pattern->text, param->text))) {
    return NULL;
  }
  Type *tuple =
      argument_tuple(f, scope, formal, formal->flags & F_REST ? actual : actual->items);
  if (tuple && (!param->annotation || (param->annotation->flags & F_READONLY))) {
    tuple->readonly_array = 1;
    tuple->syntax->flags |= F_READONLY;
  }
  return infer_argument(f, scope, pattern, param->text, tuple);
}

/* A fresh object argument retains literal discriminants for branch selection.
 * Its ordinary property types still supply widened payload candidates. */
static Type *inference_value(Frontend *f, Scope *scope, Node *argument) {
  Type *value = frontend_infer(f, scope, argument);
  if (argument->kind == N_OBJECT && value->kind == ZX_OBJECT) {
    Type *fresh = frontend_primitive(f, ZX_OBJECT);
    *fresh = *value;
    fresh->syntax = argument;
    return fresh;
  }
  return value;
}

/* Object literals in a common inference candidate keep their individual
 * shapes. A property absent in one branch is optional and undefined there.
 * Only the fresh copies made by inference_value are extended. */
static void complete_literal(Frontend *f, Type *object, Type *other) {
  for (Symbol *field = other->properties; field; field = field->next) {
    Symbol *own = object->properties;
    while (own && strcmp(own->name, field->name)) {
      own = own->next;
    }
    if (!own) {
      property(f, object, field->name, frontend_undefined(f), 1);
    }
  }
}

/* Repeated bare T parameters contribute to a single common type. Null and
 * undefined are added after finding the non-nullish candidate. Unrelated
 * primitive families still conflict at the first incompatible argument. */
static Type *direct_candidates(Frontend *f, Scope *scope, Node *formal, Node *arg,
                               Node *param, Type *first) {
  Type *value = NULL, *nullish = NULL, *objects = NULL;
  Type keys = {0};
  for (; formal && arg; formal = formal->next, arg = arg->next) {
    Node *pattern = formal->annotation;
    if (!first && (!bare_parameter(pattern, param->text) || (arg->flags & F_SPREAD))) {
      continue;
    }
    Type *item = first ? first : inference_value(f, scope, arg);
    first = NULL;
    if (item->kind == TYPE_ANY) {
      return item;
    }
    if (item->kind == ZX_NULL || item->kind == ZX_VOID) {
      nullish = check_union(f, nullish, item);
    } else if (arg->kind == N_OBJECT && item->kind == ZX_OBJECT) {
      complete_literal(f, &keys, item);
      objects = frontend_union(f, objects, item);
    } else if (!value ||
               (value->kind == TYPE_LITERAL && value->result &&
                item->kind == frontend_kind(value)) ||
               (!check_assignable(item, value, 0) &&
                check_assignable(value, item, 0))) {
      value = item;
    }
  }
  if (objects && !value) {
    if (objects->kind == TYPE_UNION) {
      for (Type *part = objects;; part = part->element) {
        complete_literal(f, part->kind == TYPE_UNION ? part->result : part, &keys);
        if (part->kind != TYPE_UNION) {
          break;
        }
      }
    }
    value = objects;
  }
  return check_union(f, value, nullish);
}

/* Explicit callback input types are contravariant candidates. Prefer a
 * narrower input when a value candidate would make the callback unsafe.
 * A generic callback's own binder cannot escape into the outer call. */
static Type *callback_input(Frontend *f, Scope *scope, Node *formal, Node *arg,
                            const char *param, Type *value) {
  Type *input = NULL;
  for (; formal && arg; formal = formal->next, arg = arg->next) {
    Node *pattern = formal->annotation;
    if (!pattern || pattern->kind != N_TYPE_FUNCTION || (arg->flags & F_SPREAD) ||
        (arg->kind != N_FUNCTION && needs_callback_context(arg))) {
      continue;
    }
    Node *actual = arg->kind == N_FUNCTION ? arg->items : NULL;
    size_t index = 0;
    for (Node *p = pattern->items; p; p = p->next, index++) {
      Node *input_node = actual;
      if (actual) {
        actual = actual->next;
      }
      if ((p->flags & F_REST) || !bare_parameter(p->annotation, param) ||
          (input_node && ((!input_node->annotation && !input_node->b) ||
                          (index && (input_node->flags & F_REST))))) {
        continue;
      }
      Type *fn = frontend_infer(f, scope, arg);
      if (fn->kind != ZX_FUNCTION || fn->next || index >= fn->arity) {
        continue;
      }
      Type *candidate = fn->parameters[index];
      if (!signature_variable(fn, candidate) && candidate->kind != TYPE_ANY &&
          (!input || check_assignable(candidate, input, 0))) {
        input = candidate;
      }
    }
  }
  return input && (!value || !check_assignable(value, input, 0)) ? input : value;
}

/* An unannotated parameter initialized with a class has both static and
 * instance members. Use the declaration's resolved type parameter identities. */
static Type *infer_default_members(Frontend *f, Type *pattern, Type *value,
                                   Node *param) {
  if (pattern->kind == TYPE_UNION) {
    Type *candidate = infer_default_members(f, pattern->element, value, param);
    return candidate ? candidate
                     : infer_default_members(f, pattern->result, value, param);
  }
  for (Symbol *p = pattern->properties; p; p = p->next) {
    if (p->type && p->type->syntax == param) {
      Type *candidate = check_property(f, value, p->name);
      if (candidate) {
        return candidate;
      }
    }
  }
  if (pattern->constructor && value->constructor && pattern->result && value->result) {
    return infer_default_members(f, pattern->result, value->result, param);
  }
  return NULL;
}

/* A generic union has a common type argument list only when all of the
 * binders agree on arity and constraints. Their local names may differ. */
static int compatible_binders(Type *a, Type *b) {
  if (a->kind != ZX_FUNCTION || b->kind != ZX_FUNCTION || a->next || b->next ||
      a->constructor || b->constructor || !a->syntax || !b->syntax ||
      !a->syntax->type_parameters || !b->syntax->type_parameters ||
      (a->syntax->kind != N_FUNCTION && a->syntax->kind != N_TYPE_FUNCTION) ||
      (b->syntax->kind != N_FUNCTION && b->syntax->kind != N_TYPE_FUNCTION)) {
    return 0;
  }
  Node *left = a->syntax->type_parameters, *right = b->syntax->type_parameters;
  for (; left && right; left = left->next, right = right->next) {
    if (!!left->annotation != !!right->annotation || !!left->a != !!right->a ||
        (left->annotation &&
         !same_input(left->annotation->type, right->annotation->type))) {
      return 0;
    }
  }
  return !left && !right;
}

static Type *instantiate_signature(Frontend *, Scope *, Node *, Type *, Type *, Type *,
                                   ArgumentCheck);

static int explicit_arity(Type *signature, Node *args) {
  Node *decl = signature->syntax;
  return decl && (decl->kind == N_FUNCTION || decl->kind == N_TYPE_FUNCTION) &&
         decl->type_parameters && check_type_arity(decl, NULL, args);
}

Type *frontend_explicit_candidate(Frontend *f, Scope *scope, Node *call,
                                  Type *signature) {
  if (!explicit_arity(signature, call->a->annotation)) {
    return NULL;
  }
  return instantiate_signature(f, scope, call, signature, NULL, NULL, PROBE_ARGUMENTS);
}

Type *frontend_instantiate_call(Frontend *f, Scope *scope, Node *call, Type *fn,
                                Type *context) {
  fn = frontend_call_signatures(f, call, fn);
  if (fn && fn->kind == TYPE_UNION && !(call->flags & F_CONSTRUCT) &&
      compatible_binders(fn->element, fn->result)) {
    /* Infer in each declaration's own scope before intersecting the
     * required value parameters and joining the possible results. */
    Type *a = instantiate_signature(f, scope, call, fn->element, context, NULL,
                                    CALL_ARGUMENTS);
    if (a->kind != ZX_FUNCTION) {
      return a;
    }
    /* The shared explicit argument list has already been checked against
     * these constraints under the first declaration's parameter names. */
    Type *b = instantiate_signature(f, scope, call, fn->result, context, NULL,
                                    SHARED_ARGUMENTS);
    return b->kind == ZX_FUNCTION ? combine_signatures(f, a, b) : b;
  }
  Type *failure_result = NULL;
  /* Try viable signatures in declaration order. For an invalid call, use
   * the last candidate with matching arity for the argument error. When no
   * arity fits, use the closest interval to locate the first excess argument. */
  if (fn && fn->kind == ZX_FUNCTION && fn->next &&
      !(call->flags & F_FORWARD_CONSTRUCTOR)) {
    if (fn->syntax && fn->syntax->kind == N_FUNCTION && fn->syntax->c) {
      fn = fn->next;
    }
    size_t count = 0;
    int spread = 0;
    for (Node *arg = call->items; arg; arg = arg->next) {
      Type *value = (arg->flags & F_SPREAD) && arg->a ? arg->a->type : NULL;
      count += value && value->syntax && value->syntax->kind == N_TYPE_TUPLE
                   ? value->arity
                   : 1;
      spread |= !!(arg->flags & F_SPREAD);
    }
    Type *by_arity = NULL, *selected = NULL, *invalid = NULL, *assignable = NULL;
    Node *explicit_args = call->a->annotation;
    size_t closest = 0;
    for (Type *signature = fn; signature && !selected; signature = signature->next) {
      size_t distance = count < signature->required ? signature->required - count
                        : !signature->rest && count > signature->arity
                            ? count - signature->arity
                            : 0;
      Type *candidate = signature;
      if (explicit_args) {
        if (!explicit_arity(signature, explicit_args)) {
          continue;
        }
        /* Compare against the substituted parameter list. A failed bound
         * disqualifies this overload without diagnosing a speculative call. */
        if (!distance) {
          candidate = frontend_explicit_candidate(f, scope, call, signature);
          if (!candidate) {
            invalid = signature;
            continue;
          }
        }
      }
      if (!by_arity || !distance || distance < closest) {
        by_arity = signature;
        closest = distance;
      }
      int assignable_only = 0;
      if (!distance &&
          (spread || overload_accepts(f, scope, call, candidate, &assignable_only))) {
        if (!assignable_only) {
          selected = candidate;
        } else if (!assignable) {
          assignable = candidate;
        }
      }
    }
    if (!selected) {
      selected = assignable;
    }
    if (!selected && invalid && (!by_arity || closest)) {
      by_arity = invalid;
    }
    if (!selected && !by_arity && explicit_args) {
      size_t total = 0;
      for (Type *part = fn; part; part = part->next) {
        size_t arity = 0;
        for (Node *p = part->syntax ? part->syntax->type_parameters : NULL; p;
             p = p->next) {
          arity++;
        }
        if (arity > total) {
          total = arity;
          by_arity = part;
        }
      }
    }
    if (!selected && by_arity && !closest && !invalid) {
      /* The last applicable arity locates the argument error, but its return
       * type alone cannot describe the failed call. Intersect the overload
       * results, or instantiate the first candidate for a generic set. */
      Type *first = NULL;
      int generic = 0;
      for (Type *part = fn; part; part = part->next) {
        if (count < part->required || (!part->rest && count > part->arity)) {
          continue;
        }
        if (!first) {
          first = part;
        }
        generic |= part->syntax && part->syntax->type_parameters;
      }
      if (first && first != by_arity) {
        if (generic &&
            (!explicit_args || !first->syntax || !first->syntax->type_parameters ||
             check_type_arity(first->syntax, NULL, explicit_args))) {
          Type isolated = *first;
          isolated.next = NULL;
          failure_result =
              frontend_instantiate_call(f, scope, call, &isolated, context)->result;
        } else if (!generic) {
          failure_result = first->result;
          for (Type *part = first->next; part; part = part->next) {
            if (count >= part->required && (part->rest || count <= part->arity)) {
              if (!failure_result || !part->result) {
                failure_result = NULL;
                break;
              }
              failure_result = intersect_types(f, failure_result, part->result, 0);
            }
          }
        }
      }
    }
    if (selected || by_arity) {
      fn = selected ? selected : by_arity;
    }
  }
  if (!fn || fn->kind != ZX_FUNCTION || !fn->syntax ||
      (fn->syntax->kind != N_FUNCTION && fn->syntax->kind != N_TYPE_FUNCTION) ||
      !fn->syntax->type_parameters) {
    if (fn && fn->kind == ZX_FUNCTION && fn->rest && fn->arity && fn->syntax) {
      Node *param = fn->syntax->items;
      while (param && param->next) {
        param = param->next;
      }
      Type *rest = fn->parameters[fn->arity - 1];
      if (param && param->annotation && param->annotation->type == rest &&
          rest->kind == TYPE_UNION && frontend_kind(rest) == ZX_ARRAY) {
        Type *selected = call_rest(f, scope, call, fn->arity - 1, rest);
        if (selected) {
          Type *copy = frontend_primitive(f, ZX_FUNCTION);
          *copy = *fn;
          copy->syntax = NULL;
          if (selected->syntax && selected->syntax->kind == N_TYPE_TUPLE) {
            expand_tuple_parameters(f, copy, fn->arity - 1, selected);
          } else {
            copy->parameters =
                source_alloc(&f->arena, fn->arity * sizeof *copy->parameters);
            memcpy(copy->parameters, fn->parameters,
                   fn->arity * sizeof *copy->parameters);
            copy->parameters[fn->arity - 1] = selected->element;
          }
          fn = copy;
        }
      }
    }
    if (failure_result) {
      Type *copy = frontend_primitive(f, ZX_FUNCTION);
      *copy = *fn;
      copy->result = failure_result;
      return copy;
    }
    return fn;
  }
  return instantiate_signature(f, scope, call, fn, context, failure_result,
                               CALL_ARGUMENTS);
}

/* An unresolved forward bound can itself have a bound. Follow only bare
 * variables of this signature, stopping at an actual argument or a structured
 * constraint. A chain cannot have more distinct links than there are binders. */
static Type *inferred_bound(Frontend *f, Scope *local, Node *param) {
  Node *bound = param->annotation;
  for (Node *link = local->owner->type_parameters;
       link && bound->kind == N_TYPE_NAME && !bound->items; link = link->next) {
    Symbol *ref = frontend_find(local, bound->text, 1);
    if (!ref || ref->scope != local || !ref->declaration ||
        ref->declaration->kind != N_TYPE_PARAMETER || !ref->declaration->annotation ||
        ref->type->kind != TYPE_UNKNOWN || ref->type->syntax) {
      break;
    }
    bound = ref->declaration->annotation;
  }
  return frontend_type(f, local, copy_type_syntax(f, bound));
}

static Type *instantiate_signature(Frontend *f, Scope *scope, Node *call, Type *fn,
                                   Type *context, Type *failure_result,
                                   ArgumentCheck mode) {
  Node *decl = fn->syntax;
  Scope *local = frontend_scope(f, decl->scope, decl);
  Type *receiver = frontend_call_receiver(f, scope, call);
  if (receiver) {
    frontend_declare(f, local, "this", decl, 1)->type = receiver;
  }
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
      Type *deferred = NULL;
      Node *actual = call->items;
      Node *first = fn->receiver ? decl->items->next : decl->items;
      for (Node *p = first; p; p = p->next, actual = actual->next) {
        if ((param->flags & F_CONST) &&
            (value = infer_const_argument(f, scope, p, param, actual))) {
          break;
        }
        if (p->flags & F_REST) {
          if (p->annotation && p->annotation->kind == N_TYPE_UNION &&
              frontend_kind(p->annotation->type) == ZX_ARRAY) {
            Type *tuple = argument_tuple(f, scope, p, actual);
            if (tuple) {
              value = infer_argument(f, decl->scope, p->annotation, param->text, tuple);
              break;
            }
          }
          /* Infer against the array formed by the remaining arguments. A
           * spread contributes its iterator element, not its container. */
          Type *element = NULL;
          for (; actual; actual = actual->next) {
            Type *item = frontend_infer(f, scope, actual);
            /* Unrelated primitive families do not form a common inference
             * candidate. Keep the first family; argument checking then
             * diagnoses the incompatible argument instead of widening T. */
            int previous_family = element ? inference_primitive(element) : 0;
            int family = inference_primitive(item);
            if (previous_family && family && previous_family != family &&
                direct_rest_parameter(p->annotation, param->text)) {
              continue;
            }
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
        Type *source = inference_value(f, scope, actual);
        if (p->annotation && p->annotation->kind == N_TYPE_FUNCTION &&
            needs_callback_context(actual)) {
          int depends = 0;
          for (Node *input = p->annotation->items; input; input = input->next) {
            depends |= bare_parameter(input->annotation, param->text);
          }
          if (!depends) {
            Type *candidate =
                source->kind == ZX_FUNCTION
                    ? infer_argument(f, local, p->annotation->a, param->text,
                                     callback_result(local, p->annotation, source))
                    : infer_argument(f, local, p->annotation, param->text, source);
            if (candidate && (!deferred || candidate->kind == ZX_NULL ||
                              candidate->kind == ZX_VOID || deferred->kind == ZX_NULL ||
                              deferred->kind == ZX_VOID)) {
              deferred = check_union(f, deferred, candidate);
            }
          }
          continue;
        }
        value = p->annotation
                    ? infer_argument(f, local, p->annotation, param->text, source)
                : p->b && p->type ? infer_default_members(f, p->type, source, param)
                                  : NULL;
        if (source->kind == ZX_FUNCTION && !source->next && source->syntax &&
            source->syntax->type_parameters && p->annotation &&
            p->annotation->kind == N_TYPE_FUNCTION &&
            bare_parameter(p->annotation->a, param->text)) {
          /* A generic callback returns a type in its own scope. Instantiate
           * the entire result, including unions of arrays and nested objects,
           * with the input types already determined by the enclosing call. */
          if (signature_variable(source, value)) {
            value = callback_result(local, p->annotation, source);
          } else if (p->annotation->type && source->syntax->kind == N_TYPE_FUNCTION) {
            Type *target = instantiate_inferred_result(f, local, p->annotation->type);
            value = align_signature(f, source, target)->result;
          }
          if (value && value->kind != ZX_NULL && value->kind != ZX_VOID) {
            deferred = value;
            continue;
          }
        } else if (signature_variable(source, value)) {
          value = NULL;
        }
        /* A nested generic call with no argument candidates can still be
         * inferred from the enclosing call's result. A declared unknown
         * property, by contrast, is a real inference candidate. */
        if (context && value && value->kind == TYPE_UNKNOWN && !value->syntax &&
            actual->kind == N_OBJECT && p->annotation &&
            p->annotation->kind == N_TYPE_OBJECT) {
          for (Node *entry = actual->items; entry; entry = entry->next) {
            Node *nested = entry->a;
            if (!nested || nested->kind != N_CALL || nested->items ||
                nested->a->annotation || nested->type != value || !nested->a->type ||
                !nested->a->type->syntax || !nested->a->type->syntax->type_parameters) {
              continue;
            }
            value = NULL;
            break;
          }
        }
        if (value && p->annotation &&
            (bare_parameter(p->annotation, param->text) ||
             p->annotation->kind == N_TYPE_OBJECT ||
             p->annotation->kind == N_TYPE_FUNCTION) &&
            !(actual->flags & F_SPREAD) && p->next && actual->next) {
          value = direct_candidates(f, scope, p, actual, param, value);
        }
        if (value) {
          break;
        }
      }
      value = callback_input(f, scope, first, call->items, param->text, value);
      if (!value) {
        value = deferred;
      }
      if (!value && fn->receiver && receiver) {
        value = infer_argument(f, decl->scope, decl->items->annotation, param->text,
                               receiver);
      }
      if (context && (!value || inference_primitive(value))) {
        Type *expected = contextual_argument(f, fn, param, context);
        if (!value) {
          value = expected;
        } else if (expected &&
                   (expected->kind == TYPE_LITERAL || expected->kind == TYPE_UNION) &&
                   primitive_constraint(expected, 0)) {
          value = literal_candidates(f, scope, first, call->items, param, value);
        }
      }
      if (!value) {
        value = infer_key_record(f, scope, first, call->items, param);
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
    if (mode != SHARED_ARGUMENTS &&
        !check_type_arguments(f, local, decl->type_parameters, call->a->annotation,
                              mode)) {
      return mode == PROBE_ARGUMENTS ? NULL : frontend_primitive(f, TYPE_ANY);
    }
  } else {
    /* Infer all arguments before checking self and forward references in
     * their constraints. An invalid candidate is checked against the bound
     * as a value argument, at the call site. */
    for (Node *param = decl->type_parameters; param; param = param->next) {
      if (param->annotation) {
        Symbol *binding = frontend_find(local, param->text, 1);
        Type *bound = inferred_bound(f, local, param);
        if (primitive_constraint(bound, 0)) {
          Node *first = fn->receiver ? decl->items->next : decl->items;
          binding->type =
              literal_candidates(f, scope, first, call->items, param, binding->type);
        }
        if (!satisfies_constraint(binding->type, bound)) {
          binding->type = bound;
        }
      }
    }
  }
  Type *t = frontend_primitive(f, ZX_FUNCTION);
  *t = *fn;
  t->syntax = NULL;
  if (fn->receiver && !fn->implicit_receiver && decl->items &&
      decl->items->annotation) {
    t->receiver = frontend_type(f, local, copy_type_syntax(f, decl->items->annotation));
  }
  t->parameters = source_alloc(&f->arena, t->arity * sizeof *t->parameters);
  size_t index = 0;
  for (Node *p = decl->items; p && index < t->arity; p = p->next) {
    if (fn->receiver && p == decl->items) {
      continue;
    }
    t->parameters[index] =
        p->annotation ? frontend_type(f, local, copy_type_syntax(f, p->annotation))
                      : instantiate_inferred_result(f, local, fn->parameters[index]);
    if ((p->flags & F_REST) && t->parameters[index]->kind == TYPE_UNION &&
        frontend_kind(t->parameters[index]) == ZX_ARRAY) {
      Type *selected = call_rest(f, scope, call, index, t->parameters[index]);
      if (selected) {
        t->parameters[index] = selected;
      }
    }
    if ((p->flags & F_REST) && t->parameters[index]->kind == ZX_ARRAY) {
      Type *rest = t->parameters[index];
      if (rest->syntax && rest->syntax->kind == N_TYPE_TUPLE) {
        expand_tuple_parameters(f, t, index, rest);
        break;
      }
      t->parameters[index] = rest->element;
    } else if ((p->flags & F_OPTIONAL) && p->annotation) {
      t->parameters[index] =
          frontend_union(f, t->parameters[index], frontend_undefined(f));
    }
    index++;
  }
  Node *result = decl->kind == N_TYPE_FUNCTION ? decl->a : decl->annotation;
  if (result) {
    Node *parameters = fn->receiver ? decl->items->next : decl->items;
    t->result = function_result(f, local, t, parameters, copy_type_syntax(f, result));
  } else {
    t->result = instantiate_inferred_result(f, local, fn->result);
  }
  if (failure_result) {
    t->result = failure_result;
  }
  return t;
}
