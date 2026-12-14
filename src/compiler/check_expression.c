#include "check.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* TypeScript sources are always strict: eval and arguments cannot be written. */
static void check_strict_write(Check *c, Node *target) {
  (void)c;
  if (target->kind == N_NAME && target->text &&
      (!strcmp(target->text, "eval") || !strcmp(target->text, "arguments")) &&
      !frontend_javascript_source(target->source)) {
    source_diagnostic(target->source, target->start,
                      "TS1100: Invalid use of '%s' in strict mode.", target->text);
  }
}

/* Strict arithmetic and ordered comparisons reject nullish literals at the
 * operand. String concatenation and equality have separate coercion rules. */
static void check_nullish_literal(Node *value) {
  if (value->kind == N_NULL || value->kind == N_UNDEFINED) {
    source_diagnostic(value->source, value->start,
                      "TS18050: The value '%s' cannot be used here.",
                      value->kind == N_NULL ? "null" : "undefined");
  }
}

/* A union can be tested when at least one branch can hold an object. A
 * constructor on the right, by contrast, must work for every branch. */
static int primitive_instance_operand(Type *t) {
  if (t->kind == TYPE_UNION) {
    return primitive_instance_operand(t->element) &&
           primitive_instance_operand(t->result);
  }
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER && t->element) {
    return primitive_instance_operand(t->element);
  }
  return t->kind == TYPE_LITERAL || t->kind == ZX_STRING || t->kind == ZX_BOOLEAN ||
         t->kind == ZX_NUMBER || t->kind == ZX_VOID || t->kind == ZX_NULL ||
         t->kind == TYPE_BIGINT || t->kind == TYPE_SYMBOL || t->kind == TYPE_NEVER;
}

/* Built-in constructors also serve as namespaces in the type environment.
 * Resolve the binding so a local variable with the same name is checked. */
static int intrinsic_instance_target(Node *n) {
  if (n->kind != N_NAME) {
    return 0;
  }
  Symbol *s = frontend_resolve(n->symbol);
  int op;
  return frontend_builtin(n) >= 0 || frontend_view_call(n, &op) ||
         (s && s->builtin == -2 &&
          (!strcmp(s->name, "Iterator") || !strcmp(s->name, "ShadowRealm")));
}

static int instance_target(Type *t, unsigned depth) {
  if (!t || depth > 64) {
    return 0;
  }
  if (t->kind == ZX_FUNCTION || t->kind == TYPE_ANY || t->kind == TYPE_NEVER) {
    return 1;
  }
  if (t->kind == TYPE_UNION) {
    return instance_target(t->element, depth + 1) &&
           instance_target(t->result, depth + 1);
  }
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    return instance_target(t->element, depth + 1);
  }
  if (frontend_has_instance_method(t)) {
    return 1;
  }
  return t->syntax && t->syntax->kind == N_INTERFACE && t->syntax->a &&
         instance_target(t->syntax->a->type, depth + 1);
}

static Type *primitive(Check *c, int kind) {
  return frontend_primitive(c->frontend, kind);
}

/* Distinguish missing required fields from a conflicting field type. */
void require_type(Node *node, Type *value, Type *expected) {
  if (!expected || !value || check_assignable(value, expected, 0)) {
    return;
  }
  if (expected->kind == ZX_OBJECT && !expected->library_name &&
      (value->kind == ZX_OBJECT || value->kind == ZX_ARRAY) &&
      !(node->flags & F_GENERATOR) && !value->library_name &&
      !(expected->syntax && expected->syntax->kind == N_TYPE_INTERSECTION) &&
      !(value->syntax && value->syntax->kind == N_TYPE_PARAMETER) &&
      !(expected->syntax && expected->syntax->kind == N_TYPE_PARAMETER)) {
    size_t count = 0;
    const char *name = NULL;
    for (Symbol *p = expected->properties; p; p = p->next) {
      if (p->optional || !p->name || !strcmp(p->name, "toString") ||
          (value->kind == ZX_ARRAY && !strcmp(p->name, "length"))) {
        continue;
      }
      Symbol *q = value->properties;
      while (q && strcmp(q->name, p->name)) {
        q = q->next;
      }
      if (!q) {
        count++;
        name = p->name;
      }
    }
    if (count == 1) {
      source_diagnostic(
          node->source, node->start,
          "TS2741: Property '%s' is missing but required in the target type.", name);
      return;
    }
    if (count > 1) {
      source_diagnostic(node->source, node->start,
                        count <= 5
                            ? "TS2739: The value is missing %zu required properties."
                            : "TS2740: The value is missing %zu required properties.",
                        count);
      return;
    }
  }
  source_diagnostic(node->source, node->start,
                    "TS2322: value is not assignable to the declared type");
}

static void require_array_item(Node *node, Type *value, Type *array) {
  if (array->kind == TYPE_UNION) {
    require_array_item(node, value, array->element);
    require_array_item(node, value, array->result);
  } else if (!check_assignable(value, array->element, 0)) {
    source_error(node->source, node->start,
                 "TS2345: argument is not assignable to the array element type");
  }
}

static Type *literal(Check *c, Node *n, int kind) {
  return frontend_literal(c->frontend, n, kind);
}

/* After a write, a union target holds one of the alternatives that accept
 * the written object or array, with that alternative's declared members. */
static Type *assigned_alternatives(Frontend *f, Type *target, Type *value) {
  if (target->kind != TYPE_UNION) {
    return check_assignable(value, target, 0) ? target : NULL;
  }
  Type *left = assigned_alternatives(f, target->element, value);
  Type *right = assigned_alternatives(f, target->result, value);
  return left && right ? frontend_union(f, left, right) : left ? left : right;
}

/* An assigned union keeps its primitive alternatives. Each object or array
 * alternative takes the declared alternatives that accept it, so a binding
 * keeps one identity for a type that reaches it through several modules. */
static Type *assigned_union(Frontend *f, Type *target, Type *value) {
  if (value->kind == TYPE_UNION) {
    Type *left = assigned_union(f, target, value->element);
    Type *right = assigned_union(f, target, value->result);
    return left && right ? check_union(f, left, right) : left ? left : right;
  }
  if (value->kind != ZX_OBJECT && value->kind != ZX_ARRAY) {
    return value;
  }
  Type *accepting = assigned_alternatives(f, target, value);
  return accepting ? accepting : value;
}

/* Keys have a declared set of possible names. Copying them into a mutable
 * object does not turn them into unrestricted strings. */
static int declared_keys(const Type *type) {
  if (type->kind == TYPE_UNION) {
    return declared_keys(type->element) && declared_keys(type->result);
  }
  return type->kind == TYPE_LITERAL && type->syntax &&
         type->syntax->kind == N_TYPE_KEYOF;
}

static Type *widen(Type *t) {
  if (t && declared_keys(t)) {
    return t;
  }
  if (t && t->kind == TYPE_UNION && frontend_kind(t) <= ZX_STRING) {
    return widen(t->element);
  }
  /* A marked enum member widens to its whole enum, not its primitive. */
  return t && t->kind == TYPE_LITERAL ? (t->result ? t->result : t->element) : t;
}

static Type *strip_nullish(Frontend *f, Type *t) {
  return check_without(f, check_without(f, t, ZX_NULL), ZX_VOID);
}

static int can_be_nullish(const Type *type) {
  if (!type || type->kind == TYPE_ANY || type->kind == TYPE_UNKNOWN ||
      type->kind == ZX_VOID || type->kind == ZX_NULL) {
    return 1;
  }
  return type->kind == TYPE_UNION &&
         (can_be_nullish(type->element) || can_be_nullish(type->result));
}

/* A redundant optional access on a required value cannot short-circuit.
 * Earlier links in the same chain can still contribute undefined. */
int check_optional_descent(Node *n) {
  for (; n; n = n->a) {
    if ((n->flags & F_OPTIONAL) && n->a && can_be_nullish(n->a->type)) {
      return 1;
    }
    if (!(n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL ||
          n->kind == N_NON_NULL || n->kind == N_CAST)) {
      return 0;
    }
  }
  return 0;
}

/* A protected member may be read through an instance of the enclosing
 * class or one of its subclasses. A sibling receiver is not sufficient. */
static void check_access(Check *c, Node *n, Type *object, const char *name) {
  if (!object || !object->syntax || !(object->syntax->flags & F_CLASS)) {
    return;
  }
  Symbol *member = object->properties;
  while (member && strcmp(member->name, name)) {
    member = member->next;
  }
  if (!member || !member->declaration || !(member->declaration->flags & F_PROTECTED)) {
    return;
  }
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    Node *owner = scope->owner;
    if (!owner || owner->kind != N_FUNCTION || !(owner->flags & F_CLASS) ||
        !owner->annotation) {
      continue;
    }
    Type *receiver = object;
    for (unsigned depth = 0; receiver && receiver->syntax && depth < 64; depth++) {
      Node *shape = receiver->syntax;
      if (shape == owner->annotation || (shape->source == owner->annotation->source &&
                                         shape->start == owner->annotation->start)) {
        return;
      }
      receiver = shape->c ? shape->c->type : NULL;
    }
  }
  source_diagnostic(n->source, n->name_start ? n->name_start : n->start,
                    "TS2445: property %s is protected", name);
}

static Type *property(Check *c, Node *n, Type *object, const char *name) {
  check_access(c, n, object, name);
  Type *value = check_property(c->frontend, object, name);
  if (value) {
    return value;
  }
  if (!check_without(c->frontend, object, ZX_VOID) || object->kind == TYPE_UNION) {
    Type *nonnull = check_without(c->frontend,
                                  check_without(c->frontend, object, ZX_VOID), ZX_NULL);
    if (nonnull && (value = check_property(c->frontend, nonnull, name))) {
      source_diagnostic(n->source, n->start,
                        "TS18048: value is possibly undefined or null");
      return value;
    }
  }
  source_diagnostic(n->source, n->name_start ? n->name_start : n->start,
                    "TS2339: property %s does not exist on this type", name);
  return primitive(c, TYPE_ANY);
}

static void check_field_write(Node *, Type *);

static Type *writable_member(Check *c, Node *member, Type *current) {
  // A remembered access can skip its children. Resolve the receiver
  // before looking up the writable field, rather than using its cache.
  Type *object = check_expression(c, member->a, NULL);
  check_field_write(member, object);
  if (object->numeric_view && member->kind == N_GET) {
    source_error(member->source, member->start,
                 "TS2540: typed array metadata is read only");
  }
  if (frontend_readonly_array(object)) {
    source_error(member->source, member->start,
                 "TS2542: cannot write to a readonly array");
  }
  if (member->kind == N_GET) {
    return check_property(c->frontend, object, member->text);
  } else if (object->element) {
    return frontend_kind(object) == ZX_ARRAY ? frontend_element(c->frontend, object)
                                             : object->element;
  }
  return current;
}

static void assign_pattern(Check *c, Node *n, Type *t, Node *value) {
  if (n->kind == N_GET || n->kind == N_INDEX) {
    Type *current = check_expression(c, n, NULL);
    require_type(n, t, writable_member(c, n, current));
    return;
  }
  if (n->kind == N_NAME) {
    Symbol *symbol = frontend_resolve(n->symbol);
    if (!symbol) {
      source_error(n->source, n->start, "TS2304: unknown binding %s", n->text);
    }
    if (symbol->declaration && (symbol->declaration->flags & F_CONST)) {
      source_error(n->source, n->start, "TS2588: cannot assign to a constant");
    }
    Type *declared = frontend_symbol_type(c->frontend, symbol);
    require_type(n, t, declared);
    check_remember(c, n, t);
    return;
  }
  /* In [x, [y]] = [1, [2]], the second target receives just [2], not
   * the widened union of both source elements. A spread ends the known
   * positional prefix. Reuse the types from checking the RHS once. */
  int literal = n->kind == N_ARRAY && value && value->kind == N_ARRAY && !value->b;
  Node *position = literal ? value->items : NULL;
  size_t index = 0;
  for (Node *part = n->items; part; part = part->next, index++) {
    if (position && (position->flags & F_SPREAD)) {
      literal = 0;
      position = NULL;
    }
    Node *element = position;
    if (position) {
      position = position->next;
    }
    if (part->kind == N_EMPTY) {
      continue;
    }
    if (part->c) {
      check_expression(c, part->c, NULL);
    }
    Type *item;
    if (part->flags & F_REST) {
      item = frontend_rest_type(c->frontend, t, n, index);
      element = NULL;
    } else if (literal) {
      item = element ? element->type : frontend_undefined(c->frontend);
    } else if (n->kind == N_ARRAY) {
      item = frontend_index_type(c->frontend, t, index);
    } else if (part->c) {
      item = primitive(c, TYPE_ANY);
    } else if (part->b && value && value->kind == N_OBJECT &&
               !check_property(c->frontend, t, part->text)) {
      item = frontend_undefined(c->frontend);
    } else {
      item = property(c, part, t, part->text);
    }
    if (!item) {
      source_error(n->source, n->start, "TS2488: assignment requires an iterable");
    }
    if (part->b) {
      Type *initial = check_expression(c, part->b, NULL);
      item =
          check_union(c->frontend, check_without(c->frontend, item, ZX_VOID), initial);
    }
    assign_pattern(c, part->a, item, element);
  }
}

static void pattern(Check *c, Node *n, Type *t) {
  if (n->kind == N_NAME) {
    Symbol *s = frontend_resolve(n->symbol);
    if (s) {
      s->type = t;
    }
    return;
  }
  size_t index = 0;
  for (Node *b = n->items; b; b = b->next, index++) {
    if (b->kind != N_EMPTY) {
      if ((b->flags & F_REST) && n->kind == N_OBJECT && t->kind != TYPE_ANY &&
          !check_assignable(t, primitive(c, TYPE_NON_PRIMITIVE), 0)) {
        source_error(b->source, b->start,
                     "TS2700: Rest types may only be created from object types.");
      }
      if ((b->flags & F_REST) && n->kind == N_ARRAY &&
          !frontend_iteration_element(c->frontend, t)) {
        source_error(b->source, b->start,
                     "TS2488: An array binding requires an iterable.");
      }
      if (b->c) {
        check_expression(c, b->c, NULL);
      }
      Type *item = b->flags & F_REST    ? frontend_rest_type(c->frontend, t, n, index)
                   : n->kind == N_ARRAY ? frontend_index_type(c->frontend, t, index)
                   : b->c               ? primitive(c, TYPE_ANY)
                                        : check_property(c->frontend, t, b->text);
      if (!item) {
        item = primitive(c, TYPE_UNKNOWN);
      }
      if (b->b) {
        Type *present = check_without(c->frontend, item, ZX_VOID);
        Type *initial = check_expression(c, b->b, present);
        if (present && present->kind != TYPE_NEVER) {
          require_type(b, initial, widen(present));
        } else {
          present = widen(initial);
        }
        item = present;
      }
      pattern(c, b->a, item);
    }
  }
}

/* Track paths that can still reach the end of the constructor with the
 * field unassigned. A throw never produces an instance. Returning this
 * before assignment remains an error even if a later path assigns it. */
enum { FIELD_PENDING = 1, FIELD_EARLY_RETURN = 2 };

static int field_paths(Node *n, const char *key) {
  if (!n) {
    return FIELD_PENDING;
  }
  switch (n->kind) {
  case N_BLOCK: {
    int paths = FIELD_PENDING;
    for (Node *s = n->items; s && (paths & FIELD_PENDING); s = s->next) {
      paths = (paths & FIELD_EARLY_RETURN) | field_paths(s, key);
    }
    return paths;
  }
  case N_IF:
    return field_paths(n->b, key) | field_paths(n->c, key);
  case N_THROW:
    return 0;
  case N_RETURN:
    return FIELD_EARLY_RETURN;
  case N_TRY: {
    int paths = field_paths(n->a, key);
    if (n->c) {
      paths |= field_paths(n->c, key);
    }
    return n->d && !field_paths(n->d, key) ? 0 : paths;
  }
  case N_EXPR: {
    Node *expr = n->a;
    if (expr->kind == N_BINARY && !strcmp(expr->text, "=")) {
      Node *left = expr->a;
      const char *name = left->kind == N_GET ? left->text
                         : left->kind == N_INDEX && left->b->kind == N_STRING
                             ? left->b->text
                             : NULL;
      if (name && !strcmp(name, key) && left->a->kind == N_NAME &&
          !strcmp(left->a->text, "this")) {
        return 0;
      }
    }
    break;
  }
  }
  return FIELD_PENDING;
}

/* A method name is checked in its declaration context, outside the flow
 * of its body. Its key still needs normal lookup and type checking. */
static Type *check_member_name(Check *c, Node *key, Type *expected) {
  int outer = c->in_member_name;
  c->in_member_name = 1;
  Type *type = check_expression(c, key, expected);
  c->in_member_name = outer;
  return type;
}

static int class_key_reference(Node *n) {
  return n && n->kind == N_NAME && !strncmp(n->text, "[[ClassKey", 10);
}

static void check_class_key(Check *c, Node *key) {
  if (!key || key->kind == N_FUNCTION) {
    return;
  }
  if (key->kind == N_NAME && key->symbol && !check_known(c, key)) {
    Node *decl = key->symbol->declaration;
    if (decl && decl->kind == N_BIND && (decl->flags & F_VAR) &&
        !(decl->flags & F_AMBIENT) && !decl->annotation && !decl->b &&
        decl->a->kind == N_NAME) {
      source_diagnostic(
          decl->source, decl->start,
          "TS7034: Variable '%s' implicitly has type 'any' in some locations "
          "where its type cannot be determined.",
          key->text);
      source_diagnostic(key->source, key->start,
                        "TS7005: Variable '%s' implicitly has an 'any' type.",
                        key->text);
    }
  }
  check_class_key(c, key->a);
  check_class_key(c, key->b);
  check_class_key(c, key->c);
  for (Node *item = key->items; item; item = item->next) {
    check_class_key(c, item);
  }
}

static void check_class_fields(Check *c, Node *n) {
  Node *shape = n->annotation;
  if (!(n->flags & F_CLASS) || !shape || shape->kind != N_TYPE_OBJECT ||
      (shape->flags & F_AMBIENT)) {
    return;
  }
  for (int i = 0; i < 2; i++) {
    Node *members = i ? n->b : shape;
    for (Node *field = members ? members->items : NULL; field; field = field->next) {
      check_class_key(c, field->d);
    }
  }
  for (int i = 0; i < 2; i++) {
    Node *members = i ? n->b : shape;
    for (Node *field = members ? members->items : NULL; field; field = field->next) {
      if (field->c && (field->flags & F_OMITTED)) {
        source_diagnostic(
            field->source, field->name_start ? field->name_start : field->start,
            "TS7032: Setter '%s' implicitly has an 'any' type.", field->text);
      }
    }
  }
  for (Node *field = shape->items; field; field = field->next) {
    if (field->annotation && field->annotation->kind == N_TYPE_FUNCTION &&
        field->annotation->a && (field->annotation->a->flags & F_OMITTED)) {
      source_diagnostic(
          field->source, field->start,
          "TS7010: '%s' lacks a return-type annotation and implicitly has an "
          "'any' return type.",
          field->text);
    }
    if ((field->flags & F_TYPE_ONLY) || field->b || field->c || !field->annotation ||
        !field->text || !strcmp(field->text, "[]") ||
        (field->flags & (F_DEFINITE | F_OPTIONAL | F_AMBIENT | F_ABSTRACT))) {
      continue;
    }
    size_t start = field->name_start ? field->name_start : field->start;
    char first = field->source->text[start];
    if (first == '\'' || first == '"' || (first >= '0' && first <= '9')) {
      continue;
    }
    Type *type = frontend_type(c->frontend, n->scope, field->annotation);
    if (!check_assignable(frontend_undefined(c->frontend), type, 0) &&
        field_paths(n->a, field->text)) {
      source_diagnostic(field->source, field->start,
                        "TS2564: property %s has no initializer and is not definitely "
                        "assigned in the constructor",
                        field->text);
    }
  }
}

static Type *function(Check *c, Node *n, Type *expected) {
  expected = check_without(c->frontend, check_without(c->frontend, expected, ZX_VOID),
                           ZX_NULL);
  /* A union with a single callable alternative still supplies a signature. */
  if (expected && expected->kind == TYPE_UNION &&
      ((expected->element->kind == ZX_FUNCTION) !=
       (expected->result->kind == ZX_FUNCTION))) {
    expected =
        expected->element->kind == ZX_FUNCTION ? expected->element : expected->result;
  }
  if (expected && expected->kind == TYPE_UNION &&
      expected->element->kind == ZX_FUNCTION && expected->result->kind == ZX_FUNCTION) {
    Type *a = expected->element, *b = expected->result;
    int compatible = a->arity == b->arity && a->rest == b->rest;
    for (size_t i = 0; compatible && i < a->arity; i++) {
      compatible = check_assignable(a->parameters[i], b->parameters[i], 0) &&
                   check_assignable(b->parameters[i], a->parameters[i], 0);
    }
    if (compatible) {
      Type *combined = primitive(c, ZX_FUNCTION);
      *combined = *a;
      combined->result = check_union(c->frontend, a->result, b->result);
      expected = combined;
    }
  }
  if ((n->flags & F_CLASS) && !(n->flags & F_CHECKED)) {
    /* Check definite assignment in declaration order. A later recursive
     * field type should not preempt an earlier uninitialized field. */
    if (n->type_parameters) {
      frontend_declare_type_parameters(c->frontend, n->scope, n);
    }
    check_class_fields(c, n);
  }
  /* A predicate may query typeof on its own contextually typed parameter. */
  if (n->annotation && n->annotation->kind == N_TYPE_PREDICATE && expected &&
      expected->kind == ZX_FUNCTION && !(n->flags & F_CHECKED)) {
    size_t index = 0;
    for (Node *p = n->items; p && index < expected->arity; p = p->next, index++) {
      if (!p->annotation && !p->b && p->a->kind == N_NAME) {
        pattern(c, p->a, expected->parameters[index]);
      }
    }
  }
  Type *t = frontend_infer(c->frontend, n->scope, n);
  if (n->flags & F_CHECKED) {
    return t;
  }
  n->flags |= F_CHECKED;
  if ((n->flags & F_CLASS) && n->annotation && n->annotation->kind == N_TYPE_OBJECT) {
    Node *shape = n->annotation;
    for (Node *implementation = shape->d; implementation;
         implementation = implementation->next) {
      Type *target = frontend_type(c->frontend, n->scope, implementation);
      if (!check_assignable(n->type->result, target, 0)) {
        source_diagnostic(n->source, n->start,
                          "TS2420: class incorrectly implements %s",
                          implementation->text ? implementation->text : "interface");
      }
    }
  }
  size_t i = 0;
  Node *first = n->items;
  if (t->receiver) {
    pattern(c, first->a, t->receiver);
    first = first->next;
  }
  for (Node *p = first; p; p = p->next, i++) {
    Type *value = t->parameters[i];
    if (!p->annotation && !p->b && expected && expected->kind == ZX_FUNCTION &&
        (i < expected->arity || expected->rest)) {
      value = t->parameters[i] =
          expected->parameters[i < expected->arity ? i : expected->arity - 1];
    } else if (value->kind == TYPE_UNKNOWN && !p->annotation && expected &&
               expected->kind == TYPE_ANY && expected->name &&
               !strcmp(expected->name, "WebIDL")) {
      value = t->parameters[i] = expected;
    } else if (value->kind == TYPE_UNKNOWN && !p->annotation) {
      if (p->flags & F_REST) {
        source_diagnostic(p->source, p->start,
                          "TS7019: Rest parameter implicitly has an 'any[]' type.");
      } else if (p->a->kind != N_NAME) {
        source_diagnostic(p->source, p->start,
                          "TS7031: binding element implicitly has an 'any' type");
      } else {
        source_diagnostic(
            p->source, p->start,
            "TS7006: parameter requires a type or a contextual function type");
      }
      /* Continue checking the body with the implicit type just diagnosed. */
      value = t->parameters[i] = primitive(c, TYPE_ANY);
    }
    if (p->b) {
      Type *initial = check_expression(c, p->b, value);
      require_type(p, initial, value);
    }
    if (p->b) {
      value = check_without(c->frontend, value, ZX_VOID);
    }
    if (p->flags & F_REST) {
      if (!p->annotation) {
        p->type = primitive(c, ZX_ARRAY);
        p->type->element = value;
      }
      value = p->type;
    }
    p->type = value;
    pattern(c, p->a, value);
  }
  Check child = *c;
  child.scope = n->scope;
  child.labels = NULL;
  child.result = NULL;
  if ((n->flags & F_GENERATOR) && expected && expected->kind == ZX_FUNCTION &&
      expected->result && expected->result->name &&
      (!strcmp(expected->result->name, "Iterable") ||
       !strcmp(expected->result->name, "Iterator") ||
       !strcmp(expected->result->name, "Generator"))) {
    child.yield_context = expected->result;
  } else if (!n->text || strcmp(n->text, "#resume")) {
    child.yield_context = NULL;
  }
  child.expected_result = n->annotation                               ? t->result
                          : expected && expected->kind == ZX_FUNCTION ? expected->result
                                                                      : NULL;
  child.in_loop = 0;
  child.switch_break = NULL;
  child.in_async = !!(n->flags & F_ASYNC);
  if (child.in_async && child.expected_result &&
      child.expected_result->kind == TYPE_PROMISE) {
    child.expected_result = child.expected_result->element;
  }
  /* A generator body returns the iterator object, so an Iterable annotation
   * expects the iterator its method produces. */
  if ((n->flags & F_GENERATOR) && child.expected_result &&
      child.expected_result->name && !strcmp(child.expected_result->name, "Iterable")) {
    Type *iterator =
        check_property(c->frontend, child.expected_result, "[Symbol.iterator]");
    if (iterator && iterator->result) {
      child.expected_result = iterator->result;
    }
  }
  if (n->a->kind == N_BLOCK) {
    int terminal = check_statement(&child, n->a);
    if (!n->annotation) {
      t->result = child.result ? child.result : primitive(c, ZX_VOID);
      if (!terminal && child.result) {
        t->result =
            check_union(c->frontend, t->result, frontend_undefined(c->frontend));
      }
    }
  } else {
    Type *value = check_expression(&child, n->a, child.expected_result);
    if (!child.expected_result || child.expected_result->kind != ZX_VOID) {
      require_type(n->a, value, child.expected_result);
    }
    if (!n->annotation) {
      t->result = value;
    }
  }
  if (n->flags & F_ASYNC) {
    if (n->annotation && t->result->kind != TYPE_PROMISE) {
      source_error(n->source, n->start,
                   "TS1064: the return type of an async function must be Promise<T>");
    }
    if (!n->annotation) {
      t->result = frontend_promise(c->frontend, t->result);
    }
  }
  return t;
}

static size_t argument_count(Node *list) {
  size_t count = 0;
  for (; list; list = list->next) {
    count++;
  }
  return count;
}

static Type *string_call(Check *c, Node *node, const char *name, size_t count) {
  Frontend *f = c->frontend;
  const ZxStringMethod *method = frontend_string_method(name);
  if (!method) {
    source_error(node->source, node->start, "unsupported string method %s", name);
  }
  if (count < method->required || count > method->maximum) {
    source_error(node->source, node->start, "TS2554: invalid argument count for %s",
                 name);
  }
  size_t i = 0;
  for (Node *arg = node->items; arg; arg = arg->next, i++) {
    int kind = i ? method->second : method->first;
    if (kind == ZX_REPLACEMENT) {
      Type *callback = primitive(c, ZX_FUNCTION);
      callback->arity = 3;
      callback->parameters = source_alloc(&f->arena, 3 * sizeof *callback->parameters);
      callback->parameters[0] = callback->parameters[2] = primitive(c, ZX_STRING);
      callback->parameters[1] = primitive(c, ZX_NUMBER);
      Type *pattern = node->items->type;
      if (pattern && pattern->name && !strcmp(pattern->name, "RegExp")) {
        /* Captured groups, offset, source and optionally named groups. */
        callback->arity = 2;
        callback->rest = 1;
        callback->parameters[1] = primitive(c, TYPE_ANY);
      }
      callback->result = primitive(c, ZX_STRING);
      Type *actual =
          check_expression(c, arg, arg->kind == N_FUNCTION ? callback : NULL);
      require_type(arg, actual,
                   actual->kind == ZX_FUNCTION ? callback : primitive(c, ZX_STRING));
      continue;
    }
    Type *expected;
    if (kind == ZX_PATTERN) {
      expected = check_union(f, primitive(c, ZX_STRING), frontend_regexp(f));
    } else if (i == 2 && !strcmp(name, "localeCompare")) {
      expected = primitive(c, ZX_OBJECT);
    } else if (kind == ZX_LOCALES) {
      Type *locales = primitive(c, ZX_ARRAY);
      locales->element = primitive(c, ZX_STRING);
      expected = check_union(f, locales->element, locales);
    } else {
      expected = primitive(c, kind);
    }
    if (i >= method->required && method->maximum != SIZE_MAX) {
      expected = check_union(f, expected, frontend_undefined(f));
    }
    if ((arg->flags & F_SPREAD) && method->maximum == SIZE_MAX) {
      Type *items = primitive(c, ZX_ARRAY);
      items->element = expected;
      require_type(arg, check_expression(c, arg->a, items), items);
    } else {
      require_type(arg, check_expression(c, arg, expected), expected);
    }
  }
  return frontend_string_result(f, method);
}

static Type *array_call(Check *c, Node *n, Type *receiver, const ArrayMethod *method,
                        size_t count, Type *context) {
  Frontend *f = c->frontend;
  if (method->mutates && frontend_readonly_array(receiver)) {
    source_error(n->source, n->start, "TS2339: %s is unavailable on a readonly array",
                 method->name);
  }
  if (count < method->min || count > method->max) {
    source_error(n->source, n->start, "TS2554: invalid argument count for %s",
                 method->name);
  }
  Type *item = frontend_element(f, receiver);
  Type *mapped = NULL, *accumulator = item;
  int kind = method->arguments;
  if (kind == ARRAY_REDUCER && n->a->annotation) {
    if (n->a->annotation->next || count != 2) {
      source_error(
          n->source, n->start,
          "TS2558: typed reduction needs one type argument and an initializer");
    }
    accumulator = frontend_type(f, c->scope, n->a->annotation);
    Node *initial = n->items->next;
    require_type(initial, check_expression(c, initial, accumulator), accumulator);
  } else if (kind == ARRAY_REDUCER && count == 2) {
    accumulator = widen(check_expression(c, n->items->next, NULL));
  }
  size_t i = 0;
  for (Node *arg = n->items; arg; arg = arg->next, i++) {
    if (kind == ARRAY_VISITOR || kind == ARRAY_REDUCER || kind == ARRAY_COMPARATOR) {
      Type *callback = primitive(c, ZX_FUNCTION);
      callback->arity = kind == ARRAY_REDUCER ? 4 : kind == ARRAY_COMPARATOR ? 2 : 3;
      callback->parameters =
          source_alloc(&f->arena, callback->arity * sizeof *callback->parameters);
      size_t start = 0;
      if (kind == ARRAY_REDUCER) {
        callback->parameters[start++] = accumulator;
      }
      callback->parameters[start++] = item;
      if (kind == ARRAY_COMPARATOR) {
        callback->parameters[start] = item;
        callback->result = primitive(c, ZX_NUMBER);
      } else {
        callback->parameters[start++] = primitive(c, ZX_NUMBER);
        callback->parameters[start] = receiver;
        callback->result =
            kind == ARRAY_REDUCER ? accumulator : primitive(c, TYPE_UNKNOWN);
      }
      Type *declared = NULL;
      if (method->result == ARRAY_MAPPED && !receiver->numeric_view) {
        if (n->a->annotation) {
          if (n->a->annotation->next) {
            source_error(n->source, n->start, "TS2558: map takes one type argument");
          }
          declared = frontend_type(f, c->scope, n->a->annotation);
          callback->result = declared;
        } else if (context && context->kind == ZX_ARRAY && context->element) {
          callback->result = context->element;
        }
      }
      Type *fn = check_expression(c, arg, callback);
      if (kind == ARRAY_COMPARATOR && fn->kind == ZX_VOID) {
        break;
      }
      if (fn->kind != ZX_FUNCTION || !check_assignable(fn, callback, 0)) {
        source_error(arg->source, arg->start, "TS2345: incompatible callback for %s",
                     method->name);
      }
      mapped = declared ? declared : fn->result;
      if (receiver->numeric_view && method->result == ARRAY_MAPPED) {
        require_type(arg, mapped, item);
      }
      break;
    }
    if (kind == ARRAY_CONCAT) {
      Type *value = check_expression(c, arg, NULL);
      if (!check_assignable(value, item, 0)) {
        Type *element = frontend_element(f, value);
        if (!element || !check_assignable(element, item, 0)) {
          source_error(arg->source, arg->start, "TS2345: invalid concat element");
        }
      }
    } else if (kind == ARRAY_ITEMS || (kind == ARRAY_SEARCH && i == 0) ||
               (kind == ARRAY_REPLACE && i == 1) || (kind == ARRAY_SPLICE && i >= 2)) {
      if ((arg->flags & F_SPREAD) && (kind == ARRAY_ITEMS || kind == ARRAY_SPLICE)) {
        Type *spread = check_expression(c, arg->a, NULL);
        Type *element = frontend_iteration_element(f, spread);
        if (!element) {
          source_error(arg->source, arg->start, "TS2488: spread requires an iterable");
        }
        require_array_item(arg, element, receiver);
      } else {
        require_array_item(arg, check_expression(c, arg, item), receiver);
      }
    } else {
      Type *index = primitive(c, ZX_NUMBER);
      if (i >= method->min) {
        index = frontend_union(f, index, frontend_undefined(f));
      }
      require_type(arg, check_expression(c, arg, index), index);
    }
  }
  return frontend_array_result(f, method, receiver, mapped, accumulator, n->items);
}

static Type *check_numeric_source(Check *c, Node *arg, Type *source, Type *expected) {
  Type *element = frontend_element(c->frontend, source);
  if (!element || !check_assignable(element, expected, 0)) {
    source_error(arg->source, arg->start,
                 "TS2345: incompatible typed array element type");
  }
  return element;
}

static Type *check_codec(Check *c, Node *n, Type *fn, size_t count) {
  if (count < fn->required || count > fn->arity) {
    source_error(n->source, n->start, "TS2554: invalid codec arguments");
  }
  size_t i = 0;
  for (Node *arg = n->items; arg; arg = arg->next, i++) {
    Type *target = fn->parameters[i];
    require_type(arg, check_expression(c, arg, target), target);
  }
  return fn->result;
}

static Type *view_constructor(Check *c, Node *n, int kind, int op) {
  Frontend *f = c->frontend;
  size_t count = argument_count(n->items);
  if ((op == ZX_TA_NEW) != !!(n->flags & F_CONSTRUCT)) {
    source_error(n->source, n->start, "TS2348: use new only with a constructor");
  }
  if (n->a->annotation) {
    source_error(n->source, n->start,
                 "TS2558: explicit constructor type arguments are unsupported");
  }
  Type *number = primitive(c, ZX_NUMBER);
  Type *item =
      kind == ZX_TA_BIG_I64 || kind == ZX_TA_BIG_U64 ? frontend_bigint(f) : number;
  Node *arg = n->items;
  if (op == ZX_TA_FROM_HEX || op == ZX_TA_FROM_BASE64) {
    Type *fn = frontend_byte_codec(
        f, n, op == ZX_TA_FROM_HEX ? "setFromHex" : "setFromBase64");
    check_codec(c, n, fn, count);
    return frontend_view_type(f, kind);
  }
  if (op == ZX_TA_IS_VIEW) {
    if (count != 1) {
      source_error(n->source, n->start, "TS2554: isView requires one argument");
    }
    check_expression(c, arg, NULL);
    return primitive(c, ZX_BOOLEAN);
  }
  if (op == ZX_TA_OF) {
    for (; arg; arg = arg->next) {
      require_type(arg, check_expression(c, arg, item), item);
    }
  } else if (op == ZX_TA_FROM) {
    if (count < 1 || count > 2) {
      source_error(n->source, n->start,
                   "TS2554: from requires a source and optional mapper");
    }
    Type *source = check_expression(c, arg, NULL);
    if (count == 1) {
      check_numeric_source(c, arg, source, item);
    } else {
      Type *element = frontend_element(f, source);
      if (!element) {
        source_error(arg->source, arg->start, "TS2345: from requires an array source");
      }
      Type *callback = primitive(c, ZX_FUNCTION);
      callback->arity = 2;
      callback->parameters = source_alloc(&f->arena, 2 * sizeof *callback->parameters);
      callback->parameters[0] = element;
      callback->parameters[1] = number;
      callback->result = item;
      require_type(arg->next, check_expression(c, arg->next, callback), callback);
    }
  } else if (zx_buffer_kind(kind)) {
    if (!count || count > 2) {
      source_error(n->source, n->start,
                   "TS2554: expected byte length and optional buffer options");
    }
    require_type(arg, check_expression(c, arg, number), number);
    if (arg->next) {
      Type *options = frontend_buffer_options(f);
      require_type(arg->next, check_expression(c, arg->next, options), options);
    }
  } else if (kind == ZX_TA_DATA_VIEW && !arg) {
    source_error(n->source, n->start, "TS2554: DataView requires an ArrayBuffer");
  } else if (arg) {
    Type *first = check_expression(c, arg, NULL);
    /* Dynamic host properties such as WebAssembly.Memory.buffer are
     * validated against the actual backing store by the typed array runtime. */
    int host_buffer =
        first->kind == TYPE_ANY && first->name && !strcmp(first->name, "WebIDL");
    if (kind == ZX_TA_DATA_VIEW && !zx_buffer_kind(first->numeric_view) &&
        !host_buffer) {
      source_error(arg->source, arg->start, "TS2345: DataView requires an ArrayBuffer");
    }
    if (zx_buffer_kind(first->numeric_view) || host_buffer) {
      if (count > 3) {
        source_error(n->source, n->start,
                     "TS2554: expected a buffer, byte offset and length");
      }
      for (arg = arg->next; arg; arg = arg->next) {
        Type *optional = frontend_union(f, number, frontend_undefined(f));
        require_type(arg, check_expression(c, arg, optional), optional);
      }
    } else {
      if (count != 1) {
        source_error(n->source, n->start, "TS2554: offsets require an ArrayBuffer");
      }
      if (frontend_kind(first) != ZX_NUMBER) {
        check_numeric_source(c, arg, first, item);
      }
    }
  }
  return frontend_backed_view(f, kind,
                              op == ZX_TA_NEW && n->items ? n->items->type : NULL);
}

static Type *view_method(Check *c, Node *n, Type *receiver, const char *name,
                         size_t count) {
  if (receiver->numeric_view == ZX_TA_U8) {
    Type *codec = frontend_byte_codec(c->frontend, n, name);
    if (codec) {
      return check_codec(c, n, codec, count);
    }
  }
  if (!strcmp(name, "subarray") || !strcmp(name, "valueOf")) {
    if (count > (!strcmp(name, "subarray") ? 2u : 0u)) {
      source_error(n->source, n->start, "TS2554: invalid argument count for %s", name);
    }
    for (Node *arg = n->items; arg; arg = arg->next) {
      Type *optional = frontend_union(c->frontend, primitive(c, ZX_NUMBER),
                                      frontend_undefined(c->frontend));
      require_type(arg, check_expression(c, arg, optional), optional);
    }
    return receiver;
  }
  if (!strcmp(name, "set")) {
    if (!count || count > 2) {
      source_error(n->source, n->start,
                   "TS2554: set requires a source and optional offset");
    }
    check_numeric_source(c, n->items, check_expression(c, n->items, NULL),
                         receiver->element);
    if (count == 2) {
      Node *offset = n->items->next;
      Type *optional = frontend_union(c->frontend, primitive(c, ZX_NUMBER),
                                      frontend_undefined(c->frontend));
      require_type(offset, check_expression(c, offset, optional), optional);
    }
    return primitive(c, ZX_VOID);
  }
  static const char *const dynamic[] = {"splice", "toSpliced", "pop",
                                        "shift",  "unshift",   "push",
                                        "flat",   "flatMap",   "concat"};
  for (size_t i = 0; i < sizeof dynamic / sizeof *dynamic; i++) {
    if (!strcmp(name, dynamic[i])) {
      source_error(n->source, n->start, "TS2339: %s is unavailable on typed arrays",
                   name);
    }
  }
  return NULL;
}

static Type *promise_call(Check *c, Node *n, int id, Type *expected) {
  Frontend *f = c->frontend;
  Node *arg = n->items, *type = n->a->annotation;
  if ((id == ZX_BUILTIN_PROMISE) != !!(n->flags & F_CONSTRUCT) ||
      (type && type->next) || (arg && arg->next) ||
      (id == ZX_BUILTIN_PROMISE && !arg) ||
      (id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS && arg)) {
    source_error(n->source, n->start, "TS2554: invalid promise invocation");
  }
  Type *element = type ? frontend_type(f, c->scope, type) : NULL;
  if (id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
    Type *promise = expected ? check_property(f, expected, "promise") : NULL;
    if (!element && promise && promise->kind == TYPE_PROMISE) {
      element = promise->element;
    }
    return frontend_resolvers(f, element ? element : primitive(c, TYPE_UNKNOWN));
  }
  if (id == ZX_BUILTIN_PROMISE) {
    if (!element && expected && expected->kind == TYPE_PROMISE) {
      element = expected->element;
    }
    if (!element) {
      element = primitive(c, TYPE_UNKNOWN);
    }
    Type *executor = frontend_promise_executor(f, element);
    require_type(arg, check_expression(c, arg, executor), executor);
  } else {
    Type *value = check_expression(c, arg, NULL);
    if (id == ZX_BUILTIN_PROMISE_RESOLVE) {
      if (value->kind == TYPE_PROMISE) {
        value = value->element;
      }
      require_type(arg ? arg : n, value, element);
      if (!element) {
        element = widen(value);
      }
    } else if (!element) {
      element = primitive(c, TYPE_NEVER);
    }
  }
  return frontend_promise(f, element);
}

#include "collection_check.h"

static Type *array_factory(Check *c, Node *n, int id) {
  Frontend *f = c->frontend;
  Node *arg = n->items, *annotation = n->a->annotation;
  if (id != ZX_BUILTIN_ARRAY && (n->flags & F_CONSTRUCT)) {
    source_error(n->source, n->start, "TS2350: array factory is not a constructor");
  }
  Type *element = annotation ? frontend_type(f, c->scope, annotation) : NULL;
  if (annotation && annotation->next &&
      (id == ZX_BUILTIN_ARRAY_OF || !arg || !arg->next || annotation->next->next)) {
    source_error(n->source, n->start, "TS2558: invalid array factory type arguments");
  }
  if (id == ZX_BUILTIN_ARRAY && arg && !arg->next &&
      frontend_kind(check_expression(c, arg, NULL)) == ZX_NUMBER) {
    if (!element) {
      element = primitive(c, TYPE_ANY);
    }
  } else if (id == ZX_BUILTIN_ARRAY_OF || id == ZX_BUILTIN_ARRAY) {
    for (; arg; arg = arg->next) {
      Type *value = check_expression(c, arg, element);
      require_type(arg, value, element);
      if (!element) {
        element = widen(value);
      }
    }
  } else {
    if (!arg || (arg->next && arg->next->next)) {
      source_error(n->source, n->start,
                   "TS2554: Array.from requires a source and optional mapper");
    }
    Type *item = frontend_from_element(f, check_expression(c, arg, NULL));
    if (!item) {
      source_error(arg->source, arg->start,
                   "TS2769: expected an iterable or array-like source");
    }
    if (id == ZX_BUILTIN_ARRAY_FROM_ASYNC && item->kind == TYPE_PROMISE) {
      item = item->element;
    }
    require_type(arg, item, element);
    if (!element) {
      element = item;
    }
    if (arg->next) {
      Type *mapper = primitive(c, ZX_FUNCTION);
      mapper->arity = 2;
      mapper->parameters = source_alloc(&f->arena, 2 * sizeof *mapper->parameters);
      mapper->parameters[0] = element;
      mapper->parameters[1] = primitive(c, ZX_NUMBER);
      mapper->result = annotation && annotation->next
                           ? frontend_type(f, c->scope, annotation->next)
                           : primitive(c, TYPE_UNKNOWN);
      Type *fn = check_expression(c, arg->next, mapper);
      if (fn->kind != ZX_FUNCTION || !check_assignable(fn, mapper, 0)) {
        source_error(arg->next->source, arg->next->start,
                     "TS2345: incompatible Array.from mapper");
      }
      element = annotation && annotation->next ? mapper->result : widen(fn->result);
    }
  }
  Type *result = primitive(c, ZX_ARRAY);
  result->element = element ? element : primitive(c, TYPE_UNKNOWN);
  if (id == ZX_BUILTIN_ARRAY_FROM_ASYNC) {
    if (result->element->kind == TYPE_PROMISE) {
      result->element = result->element->element;
    }
    return frontend_promise(f, result);
  }
  return result;
}

static Type *check_part(Check *c, Node *n, Type *expected);

/* A fulfilled handler replaces the original value, a rejected handler
 * adds a possible recovery value, and finally preserves the original one. */
static Type *promise_reaction(Check *c, Node *n, Type *receiver) {
  Frontend *f = c->frontend;
  const char *method = n->a->text;
  int then = !strcmp(method, "then"), cleanup = !strcmp(method, "finally");
  Type *result = receiver->element;
  n->a->type = check_property(f, receiver, method);
  for (Node *arg = n->items; arg; arg = arg->next) {
    int fulfilled = then && arg == n->items;
    Type *fn = primitive(c, ZX_FUNCTION);
    if (!cleanup) {
      fn->arity = fn->required = 1;
      fn->parameters = source_alloc(&f->arena, sizeof *fn->parameters);
      fn->parameters[0] = fulfilled ? receiver->element : primitive(c, TYPE_ANY);
    }
    fn->result = primitive(c, TYPE_UNKNOWN);
    Type *handler = check_expression(c, arg, fn);
    Type *present = strip_nullish(f, handler);
    if (!present) {
      continue;
    }
    require_type(arg, present, fn);
    if (cleanup) {
      continue;
    }
    Type *returned = present->kind == ZX_FUNCTION && present->result
                         ? frontend_awaited(f, present->result)
                         : primitive(c, TYPE_ANY);
    if (fulfilled && (check_assignable(frontend_undefined(f), handler, 0) ||
                      check_assignable(primitive(c, ZX_NULL), handler, 0))) {
      returned = check_union(f, returned, receiver->element);
    }
    result = fulfilled ? returned : check_union(f, result, returned);
  }
  return frontend_promise(f, result);
}

static Type *call(Check *c, Node *n, Type *context) {
  int op;
  int view = frontend_view_call(n->a, &op);
  if (view) {
    return view_constructor(c, n, view, op);
  }
  int id = frontend_builtin(n->a);
  if ((id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_MAP_GROUP_BY) ||
      id == ZX_BUILTIN_OBJECT_GROUP_BY) {
    return collection_call(c, n, id);
  }
  if (id == ZX_BUILTIN_PROXY || id == ZX_BUILTIN_REVOCABLE) {
    if (!!(n->flags & F_CONSTRUCT) != (id == ZX_BUILTIN_PROXY) ||
        argument_count(n->items) != 2) {
      source_error(n->source, n->start, "TS2554: expected a proxy target and handler");
    }
    Type *target = check_expression(c, n->items, NULL);
    require_type(n->items, target, primitive(c, TYPE_NON_PRIMITIVE));
    Type *handler = frontend_proxy_handler(c->frontend, target);
    Node *arg = n->items->next;
    require_type(arg, check_expression(c, arg, handler), handler);
    n->type = NULL;
    return frontend_infer(c->frontend, c->scope, n);
  }
  if (id == ZX_BUILTIN_ITERATOR_FROM) {
    if (!n->items || n->items->next || (n->flags & F_CONSTRUCT)) {
      source_error(n->source, n->start, "TS2554: Iterator.from requires one source");
    }
    Type *source = check_expression(c, n->items, NULL);
    Type *element = frontend_from_element(c->frontend, source);
    if (!element) {
      source_error(n->source, n->start, "TS2345: expected an iterator or iterable");
    }
    return frontend_iterator(c->frontend, widen(element));
  }
  if (id == ZX_BUILTIN_ARRAY_FROM || id == ZX_BUILTIN_ARRAY_OF ||
      id == ZX_BUILTIN_ARRAY || id == ZX_BUILTIN_ARRAY_FROM_ASYNC) {
    return array_factory(c, n, id);
  }
  if (id >= ZX_BUILTIN_PROMISE && id <= ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
    return promise_call(c, n, id, context);
  }
  if (id == ZX_BUILTIN_DISPOSABLE_STACK || id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK) {
    if (!(n->flags & F_CONSTRUCT)) {
      source_error(n->source, n->start, "TS2348: stack constructor requires new");
    }
    if (n->items || n->a->annotation) {
      source_error(n->source, n->start, "TS2554: expected no constructor arguments");
    }
    return frontend_disposable(c->frontend, id == ZX_BUILTIN_ASYNC_DISPOSABLE_STACK, 1);
  }
  if (id == ZX_BUILTIN_REGEXP || id == ZX_BUILTIN_REGEXP_ESCAPE) {
    int escape = id == ZX_BUILTIN_REGEXP_ESCAPE;
    size_t count = argument_count(n->items);
    if (n->a->annotation ||
        (escape ? count != 1 || (n->flags & F_CONSTRUCT) : count > 2)) {
      source_error(n->source, n->start, "TS2554: invalid RegExp arguments");
    }
    Type *text = primitive(c, ZX_STRING);
    for (Node *a = n->items; a; a = a->next) {
      Type *expected =
          escape ? text
                 : check_union(c->frontend,
                               a == n->items ? check_union(c->frontend, text,
                                                           frontend_regexp(c->frontend))
                                             : text,
                               frontend_undefined(c->frontend));
      require_type(a, check_expression(c, a, expected), expected);
    }
    return escape ? text : frontend_regexp(c->frontend);
  }
  if (id >= ZX_BUILTIN_BIGINT && id <= ZX_BUILTIN_BIGINT_AS_UINT_N) {
    if ((n->flags & F_CONSTRUCT) || n->a->annotation ||
        argument_count(n->items) != (id == ZX_BUILTIN_BIGINT ? 1u : 2u)) {
      source_error(n->source, n->start, "TS2554: invalid BigInt invocation");
    }
    Type *first = check_expression(c, n->items, NULL);
    if (id == ZX_BUILTIN_BIGINT) {
      int kind = frontend_kind(first);
      if (kind != ZX_NUMBER && kind != ZX_STRING && kind != ZX_BOOLEAN &&
          first->kind != TYPE_BIGINT && first->kind != TYPE_ANY) {
        source_error(n->source, n->start, "TS2345: invalid BigInt conversion");
      }
    } else {
      require_type(n->items, first, primitive(c, ZX_NUMBER));
      require_type(n->items->next, check_expression(c, n->items->next, NULL),
                   frontend_bigint(c->frontend));
    }
    return frontend_bigint(c->frontend);
  }
  if (id >= ZX_BUILTIN_DATE && id <= ZX_BUILTIN_DATE_UTC) {
    size_t count = argument_count(n->items);
    if (n->a->annotation || count > 7 ||
        (id != ZX_BUILTIN_DATE && (n->flags & F_CONSTRUCT)) ||
        (id == ZX_BUILTIN_DATE_PARSE && count != 1) ||
        (id == ZX_BUILTIN_DATE_UTC && !count) ||
        (id == ZX_BUILTIN_DATE && !(n->flags & F_CONSTRUCT) && count)) {
      source_error(n->source, n->start, "TS2554: invalid Date invocation");
    }
    for (Node *arg = n->items; arg; arg = arg->next) {
      Type *value = check_expression(c, arg, NULL);
      if (id == ZX_BUILTIN_DATE && count == 1 &&
          (frontend_kind(value) == ZX_STRING ||
           (value->name && !strcmp(value->name, "Date")))) {
        continue;
      }
      require_type(arg, value,
                   primitive(c, id == ZX_BUILTIN_DATE_PARSE ? ZX_STRING : ZX_NUMBER));
    }
    return frontend_infer(c->frontend, c->scope, n);
  }
  if (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_TRY) {
    Node *arg = n->items;
    if (!arg || (n->flags & F_CONSTRUCT) ||
        (id != ZX_BUILTIN_PROMISE_TRY && arg->next)) {
      source_error(n->source, n->start, "TS2554: invalid Promise invocation");
    }
    Type *source = check_expression(c, arg, NULL);
    if (id == ZX_BUILTIN_PROMISE_TRY) {
      size_t count = argument_count(arg->next);
      if (source->kind != ZX_FUNCTION || count < source->required ||
          (!source->rest && count > source->arity)) {
        source_error(n->source, n->start, "TS2554: invalid Promise.try arguments");
      }
      size_t i = 0;
      for (Node *p = arg->next; p; p = p->next, i++) {
        Type *parameter = source->parameters[i < source->arity ? i : source->arity - 1];
        require_type(p, check_expression(c, p, parameter), parameter);
      }
    } else if (!frontend_from_element(c->frontend, source)) {
      source_error(n->source, n->start, "TS2345: expected an iterable");
    }
    n->type = NULL;
    return frontend_infer(c->frontend, c->scope, n);
  }
  if (ZX_ERROR_CONSTRUCTOR(id)) {
    size_t required = id == ZX_BUILTIN_AGGREGATE_ERROR    ? 1
                      : id == ZX_BUILTIN_SUPPRESSED_ERROR ? 2
                                                          : 0;
    size_t count = argument_count(n->items);
    if (n->a->annotation || count < required ||
        count > required + (id == ZX_BUILTIN_SUPPRESSED_ERROR ? 1 : 2)) {
      source_error(n->source, n->start, "TS2554: invalid error constructor arguments");
    }
    size_t index = 0;
    for (Node *arg = n->items; arg; arg = arg->next, index++) {
      if (index < required) {
        Type *value = check_expression(c, arg, NULL);
        if (id == ZX_BUILTIN_AGGREGATE_ERROR && value->kind != TYPE_ANY &&
            !frontend_from_element(c->frontend, value)) {
          source_error(arg->source, arg->start,
                       "TS2345: expected an iterable of errors");
        }
      } else {
        Type *target = index == required ? primitive(c, ZX_STRING)
                                         : frontend_error_options(c->frontend);
        Type *actual = check_expression(c, arg, target);
        require_type(
            arg, actual,
            frontend_union(c->frontend, target, frontend_undefined(c->frontend)));
      }
    }
    return frontend_infer(c->frontend, c->scope, n);
  }
  if (id == ZX_BUILTIN_WELL_KNOWN_SYMBOL) {
    source_error(n->source, n->start, "TS2349: symbol is not callable");
  }
  if (id == ZX_BUILTIN_DOM_PARSER) {
    if (!(n->flags & F_CONSTRUCT) || n->items || n->a->annotation) {
      source_error(n->source, n->start, "DOMParser requires new and no arguments");
    }
    return frontend_infer(c->frontend, c->scope, n);
  }
  if ((n->flags & F_CONSTRUCT) && id != ZX_BUILTIN_OBJECT && id != ZX_BUILTIN_NUMBER &&
      id != ZX_BUILTIN_BOOLEAN && id != 2) {
    Type *callee = check_expression(c, n->a, NULL);
    if (!callee->constructor && !(n->a->kind == N_GET && callee->kind == TYPE_ANY &&
                                  callee->name && !strcmp(callee->name, "WebIDL"))) {
      source_error(n->source, n->start, "unsupported constructor %s", n->a->text);
    }
  }
  Frontend *f = c->frontend;
  if (id >= 0) {
    size_t count = argument_count(n->items), min = 0, max = SIZE_MAX;
    switch (id) {
    case ZX_BUILTIN_STRING_RAW:
      min = 1;
      break;
    case ZX_BUILTIN_GLOBAL_FINITE:
    case ZX_BUILTIN_GLOBAL_NAN:
    case ZX_BUILTIN_ENCODE_URI:
    case ZX_BUILTIN_ENCODE_COMPONENT:
    case ZX_BUILTIN_DECODE_URI:
    case ZX_BUILTIN_DECODE_COMPONENT:
      min = max = 1;
      break;
    case 1:
    case 2:
    case ZX_BUILTIN_BOOLEAN:
    case ZX_BUILTIN_NUMBER:
    case ZX_BUILTIN_IS_FINITE:
    case ZX_BUILTIN_IS_INTEGER:
    case ZX_BUILTIN_IS_NAN:
    case ZX_BUILTIN_IS_SAFE_INTEGER:
    case ZX_BUILTIN_PARSE_FLOAT:
    case 17:
    case 20:
    case 21:
    case 28:
    case ZX_BUILTIN_SYMBOL:
      max = 1;
      break;
    case 15: // JSON.parse(value, reviver)
      max = 2;
      break;
    case 16: // JSON.stringify(value, replacer, space)
      max = 3;
      break;
    case ZX_BUILTIN_SYMBOL_FOR:
    case ZX_BUILTIN_SYMBOL_KEY_FOR:
    case ZX_BUILTIN_OBJECT:
      max = 1;
      break;
    case ZX_BUILTIN_OBJECT_CREATE:
      min = 1;
      max = 2;
      break;
    case ZX_BUILTIN_OBJECT_DEFINE:
    case ZX_BUILTIN_REFLECT_DEFINE:
    case ZX_BUILTIN_REFLECT_APPLY:
      min = max = 3;
      break;
    case ZX_BUILTIN_REFLECT_GET:
      min = 2;
      max = 3;
      break;
    case ZX_BUILTIN_REFLECT_SET:
      min = 3;
      max = 4;
      break;
    case ZX_BUILTIN_REFLECT_CONSTRUCT:
    case ZX_BUILTIN_OBJECT_DESCRIPTOR:
    case ZX_BUILTIN_OBJECT_DEFINE_MANY:
    case ZX_BUILTIN_OBJECT_SET_PROTOTYPE:
    case ZX_BUILTIN_REFLECT_DESCRIPTOR:
    case ZX_BUILTIN_REFLECT_HAS:
    case ZX_BUILTIN_REFLECT_SET_PROTOTYPE:
    case ZX_BUILTIN_REFLECT_DELETE:
      min = max = 2;
      break;
    case ZX_BUILTIN_OBJECT_DESCRIPTORS:
    case ZX_BUILTIN_OBJECT_FREEZE:
    case ZX_BUILTIN_OBJECT_SEAL:
    case ZX_BUILTIN_OBJECT_PREVENT:
    case ZX_BUILTIN_OBJECT_EXTENSIBLE:
    case ZX_BUILTIN_OBJECT_FROZEN:
    case ZX_BUILTIN_OBJECT_SEALED:
    case ZX_BUILTIN_REFLECT_KEYS:
    case ZX_BUILTIN_REFLECT_PROTOTYPE:
    case ZX_BUILTIN_REFLECT_EXTENSIBLE:
    case ZX_BUILTIN_REFLECT_PREVENT:
      min = max = 1;
      break;
    case ZX_BUILTIN_OBJECT_ASSIGN:
      min = 1;
      break;
    case ZX_BUILTIN_OBJECT_IS:
    case ZX_BUILTIN_OBJECT_HAS_OWN:
      min = max = 2;
      break;
    case ZX_BUILTIN_OBJECT_VALUES:
    case ZX_BUILTIN_OBJECT_NAMES:
    case ZX_BUILTIN_OBJECT_ENTRIES:
    case ZX_BUILTIN_OBJECT_FROM_ENTRIES:
    case ZX_BUILTIN_OBJECT_SYMBOLS:
    case ZX_BUILTIN_IS_ERROR:
    case ZX_BUILTIN_GET_PROTOTYPE_OF:
    case ZX_BUILTIN_PARSE_HTML_UNSAFE:
    case ZX_BUILTIN_QUERY_SELECTOR:
    case ZX_BUILTIN_ELEMENT_BY_ID:
    case ZX_BUILTIN_COUNT:
    case ZX_BUILTIN_NATIVE_BINDING:
      min = max = 1;
      break;
    case ZX_BUILTIN_RANDOM:
    case 3:
    case 18:
    case 26:
    case 27:
    case ZX_BUILTIN_DROPPED:
    case ZX_BUILTIN_MONITOR_BOUNDS:
    case ZX_BUILTIN_REQUEST_CLOSE:
    case ZX_BUILTIN_CLOSE:
      min = max = 0;
      break;
    case 12:
    case 13:
      min = max = 3;
      break;
    case ZX_BUILTIN_PARSE_INT:
      min = 1;
      max = 2;
      break;
    case ZX_BUILTIN_WINDOW_BOUNDS:
      min = max = 4;
      break;
    case 25:
      min = max = 1;
      break;
    }
    if (ZX_BUILTIN_MATH_UNARY(id) || ZX_BUILTIN_MATH_BINARY(id)) {
      min = max = zx_builtin_arity(id);
    }
    if (id == ZX_BUILTIN_FOCUS) {
      min = 1;
      max = 2;
    }
    if (count < min || count > max) {
      source_error(n->source, n->start, "TS2554: invalid argument count");
    }
    size_t index = 0;
    for (Node *a = n->items; a; a = a->next, index++) {
      Type *expected = NULL;
      if ((id >= 5 && id <= 11) || ZX_BUILTIN_MATH_UNARY(id) ||
          ZX_BUILTIN_MATH_BINARY(id) || id == ZX_BUILTIN_HYPOT || id == 22 ||
          id == ZX_BUILTIN_FROM_CODE_POINT || id == 25 ||
          id == ZX_BUILTIN_WINDOW_BOUNDS) {
        expected = primitive(c, ZX_NUMBER);
      }
      if (id == ZX_BUILTIN_GLOBAL_NAN || id == ZX_BUILTIN_GLOBAL_FINITE) {
        expected = primitive(c, ZX_NUMBER);
      }
      if (id == ZX_BUILTIN_ENCODE_URI || id == ZX_BUILTIN_DECODE_COMPONENT ||
          id == ZX_BUILTIN_DECODE_URI) {
        expected = primitive(c, ZX_STRING);
      }
      if (id == ZX_BUILTIN_ENCODE_COMPONENT) {
        expected = check_union(
            f, primitive(c, ZX_STRING),
            check_union(f, primitive(c, ZX_NUMBER), primitive(c, ZX_BOOLEAN)));
      }
      if (id == ZX_BUILTIN_SYMBOL) {
        expected = check_union(
            f, check_union(f, primitive(c, ZX_STRING), primitive(c, ZX_NUMBER)),
            frontend_undefined(f));
      }
      if (id == ZX_BUILTIN_SYMBOL_KEY_FOR) {
        expected = primitive(c, TYPE_SYMBOL);
      }
      if (id == ZX_BUILTIN_SYMBOL_FOR || id == 15 || id == 17 || id == 28 ||
          id == ZX_BUILTIN_FOCUS || id == ZX_BUILTIN_PARSE_HTML_UNSAFE ||
          id == ZX_BUILTIN_QUERY_SELECTOR || id == ZX_BUILTIN_ELEMENT_BY_ID ||
          id == ZX_BUILTIN_COUNT || id == ZX_BUILTIN_NATIVE_BINDING ||
          (id == 12 && index < 2) || (id == 13 && index < 2)) {
        expected = primitive(c, ZX_STRING);
      }
      if (id == ZX_BUILTIN_PARSE_INT || id == ZX_BUILTIN_PARSE_FLOAT) {
        expected = index
                       ? check_union(f, primitive(c, ZX_NUMBER), frontend_undefined(f))
                       : primitive(c, ZX_STRING);
      }
      if (id == ZX_BUILTIN_FOCUS && index == 1) {
        expected = primitive(c, ZX_NUMBER);
      }
      if ((a->flags & F_SPREAD) && (id == 10 || id == 11 || id == ZX_BUILTIN_HYPOT)) {
        Type *sequence = check_expression(c, a->a, NULL);
        Type *item = frontend_iteration_element(f, sequence);
        if (!item) {
          source_error(a->source, a->start, "TS2488: spread requires an iterable");
        }
        require_type(a, item, expected);
        continue;
      }
      Type *hint = expected;
      if (id == ZX_BUILTIN_OBJECT_FROM_ENTRIES) {
        Type *item = context && context->kind == ZX_OBJECT ? context->element : NULL;
        hint = entry_context(c, a, NULL, item);
      }
      Type *value =
          index == 1 && (n->flags & F_LITERAL_DESCRIPTOR) && (n->flags & F_METHOD_NAME)
              ? check_member_name(c, a, hint)
              : check_expression(c, a, hint);
      if (id == ZX_BUILTIN_STRING_RAW && !index && value->kind != TYPE_ANY) {
        Type *raw = check_property(f, value, "raw");
        if (!raw || !check_property(f, raw, "length")) {
          source_error(a->source, a->start, "TS2345: expected array-like raw strings");
        }
      }
      if (id == ZX_BUILTIN_REFLECT_CONSTRUCT && value->kind != TYPE_ANY &&
          (index ? value->kind != ZX_ARRAY : !value->constructor)) {
        source_error(a->source, a->start,
                     "TS2345: expected a constructor and argument list");
      }
      require_type(a, value, expected);
    }
    n->type = NULL;
    Type *value = frontend_infer(f, c->scope, n);
    /* Object literal accessors are lowered to defineProperty calls. Preserve
     * the inferred field on the result without mutating the receiver type. */
    if (id == ZX_BUILTIN_OBJECT_DEFINE && (n->flags & F_LITERAL_DESCRIPTOR) &&
        value->kind == ZX_OBJECT) {
      Node *key = n->items->next;
      const char *name = frontend_symbol_key(f, key);
      if (name) {
        Type *descriptor = key->next->type;
        Type *field = check_property(f, descriptor, "value");
        Type *getter = check_property(f, descriptor, "get");
        Type *setter = check_property(f, descriptor, "set");
        if (getter && getter->kind == ZX_FUNCTION) {
          field = getter->result;
        } else if (setter && setter->kind == ZX_FUNCTION && setter->arity) {
          field = setter->parameters[0];
        }
        if (field) {
          Type *result = primitive(c, ZX_OBJECT);
          *result = *value;
          Symbol *member = source_alloc(&f->arena, sizeof *member);
          member->name = name;
          member->type = field;
          member->next = result->properties;
          result->properties = member;
          value = result;
        }
      }
    }
    if (id == 1 && !n->a->annotation) {
      for (Symbol *p = value->properties; p; p = p->next) {
        p->type = widen(p->type);
      }
    }
    if (id == 1 && n->a->annotation) {
      Type *arg = frontend_type(f, c->scope, n->a->annotation);
      require_type(n->items, n->items->type, arg);
      for (Symbol *p = value->properties; p; p = p->next) {
        if (!strcmp(p->name, "value")) {
          p->type = arg;
        }
      }
    }
    return value;
  }
  if (n->a->kind == N_GET) {
    Node *member = n->a;
    Type *receiver = check_part(c, member->a, NULL);
    if (member->flags & F_OPTIONAL) {
      receiver = strip_nullish(f, receiver);
    }
    int kind = frontend_kind(receiver);
    const char *method = member->text;
    if (receiver->kind == TYPE_PROMISE && !member->annotation &&
        (!strcmp(method, "then") || !strcmp(method, "catch") ||
         !strcmp(method, "finally")) &&
        argument_count(n->items) <= (!strcmp(method, "then") ? 2u : 1u)) {
      return promise_reaction(c, n, receiver);
    }
    if (frontend_stack_type(receiver) >= 0 &&
        (!strcmp(method, "use") || !strcmp(method, "adopt"))) {
      int adopt = !strcmp(method, "adopt");
      if (argument_count(n->items) != (size_t)(adopt + 1)) {
        source_error(n->source, n->start, "TS2554: incorrect resource argument count");
      }
      Type *signature = check_property(f, receiver, method);
      Type *item = check_expression(c, n->items, NULL);
      if (adopt) {
        Type *fn = primitive(c, ZX_FUNCTION);
        fn->arity = fn->required = 1;
        fn->parameters = source_alloc(&f->arena, sizeof *fn->parameters);
        fn->parameters[0] = widen(item);
        fn->result = signature->parameters[1]->result;
        Node *cleanup = n->items->next;
        require_type(cleanup, check_expression(c, cleanup, fn), fn);
      } else {
        require_type(n->items, item, signature->parameters[0]);
      }
      member->type = signature;
      return item;
    }
    if (receiver->name && !strcmp(receiver->name, "ArrayIterator") &&
        !strcmp(method, "reduce") && n->items && n->items->next &&
        !n->items->next->next) {
      Type *accumulator = widen(check_expression(c, n->items->next, NULL));
      Type *callback = primitive(c, ZX_FUNCTION);
      callback->arity = callback->required = 3;
      callback->parameters = source_alloc(&f->arena, 3 * sizeof *callback->parameters);
      callback->result = callback->parameters[0] = accumulator;
      callback->parameters[1] = receiver->result;
      callback->parameters[2] = primitive(c, ZX_NUMBER);
      require_type(n->items, check_expression(c, n->items, callback), callback);
      return accumulator;
    }
    if (receiver->name && !strcmp(receiver->name, "ArrayIterator") &&
        (!strcmp(method, "map") || !strcmp(method, "flatMap"))) {
      if (!n->items || n->items->next) {
        source_error(n->source, n->start, "TS2554: expected one iterator callback");
      }
      Type *callback = check_property(f, receiver, method)->parameters[0];
      Type *actual = check_expression(c, n->items, callback);
      require_type(n->items, actual, callback);
      Type *item = actual->kind == TYPE_ANY ? actual : actual->result;
      if (!strcmp(method, "flatMap")) {
        Type *element = frontend_from_element(f, item);
        if (!element || frontend_kind(item) == ZX_STRING) {
          source_error(n->source, n->start,
                       "TS2345: expected an iterator or iterable object");
        }
        item = element;
      }
      return frontend_iterator(f, widen(item));
    }
    if ((kind == ZX_ARRAY || kind == ZX_STRING || kind == ZX_NUMBER) &&
        !frontend_declared_method(receiver, method)) {
      size_t count = argument_count(n->items);
      Type *value = NULL;
      const ArrayMethod *signature =
          kind == ZX_ARRAY ? frontend_array_method(method) : NULL;
      if (receiver->numeric_view) {
        value = view_method(c, n, receiver, method, count);
      }
      if (value) {
        member->type = primitive(c, ZX_FUNCTION);
        member->type->result = value;
        return value;
      }
      if ((kind == ZX_ARRAY || kind == ZX_NUMBER) &&
          !strcmp(method, "toLocaleString")) {
        if (count > 2) {
          source_error(n->source, n->start,
                       "TS2554: toLocaleString accepts a locale and options");
        }
        if (count) {
          Type *list = primitive(c, ZX_ARRAY);
          list->element = primitive(c, ZX_STRING);
          Type *locales = check_union(f, check_union(f, list->element, list),
                                      frontend_undefined(f));
          require_type(n->items, check_expression(c, n->items, locales), locales);
        }
        if (count == 2) {
          Node usage = {.text = "Intl.NumberFormatOptions",
                        .source = n->source,
                        .start = n->start};
          Type *format = frontend_library_type(f, c->scope, &usage);
          Type *options = check_union(f, format, frontend_undefined(f));
          require_type(n->items->next, check_expression(c, n->items->next, options),
                       options);
        }
        value = primitive(c, ZX_STRING);
      } else if (kind == ZX_NUMBER && !strcmp(method, "valueOf")) {
        if (count) {
          source_error(n->source, n->start, "TS2554: valueOf takes no arguments");
        }
        value = primitive(c, ZX_NUMBER);
      } else if (kind == ZX_NUMBER &&
                 (!strcmp(method, "toString") || !strcmp(method, "toFixed") ||
                  !strcmp(method, "toPrecision") || !strcmp(method, "toExponential"))) {
        if (count > 1) {
          source_error(n->source, n->start, "TS2554: %s accepts one optional number",
                       method);
        }
        if (count) {
          Type *digits = check_union(f, primitive(c, ZX_NUMBER), frontend_undefined(f));
          require_type(n->items, check_expression(c, n->items, digits), digits);
        }
        value = primitive(c, ZX_STRING);
      } else if (signature) {
        value = array_call(c, n, receiver, signature, count, context);
      } else if (kind == ZX_ARRAY && !strcmp(method, "join")) {
        if (count > 1) {
          source_error(n->source, n->start, "join accepts one optional separator");
        }
        if (count) {
          Type *separator = primitive(c, TYPE_UNION);
          separator->element = primitive(c, ZX_STRING);
          separator->result = primitive(c, ZX_VOID);
          require_type(n->items, check_expression(c, n->items, separator), separator);
        }
        value = primitive(c, ZX_STRING);
      } else if (!strcmp(method, "toString")) {
        if (count) {
          source_error(n->source, n->start, "unsupported arguments for toString");
        }
        value = primitive(c, ZX_STRING);
      } else if (kind == ZX_STRING) {
        value = string_call(c, n, method, count);
      } else {
        source_error(n->source, n->start, "unsupported method %s", method);
      }
      member->type = primitive(c, ZX_FUNCTION);
      member->type->result = value;
      return value;
    }
  }
  Type *fn = frontend_instantiate_call(f, c->scope, n, check_part(c, n->a, NULL));
  if (n->a->kind == N_GET && n->a->a->type) {
    Type *overload = frontend_atomic_overload(f, c->scope, n, n->a->a->type);
    if (overload) {
      fn = overload;
    }
  }
  if (fn->constructor && !fn->callable_constructor && !(n->flags & F_CONSTRUCT)) {
    source_error(n->source, n->start, "TS2348: class constructor requires new");
  }
  if (n->flags & F_OPTIONAL) {
    fn = strip_nullish(f, fn);
  }
  if (fn->kind == TYPE_ANY) {
    for (Node *a = n->items; a; a = a->next) {
      check_expression(c, a, a->kind == N_FUNCTION || a->kind == N_OBJECT ? fn : NULL);
    }
    if (n->flags & F_CLASS) {
      Type *constructor = primitive(c, ZX_FUNCTION);
      constructor->constructor = 1;
      constructor->result = fn;
      if (n->items->next) {
        constructor->properties = n->items->next->type->properties;
      }
      return constructor;
    }
    return fn;
  }
  if (fn->kind != ZX_FUNCTION) {
    source_error(n->source, n->start, "TS2349: expression is not callable");
  }
  if (n->flags & F_DECORATOR) {
    Type *original = check_expression(c, n->items, NULL);
    Type *replacement = check_without(f, fn->result, ZX_VOID);
    if (replacement && !check_assignable(replacement, original, 0)) {
      source_error(
          n->source, n->start,
          "TS1270: class decorator must return a compatible constructor or void");
    }
  }
  size_t count = argument_count(n->items);
  int spreads = 0;
  for (Node *a = n->items; a; a = a->next) {
    if (a->flags & F_SPREAD) {
      spreads++;
    }
  }
  int invalid_arguments =
      !spreads && (count < fn->required || (!fn->rest && count > fn->arity));
  if (invalid_arguments) {
    Node *at = n->a;
    if (count > fn->arity) {
      at = n->items;
      for (size_t j = 0; j < fn->arity; j++) {
        at = at->next;
      }
    }
    source_diagnostic(at->source, at->start, "TS2554: invalid argument count");
  }
  size_t i = 0;
  for (Node *a = n->items; a; a = a->next) {
    Type *expected = i < fn->arity ? fn->parameters[i]
                     : fn->rest    ? fn->parameters[fn->arity - 1]
                                   : NULL;
    if (a->flags & F_SPREAD) {
      Type *spread = check_expression(c, a->a, NULL);
      Type *item = frontend_iteration_element(c->frontend, spread);
      if (!item) {
        source_error(a->source, a->start, "TS2488: spread requires an iterable");
      }
      if (spread->kind != TYPE_ANY && frontend_kind(spread) != ZX_ARRAY && !fn->rest) {
        source_error(a->source, a->start,
                     "TS2556: a spread argument must have a tuple type or be passed to "
                     "a rest parameter");
      }
      if (spread->syntax && spread->syntax->kind == N_TYPE_TUPLE) {
        for (Node *element = spread->syntax->items; element;
             element = element->next, i++) {
          Type *target = i < fn->arity ? fn->parameters[i]
                         : fn->rest    ? fn->parameters[fn->arity - 1]
                                       : NULL;
          if (!target) {
            source_error(a->source, a->start, "TS2554: too many spread arguments");
          }
          if (!check_assignable(element->type, target, 0)) {
            source_error(a->source, a->start,
                         "TS2345: spread argument is not assignable to the parameter");
          }
        }
      } else {
        if (fn->rest && i + 1 >= fn->arity && expected &&
            !check_assignable(item, expected, 0)) {
          source_error(
              a->source, a->start,
              "TS2345: Spread element is not assignable to the rest parameter.");
        }
        i++;
      }
      continue;
    }
    i++;
    size_t before = f->arena.diagnostic_count;
    Type *value = check_expression(c, a, expected);
    /* Report one incompatibility per call. A more specific error inside a
     * contextual object or array already identifies the offending value. */
    if (!invalid_arguments && expected && !check_assignable(value, expected, 0)) {
      if (before == f->arena.diagnostic_count ||
          (a->kind != N_OBJECT && a->kind != N_ARRAY && a->kind != N_FUNCTION)) {
        source_diagnostic(a->source, a->start,
                          "TS2345: argument is not assignable to the parameter");
      }
      invalid_arguments = 1;
    }
  }
  Type *result = fn->result;
  if (n->a->kind == N_GET && n->a->a->type && n->a->a->type->kind == ZX_FUNCTION) {
    Type *target = n->a->a->type;
    if (!strcmp(n->a->text, "bind") && count) {
      result = frontend_bound_function(f, target, count - 1);
    } else if (!strcmp(n->a->text, "apply") && count == 2 &&
               n->items->next->kind == N_ARRAY) {
      Node *list = n->items->next;
      size_t index = 0;
      for (Node *item = list->items; item; item = item->next, index++) {
        if (item->flags & F_SPREAD) {
          break;
        }
        if (index >= target->arity && !target->rest) {
          source_error(item->source, item->start, "TS2554: too many applied arguments");
        }
        require_type(
            item, item->type,
            target->parameters[index < target->arity ? index : target->arity - 1]);
      }
      if (index < target->required && index == argument_count(list->items)) {
        source_error(list->source, list->start, "TS2554: missing applied arguments");
      }
    }
  }
  return result;
}

static Type *jsx(Check *c, Node *n) {
  Type *props = NULL;
  Symbol *renderer = frontend_jsx_runtime(c->frontend);
  Symbol *form_event = renderer ? NULL : frontend_jsx_form_event(c->frontend);
  int intrinsic = !n->b && (!n->text[0] || (n->text[0] >= 'a' && n->text[0] <= 'z'));
  if (!intrinsic) {
    Type *fn;
    if (n->b) {
      fn = check_expression(c, n->b, NULL);
    } else {
      Symbol *symbol = frontend_find(n->scope, n->text, 0);
      if (!symbol) {
        source_error(n->source, n->start, "unknown component %s", n->text);
      }
      fn = frontend_symbol_type(c->frontend, symbol);
    }
    // A renderer receives the tag as a value. A local binding such as
    // const Row = linked ? "a" : "div" is an intrinsic at render time.
    if (renderer && frontend_kind(fn) == ZX_STRING) {
      intrinsic = 1;
    } else if (fn->kind != ZX_FUNCTION) {
      source_error(n->source, n->start, "component must be a function");
    } else if (fn->arity) {
      props = fn->parameters[0];
      /* An array of render functions declares a lazy child boundary. */
      Type *children = check_property(c->frontend, props, "children");
      Type *element = frontend_element(c->frontend, children);
      if (!renderer && element && element->kind == ZX_FUNCTION && !element->arity) {
        n->flags |= F_THUNK;
      }
    }
  }
  for (Node *p = n->items; p; p = p->next) {
    if (p->flags & F_SPREAD) {
      Type *spread = check_expression(c, p->a, NULL);
      if (spread->kind != TYPE_ANY && frontend_kind(spread) != ZX_OBJECT) {
        source_error(p->source, p->start, "TS2698: JSX spread requires an object type");
      }
      for (Symbol *field = spread->properties; props && field; field = field->next) {
        /* Later attributes overwrite spread values before the component runs. */
        int overridden = 0;
        for (Node *after = p->next; after; after = after->next) {
          if (!strcmp(field->name, after->text)) {
            overridden = 1;
            break;
          }
        }
        if (!overridden) {
          require_type(p, field->type, check_property(c->frontend, props, field->name));
        }
      }
      continue;
    }
    Type *expected = props ? check_property(c->frontend, props, p->text) : NULL;
    if (intrinsic && frontend_jsx_event(p)) {
      Type *handler = primitive(c, ZX_FUNCTION);
      handler->arity = handler->required =
          (!strcmp(p->text, "onCancel") || !strcmp(p->text, "onDismiss") ||
           !strcmp(p->text, "onBlur") || !strcmp(p->text, "onCloseRequest"))
              ? 0
              : 1;
      handler->parameters =
          source_alloc(&c->frontend->arena, sizeof *handler->parameters);
      handler->result =
          primitive(c, !strcmp(p->text, "onCloseRequest") ? ZX_BOOLEAN : ZX_VOID);
      if (renderer) {
        Symbol *event = frontend_find(renderer->scope, "JSXEvent", 1);
        handler->arity = handler->required = 1;
        handler->parameters[0] =
            event ? frontend_symbol_type(c->frontend, event) : primitive(c, TYPE_ANY);
      } else if (form_event &&
                 (!strcmp(p->text, "onSubmit") ||
                  (!strcmp(p->text, "onChange") && frontend_jsx_text_control(n)))) {
        handler->parameters[0] = frontend_symbol_type(c->frontend, form_event);
      } else if (!strcmp(p->text, "onFrame")) {
        handler->parameters[0] = primitive(c, ZX_NUMBER);
      } else if (!strcmp(p->text, "onInput") || !strcmp(p->text, "onChange")) {
        handler->parameters[0] = primitive(c, ZX_STRING);
        if (!strcmp(n->text, "input")) {
          for (Node *attribute = n->items; attribute; attribute = attribute->next) {
            if (!strcmp(attribute->text, "type") && attribute->a->kind == N_STRING &&
                (!strcmp(attribute->a->text, "checkbox") ||
                 !strcmp(attribute->a->text, "radio"))) {
              handler->parameters[0] = primitive(c, ZX_BOOLEAN);
            }
          }
        }
      } else {
        Node type = {.kind = N_TYPE_NAME,
                     .text = !strcmp(p->text, "onKeyDown")           ? "KeyEvent"
                             : !strcmp(p->text, "onWheel")           ? "WheelEvent"
                             : !strcmp(p->text, "onSelectionChange") ? "SelectionEvent"
                             : !strncmp(p->text, "onPointer", 9) ||
                                     !strcmp(p->text, "onContextMenu")
                                 ? "PointerEvent"
                                 : "ClickEvent",
                     .source = p->source,
                     .start = p->start};
        handler->parameters[0] = frontend_type(c->frontend, n->scope, &type);
      }
      expected = handler;
    }
    Type *value = check_expression(c, p->a, expected);
    if (intrinsic && frontend_jsx_event(p)) {
      expected = check_union(c->frontend, expected, primitive(c, ZX_VOID));
    }
    require_type(p, value, expected);
  }
  for (Node *child = n->a; child; child = child->next) {
    check_expression(c, child->kind == N_JSX_EXPR ? child->a : child, NULL);
  }
  return primitive(c, TYPE_ELEMENT);
}

static void check_field_write(Node *access, Type *object) {
  const char *key = access->kind == N_GET         ? access->text
                    : access->b->kind == N_STRING ? access->b->text
                                                  : NULL;
  if (key && !strcmp(key, "disposed") && frontend_stack_type(object) >= 0) {
    source_error(access->source, access->start, "TS2540: disposed is read only");
  }
  if (object->kind == TYPE_UNION) {
    check_field_write(access, object->element);
    check_field_write(access, object->result);
    return;
  }
  Node *shape = object->syntax;
  if (!shape || !(shape->flags & F_CLASS)) {
    for (Symbol *member = object->properties; key && member; member = member->next) {
      if (member->declaration && (member->declaration->flags & F_READONLY) &&
          !strcmp(member->name, key)) {
        source_error(access->source, access->start, "TS2540: field %s is read only",
                     key);
      }
    }
    return;
  }
  for (Node *field = shape->items; key && field; field = field->next) {
    if ((field->flags & F_READONLY) && !strcmp(key, field->text)) {
      Scope *scope = access->scope;
      while (scope && scope->owner && scope->owner->kind != N_FUNCTION) {
        scope = scope->parent;
      }
      if (!scope || !scope->owner || scope->owner->annotation != shape ||
          access->a->kind != N_NAME || strcmp(access->a->text, "this")) {
        source_error(access->source, access->start, "TS2540: field %s is read only",
                     key);
      }
    }
  }
}

/* A function can run after its outer scope has initialized a captured var.
 * Diagnose direct reads in the declaring function only. Known assignments
 * and narrowing have already been handled by check_known. */
static Type *check_var_read(Check *c, Node *n, Type *type) {
  Symbol *symbol = n->symbol;
  Node *decl = symbol ? symbol->declaration : NULL;
  /* Class declarations acquire their value at the declaration. A later
   * function execution may safely refer to a class below its definition. */
  if (decl && decl->kind == N_BIND && decl->b && (decl->b->flags & F_CLASS) &&
      decl->source == n->source && n->start < decl->start &&
      !(decl->flags & F_AMBIENT) && !(n->flags & F_NAMESPACE)) {
    Scope *scope = c->scope;
    while (scope && scope != symbol->scope &&
           (!scope->owner || scope->owner->kind != N_FUNCTION)) {
      scope = scope->parent;
    }
    if (scope == symbol->scope) {
      source_diagnostic(n->source, n->start,
                        "TS2449: Class '%s' used before its declaration.", n->text);
    }
  }
  if (c->in_member_name || !check_tracks_assignment(decl)) {
    return type;
  }
  for (Scope *scope = c->scope; scope != symbol->scope; scope = scope->parent) {
    if (!scope || (scope->owner && scope->owner->kind == N_FUNCTION)) {
      return type;
    }
  }
  Node *owner = decl->scope ? decl->scope->owner : NULL;
  int iteration = owner && (owner->kind == N_FOR_OF || owner->kind == N_FOR_IN) &&
                  owner->a->items == decl;
  int early = (decl->b && n->start < decl->start) || (!decl->b && decl->annotation);
  if ((iteration && type->kind != TYPE_ANY && type->kind != ZX_VOID) ||
      (early && !check_assignable(frontend_undefined(c->frontend), type, 0))) {
    source_diagnostic(n->source, n->start,
                      "TS2454: variable %s is used before being assigned", n->text);
    /* Downstream operations on this invalid read cannot tell us whether
     * the intended value has a property or fits an assignment target. */
    return primitive(c, TYPE_ANY);
  }
  return type;
}

/* TypeScript diagnoses syntactically constant operands independently of flow
 * types. Boolean literals and the idiomatic 0 and 1 are exempt. */
static void check_truthiness(Node *n) {
  if (n->kind == N_NULL || (n->kind == N_STRING && !*n->text) ||
      (n->kind == N_UNARY && !strcmp(n->text, "void"))) {
    source_error(n->source, n->start, "TS2873: this expression is always falsy");
  }
  if (n->kind == N_REGEXP || n->kind == N_OBJECT || n->kind == N_ARRAY ||
      n->kind == N_FUNCTION || n->kind == N_STRING ||
      (n->kind == N_NUMBER && n->number != 0 && n->number != 1)) {
    source_error(n->source, n->start, "TS2872: this expression is always truthy");
  }
}

static int const_assertion(Node *n) {
  return n->kind == N_CAST && n->annotation && n->annotation->text &&
         !strcmp(n->annotation->text, "const");
}

static Symbol *spread_member(Type *type, const char *name) {
  for (Symbol *field = type->properties; field; field = field->next) {
    if (!strcmp(field->name, name)) {
      return field;
    }
  }
  return NULL;
}

/* Spread alternatives can share a list tail. Copy only the prefix before
 * an overwritten field so no other branch loses its original property. */
static void put_object_property(Check *c, Type *t, Symbol *prop) {
  Symbol *prior = spread_member(t, prop->name);
  prop->next = t->properties;
  if (prior) {
    Symbol **tail = &prop->next;
    for (Symbol *s = t->properties; s != prior; s = s->next) {
      *tail = source_alloc(&c->frontend->arena, sizeof *s);
      **tail = *s;
      tail = &(*tail)->next;
    }
    *tail = prior->next;
  }
  t->properties = prop;
}

static void copy_spread(Check *c, Type *t, Type *spread) {
  t->number_index = check_union(c->frontend, t->number_index, spread->number_index);
  t->symbol_index = check_union(c->frontend, t->symbol_index, spread->symbol_index);
  t->element = check_union(c->frontend, t->element, spread->element);
  for (Symbol *s = spread->properties; s; s = s->next) {
    Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
    prop->name = s->name;
    prop->type = s->type;
    prop->optional = s->optional;
    // An optional override leaves an existing property in place when
    // absent. Its result is required if the earlier field was required.
    if (s->optional) {
      Symbol *prior = spread_member(t, s->name);
      if (prior) {
        prop->optional = prior->optional;
        prop->type = check_union(c->frontend, prior->type,
                                 check_without(c->frontend, s->type, ZX_VOID));
      }
    }
    put_object_property(c, t, prop);
  }
}

/* Preserve each possible object shape across successive spreads. Otherwise
 * a union like {a: number} | {b: string} would admit an empty object. */
static Type *spread_product(Check *c, Type *left, Type *right, Node *at,
                            size_t *count) {
  if (left->kind == TYPE_UNION) {
    Type *a = spread_product(c, left->element, right, at, count);
    Type *b = spread_product(c, left->result, right, at, count);
    return check_union(c->frontend, a, b);
  }
  if (right->kind == TYPE_UNION) {
    Type *a = spread_product(c, left, right->element, at, count);
    Type *b = spread_product(c, left, right->result, at, count);
    return check_union(c->frontend, a, b);
  }
  if (++*count >= 100000) {
    source_error(
        at->source, at->start,
        "TS2590: Expression produces a union type that is too complex to represent.");
  }
  Type *out = primitive(c, ZX_OBJECT);
  *out = *left;
  copy_spread(c, out, right);
  return out;
}

/* A property following a spread overrides the same key on every branch.
 * Check its initializer once even when there are many possible results. */
static void add_object_property(Check *c, Type *t, Symbol *prop) {
  if (t->kind == TYPE_UNION) {
    Symbol *other = source_alloc(&c->frontend->arena, sizeof *other);
    *other = *prop;
    add_object_property(c, t->element, prop);
    add_object_property(c, t->result, other);
    return;
  }
  put_object_property(c, t, prop);
}

static void add_computed_property(Check *c, Type *t, Type *key, Type *value,
                                  int protocol) {
  if (t->kind == TYPE_UNION) {
    add_computed_property(c, t->element, key, value, protocol);
    add_computed_property(c, t->result, key, value, protocol);
    return;
  }
  if (protocol >= 0) {
    t->disposal[protocol] = value;
  }
  if (key) {
    Type **slot = key->kind == TYPE_SYMBOL          ? &t->symbol_index
                  : frontend_kind(key) == ZX_NUMBER ? &t->number_index
                                                    : &t->element;
    *slot = check_union(c->frontend, *slot, value);
  }
}

/* A short circuit skips the rest of the chain. Add its undefined result
 * only at the boundary, leaving genuine nullable properties in intermediate
 * types so that a?.required.value and a?.optional.value stay distinct. */
Type *check_expression(Check *c, Node *n, Type *expected) {
  Type *t = check_part(c, n, expected);
  if (n && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL) &&
      check_optional_descent(n)) {
    t = check_union(c->frontend, t, frontend_undefined(c->frontend));
    n->type = t;
  }
  return t;
}

static Type *check_part(Check *c, Node *n, Type *expected) {
  if (!n) {
    return primitive(c, ZX_VOID);
  }
  Scope *previous = c->scope;
  if (n->scope) {
    c->scope = n->scope;
  }
  Type *t = check_known(c, n);
  if (t) {
    n->type = t;
    c->scope = previous;
    return t;
  }
  switch (n->kind) {
  case N_STRING:
    t = literal(c, n, ZX_STRING);
    break;
  case N_REGEXP:
    t = frontend_regexp(c->frontend);
    break;
  case N_BIGINT:
    t = frontend_bigint(c->frontend);
    break;
  case N_NUMBER:
    t = literal(c, n, ZX_NUMBER);
    break;
  case N_BOOL:
    t = literal(c, n, ZX_BOOLEAN);
    break;
  case N_NULL:
    t = primitive(c, ZX_NULL);
    break;
  case N_UNDEFINED:
    t = frontend_undefined(c->frontend);
    break;
  case N_NAME:
    n->type = NULL;
    t = frontend_infer(c->frontend, c->scope, n);
    t = check_var_read(c, n, t);
    break;
  case N_FUNCTION:
    t = function(c, n, expected);
    break;
  case N_ARRAY: {
    if (n->b) {
      t = frontend_template_strings(c->frontend);
      break;
    }
    expected = strip_nullish(c->frontend, expected);
    Type *element = expected && expected->kind == ZX_ARRAY ? expected->element : NULL,
         *inferred = NULL;
    int contextual_tuple =
        element && expected->syntax && expected->syntax->kind == N_TYPE_TUPLE;
    Node *position = contextual_tuple ? expected->syntax->items : NULL;
    Node *tuple = contextual_tuple || c->const_context
                      ? source_node(n->source, N_TYPE_TUPLE, n->start)
                      : NULL;
    if (tuple && c->const_context) {
      tuple->flags |= F_READONLY;
    }
    Node **tail = tuple ? &tuple->items : NULL;
    for (Node *item = n->items; item; item = item->next) {
      if (item->flags & F_SPREAD) {
        Type *spread = check_expression(c, item->a, tuple ? NULL : expected);
        Type *item_element = frontend_iteration_element(c->frontend, spread);
        if (!item_element) {
          source_error(item->source, item->start,
                       "TS2488: spread requires an iterable");
        }
        require_type(item, item_element, element);
        inferred = check_union(c->frontend, inferred, widen(item_element));
        position = tuple = NULL;
        continue;
      }
      if (tuple && contextual_tuple && !position && !expected->rest) {
        source_error(item->source, item->start, "TS2322: too many tuple elements");
      }
      Type *target = position                                      ? position->type
                     : tuple && contextual_tuple && expected->rest ? expected->result
                                                                   : element;
      Type *value = check_expression(c, item, target);
      require_type(item, value, target);
      if (tuple) {
        *tail = source_node(n->source, N_TYPE_NAME, item->start);
        (*tail)->type = target && target->kind == TYPE_UNKNOWN ? widen(value) : value;
        tail = &(*tail)->next;
        position = position ? position->next : NULL;
      }
      inferred =
          check_union(c->frontend, inferred,
                      c->const_context || const_assertion(item) ? value : widen(value));
    }
    if (tuple) {
      if (position && !(position->flags & (F_REST | F_OPTIONAL))) {
        source_error(n->source, n->start, "TS2322: missing tuple element");
      }
      t = frontend_type(c->frontend, c->scope, tuple);
      break;
    }
    t = primitive(c, ZX_ARRAY);
    t->element = element ? element : inferred ? inferred : primitive(c, TYPE_ANY);
    break;
  }
  case N_OBJECT: {
    int spreading = expected && expected == c->spread_context;
    Type *context = check_without(
        c->frontend, check_without(c->frontend, expected, ZX_VOID), ZX_NULL);
    context = check_object_context(c, n, context);
    t = primitive(c, ZX_OBJECT);
    for (Node *p = n->items; p; p = p->next) {
      if (p->flags & F_SPREAD) {
        // Object literals in a spread still receive contextual field types.
        // Extra keys are allowed and the final object determines which fields
        // are required, since later properties may override the spread.
        Check source = *c;
        source.spread_context = context;
        Type *spread = check_expression(&source, p->a, context);
        if (spread->kind == TYPE_ANY && p->a->kind == N_NAME && p->a->symbol &&
            p->a->symbol->declaration && p->a->symbol->declaration->annotation &&
            check_tracks_assignment(p->a->symbol->declaration)) {
          spread = frontend_symbol_type(c->frontend, p->a->symbol);
        }
        c->flow = source.flow;
        Type *present = strip_nullish(c->frontend, spread);
        if (!present ||
            (present->kind != TYPE_ANY && frontend_kind(present) != ZX_OBJECT)) {
          source_error(p->source, p->start,
                       "TS2698: object spread requires an object type");
        }
        if (frontend_kind(spread) != ZX_OBJECT) {
          p->flags |= F_OPTIONAL;
        }
        if (spread->kind == TYPE_UNION || t->kind == TYPE_UNION) {
          size_t count = 0;
          t = spread_product(c, t, spread, p, &count);
        } else {
          copy_spread(c, t, spread);
        }
        continue;
      }
      if (p->b) {
        Type *key = p->flags & F_METHOD_NAME ? check_member_name(c, p->b, NULL)
                                             : check_expression(c, p->b, NULL);
        if (!frontend_property_key(key)) {
          source_diagnostic(p->source, p->start,
                            "TS2464: invalid computed property key");
        }
        if (p->b->kind != N_STRING) {
          const char *name = frontend_symbol_key(c->frontend, p->b);
          if (name) {
            for (Node *prior = n->items; prior != p; prior = prior->next) {
              if (prior->b &&
                  frontend_builtin(prior->b) == ZX_BUILTIN_WELL_KNOWN_SYMBOL &&
                  !strcmp(prior->b->text, p->b->text)) {
                source_diagnostic(p->source, p->start,
                                  "TS1117: Duplicate property '%s' in object literal.",
                                  name);
                break;
              }
            }
          }
          if (key->kind == TYPE_SYMBOL && context && p->b->kind == N_GET &&
              p->b->a->kind == N_NAME) {
            int matched = 0;
            for (Symbol *member = context->properties; member; member = member->next) {
              Node *expr = member->declaration ? member->declaration->d : NULL;
              if ((name && !strcmp(member->name, name)) ||
                  (expr && expr->kind == N_GET && expr->a->kind == N_NAME &&
                   expr->a->symbol == p->b->a->symbol &&
                   !strcmp(expr->text, p->b->text))) {
                Type *value = check_expression(c, p->a, member->type);
                require_type(p, value, member->type);
                Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
                *prop = *member;
                prop->type = value;
                add_object_property(c, t, prop);
                matched = 1;
                break;
              }
            }
            if (matched) {
              continue;
            }
          }
          Type *target = context ? check_index(c->frontend, context, key) : NULL;
          Type *value = widen(check_expression(c, p->a, target));
          if (name) {
            if (context && context->kind == ZX_OBJECT && context->properties &&
                !target && !context->library_name && !spreading) {
              source_diagnostic(p->source, p->start,
                                "TS2353: Unknown property %s in object literal.", name);
            }
            Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
            prop->name = name;
            prop->declaration = p;
            prop->type = value;
            add_object_property(c, t, prop);
          }
          add_computed_property(c, t, name ? NULL : key, value,
                                frontend_disposal_key(p->b));
          continue;
        }
      }
      Type *target = check_context_property(c->frontend, context, p->text);
      if (!spreading && !target && context && context->kind == ZX_OBJECT &&
          context->properties && !context->element && !context->number_index &&
          !context->symbol_index && !context->library_name) {
        source_error(p->source, p->start,
                     "TS2353: unknown property %s in object literal", p->text);
      }
      /* A WebIDL dictionary can contain callbacks, just like an interface. */
      if (!target && context && context->kind == TYPE_ANY && context->name &&
          !strcmp(context->name, "WebIDL")) {
        target = context;
      }
      Type *value = check_expression(c, p->a, target);
      if (!spreading) {
        require_type(p, value, target);
      }
      Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
      prop->name = p->text;
      prop->type =
          target || c->const_context || const_assertion(p->a) ? value : widen(value);
      add_object_property(c, t, prop);
    }
    break;
  }
  case N_GET: {
    if (n->flags & F_PRIVATE) {
      source_error(n->source, n->start,
                   "TS18016: private identifiers are not allowed outside class bodies");
    }
    double constant;
    if (frontend_math_constant(n, &constant)) {
      t = primitive(c, ZX_NUMBER);
      break;
    }
    t = frontend_builtin_function(c->frontend, n);
    if (t) {
      break;
    }
    Type *object = check_part(c, n->a, NULL);
    int optional = (n->flags & F_OPTIONAL) != 0;
    if (optional) {
      object = strip_nullish(c->frontend, object);
    }
    t = property(c, n, object, n->text);
    break;
  }
  case N_INDEX: {
    Type *object = check_part(c, n->a, NULL), *key = check_expression(c, n->b, NULL);
    int optional = (n->flags & F_OPTIONAL) != 0;
    if (optional) {
      object = strip_nullish(c->frontend, object);
    }
    int kind = frontend_kind(object);
    if (kind == ZX_STRING || kind == ZX_ARRAY) {
      if (!check_assignable(widen(key), primitive(c, ZX_NUMBER), 0)) {
        source_error(n->source, n->b->start,
                     "TS7015: index expression is not of type number");
      }
      if (object->syntax && object->syntax->kind == N_TYPE_TUPLE && !object->rest &&
          n->b->kind == N_NUMBER && n->b->number >= 0 &&
          n->b->number == floor(n->b->number)) {
        size_t length = 0;
        for (Node *item = object->syntax->items; item; item = item->next) {
          length++;
        }
        if (n->b->number >= length) {
          source_error(n->source, n->b->start,
                       "TS2493: tuple of length %zu has no element at index %.0f",
                       length, n->b->number);
        }
      }
      t = kind == ZX_STRING ? primitive(c, ZX_STRING)
                            : frontend_tuple_member(c->frontend, object, n->b);
    } else if (n->b->kind == N_STRING) {
      t = property(c, n, object, n->b->text);
    } else {
      int protocol = frontend_disposal_key(n->b);
      const char *name = frontend_symbol_key(c->frontend, n->b);
      t = frontend_symbol_member(c->frontend, object, name);
      if (!t && !class_key_reference(n->b)) {
        t = protocol >= 0 && object->disposal[protocol]
                ? object->disposal[protocol]
                : check_index(c->frontend, object, key);
      }
      if (!t && (key->kind == TYPE_SYMBOL || key->kind == TYPE_ANY ||
                 class_key_reference(n->b))) {
        Node *index = n->b;
        if (class_key_reference(index) && index->symbol && index->symbol->declaration &&
            index->symbol->declaration->b) {
          index = index->symbol->declaration->b;
        }
        for (Symbol *p = object->properties; p; p = p->next) {
          Node *expr = p->declaration ? p->declaration->d : NULL;
          if (!expr || expr->kind != index->kind) {
            continue;
          }
          if (expr == index ||
              (expr->kind == N_NAME && expr->symbol == index->symbol) ||
              (expr->kind == N_GET && expr->a->kind == N_NAME &&
               index->a->kind == N_NAME && expr->a->symbol == index->a->symbol &&
               !strcmp(expr->text, index->text))) {
            t = p->type;
            break;
          }
        }
      }
      if (!t && class_key_reference(n->b)) {
        /* A generated assignment installs the declaration itself. Its key
         * was already validated against the class shape. */
        t = primitive(c, TYPE_ANY);
      }
      if (!t && key->kind == TYPE_SYMBOL && (object->number_index || object->element)) {
        source_diagnostic(n->source, n->b->start,
                          "TS7015: index expression is not of type number");
      } else if (!t && (key->kind == ZX_OBJECT || key->kind == ZX_FUNCTION ||
                        key->kind == ZX_ARRAY || frontend_kind(key) == ZX_BOOLEAN)) {
        source_diagnostic(n->source, n->b->start,
                          "TS2538: This type cannot be used as an index type.");
      } else if (!t) {
        source_diagnostic(n->source, n->start,
                          "TS7053: value cannot be indexed by this expression");
      }
      if (!t) {
        t = primitive(c, TYPE_ANY);
      }
    }
    break;
  }
  case N_CALL:
    t = call(c, n, expected);
    break;
  case N_NON_NULL:
    t = check_expression(c, n->a, expected);
    t = check_without(c->frontend, check_without(c->frontend, t, ZX_VOID), ZX_NULL);
    break;
  case N_CAST: {
    Type *target = frontend_type(c->frontend, c->scope, n->annotation);
    int assertion = target->kind == TYPE_UNKNOWN && const_assertion(n);
    int previous_const = c->const_context;
    c->const_context = assertion;
    Type *value = check_expression(c, n->a,
                                   !strcmp(n->text, "satisfies") ? target
                                   : (n->flags & F_GENERATOR)    ? c->yield_context
                                                                 : NULL);
    c->const_context = previous_const;
    if (!strcmp(n->text, "satisfies")) {
      require_type(n, value, target);
      t = value;
    } else {
      t = assertion ? value : target;
    }
    break;
  }
  case N_BINARY: {
    const char *op = n->text;
    if (!strcmp(op, ",")) {
      check_expression(c, n->a, NULL);
      if (n->a->kind == N_NUMBER || n->a->kind == N_STRING || n->a->kind == N_BOOL ||
          n->a->kind == N_GET || n->a->kind == N_INDEX ||
          (n->a->kind == N_UNARY &&
           (!strcmp(n->a->text, "-") || !strcmp(n->a->text, "+") ||
            !strcmp(n->a->text, "!") || !strcmp(n->a->text, "~"))) ||
          n->a->kind == N_NULL || n->a->kind == N_NAME || n->a->kind == N_UNDEFINED) {
        source_error(
            n->source, n->a->start,
            "TS2695: left side of comma operator is unused and has no side effects");
      }
      t = check_expression(c, n->b, expected);
      break;
    }
    size_t len = strlen(op);
    int assign =
        !strcmp(op, "=") ||
        (len > 1 && op[len - 1] == '=' && strcmp(op, "===") && strcmp(op, "!==") &&
         strcmp(op, "<=") && strcmp(op, ">=") && strcmp(op, "==") && strcmp(op, "!="));
    if (assign && n->a->kind == N_NAME) {
      check_strict_write(c, n->a);
    }
    /* Track fields introduced by direct initialization of an inferred empty
     * object. Keep declared shapes, reads and compound writes strict. */
    if (!strcmp(op, "=") && n->a->kind == N_GET && n->a->a->kind == N_NAME) {
      Symbol *receiver = frontend_resolve(n->a->a->symbol);
      Node *decl = receiver ? receiver->declaration : NULL;
      if (decl && decl->kind == N_BIND && !decl->annotation && decl->b &&
          decl->b->kind == N_OBJECT && !decl->b->items) {
        Type *object = check_expression(c, n->a->a, NULL);
        if (object->kind == ZX_OBJECT &&
            !check_property(c->frontend, object, n->a->text)) {
          Type *value = check_expression(c, n->b, NULL);
          Symbol *field = source_alloc(&c->frontend->arena, sizeof *field);
          field->name = n->a->text;
          field->type = widen(value);
          field->next = object->properties;
          object->properties = field;
          n->a->type = field->type;
          t = value;
          break;
        }
      }
    }
    if (!strcmp(op, "=") && (n->a->kind == N_ARRAY || n->a->kind == N_OBJECT)) {
      t = check_expression(c, n->b, NULL);
      assign_pattern(c, n->a, t, n->b);
      break;
    }
    // A simple assignment writes its left side without reading the old value.
    int write_var = !strcmp(op, "=") && n->a->kind == N_NAME && n->a->symbol &&
                    n->a->symbol->declaration &&
                    n->a->symbol->declaration->kind == N_BIND;
    Type *a = write_var ? frontend_symbol_type(c->frontend, n->a->symbol)
                        : check_expression(c, n->a, NULL);
    if (write_var) {
      n->a->type = a;
    }
    if (assign) {
      Type *read = a;
      if (n->a->kind == N_NAME) {
        Symbol *s = frontend_resolve(n->a->symbol);
        if (!s) {
          /* The left side has already reported an unresolved name. Do not
           * record an assignment for a binding that does not exist. */
          t = check_expression(c, n->b, NULL);
          break;
        }
        if (s->declaration && (s->declaration->flags & F_CONST)) {
          source_error(n->source, n->start, "TS2588: cannot assign to a constant");
        }
        a = frontend_symbol_type(c->frontend, s);
      }
      if (n->a->kind == N_GET || n->a->kind == N_INDEX) {
        a = writable_member(c, n->a, a);
      }
      if ((n->flags & F_GENERATOR) && c->yield_context && c->yield_context->result) {
        a = c->yield_context->result;
      }
      if (!strncmp(op, "??", 2) || !strncmp(op, "&&", 2) || !strncmp(op, "||", 2)) {
        Check branch = *c;
        if (op[0] != '?') {
          check_narrow(&branch, n->a, op[0] == '&');
        }
        Type *right = check_expression(&branch, n->b, a);
        require_type(n->a, right, a);
        // Keep contextual element and field types when initializing an
        // empty collection. The left value may already have been narrowed.
        if (a->kind == ZX_ARRAY || a->kind == ZX_OBJECT) {
          right = a;
        } else if (a->kind == TYPE_UNION) {
          right = assigned_union(c->frontend, a, right);
        }
        t = frontend_logical(c->frontend, read, right, n);
        check_remember(c, n->a, t);
        break;
      }
      Type *b = check_expression(c, n->b, a);
      t = b;
      if (strcmp(op, "=") && a->kind == TYPE_BIGINT) {
        require_type(n->b, b, a);
        t = a;
      } else if (strcmp(op, "=")) {
        t = primitive(c, !strcmp(op, "+=") && (frontend_kind(a) == ZX_STRING ||
                                               frontend_kind(b) == ZX_STRING)
                             ? ZX_STRING
                             : ZX_NUMBER);
      }
      require_type(n->a, t, a);
      /* A successful write of a function to an optional callback establishes
         its declared signature. Keep the same type as the already-defined
         path so their join remains callable after lazy initialization. */
      if (a && a->kind == TYPE_UNION && t->kind == ZX_FUNCTION) {
        Type *present = strip_nullish(c->frontend, a);
        if (present && present->kind == ZX_FUNCTION) {
          a = present;
        }
      }
      Type *known = t;
      if (a &&
          (a->kind == ZX_OBJECT || a->kind == ZX_ARRAY || a->kind == ZX_FUNCTION)) {
        known = a;
      } else if (a && a->kind == TYPE_UNION) {
        known = assigned_union(c->frontend, a, t);
      }
      check_remember(c, n->a, known);
      break;
    }
    if (!strcmp(op, "&&") || !strcmp(op, "||") || !strcmp(op, "??")) {
      Check branch = *c;
      if (strcmp(op, "??")) {
        check_truthiness(n->a);
        check_narrow(&branch, n->a, !strcmp(op, "&&"));
      } else {
        check_remember(&branch, n->a,
                       check_without(c->frontend,
                                     check_without(c->frontend, a, ZX_VOID), ZX_NULL));
      }
      Type *b = check_expression(&branch, n->b, expected);
      t = frontend_logical(c->frontend, a, b, n);
      break;
    }
    Type *b = check_expression(c, n->b, NULL);
    int equality = !strcmp(op, "===") || !strcmp(op, "!==") || !strcmp(op, "==") ||
                   !strcmp(op, "!=");
    int concatenation = !strcmp(op, "+") && (frontend_kind(a) == ZX_STRING ||
                                             frontend_kind(b) == ZX_STRING);
    const char *extension = strrchr(n->source->path, '.');
    int typed = extension && (!strcmp(extension, ".ts") || !strcmp(extension, ".tsx") ||
                              !strcmp(extension, ".mts") || !strcmp(extension, ".cts"));
    if (typed && !strcmp(op, "instanceof")) {
      if (primitive_instance_operand(a)) {
        source_diagnostic(
            n->source, n->start,
            "TS2358: The left operand of 'instanceof' must allow an object value.");
      }
      if (!intrinsic_instance_target(n->b) && !instance_target(b, 0)) {
        source_diagnostic(
            n->source, n->name_start,
            "TS2359: The right operand of 'instanceof' must be a function, "
            "a constructor or an object with a 'Symbol.hasInstance' method.");
      }
    }
    if (typed && !equality && !concatenation && strcmp(op, "in") &&
        strcmp(op, "instanceof") && strcmp(op, ",")) {
      check_nullish_literal(n->a);
      check_nullish_literal(n->b);
    }
    if (equality &&
        ((a->kind == TYPE_UNION && b->kind == TYPE_LITERAL) ||
         (b->kind == TYPE_UNION && a->kind == TYPE_LITERAL) ||
         (typed && a->kind == TYPE_LITERAL && b->kind == TYPE_LITERAL)) &&
        !check_assignable(a, b, 0) && !check_assignable(b, a, 0)) {
      source_diagnostic(
          n->source, n->a->start,
          "TS2367: this comparison appears unintentional because the types "
          "have no overlap");
    }
    if ((a->kind == TYPE_SYMBOL || b->kind == TYPE_SYMBOL) &&
        (!strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") ||
         !strcmp(op, ">="))) {
      source_error(n->source, n->start,
                   "TS2469: a symbol cannot be used in an ordered comparison");
    }
    if (!strcmp(op, "in") || !strcmp(op, "instanceof") || !strcmp(op, "==") ||
        !strcmp(op, "!=") || !strcmp(op, "===") || !strcmp(op, "!==") ||
        !strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") ||
        !strcmp(op, ">=")) {
      t = primitive(c, ZX_BOOLEAN);
    } else if (concatenation) {
      t = primitive(c, ZX_STRING);
      if ((n->flags & F_TEMPLATE) && a->kind == TYPE_LITERAL &&
          b->kind == TYPE_LITERAL) {
        size_t length = strlen(a->name) + strlen(b->name) + 1;
        char *text = source_alloc(&c->frontend->arena, length);
        snprintf(text, length, "%s%s", a->name, b->name);
        Type *result = primitive(c, TYPE_LITERAL);
        result->element = t;
        result->name = text;
        t = result;
      }
    } else if (a->kind == TYPE_BIGINT && b->kind == TYPE_BIGINT && strcmp(op, ">>>")) {
      t = a;
    } else {
      if (!check_assignable(widen(a), primitive(c, ZX_NUMBER), 0)) {
        source_error(
            n->source, n->a->start,
            "TS2362: the left operand of an arithmetic operation must be numeric");
      }
      if (!check_assignable(widen(b), primitive(c, ZX_NUMBER), 0)) {
        source_error(
            n->source, n->b->start,
            "TS2363: the right operand of an arithmetic operation must be numeric");
      }
      t = primitive(c, ZX_NUMBER);
    }
    break;
  }
  case N_UNARY:
  case N_POSTFIX: {
    Type *value = check_expression(c, n->a, NULL);
    if ((!strcmp(n->text, "++") || !strcmp(n->text, "--")) && n->a->kind == N_NAME) {
      check_strict_write(c, n->a);
    }
    if ((!strcmp(n->text, "++") || !strcmp(n->text, "--")) &&
        (n->a->kind == N_INDEX || n->a->kind == N_GET)) {
      Type *object = check_expression(c, n->a->a, NULL);
      check_field_write(n->a, object);
      if (frontend_readonly_array(object)) {
        source_error(n->source, n->start, "TS2542: cannot write to a readonly array");
      }
    }
    if (!strcmp(n->text, "delete")) {
      if (n->a->kind != N_GET && n->a->kind != N_INDEX) {
        source_error(n->source, n->start,
                     "TS2703: expected a property access after delete");
      }
      if (value->kind != TYPE_ANY && value->kind != TYPE_UNKNOWN &&
          !check_assignable(frontend_undefined(c->frontend), value, 0)) {
        source_error(n->source, n->start,
                     "TS2790: delete requires an optional property");
      }
      check_field_write(n->a, n->a->a->type);
      t = primitive(c, ZX_BOOLEAN);
    } else if (!strcmp(n->text, "!")) {
      check_truthiness(n->a);
      t = primitive(c, ZX_BOOLEAN);
    } else if (!strcmp(n->text, "void")) {
      t = frontend_undefined(c->frontend);
    } else if (!strcmp(n->text, "typeof")) {
      t = primitive(c, ZX_STRING);
    } else if (value->kind == TYPE_BIGINT && strcmp(n->text, "+")) {
      t = value;
    } else if (n->a->kind == N_NUMBER && !strcmp(n->text, "-")) {
      Node negative = *n->a;
      negative.number = -negative.number;
      t = literal(c, &negative, ZX_NUMBER);
    } else if ((!strcmp(n->text, "+") || !strcmp(n->text, "-")) &&
               value->kind != TYPE_BIGINT && value->kind != TYPE_SYMBOL &&
               value->kind != TYPE_UNKNOWN) {
      t = primitive(c, ZX_NUMBER);
    } else {
      require_type(n->a, widen(value), primitive(c, ZX_NUMBER));
      t = primitive(c, ZX_NUMBER);
    }
    break;
  }
  case N_CONDITIONAL: {
    check_expression(c, n->a, NULL);
    Check yes = *c, no = *c;
    check_narrow(&yes, n->a, 1);
    check_narrow(&no, n->a, 0);
    Type *a = check_expression(&yes, n->b, expected),
         *b = check_expression(&no, n->c, expected);
    // Match array literal inference in frontend_infer. A bare empty branch
    // contributes no elements to the other branch's mutable array type.
    if (n->b->kind == N_ARRAY && !n->b->items && !n->b->b && b->kind == ZX_ARRAY &&
        !b->syntax && !b->readonly_array) {
      t = b;
    } else if (n->c->kind == N_ARRAY && !n->c->items && !n->c->b &&
               a->kind == ZX_ARRAY && !a->syntax && !a->readonly_array) {
      t = a;
    } else {
      t = check_union(c->frontend, a, b);
    }
    break;
  }
  case N_AWAIT: {
    if (!c->in_async) {
      source_error(n->source, n->start,
                   "TS2790: await is only allowed within async functions");
    }
    Type *value = check_expression(c, n->a, NULL);
    t = frontend_awaited(c->frontend, value);
    break;
  }
  case N_EMPTY:
    if (n->flags & F_SPREAD) {
      source_error(n->source, n->start,
                   "spread is only supported in array, object and call lists");
    }
    source_error(n->source, n->start, "unsupported expression in type checking");
  case N_JSX:
    t = jsx(c, n);
    break;
  default:
    source_error(n->source, n->start, "unsupported expression in type checking");
  }
  if (!t) {
    t = primitive(c, TYPE_UNKNOWN);
  }
  n->type = t;
  c->scope = previous;
  return t;
}

static void remember_iteration(Check *c, Node *target) {
  if (target->kind == N_NAME) {
    check_remember(c, target, frontend_symbol_type(c->frontend, target->symbol));
    return;
  }
  for (Node *item = target->items; item; item = item->next) {
    if (item->kind != N_EMPTY) {
      remember_iteration(c, item->a);
    }
  }
}

void check_iteration(Check *c, Node *n) {
  /* A block-scoped loop variable is in its temporal dead zone while
   * computing the iterable, even when it shadows an outer binding. */
  Node *binding = n->a->items->a;
  Symbol *pending =
      !(n->a->flags & F_VAR) && binding->kind == N_NAME ? binding->symbol : NULL;
  if (pending) {
    pending->checking = 1;
  }
  Type *source = check_expression(c, n->b, NULL);
  if (pending) {
    pending->checking = 0;
  }
  int kind = frontend_kind(source);
  Type *value = primitive(c, ZX_STRING);
  if (n->kind == N_FOR_IN) {
    if (source->kind != TYPE_ANY && kind != ZX_OBJECT && kind != ZX_ARRAY) {
      source_error(n->source, n->b->start,
                   "TS2407: for-in requires an object or array");
    }
    if (n->a->items->a->kind != N_NAME) {
      source_error(n->source, n->start,
                   "TS2491: for-in does not allow a destructuring pattern");
    }
  } else if (n->flags & F_ASYNC) {
    if (!c->in_async) {
      source_error(n->source, n->start, "TS1103: for await requires an async context");
    }
    value = frontend_async_iteration_element(c->frontend, source);
    if (!value) {
      source_error(n->source, n->b->start, "TS2504: for await requires an iterable");
    }
  } else if (kind == ZX_ARRAY) {
    value = n->b->kind == N_ARRAY && !n->b->items
                ? primitive(c, TYPE_NEVER)
                : frontend_element(c->frontend, source);
    if (!value) {
      value = primitive(c, TYPE_UNKNOWN);
    }
  } else if (!(value = frontend_iteration_element(c->frontend, source))) {
    source_error(n->source, n->b->start, "TS2488: for-of requires an iterable");
  }
  Node *target = n->a->items->a;
  if ((n->a->flags & F_VAR) && target->kind == N_NAME &&
      target->symbol->declaration != n->a->items) {
    require_type(target, value, frontend_symbol_type(c->frontend, target->symbol));
  } else {
    pattern(c, target, value);
  }
  if (n->a->flags & F_VAR) {
    // The loop may execute zero times. Its body always has an element.
    remember_iteration(c, target);
  }
}

void check_binding(Check *c, Node *n) {
  Type *declared =
           n->annotation ? frontend_type(c->frontend, c->scope, n->annotation) : NULL,
       *value = class_key_reference(n->a) ? check_member_name(c, n->b, declared)
                                          : check_expression(c, n->b, declared);
  if (n->b) {
    require_type(n, value, declared);
  } else if ((n->flags & F_CONST) && !(n->flags & F_AMBIENT)) {
    source_error(n->source, n->start,
                 "TS1155: 'const' declarations must be initialized.");
  }
  if ((n->flags & F_VAR) && n->a->kind == N_NAME) {
    Symbol *s = n->a->symbol;
    if (declared && !c->external_module && n->scope && !n->scope->owner &&
        n->scope->parent == c->frontend->builtins) {
      Symbol *global = frontend_find(c->frontend->builtins, n->a->text, 0);
      if (global && s != global && !strcmp(global->name, "Symbol")) {
        /* The global symbol constructor already has a value. Declaring its
         * type again neither shadows it nor makes it uninitialized. */
        if (!n->annotation || n->annotation->kind != N_TYPE_NAME ||
            !n->annotation->text || strcmp(n->annotation->text, "SymbolConstructor")) {
          source_diagnostic(
              n->source, n->start,
              "TS2403: subsequent variable declarations must have the same type");
        }
        if (!n->b) {
          s->alias = global;
          return;
        }
      } else if ((n->flags & F_AMBIENT) && global && global->builtin == -2 &&
                 declared->kind == ZX_OBJECT && declared->properties &&
                 !declared->name) {
        Type *previous = frontend_infer(c->frontend, c->frontend->builtins,
                                        &(Node){.kind = N_NAME,
                                                .text = n->a->text,
                                                .symbol = global,
                                                .source = n->source,
                                                .start = n->start});
        if (!check_assignable(declared, previous, 0) ||
            !check_assignable(previous, declared, 0)) {
          source_diagnostic(
              n->source, n->start,
              "TS2403: subsequent variable declarations must have the same type");
        }
      }
    }
    if (!declared && !n->b) {
      // An uninitialized declaration performs no assignment, including
      // when it repeats a parameter or an earlier initialized declaration.
      if (s->declaration == n) {
        s->type = primitive(c, TYPE_ANY);
      }
      return;
    }
    if (s->declaration != n) {
      Type *previous = frontend_symbol_type(c->frontend, s);
      Type *next = declared ? declared : widen(value);
      if (!check_assignable(next, previous, 0) ||
          !check_assignable(previous, next, 0)) {
        source_diagnostic(
            n->source, n->start,
            "TS2403: subsequent variable declarations must have the same type");
      }
      if (n->b) {
        check_remember(c, n->a, next);
      }
      return;
    }
  }
  if (!declared && !n->b && n->a->kind == N_NAME && !(n->flags & F_AMBIENT)) {
    // An unannotated let can take different types over its lifetime. Reads
    // see undefined until an assignment supplies its current value.
    pattern(c, n->a, primitive(c, TYPE_UNKNOWN));
    check_remember(c, n->a, frontend_undefined(c->frontend));
    return;
  }
  // A const binding keeps its initializer's literal alternatives. Widen only
  // mutable bindings, whose later writes need the primitive type.
  pattern(c, n->a, declared ? declared : (n->flags & F_CONST) ? value : widen(value));
}
