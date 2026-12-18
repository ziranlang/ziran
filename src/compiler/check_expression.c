#include "check.h"
#include "parser.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* TypeScript sources are always strict: eval and arguments cannot be written. */
static void check_strict_write(Check *c, Node *target) {
  if (target->kind == N_NAME && target->text &&
      (!strcmp(target->text, "eval") || !strcmp(target->text, "arguments")) &&
      !frontend_javascript_source(target->source)) {
    for (Scope *scope = c->scope; scope; scope = scope->parent) {
      if (scope->owner && (scope->owner->flags & F_CLASS)) {
        source_diagnostic(target->source, target->start,
                          "TS1210: Invalid use of '%s' in strict mode within a class.",
                          target->text);
        return;
      }
    }
    source_diagnostic(target->source, target->start,
                      "TS1100: Invalid use of '%s' in strict mode.", target->text);
  }
}

/* Test the declaration, not just the value's type. A mutable variable can
 * hold a function or the enum object without becoming a declaration of it. */
static int immutable_binding(Node *target, Symbol *symbol) {
  Node *decl = symbol ? symbol->declaration : NULL;
  if (!decl) {
    return 0;
  }
  /* The implicit arguments object shares the function's declaration node,
   * but assigning it does not overwrite the function binding. */
  if (decl->kind == N_FUNCTION && decl->scope == symbol->scope &&
      !strcmp(symbol->name, "arguments")) {
    return 0;
  }
  if (decl->kind == N_FUNCTION ||
      (symbol->builtin == FRONTEND_WINDOW_MEMBER && !strcmp(symbol->name, "eval"))) {
    source_diagnostic(target->source, target->start,
                      "TS2630: Cannot assign to '%s' because it is a function.",
                      target->text);
  } else if (decl->kind == N_BIND && (decl->flags & F_NAMESPACE)) {
    source_diagnostic(target->source, target->start,
                      "TS2631: Cannot assign to '%s' because it is a namespace.",
                      target->text);
  } else if (decl->kind == N_BIND && (decl->flags & F_CONST) && decl->b &&
             (decl->b->flags & F_CLASS)) {
    source_diagnostic(target->source, target->start,
                      "TS2629: Cannot assign to '%s' because it is a class.",
                      target->text);
  } else if (decl->flags & F_CONST) {
    Symbol *type = frontend_find(symbol->scope, symbol->name, 1);
    if (type && type->scope == symbol->scope && type->declaration &&
        type->declaration->kind == N_TYPE && (type->declaration->flags & F_ENUM)) {
      source_diagnostic(target->source, target->start,
                        "TS2628: Cannot assign to '%s' because it is an enum.",
                        target->text);
    } else {
      source_diagnostic(target->source, target->start,
                        "TS2588: cannot assign to a constant");
    }
  } else {
    return 0;
  }
  return 1;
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

/* Structural comparisons in assignments, calls and type arguments share
 * the same missing-property diagnostics. The caller handles other errors. */
int check_missing_properties(Node *node, Type *value, Type *expected) {
  if (check_disjoint_weak_type(value, expected)) {
    source_diagnostic(
        node->source, node->start,
        "TS2559: The value has no properties in common with the target type.");
    return 1;
  }
  /* A structural object can be iterable without implementing the array
   * interface. The missing array members are reported together. */
  if (expected->kind == ZX_ARRAY && !expected->syntax && !expected->numeric_view &&
      value->kind == ZX_OBJECT && !value->library_name && !value->number_index &&
      !(value->syntax && value->syntax->kind == N_TYPE_PARAMETER)) {
    source_diagnostic(node->source, node->start,
                      "TS2740: The value is missing required array members.");
    return 1;
  }
  if ((expected->kind == ZX_OBJECT ||
       (expected->kind == ZX_ARRAY && value->kind == ZX_ARRAY && !expected->syntax)) &&
      (!expected->library_name || node->kind == N_OBJECT) &&
      (value->kind == ZX_OBJECT || value->kind == ZX_ARRAY) &&
      (!(node->flags & F_GENERATOR) || node->kind == N_ARRAY) && !value->library_name &&
      !(expected->syntax && expected->syntax->kind == N_TYPE_INTERSECTION) &&
      !(value->syntax && value->syntax->kind == N_TYPE_PARAMETER) &&
      !(expected->syntax && expected->syntax->kind == N_TYPE_PARAMETER)) {
    size_t count = 0;
    const char *name = NULL;
    for (Symbol *p = expected->properties; p; p = p->next) {
      if (p->optional || !p->name || !strcmp(p->name, "toString") ||
          !strcmp(p->name, "valueOf") ||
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
      return 1;
    }
    if (count > 1) {
      source_diagnostic(node->source, node->start,
                        count <= 5
                            ? "TS2739: The value is missing %zu required properties."
                            : "TS2740: The value is missing %zu required properties.",
                        count);
      return 1;
    }
  }
  return 0;
}

/* Distinguish missing required fields from a conflicting field type. */
void require_type(Node *node, Type *value, Type *expected) {
  if (!expected || !value || check_assignable(value, expected, 0)) {
    return;
  }
  if (expected->kind == ZX_ARRAY && expected->syntax &&
      expected->syntax->kind == N_TYPE_TUPLE && value->kind == ZX_ARRAY &&
      value->syntax && value->syntax->kind == N_INTERFACE) {
    size_t missing = 0;
    for (size_t i = 0; i < expected->required; i++) {
      char name[32];
      snprintf(name, sizeof name, "%zu", i);
      Symbol *p = value->properties;
      while (p && strcmp(p->name, name)) {
        p = p->next;
      }
      missing += !p;
    }
    if (missing == 1) {
      source_diagnostic(node->source, node->start,
                        "TS2741: A required tuple position is missing.");
      return;
    }
  }
  if (check_missing_properties(node, value, expected)) {
    return;
  }
  size_t end = node->kind == N_GET     ? node->name_start
               : node->kind == N_INDEX ? node->b->start
                                       : node->start;
  source_range_diagnostic(node->source, node->start, end,
                          "TS2322: value is not assignable to the declared type");
}

static int excess_field(Type *context, Type *field) {
  /* A number or symbol signature only covers its own domain. The lookup
   * already matched numeric keys against any applicable number index. */
  return !field && context && !context->conditional && context->kind == ZX_OBJECT &&
         (context->properties || context->number_index || context->symbol_index) &&
         !context->element && !context->library_name;
}

/* An explicit parameter or result type makes the signature itself the
 * location of an assignment error, even for a concise arrow. */
static int inferred_arrow(Node *expr) {
  if (!expr || expr->kind != N_FUNCTION || expr->annotation || !expr->a ||
      expr->a->kind == N_BLOCK) {
    return 0;
  }
  for (Node *p = expr->items; p; p = p->next) {
    if (p->annotation) {
      return 0;
    }
  }
  return 1;
}

static Node arrow_result(Node *fn) {
  Node body = *fn->a;
  if ((fn->flags & F_ARROW) && fn->text_length && body.kind == N_BINARY &&
      !strcmp(body.text, ",")) {
    body.start = fn->text_length;
  }
  return body;
}

/* A type variable local to one overload cannot escape into the contextual
 * signature of a non-generic implementation. */
static Type *overload_context_type(Check *c, Type *signature, Type *value) {
  if (value && value->syntax && value->syntax->kind == N_TYPE_PARAMETER &&
      signature->syntax) {
    for (Node *p = signature->syntax->type_parameters; p; p = p->next) {
      if (p == value->syntax) {
        return p->annotation ? value->element : primitive(c, TYPE_ANY);
      }
    }
  }
  return value;
}

static Type *contextual_function(Check *c, Type *expected) {
  expected = check_without(c->frontend, check_without(c->frontend, expected, ZX_VOID),
                           ZX_NULL);
  if (expected && expected->kind == ZX_FUNCTION && expected->next && expected->syntax &&
      expected->syntax->kind == N_TYPE_FUNCTION && expected->syntax->type_parameters) {
    Type *combined = primitive(c, ZX_FUNCTION);
    *combined = *expected;
    combined->next = NULL;
    combined->parameters =
        source_alloc(&c->frontend->arena, (expected->arity + 1) * sizeof(Type *));
    combined->result = NULL;
    for (Type *sig = expected; sig; sig = sig->next) {
      if (sig->arity != expected->arity || sig->rest != expected->rest ||
          sig->required != expected->required) {
        return expected;
      }
      for (size_t i = 0; i < sig->arity; i++) {
        combined->parameters[i] =
            check_union(c->frontend, combined->parameters[i],
                        overload_context_type(c, sig, sig->parameters[i]));
      }
      combined->result = check_union(c->frontend, combined->result,
                                     overload_context_type(c, sig, sig->result));
    }
    return combined;
  }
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
    /* Overloads can contribute different return types, but every input
     * position must have an unambiguous type in the entire union. */
    Type *result = a->result;
    for (int side = 0; side < 2; side++) {
      for (Type *sig = side ? b : a->next; sig; sig = sig->next) {
        if (sig->arity != a->arity || sig->rest != a->rest ||
            sig->required != a->required) {
          return expected;
        }
        for (size_t i = 0; i < a->arity; i++) {
          if (!check_assignable(a->parameters[i], sig->parameters[i], 0) ||
              !check_assignable(sig->parameters[i], a->parameters[i], 0)) {
            return expected;
          }
        }
        result = check_union(c->frontend, result, sig->result);
      }
    }
    Type *combined = primitive(c, ZX_FUNCTION);
    *combined = *a;
    combined->next = NULL;
    combined->result = result;
    expected = combined;
  }
  return expected;
}

static Type *literal_context(Check *c, Node *object, Type *expected) {
  Type *context = check_without(c->frontend,
                                check_without(c->frontend, expected, ZX_VOID), ZX_NULL);
  return check_object_context(c, object, context);
}

/* A contextual literal is checked one field at a time. If a surviving
 * initializer already fails its field type, that field is the assignment
 * error. The enclosing check still covers missing fields and spreads. */
static void require_initializer(Check *c, Node *at, Node *expr, Type *value,
                                Type *target) {
  /* A concise arrow reports an incompatible result on its expression. Use
   * the binding for an incompatible parameter or for a block-bodied arrow. */
  if (at->kind != N_CAST && inferred_arrow(expr) && value &&
      value->kind == ZX_FUNCTION && target &&
      (target->kind == ZX_FUNCTION || target->kind == TYPE_UNION) &&
      !check_assignable(value, target, 0)) {
    Type signature = *value;
    signature.result = frontend_primitive(c->frontend, TYPE_NEVER);
    Type *context = contextual_function(c, target);
    if (context && context->kind == ZX_FUNCTION && context->result &&
        !check_assignable(value->result, context->result, 0) &&
        check_assignable(&signature, target, 0)) {
      Node body = arrow_result(expr);
      require_type(&body, value, target);
      return;
    }
  }
  /* Accessor literals lower to a descriptor call and an asserted shape.
   * Its properties still identify the individual source keys. */
  if (expr && expr->kind == N_CAST && expr->a->kind == N_CALL &&
      (expr->a->flags & F_LITERAL_DESCRIPTOR) && target && target->kind == ZX_OBJECT &&
      (target->number_index || target->element) && value && value->kind == ZX_OBJECT) {
    int conflict = 0;
    for (Symbol *p = value->properties; p; p = p->next) {
      Type *field = check_context_property(c->frontend, target, p->name);
      if (field && p->declaration && !check_assignable(p->type, field, 0)) {
        require_type(p->declaration, p->type, field);
        conflict = 1;
      }
    }
    if (conflict) {
      return;
    }
  }
  if (expr && expr->kind == N_OBJECT && target &&
      (target->kind == ZX_OBJECT || target->kind == TYPE_UNION) && value &&
      value->kind == ZX_OBJECT) {
    /* Match the branch used to diagnose a tagged literal. A key from another
     * branch can otherwise hide the excess property error behind TS2322. */
    Type *context = literal_context(c, expr, target);
    for (Node *p = expr->items; p; p = p->next) {
      if ((p->flags & F_SPREAD) || (p->b && p->b->kind != N_STRING) || !p->text ||
          !p->a || !p->a->type) {
        continue;
      }
      Type *field = check_context_property(c->frontend, context, p->text);
      if (excess_field(context, field) ||
          (field && !check_assignable(p->a->type, field, 0) &&
           !check_object_overwritten(c->frontend, p))) {
        return;
      }
    }
  }
  if (at->kind == N_CAST && at->name_start && !strcmp(at->text, "satisfies")) {
    Node keyword = *at;
    keyword.start = at->name_start;
    if (!check_assignable(value, target, 0) &&
        !check_missing_properties(&keyword, value, target)) {
      source_diagnostic(at->source, keyword.start,
                        "TS1360: Type does not satisfy the expected type.");
    }
    return;
  }
  require_type(at, value, target);
}

/* A union of arrays accepts only values valid for every receiver. */
static int accepts_array_item(Type *value, Type *array) {
  if (array->kind == TYPE_UNION) {
    return accepts_array_item(value, array->element) &&
           accepts_array_item(value, array->result);
  }
  return check_assignable(value, array->element, 0);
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

/* An assignment evaluates to the written value. An empty array literal has
 * no elements, even when its destination accepts a wider mutable array. */
static Type *assignment_value(Check *c, Node *rhs, Type *value) {
  if (rhs->kind == N_ARRAY && !rhs->items && !rhs->b && value->kind == ZX_ARRAY &&
      !value->syntax) {
    Type *empty = primitive(c, ZX_ARRAY);
    empty->element = primitive(c, TYPE_NEVER);
    return empty;
  }
  return value;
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

/* Unlike void, the undefined type participates in strict null checks. */
static unsigned nullish_parts(Type *t) {
  if (t->kind == TYPE_UNION) {
    return nullish_parts(t->element) | nullish_parts(t->result);
  }
  if (t->kind == ZX_NULL) {
    return 1;
  }
  return t->kind == ZX_VOID && t->name && !strcmp(t->name, "undefined") ? 2 : 0;
}

/* Recover with the present alternatives. A wholly nullish operand has
 * already been diagnosed and should not also get an arithmetic error. */
static Type *present_operand(Check *c, Node *value, size_t at, Type *type) {
  if (type->kind == TYPE_UNKNOWN && !type->syntax) {
    source_diagnostic(value->source, at, "TS18046: The value is of type 'unknown'.");
    return NULL;
  }
  unsigned parts = nullish_parts(type);
  if (!parts) {
    return type;
  }
  const char *what = parts == 1   ? "null"
                     : parts == 2 ? "undefined"
                                  : "null or undefined";
  if (value->kind == N_NULL || value->kind == N_UNDEFINED) {
    source_diagnostic(value->source, at, "TS18050: The value '%s' cannot be used here.",
                      what);
  } else if (!(at < value->start && value->source->text[at] == '(') &&
             (value->kind == N_NAME || value->kind == N_GET ||
              (value->kind == N_INDEX && value->b->kind == N_STRING))) {
    source_diagnostic(value->source, at, "TS%u: The value is possibly %s.",
                      18046 + parts, what);
  } else {
    source_diagnostic(value->source, at, "TS%u: Object is possibly %s.", 2530 + parts,
                      what);
  }
  return strip_nullish(c->frontend, type);
}

static int contains_symbol(Type *type) {
  return type && (type->kind == TYPE_SYMBOL ||
                  (type->kind == TYPE_UNION &&
                   (contains_symbol(type->element) || contains_symbol(type->result))));
}

/* Addition with a string or any implicitly converts its operands. Two
 * incompatible concrete operands instead receive the binary operator error. */
static int check_symbol_conversion(Node *n, Type *a, Type *b) {
  int left = contains_symbol(a), right = contains_symbol(b);
  if (!left && !right) {
    return 0;
  }
  if (n->flags & F_TEMPLATE) {
    source_diagnostic(
        n->source, n->name_start ? n->name_start : n->b->start,
        "TS2731: Implicit conversion of a 'symbol' to a 'string' will fail at runtime. "
        "Consider wrapping this expression in 'String(...)'.");
  } else {
    source_diagnostic(
        n->source, left ? n->start : (n->name_start ? n->name_start : n->b->start),
        "TS2469: The '%s' operator cannot be applied to type 'symbol'.", n->text);
  }
  return 1;
}

static int contains_bigint(Type *t) {
  return t->kind == TYPE_BIGINT ||
         (t->kind == TYPE_UNION &&
          (contains_bigint(t->element) || contains_bigint(t->result)));
}

static int numeric_operand(Check *c, Type *type) {
  if (type->kind == TYPE_UNION) {
    return numeric_operand(c, type->element) && numeric_operand(c, type->result);
  }
  return type->kind == TYPE_BIGINT ||
         check_assignable(type, primitive(c, ZX_NUMBER), 0);
}

static int property_key_operand(Type *t) {
  if (t->kind == TYPE_UNION) {
    return property_key_operand(t->element) && property_key_operand(t->result);
  }
  int kind = frontend_kind(t);
  return t->kind == TYPE_ANY || t->kind == TYPE_NEVER || t->kind == TYPE_SYMBOL ||
         kind == ZX_NUMBER || kind == ZX_STRING;
}

static int object_operand(Type *t) {
  if (t->syntax && t->syntax->kind == N_TYPE_PARAMETER && t->element) {
    return object_operand(t->element);
  }
  if (t->kind == TYPE_UNION) {
    return object_operand(t->element) && object_operand(t->result);
  }
  return t->kind == TYPE_ANY || t->kind == TYPE_NEVER || t->kind == ZX_OBJECT ||
         t->kind == ZX_FUNCTION || t->kind == ZX_ARRAY || t->kind == TYPE_ELEMENT ||
         t->kind == TYPE_NON_PRIMITIVE || t->kind == TYPE_PROMISE;
}

/* Comparing generic signatures erases type parameters to their constraints.
 * An unconstrained parameter can be instantiated for either signature. */
static Type *signature_bound(Type *t) {
  while (t && t->syntax && t->syntax->kind == N_TYPE_PARAMETER) {
    if (!t->syntax->annotation) {
      return NULL;
    }
    t = t->element;
  }
  return t;
}

typedef struct Comparison Comparison;

struct Comparison {
  Type *a, *b;
  const Comparison *parent;
};

static int operands_overlap(Type *, Type *, int, const Comparison *);

/* Once the source and target shapes are chosen, every nested required
 * property must be present in that direction. Literal values can still
 * overlap in either direction, e.g. {x: 1, y: number} and {x: number, y: 2}. */
static int comparable_members(Type *from, Type *to, const Comparison *parent) {
  if (from == to) {
    return 1;
  }
  for (const Comparison *p = parent; p; p = p->parent) {
    if (p->a == from && p->b == to) {
      return 1;
    }
  }
  Comparison pair = {from, to, parent};
  int common = 0;
  for (Symbol *q = to->properties; q; q = q->next) {
    Symbol *p = from->properties;
    while (p && strcmp(p->name, q->name)) {
      p = p->next;
    }
    if (!p) {
      if (!q->optional) {
        return 0;
      }
      continue;
    }
    common = 1;
    if (p->declaration != q->declaration &&
        ((p->declaration && (p->declaration->flags & F_PRIVATE)) ||
         (q->declaration && (q->declaration->flags & F_PRIVATE)))) {
      return 0;
    }
    if (p->optional && q->optional) {
      continue;
    }
    Type *a = p->type, *b = q->type;
    if (a->kind == ZX_OBJECT && b->kind == ZX_OBJECT && b->properties && !a->element &&
        !b->element && !a->number_index && !b->number_index && !a->symbol_index &&
        !b->symbol_index) {
      if (!comparable_members(a, b, &pair)) {
        return 0;
      }
    } else if (!operands_overlap(a, b, 1, &pair)) {
      return 0;
    }
  }
  return common;
}

static int operands_overlap(Type *a, Type *b, int equality, const Comparison *parent) {
  if (a == b || a->kind == TYPE_ANY || b->kind == TYPE_ANY) {
    return 1;
  }
  for (const Comparison *p = parent; p; p = p->parent) {
    if (p->a == a && p->b == b) {
      return 1;
    }
  }
  Comparison pair = {a, b, parent};
  if (a->kind == TYPE_UNION) {
    return operands_overlap(a->element, b, equality, &pair) ||
           operands_overlap(a->result, b, equality, &pair);
  }
  if (b->kind == TYPE_UNION) {
    return operands_overlap(a, b->element, equality, &pair) ||
           operands_overlap(a, b->result, equality, &pair);
  }
  /* A tuple's element union loses both its length and positional types.
   * Fixed tuples must have a common length and overlap at each position. */
  if (a->kind == ZX_ARRAY && b->kind == ZX_ARRAY && !a->rest && !b->rest && a->syntax &&
      a->syntax->kind == N_TYPE_TUPLE && b->syntax && b->syntax->kind == N_TYPE_TUPLE) {
    Node *x = a->syntax->items, *y = b->syntax->items;
    while (x && y) {
      if (x->kind == N_TYPE_TUPLE_ITEM && y->kind == N_TYPE_TUPLE_ITEM &&
          (x->flags & y->flags & F_OPTIONAL)) {
        return 1;
      }
      if (x->type && y->type && !operands_overlap(x->type, y->type, 1, &pair)) {
        return 0;
      }
      x = x->next;
      y = y->next;
    }
    Node *extra = x ? x : y;
    return !extra || (extra->kind == N_TYPE_TUPLE_ITEM && (extra->flags & F_OPTIONAL));
  }
  if (a->kind == ZX_ARRAY && b->kind == ZX_ARRAY) {
    /* An array narrowed by kind alone has no element constraint yet. */
    return !a->element || !b->element ||
           operands_overlap(a->element, b->element, equality, &pair);
  }
  /* A branded primitive can equal a literal of its underlying kind even
   * though the literal alone does not satisfy the brand on assignment. */
  if ((a->kind == TYPE_LITERAL && a->element->kind == b->kind && b->properties) ||
      (b->kind == TYPE_LITERAL && b->element->kind == a->kind && a->properties)) {
    return 1;
  }
  int param_a = a->syntax && a->syntax->kind == N_TYPE_PARAMETER;
  int param_b = b->syntax && b->syntax->kind == N_TYPE_PARAMETER;
  if (param_a != param_b) {
    Type *param = param_a ? a : b, *other = param_a ? b : a;
    if (!param->syntax->annotation) {
      return equality || frontend_kind(other) != ZX_NUMBER;
    }
    if (equality && param->element &&
        (other->kind == TYPE_LITERAL || other->kind == ZX_STRING ||
         other->kind == ZX_NUMBER || other->kind == ZX_BOOLEAN)) {
      return operands_overlap(param->element, other, equality, &pair);
    }
  }
  if (!equality) {
    if (a->kind == TYPE_LITERAL) {
      a = a->element;
    }
    if (b->kind == TYPE_LITERAL) {
      b = b->element;
    }
    if ((a->kind == TYPE_BIGINT && b->kind == ZX_NUMBER) ||
        (b->kind == TYPE_BIGINT && a->kind == ZX_NUMBER)) {
      return 1;
    }
  }
  if (check_assignable(a, b, 0) || check_assignable(b, a, 0)) {
    return 1;
  }
  if (a->kind == ZX_FUNCTION && b->kind == ZX_FUNCTION &&
      a->constructor == b->constructor && a->result && b->result) {
    int generic = (a->syntax && a->syntax->type_parameters) ||
                  (b->syntax && b->syntax->type_parameters);
    /* Methods are bivariant. Constructors retain the parameter direction
     * checked by assignability, except where omitted arguments overlap. */
    for (size_t i = 0; i < a->arity && i < b->arity; i++) {
      if (!a->rest && !b->rest && i >= a->required && i >= b->required) {
        continue;
      }
      Type *left = signature_bound(a->parameters[i]);
      Type *right = signature_bound(b->parameters[i]);
      if ((!generic && a->constructor) ||
          (left && right && !operands_overlap(left, right, 1, &pair))) {
        return 0;
      }
    }
    Type *left = signature_bound(a->result), *right = signature_bound(b->result);
    return !left || !right || operands_overlap(left, right, 1, &pair);
  }
  if (a->kind != ZX_OBJECT || b->kind != ZX_OBJECT || !a->properties ||
      !b->properties || a->number_index || b->number_index || a->element ||
      b->element || a->symbol_index || b->symbol_index) {
    return 0;
  }
  return comparable_members(a, b, parent) || comparable_members(b, a, parent);
}

int check_equality_overlap(Type *a, Type *b) {
  return operands_overlap(a, b, 1, NULL);
}

/* A loop with an existing target lowers the head to a temporary and
 * assigns the original target at the beginning of each iteration. */
static Node *for_in_target(Node *loop) {
  Node *first = loop->d->kind == N_BLOCK ? loop->d->items : NULL;
  if (first && first->kind == N_EXPR && first->a->kind == N_BINARY &&
      (first->a->flags & F_FOR_IN_WRITE)) {
    return first->a->a;
  }
  return loop->a->items->a;
}

/* A for-in key stays a string, but inside a loop over a numeric index
 * signature TypeScript also admits it as a numeric index. */
static int numeric_loop_key(Node *key) {
  if (key->kind != N_NAME || !key->symbol) {
    return 0;
  }
  for (Scope *scope = key->scope; scope; scope = scope->parent) {
    Node *loop = scope->owner;
    if (!loop || loop->kind != N_FOR_IN || !loop->a->items) {
      continue;
    }
    Node *target = for_in_target(loop);
    if (target->kind == N_NAME && target->symbol == key->symbol) {
      Type *source = loop->b->type;
      if (loop->b->kind == N_NAME && (loop->b->flags & F_UNASSIGNED_READ) &&
          loop->b->symbol) {
        source = loop->b->symbol->type;
      }
      return frontend_kind(source) == ZX_ARRAY ||
             (source && source->number_index && !source->element);
    }
  }
  return 0;
}

static Type *declared_read(Check *c, Node *n, Type *read) {
  /* A use before assignment still has a declared type for operator and call checks. */
  if (read->kind == TYPE_ANY && n->kind == N_NAME && n->symbol &&
      check_tracks_assignment(n->symbol->declaration) && !check_known(c, n)) {
    return frontend_symbol_type(c->frontend, n->symbol);
  }
  return read;
}

static void incompatible_operands(Node *n) {
  source_range_diagnostic(
      n->source, n->start, n->name_start,
      "TS2365: Operator '%s' cannot be applied to these operand types.", n->text);
}

/* A compound assignment first applies the underlying operator to the
 * narrowed read type, then checks its result against the declared target. */
static Type *arithmetic(Check *c, Node *n, Type *a, Type *b) {
  int add = !strcmp(n->text, "+") || !strcmp(n->text, "+=");
  int string = frontend_kind(a) == ZX_STRING || frontend_kind(b) == ZX_STRING;
  if (add && (string || a->kind == TYPE_ANY || b->kind == TYPE_ANY)) {
    if (check_symbol_conversion(n, a, b)) {
      return primitive(c, TYPE_ANY);
    }
    return primitive(c, string ? ZX_STRING : TYPE_ANY);
  }
  size_t right = n->name_start ? n->name_start : n->b->start;
  a = present_operand(c, n->a, n->start, a);
  b = present_operand(c, n->b, right, b);
  if (add && (!a || !b)) {
    check_symbol_conversion(n, a, b);
    return primitive(c, TYPE_ANY);
  }
  int left_ok = !a || numeric_operand(c, a), right_ok = !b || numeric_operand(c, b);
  if (!left_ok || !right_ok) {
    if (add) {
      if (a && b) {
        incompatible_operands(n);
      }
    } else {
      if (!left_ok) {
        source_diagnostic(
            n->source, n->start,
            "TS2362: the left operand of an arithmetic operation must be numeric");
      }
      if (!right_ok) {
        source_diagnostic(
            n->source, right,
            "TS2363: the right operand of an arithmetic operation must be numeric");
      }
    }
    return primitive(c, TYPE_ANY);
  }
  if (!a || !b) {
    return primitive(c, TYPE_ANY);
  }
  if (contains_bigint(a) || contains_bigint(b)) {
    if (a->kind == TYPE_BIGINT && b->kind == TYPE_BIGINT &&
        strncmp(n->text, ">>>", 3)) {
      return a;
    }
    if (a->kind != TYPE_ANY && b->kind != TYPE_ANY) {
      incompatible_operands(n);
    }
    return primitive(c, TYPE_ANY);
  }
  return primitive(c, ZX_NUMBER);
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

static Node *enclosing_class(Scope *scope) {
  Node *owner = scope->owner;
  if (owner && owner->kind == N_FUNCTION && (owner->flags & F_CLASS)) {
    return owner->annotation;
  }
  return owner && owner->kind == N_BLOCK ? owner->declaring_class : NULL;
}

static void check_constructor_access(Check *c, Node *n, Node *shape) {
  if (!shape || !(shape->flags & F_CLASS) ||
      !(shape->flags & (F_PRIVATE | F_PROTECTED))) {
    return;
  }
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    Node *owner = enclosing_class(scope);
    if (check_same_class(owner, shape) ||
        ((shape->flags & F_PROTECTED) && check_derives_from(owner, shape))) {
      return;
    }
  }
  source_diagnostic(n->source, n->start,
                    shape->flags & F_PRIVATE
                        ? "TS2673: Constructor is private and only accessible within "
                          "its class declaration."
                        : "TS2674: Constructor is protected and only accessible within "
                          "its class declaration and subclasses.");
}

/* Restricted members of a union must come from one declaration. Two
 * unrelated classes can each declare the same spelling without giving the
 * union a common accessible property. */
static int common_member_origin(Type *type, const char *name, Node **origin,
                                int *shared) {
  if (type->kind == TYPE_UNION) {
    return common_member_origin(type->element, name, origin, shared) &&
           common_member_origin(type->result, name, origin, shared);
  }
  Node *owner = NULL;
  for (Symbol *p = type->properties; p; p = p->next) {
    if (!strcmp(p->name, name)) {
      Node *d = p->declaration;
      if (d && (d->flags & (F_PRIVATE | F_PROTECTED))) {
        owner = d->declaring_class;
      }
      break;
    }
  }
  if (*shared && *origin != owner && !check_same_class(*origin, owner)) {
    return 0;
  }
  *shared = 1;
  *origin = owner;
  return 1;
}

static void check_access(Check *c, Node *n, Type *object, const char *name) {
  /* A string-literal bracket access is allowed for soft-private TS fields.
   * ECMAScript #private accesses are checked separately by the class parser. */
  if (!object || n->kind == N_INDEX || !name) {
    return;
  }
  for (unsigned depth = 0; depth < 64 && object->syntax &&
                           object->syntax->kind == N_TYPE_PARAMETER && object->element;
       depth++) {
    object = object->element;
  }
  Symbol *member = object->properties;
  while (member && strcmp(member->name, name)) {
    member = member->next;
  }
  Node *decl = member ? member->declaration : NULL;
  Node *origin = decl ? decl->declaring_class : NULL;
  if (!origin) {
    return;
  }
  /* An explicitly typed this can access protected instance members of
   * its base. Private members still require the declaring class scope. */
  if ((decl->flags & F_PROTECTED) && n->a && n->a->kind == N_NAME &&
      !strcmp(n->a->text, "this") && !object->constructor) {
    return;
  }
  int wrong_receiver = 0;
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    Node *owner = enclosing_class(scope);
    if (check_same_class(owner, origin)) {
      return;
    }
    if ((decl->flags & F_PROTECTED) && check_derives_from(owner, origin)) {
      /* Subclasses can access inherited protected instance members through
       * their own instances or descendants, but not through a sibling. */
      if (object->constructor || check_derives_from(object->syntax, owner) ||
          (n->a && n->a->kind == N_NAME && !strcmp(n->a->text, "super"))) {
        return;
      }
      wrong_receiver = 1;
    }
  }
  size_t at = n->name_start ? n->name_start : n->start;
  source_diagnostic(
      n->source, at,
      decl->flags & F_PRIVATE ? "TS2341: Property '%s' is private and only accessible "
                                "within its declaring class."
      : wrong_receiver ? "TS2446: Protected property '%s' must be accessed through an "
                         "instance of the enclosing class or a subclass."
                       : "TS2445: Property '%s' is protected and only accessible "
                         "within its declaring class and subclasses.",
      name);
}

/* Search the static declarations of this class and its bases. A namespace
 * merged with a class may add other exports, but those are not static members. */
static int class_static_member(Check *c, Node *shape, const char *name) {
  for (unsigned depth = 0;
       shape && shape->kind == N_TYPE_OBJECT && (shape->flags & F_CLASS) && depth < 64;
       depth++) {
    const char *id = shape->symbol ? shape->symbol->name : shape->text;
    Scope *scope = shape->symbol ? shape->symbol->scope : c->scope;
    Symbol *value = id ? frontend_find(scope, id, 0) : NULL;
    Node *decl = value ? value->declaration : NULL;
    if (decl && decl->kind == N_BIND) {
      Node *factory = parse_class_factory(decl->b);
      Node *statics =
          factory && check_same_class(shape, factory->annotation) ? factory->b : NULL;
      if (decl->annotation &&
          check_same_class(shape, decl->annotation->declaring_class)) {
        statics = decl->annotation;
      }
      for (Node *member = statics ? statics->items : NULL; member;
           member = member->next) {
        if (member->text && !strcmp(member->text, name)) {
          return 1;
        }
      }
    }
    Type *parent = shape->c ? shape->c->type : NULL;
    shape = parent ? parent->syntax : NULL;
  }
  return 0;
}

static Type *property(Check *c, Node *n, Type *object, const char *name) {
  if (object->kind == TYPE_UNKNOWN && !object->syntax && n->kind == N_GET &&
      frontend_builtin(n->a) < 0) {
    source_diagnostic(n->source, n->start,
                      (n->a->kind == N_NAME || n->a->kind == N_GET)
                          ? "TS18046: The value is of type 'unknown'."
                          : "TS2571: Object is of type 'unknown'.");
    return primitive(c, TYPE_ANY);
  }
  int allowed = 1;
  if (n->a && n->a->kind == N_NAME && !strcmp(n->a->text, "super")) {
    for (Symbol *member = object->properties; member; member = member->next) {
      Node *decl = member->declaration;
      if (strcmp(member->name, name) || !decl) {
        continue;
      }
      size_t at = n->name_start ? n->name_start : n->start;
      if (decl->flags & F_ABSTRACT) {
        source_diagnostic(n->source, at,
                          "TS2513: Abstract member cannot be accessed via super.");
        allowed = 0;
      } else if (!object->constructor && object->syntax &&
                 (object->syntax->flags & F_CLASS) && !(decl->flags & F_METHOD_NAME) &&
                 !decl->c) {
        source_diagnostic(n->source, at,
                          "TS2855: Class field '%s' is not accessible via super.",
                          name);
        allowed = 0;
      }
      break;
    }
  }
  if (object->kind == TYPE_UNION && n->kind == N_GET) {
    Node *origin = NULL;
    int shared = 0;
    if (!common_member_origin(object, name, &origin, &shared)) {
      source_diagnostic(n->source, n->name_start ? n->name_start : n->start,
                        "TS2339: Property '%s' does not exist on this union.", name);
      return primitive(c, TYPE_ANY);
    }
    if (origin) {
      while (object->kind == TYPE_UNION) {
        object = object->element;
      }
    }
  }
  if (allowed) {
    check_access(c, n, object, name);
  }
  Type *value = check_property(c->frontend, object, name);
  /* A missing field of a fresh empty literal contributes undefined on a
   * read. An assignment must still be valid on the widened receiver. */
  if (!value && object->kind == TYPE_UNION && c->array_target != n->a) {
    Type *left = object->element, *right = object->result;
    Type *other = left->syntax && left->syntax->kind == N_OBJECT     ? right
                  : right->syntax && right->syntax->kind == N_OBJECT ? left
                                                                     : NULL;
    Type *field = other ? check_property(c->frontend, other, name) : NULL;
    if (field) {
      value = check_union(c->frontend, field, frontend_undefined(c->frontend));
    }
  }
  if (!value) {
    value = frontend_primitive_member(c->frontend, c->scope, object, name);
  }
  if (value) {
    return value;
  }
  Type *bound = object->syntax && object->syntax->kind == N_TYPE_PARAMETER
                    ? object->element
                    : object;
  if (bound && nullish_parts(bound)) {
    Type *nonnull = strip_nullish(c->frontend, bound);
    if (nonnull) {
      value = check_property(c->frontend, nonnull, name);
      if (!value) {
        value = frontend_primitive_member(c->frontend, c->scope, nonnull, name);
      }
      if (value) {
        present_operand(c, n->a, n->start, bound);
        return value;
      }
    }
  }
  if (object->kind == ZX_OBJECT && class_static_member(c, object->syntax, name)) {
    source_diagnostic(n->source, n->name_start ? n->name_start : n->start,
                      "TS2576: Property '%s' is a static member of the class.", name);
    return primitive(c, TYPE_ANY);
  }
  const char *suggestion = frontend_suggest_member(c->frontend, object, name);
  if (suggestion) {
    size_t at = n->kind == N_INDEX ? n->b->start
                : n->name_start    ? n->name_start
                                   : n->start;
    source_diagnostic(
        n->source, at,
        "TS2551: Property '%s' does not exist on this type. Did you mean '%s'?", name,
        suggestion);
  } else if (n->kind == N_INDEX) {
    source_diagnostic(n->source, n->start,
                      "TS7053: value cannot be indexed by this expression");
  } else {
    source_diagnostic(n->source, n->name_start ? n->name_start : n->start,
                      "TS2339: property %s does not exist on this type", name);
  }
  return primitive(c, TYPE_ANY);
}

static int check_field_write(Frontend *, Node *, Type *);

/* A setter may accept a wider type than the getter exposes. Its parameter
 * was resolved in the declaration scope, including any generic arguments. */
static Type *setter_parameter(Node *member, Type *object) {
  const char *name = member->kind == N_GET ? member->text
                     : member->kind == N_INDEX && member->b->kind == N_STRING
                         ? member->b->text
                         : NULL;
  for (Symbol *p = name && object ? object->properties : NULL; p; p = p->next) {
    if (!strcmp(p->name, name)) {
      Node *setter = p->declaration ? p->declaration->c : NULL;
      Node *param = setter && setter->kind == N_TYPE_FUNCTION ? setter->items : NULL;
      return param && param->annotation ? param->annotation->type : NULL;
    }
  }
  return NULL;
}

static int class_key_reference(Node *n) {
  return n && n->kind == N_NAME && !strncmp(n->text, "[[ClassKey", 10);
}

static Type *writable_member(Check *c, Node *member, Type *current) {
  // A remembered access can skip its children. Resolve the receiver
  // before looking up the writable field, rather than using its cache.
  Node *saved = c->array_target;
  if ((member->kind == N_INDEX && member->b->kind != N_STRING) ||
      (member->kind == N_GET && !strcmp(member->text, "length"))) {
    c->array_target = member->a;
  }
  Type *object = check_expression(c, member->a, NULL);
  c->array_target = saved;
  object = declared_read(c, member->a, object);
  if (!check_field_write(c->frontend, member, object)) {
    return NULL;
  }
  Type *write = setter_parameter(member, object);
  if (write) {
    return write;
  }
  if (object->numeric_view && member->kind == N_GET) {
    source_error(member->source, member->start,
                 "TS2540: typed array metadata is read only");
  }
  if (frontend_readonly_array(object) &&
      (member->kind == N_INDEX || frontend_kind(object) == ZX_ARRAY)) {
    source_diagnostic(member->source, member->start,
                      "TS2542: cannot write to a readonly array");
    return NULL;
  }
  if (member->kind == N_GET) {
    if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element &&
        object->element->kind == ZX_OBJECT && object->element->element &&
        !check_declared_member(object->element, member->text)) {
      source_diagnostic(member->source, member->name_start,
                        "TS2339: Property '%s' is not declared on the generic type.",
                        member->text);
      return NULL;
    }
    return check_property(c->frontend, object, member->text);
  } else if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER) {
    /* A generic constraint is not a writable index signature. */
    Type *key = check_expression(c, member->b, NULL);
    Type *bound = object->element;
    if (bound && bound->kind == ZX_OBJECT && bound->element) {
      Node *decl = member->b->symbol ? member->b->symbol->declaration : NULL;
      Node *annotation = decl ? decl->annotation : NULL;
      if ((annotation && annotation->kind == N_TYPE_KEYOF &&
           annotation->a->type == object) ||
          (key->syntax && (key->syntax->kind == N_TYPE_KEYOF ||
                           key->syntax->kind == N_TYPE_PARAMETER))) {
        Type *slot = primitive(c, TYPE_INDEXED);
        slot->element = object;
        slot->result = key;
        return slot;
      }
      if (key->kind == ZX_STRING || key->kind == ZX_NUMBER || key->kind == TYPE_UNION) {
        source_diagnostic(member->source, member->start,
                          "TS2862: A generic type can only be indexed for reading.");
        return NULL;
      }
    }
    if (bound && bound->properties) {
      Type *keys =
          key->syntax && key->syntax->kind == N_TYPE_PARAMETER ? key->element : key;
      if (keys && keys->kind == TYPE_UNION) {
        return frontend_write_index(c->frontend, bound, keys);
      }
    }
    return check_index(c->frontend, object, key);
  } else if (object->syntax && object->syntax->kind == N_TYPE_TUPLE) {
    return current;
  } else if (class_key_reference(member->b)) {
    /* The generated write installs this declaration, whose compatibility
     * with an index signature is checked once against the class shape. */
    return current;
  } else if (object->kind == ZX_OBJECT || object->kind == ZX_FUNCTION ||
             (object->kind == TYPE_UNION && frontend_kind(object) != ZX_ARRAY)) {
    Type *symbol = frontend_symbol_member(c->frontend, object,
                                          frontend_symbol_key(c->frontend, member->b));
    if (symbol) {
      return symbol;
    }
    Type *key = check_expression(c, member->b, NULL);
    Type *indexed = frontend_write_index(c->frontend, object, key);
    return indexed ? indexed : current;
  } else if (object->element) {
    return frontend_kind(object) == ZX_ARRAY ? frontend_element(c->frontend, object)
                                             : object->element;
  }
  return current;
}

/* A union permits an index when at least one of its alternatives has
 * the position. A shorter alternative contributes undefined to the read. */
static int missing_tuple_index(Type *type, double index) {
  if (type->kind == TYPE_UNION) {
    return missing_tuple_index(type->element, index) &&
           missing_tuple_index(type->result, index);
  }
  return type->kind == ZX_ARRAY && type->syntax && type->syntax->kind == N_TYPE_TUPLE &&
         !type->rest && index >= type->arity;
}

static Node *binding_property(Node *pattern, const char *name) {
  for (Node *part = pattern->items; part; part = part->next) {
    if (part->text && !strcmp(part->text, name)) {
      return part;
    }
  }
  return NULL;
}

/* A fresh object must match the keys in a binding pattern. A
 * rest binding or a dynamic key can consume other properties as well. */
static void binding_excess(Node *pattern, Node *literal) {
  for (Node *part = pattern->items; part; part = part->next) {
    if ((part->flags & F_REST) || !part->text) {
      return;
    }
  }
  for (Node *field = literal->items; field; field = field->next) {
    if (field->flags & F_SPREAD) {
      if (field->a->kind == N_OBJECT) {
        binding_excess(pattern, field->a);
      }
      continue;
    }
    const char *name = field->text;
    if (field->b) {
      Type *key = field->b->type;
      name = key && key->kind == TYPE_LITERAL ? key->name : NULL;
    }
    if (name && !binding_property(pattern, name)) {
      source_diagnostic(field->source, field->start,
                        "TS2353: Unknown property '%s' in object literal.", name);
    }
  }
}

/* A destructuring declaration contextually types a literal as a tuple. Reuse
 * the checked elements, descending only where the target also destructures. */
static Type *binding_source(Frontend *f, Scope *scope, Node *target, Node *value,
                            Type *type, int parameter) {
  if (!target || !value) {
    return type;
  }
  if (target->kind == N_OBJECT && value->kind == N_OBJECT && type->kind == ZX_OBJECT) {
    /* An empty declaration pattern imposes no context. An assignment
     * pattern, even an empty one, always supplies a target shape. */
    if (target->items) {
      binding_excess(target, value);
    }
    /* Refine only fields of this fresh initializer. A spread or duplicate
     * key may have replaced the original property. */
    for (Node *part = target->items; part; part = part->next) {
      if (!part->text || !part->a || part->a->kind == N_NAME) {
        continue;
      }
      Symbol *field = type->properties;
      while (field && strcmp(field->name, part->text)) {
        field = field->next;
      }
      for (Node *p = value->items; field && p; p = p->next) {
        if (p->a && p->text && !strcmp(p->text, part->text) &&
            p->a->type == field->type) {
          field->type = binding_source(f, scope, part->a, p->a, field->type, parameter);
          break;
        }
      }
    }
    return type;
  }
  /* TypeScript considers an object pattern tuple-like when it names index zero. */
  if ((target->kind != N_ARRAY &&
       !(target->kind == N_OBJECT && binding_property(target, "0"))) ||
      value->kind != N_ARRAY || value->b ||
      (type->syntax && type->syntax->kind == N_TYPE_TUPLE)) {
    return type;
  }
  for (Node *p = value->items; p; p = p->next) {
    if ((p->flags & F_SPREAD) || !p->type) {
      return type;
    }
  }
  Node *tuple = source_node(value->source, N_TYPE_TUPLE, value->start);
  Node **tail = &tuple->items;
  Node *part = target->items;
  size_t position = 0;
  for (Node *p = value->items; p; p = p->next, position++) {
    if (target->kind == N_OBJECT) {
      char name[32];
      snprintf(name, sizeof name, "%zu", position);
      part = binding_property(target, name);
    }
    while (part && (part->flags & F_REST)) {
      part = part->a->kind == N_ARRAY ? part->a->items : NULL;
    }
    *tail = source_node(value->source, N_TYPE_NAME, p->start);
    (*tail)->type =
        binding_source(f, scope, part ? part->a : NULL, p, widen(p->type), parameter);
    tail = &(*tail)->next;
    part = part ? part->next : NULL;
  }
  /* A parameter may accept more positions than its default supplies. The
   * omitted suffix is optional, with types from individual binding defaults.
   * A rest binding alone doesn't extend the initializer's tuple. */
  if (parameter && target->kind == N_ARRAY) {
    for (; part && !(part->flags & F_REST); part = part->next) {
      Type *item = frontend_primitive(f, TYPE_ANY);
      if (part->b) {
        item = widen(frontend_infer(f, scope, part->b));
        item = frontend_union(f, item, frontend_undefined(f));
      } else if (part->kind != N_EMPTY) {
        if (part->a->kind == N_NAME) {
          source_diagnostic(part->source, part->a->start,
                            "TS7031: binding element implicitly has an 'any' type");
        } else {
          frontend_implicit_bindings(part->a);
        }
      }
      *tail = source_node(part->source, N_TYPE_TUPLE_ITEM, part->start);
      (*tail)->flags = F_OPTIONAL;
      (*tail)->type = item;
      tail = &(*tail)->next;
    }
  }
  return frontend_type(f, scope, tuple);
}

Type *check_binding_default(Frontend *f, Scope *scope, Node *target, Node *value,
                            Type *type) {
  return binding_source(f, scope, target, value, type, 1);
}

static Type *pattern_source(Check *c, Node *n, Type *type) {
  if (n->kind == N_OBJECT && !n->items && type->kind == TYPE_UNKNOWN && !type->syntax) {
    source_diagnostic(n->source, n->start, "TS2571: Object is of type 'unknown'.");
  }
  if (n->kind == N_OBJECT && !n->items &&
      (type->kind == ZX_VOID || type->kind == ZX_NULL)) {
    source_diagnostic(n->source, n->start,
                      type->kind == ZX_VOID ? "TS2532: Object is possibly 'undefined'."
                                            : "TS2531: Object is possibly 'null'.");
  }
  if (n->kind == N_ARRAY && type->kind != ZX_ARRAY && type->kind != TYPE_NEVER &&
      !frontend_iteration_element(c->frontend, type)) {
    source_diagnostic(n->source, n->start,
                      "TS2488: An array pattern requires an iterable.");
    return primitive(c, TYPE_ANY);
  }
  return type;
}

static Type *pattern_index(Check *c, Node *part, Type *type, size_t index) {
  if (type->kind == TYPE_NEVER) {
    return type;
  }
  if (missing_tuple_index(type, index)) {
    /* Even after reporting the missing slot, its value is undefined.
     * A default consumes it, and a nested pattern must still check it. */
    if (!part->b) {
      source_diagnostic(part->source, part->start,
                        type->kind == TYPE_UNION
                            ? "TS2339: Property '%zu' does not exist on this union."
                            : "TS2493: Tuple has no element at index %zu.",
                        index);
    }
    return frontend_undefined(c->frontend);
  }
  Type *item = frontend_index_type(c->frontend, type, index);
  return item ? item : frontend_iteration_element(c->frontend, type);
}

static Type *computed_pattern_item(Check *c, Type *object, Node *part) {
  Node *key = part->c;
  Type *index = check_expression(c, key, NULL);
  if (!frontend_property_key(index)) {
    source_diagnostic(part->source, part->start,
                      "TS2464: A computed property name must be of type 'string', "
                      "'number', 'symbol', or 'any'.");
    source_diagnostic(key->source, key->start,
                      "TS2538: This type cannot be used as an index type.");
    return primitive(c, TYPE_ANY);
  }
  Type *item = check_index(c->frontend, object, index);
  if (item) {
    return item;
  }
  if (object->kind == ZX_ARRAY && frontend_kind(index) == ZX_NUMBER) {
    return frontend_element(c->frontend, object);
  }
  if (object->kind == TYPE_NEVER) {
    return object;
  }
  if (index->kind == TYPE_ANY && object->kind != TYPE_ANY && object->kind != ZX_ARRAY &&
      !check_index_signature(object, ZX_STRING) &&
      !check_index_signature(object, ZX_NUMBER)) {
    source_diagnostic(key->source, key->start,
                      "TS2538: This type cannot be used as an index type.");
  } else if (index->kind == TYPE_LITERAL &&
             (index->element->kind == ZX_STRING || index->element->kind == ZX_NUMBER)) {
    item = frontend_primitive_member(c->frontend, c->scope, object, index->name);
    if (item) {
      return item;
    }
    source_diagnostic(key->source, key->start,
                      "TS2339: Property '%s' does not exist on this type.",
                      index->name);
  } else if (index->kind == ZX_STRING || index->kind == ZX_NUMBER) {
    source_diagnostic(key->source, key->start,
                      "TS2537: Type has no matching index signature for type '%s'.",
                      index->kind == ZX_STRING ? "string" : "number");
  }
  return primitive(c, TYPE_ANY);
}

/* Invalid assignment targets are a syntactic restriction even when the
 * receiver is known to be present and the chain cannot short-circuit. */
static int optional_target(Node *n) {
  for (; n && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL ||
               n->kind == N_NON_NULL);
       n = n->a) {
    if (n->flags & F_OPTIONAL) {
      return 1;
    }
  }
  return 0;
}

/* A destructuring read uses the same flow location as an ordinary access.
 * These temporary references are only looked up, never added to the flow. */
static Type *pattern_read(Check *c, Node *source, Node *pattern, Node *part,
                          size_t index, Type *item) {
  if (!source || (part->flags & F_REST) || part->c) {
    return item;
  }
  Node key = {.kind = N_NUMBER, .number = index};
  Node access = {.kind = pattern->kind == N_ARRAY ? N_INDEX : N_GET,
                 .a = source,
                 .b = &key,
                 .text = part->text};
  Type *known = check_known(c, &access);
  return known ? known : item;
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
      frontend_infer(c->frontend, c->scope, n);
      return;
    }
    check_strict_write(c, n);
    if (immutable_binding(n, symbol)) {
      return;
    }
    Type *declared = frontend_symbol_type(c->frontend, symbol);
    require_type(n, t, declared);
    check_assign(c, n, t);
    return;
  }
  t = pattern_source(c, n, t);
  int object = n->kind == N_OBJECT && value && value->kind == N_OBJECT;
  if (object) {
    binding_excess(n, value);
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
    Type *item;
    Node suffix = {
        .kind = N_ARRAY, .items = element, .source = n->source, .start = part->start};
    if (part->flags & F_REST) {
      item = frontend_rest_type(c->frontend, t, n, index);
      if (literal && part->a->kind == N_NAME) {
        /* A literal tail preserves the individual positions of its values. */
        Node target = {.kind = N_ARRAY};
        item = binding_source(c->frontend, c->scope, &target, &suffix, item, 0);
      }
      /* A nested array pattern consumes the remaining literal positions. */
      element = literal && part->a->kind == N_ARRAY ? &suffix : NULL;
    } else if (literal) {
      item = element ? element->type : frontend_undefined(c->frontend);
    } else if (n->kind == N_ARRAY) {
      item = pattern_index(c, part, t, index);
    } else if (part->c) {
      item = computed_pattern_item(c, t, part);
    } else if (t->kind == TYPE_NEVER) {
      /* An empty iterable has no values from which to read a field. */
      item = t;
    } else if (part->b && value && value->kind == N_OBJECT &&
               !check_property(c->frontend, t, part->text)) {
      item = frontend_undefined(c->frontend);
    } else {
      item = property(c, part, t, part->text);
    }
    item = pattern_read(c, value, n, part, index, item);
    if (!item) {
      item = primitive(c, TYPE_UNKNOWN);
    }
    if (part->b) {
      Type *initial = check_expression(c, part->b, NULL);
      item =
          check_union(c->frontend, check_without(c->frontend, item, ZX_VOID), initial);
    }
    if (optional_target(part->a)) {
      check_expression(c, part->a, NULL);
      source_diagnostic(part->source, part->a->start,
                        n->kind == N_OBJECT && (part->flags & F_REST)
                            ? "TS2778: The target of an object rest assignment may not "
                              "be an optional property access."
                            : "TS2779: The left-hand side of an assignment may not be "
                              "an optional property access.");
    } else {
      if (object && part->text && !(part->flags & F_REST)) {
        for (Node *entry = value->items; entry; entry = entry->next) {
          if (entry->text && !strcmp(entry->text, part->text) && entry->a &&
              entry->a->type == item) {
            element = entry->a;
          }
        }
      }
      assign_pattern(c, part->a, item, element);
    }
  }
}

static void pattern(Check *c, Node *n, Type *t, int annotated, Node *source) {
  if (n->kind == N_NAME) {
    Symbol *s = frontend_resolve(n->symbol);
    if (s) {
      s->type = t;
    }
    return;
  }
  t = pattern_source(c, n, t);
  size_t index = 0;
  for (Node *b = n->items; b; b = b->next, index++) {
    if (b->kind != N_EMPTY) {
      int invalid_rest = (b->flags & F_REST) && n->kind == N_OBJECT &&
                         t->kind != TYPE_ANY &&
                         !(t->syntax && t->syntax->kind == N_TYPE_PARAMETER &&
                           t->element && t->element->kind == TYPE_UNKNOWN) &&
                         !check_assignable(t, primitive(c, TYPE_NON_PRIMITIVE), 0);
      if (invalid_rest) {
        source_diagnostic(b->source, b->a->start,
                          "TS2700: Rest types may only be created from object types.");
      }
      if (n->kind == N_OBJECT && !(b->flags & F_REST) && !b->c) {
        check_access(c, b, t, b->text);
      }
      Type *item = invalid_rest         ? primitive(c, TYPE_ANY)
                   : b->flags & F_REST  ? frontend_rest_type(c->frontend, t, n, index)
                   : n->kind == N_ARRAY ? pattern_index(c, b, t, index)
                   : b->c               ? computed_pattern_item(c, t, b)
                                        : check_property(c->frontend, t, b->text);
      if (!item && n->kind == N_OBJECT && !b->c && !(b->flags & F_REST)) {
        item = frontend_primitive_member(c->frontend, c->scope, t, b->text);
      }
      item = pattern_read(c, source, n, b, index, item);
      if (!item && n->kind == N_OBJECT && (t->kind != TYPE_UNKNOWN || !t->syntax) &&
          t->kind != TYPE_NEVER) {
        if (b->b && !annotated && t->kind == ZX_OBJECT) {
          item = frontend_undefined(c->frontend);
        } else {
          source_diagnostic(b->source, b->start,
                            "TS2339: Property '%s' does not exist on this type.",
                            b->text);
          item = primitive(c, TYPE_ANY);
        }
      }
      if (!item) {
        item = primitive(c, TYPE_UNKNOWN);
      }
      if (b->b) {
        Type *present = check_without(c->frontend, item, ZX_VOID);
        Type *initial = check_expression(c, b->b, annotated ? present : NULL);
        if (!annotated) {
          /* An inferred binding can take either the present value or its default. */
          initial =
              binding_source(c->frontend, c->scope, b->a, b->b, widen(initial), 0);
          present = check_union(c->frontend, present, initial);
        } else {
          require_type(b, initial, present ? present : item);
          if (!present) {
            present = widen(initial);
          }
        }
        item = present;
      }
      /* A repeated var binding retains its original declared type, including
       * when the same variable supplies the source of an object rest. */
      if (n->kind == N_OBJECT && (b->flags & F_REST) && b->a->kind == N_NAME) {
        Symbol *s = b->a->symbol;
        Node *decl = s ? s->declaration : NULL;
        if (decl && (decl->flags & F_VAR) && decl->a->kind == N_NAME && s->type) {
          if (!check_assignable(item, s->type, 0) ||
              !check_assignable(s->type, item, 0)) {
            source_diagnostic(
                b->source, b->a->start,
                "TS2403: subsequent variable declarations must have the same type");
          }
          continue;
        }
      }
      pattern(c, b->a, item, annotated, NULL);
    }
  }
}

void check_pattern(Check *c, Node *n, Type *t, int annotated) {
  pattern(c, n, t, annotated, NULL);
}

/* Track paths that can still reach the end of the constructor with the
 * field unassigned. A throw never produces an instance. Returning this
 * before assignment remains an error even if a later path assigns it. */
enum { FIELD_PENDING = 1, FIELD_EARLY_RETURN = 2 };

/* A private access may have been lowered to a local slot or a map lookup. */
static Node *private_access(Node *n) {
  if (n->kind == N_NAME && n->declaring_class && n->text && n->text[0] == '#') {
    return n;
  }
  if (n->kind != N_GET) {
    return NULL;
  }
  if (n->flags & F_PRIVATE) {
    return n;
  }
  Node *base = n->a;
  if (base->kind == N_CAST) {
    base = base->a;
  }
  return base->kind == N_CALL && (base->flags & F_PRIVATE_RECEIVER) ? base : NULL;
}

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
    /* Installing a parameter property does not initialize a separate
     * declaration with the same name. */
    if ((n->flags & F_PARAMETER_PROPERTY) ||
        (n->a->kind == N_BINARY && (n->a->flags & F_METHOD_INSTALL))) {
      return FIELD_PENDING;
    }
    Node *expr = n->a;
    if (expr->kind == N_BINARY && !strcmp(expr->text, "=")) {
      Node *left = expr->a;
      Node *slot = private_access(left);
      if (slot && !strcmp(slot->text, key) &&
          (slot->kind == N_NAME || (slot->items && slot->items->kind == N_NAME &&
                                    !strcmp(slot->items->text, "this")))) {
        return 0;
      }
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
  Check name = *c;
  name.in_member_name = 1;
  return check_expression(&name, key, expected);
}

static void check_class_key(Check *c, Node *key, Node *factory, int nested) {
  if (!key) {
    return;
  }
  nested |= key->kind == N_FUNCTION;
  if (key->kind == N_NAME && key->symbol) {
    Node *decl = key->symbol->declaration;
    if (decl && decl->kind == N_BIND && decl->b == factory) {
      source_diagnostic(key->source, key->start,
                        "TS2449: Class '%s' used before its declaration.", key->text);
    }
    if (!nested && !check_known(c, key) && decl && decl->kind == N_BIND &&
        (decl->flags & F_VAR) && !(decl->flags & (F_AMBIENT | F_EXPORT)) &&
        !decl->annotation && !decl->b && decl->a->kind == N_NAME) {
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
  check_class_key(c, key->a, factory, nested);
  check_class_key(c, key->b, factory, nested);
  check_class_key(c, key->c, factory, nested);
  for (Node *item = key->items; item; item = item->next) {
    check_class_key(c, item, factory, nested);
  }
}

/* Override checks use the public method signature. The implicit receiver
 * refers to a different class on each side and method parameters are
 * bivariant, unlike parameters of a function-valued field. */
static int override_assignable(Symbol *actual, Symbol *expected) {
  Node *decl = actual->declaration;
  if (!(decl->flags & F_METHOD_NAME) || actual->type->kind != ZX_FUNCTION ||
      expected->type->kind != ZX_FUNCTION || actual->type->next ||
      expected->type->next) {
    return check_assignable(actual->type, expected->type, 0);
  }
  Type from = *actual->type, to = *expected->type;
  from.receiver = to.receiver = NULL;
  if (decl->b && !decl->b->annotation) {
    from.result = widen(from.result);
  }
  if (expected->declaration && expected->declaration->b &&
      !expected->declaration->b->annotation) {
    to.result = widen(to.result);
  }
  if (check_assignable(&from, &to, 0)) {
    return 1;
  }
  if (from.required > to.arity ||
      (to.result->kind != ZX_VOID && !check_assignable(from.result, to.result, 0))) {
    return 0;
  }
  from.result = to.result;
  to.required = 0;
  return check_assignable(&to, &from, 0);
}

/* Report incompatible overrides on their declarations. A missing member
 * or a private member from another class remains a class-level error. */
static int check_overrides(Type *instance, Type *base, Node *constructor) {
  int incompatible = 0;
  for (Symbol *expected = base->properties; expected; expected = expected->next) {
    Symbol *actual = instance->properties;
    while (actual && strcmp(actual->name, expected->name)) {
      actual = actual->next;
    }
    if (!actual || !actual->declaration ||
        actual->declaration == expected->declaration || !actual->type ||
        !expected->type ||
        (expected->declaration && (expected->declaration->flags & F_PRIVATE)) ||
        (actual->declaration->flags & F_PRIVATE)) {
      continue;
    }
    /* Two computed keys with the same spelling need not be the same
     * property. Only statically known names can establish an override. */
    Node *key = actual->declaration->kind == N_PROPERTY ? actual->declaration->d : NULL;
    if (key && (!key->type || key->type->kind != TYPE_LITERAL) &&
        frontend_builtin(key) != ZX_BUILTIN_WELL_KNOWN_SYMBOL) {
      continue;
    }
    /* Only emitted fields can overwrite a base field. An assignment on
     * every path through the derived constructor initializes the new slot. */
    Node *field = actual->declaration;
    if (constructor && !field->b && !field->c && field->annotation &&
        !(field->flags & (F_AMBIENT | F_ABSTRACT | F_TYPE_ONLY | F_METHOD_NAME)) &&
        expected->declaration &&
        !(expected->declaration->flags & (F_ABSTRACT | F_TYPE_ONLY | F_METHOD_NAME)) &&
        !(constructor->annotation->flags & F_AMBIENT) &&
        ((field->flags & F_DEFINITE) || field_paths(constructor->a, field->text))) {
      source_diagnostic(field->source, field->start,
                        "TS2612: Property '%s' will overwrite the base property. "
                        "Add an initializer or a 'declare' modifier.",
                        field->text);
    }
    if (expected->declaration && expected->declaration->c && !actual->declaration->c &&
        (actual->declaration->flags & F_METHOD_NAME)) {
      source_diagnostic(actual->declaration->source, actual->declaration->start,
                        "TS2426: Base class defines an accessor that the derived class "
                        "defines as a method.");
    }
    if (!override_assignable(actual, expected)) {
      Node *member = actual->declaration;
      source_diagnostic(member->source,
                        member->name_start ? member->name_start : member->start,
                        "TS2416: Property '%s' is not assignable to the same property "
                        "in the base type.",
                        actual->name);
      incompatible = 1;
    }
  }
  return incompatible;
}

/* A repeated property access in a computed name is a collision only if it
 * denotes one specific key. Its getter and setter still run as separate
 * definitions, so both expressions are evaluated in declaration order. */
static void check_computed_member(Check *c, Node *members, Node *field) {
  Node *key = field->d;
  if (!key || key->kind != N_GET || key->a->kind != N_NAME ||
      !strcmp(key->a->text, "Symbol") || frontend_javascript_source(field->source)) {
    return;
  }
  for (Node *other = members->items; other != field; other = other->next) {
    if (!other->d || strcmp(field->text, other->text)) {
      continue;
    }
    Type *type = frontend_infer(c->frontend, c->scope, key);
    if (type->kind != TYPE_LITERAL && !(type->kind == TYPE_SYMBOL && type->syntax)) {
      return;
    }
    if (field->c && other->c && !!field->b != !!other->b) {
      parse_pair_computed_accessors(field->b ? field : other, field->b ? other : field);
      continue;
    }
    int methods = !field->c && !other->c && (field->flags & F_METHOD_NAME) &&
                  (other->flags & F_METHOD_NAME);
    const char *message = methods ? "TS2393: Duplicate function implementation."
                                  : "TS2300: Duplicate identifier '%s'.";
    source_diagnostic(other->source, other->name_start, message, other->text);
    source_diagnostic(field->source, field->name_start, message, field->text);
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
      Node *method = i ? field->a : field->b;
      if ((field->flags & F_METHOD_NAME) && method && method->kind == N_FUNCTION &&
          method->c) {
        /* Duplicate implementations invalidate the entire overload group. */
        for (Node *other = members->items; other; other = other->next) {
          Node *body = i ? other->a : other->b;
          if (other != field && (other->flags & F_METHOD_NAME) && body &&
              body->kind == N_FUNCTION && !strcmp(field->text, other->text)) {
            for (Node *sig = method->c; sig; sig = sig->next) {
              source_diagnostic(sig->source, sig->start,
                                "TS2393: Duplicate function implementation.");
            }
            break;
          }
        }
      }
      if (i && field->text && !strcmp(field->text, "prototype")) {
        source_diagnostic(field->source,
                          field->name_start ? field->name_start : field->start,
                          "TS2699: Static property 'prototype' conflicts with the "
                          "built-in constructor property.");
      }
      check_class_key(c, field->d, n, 0);
      check_computed_member(c, members, field);
      /* Instance keys are checked when the shape is resolved. Static keys
       * are evaluated outside that shape, on the constructor itself. */
      if (i && field->d) {
        Type *key = frontend_infer(c->frontend, c->scope, field->d);
        if (key->kind == TYPE_UNKNOWN && field->d->kind == N_CALL) {
          key = check_member_name(c, field->d, NULL);
        }
        if (!frontend_property_key(key)) {
          source_diagnostic(field->source,
                            field->name_start ? field->name_start : field->start,
                            "TS2464: invalid computed property key");
        }
      }
      if (field->d && (field->flags & F_MISSING_IMPLEMENTATION)) {
        Type *key = check_member_name(c, field->d, NULL);
        if (key->kind == TYPE_SYMBOL || key->kind == TYPE_LITERAL) {
          source_diagnostic(field->source, field->start,
                            "TS2391: Function implementation is missing or not "
                            "immediately following the declaration.");
        }
      }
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
  Scope *field_scope = frontend_field_scope(c->frontend, n->scope, n);
  for (Node *key = shape->b; key; key = key->next) {
    if (key->annotation && field_paths(n->a, key->text) &&
        !check_assignable(frontend_undefined(c->frontend),
                          frontend_type(c->frontend, field_scope, key->annotation),
                          0)) {
      source_diagnostic(key->source, key->start,
                        "TS2564: property %s has no initializer and is not definitely "
                        "assigned in the constructor",
                        key->text);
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
    Type *type = frontend_type(c->frontend, field_scope, field->annotation);
    /* When a field collides with an accessor, definite assignment uses
     * the property's read type, including an implicit any setter. */
    for (Node *other = shape->items; other; other = other->next) {
      if (other == field || strcmp(other->text, field->text)) {
        continue;
      }
      if (other->c && !other->b) {
        type = other->annotation
                   ? frontend_type(c->frontend, field_scope, other->annotation)
                   : primitive(c, TYPE_ANY);
      } else if (other->flags & F_OPTIONAL) {
        type = check_union(c->frontend, type, frontend_undefined(c->frontend));
      }
    }
    if (!check_assignable(frontend_undefined(c->frontend), type, 0) &&
        field_paths(n->a, field->text)) {
      source_diagnostic(field->source, field->start,
                        "TS2564: property %s has no initializer and is not definitely "
                        "assigned in the constructor",
                        field->text);
    }
  }
}

/* A destructuring parameter gets its implicit type from the bindings,
 * including nested patterns. Defaults and object rest supply their own types. */
void frontend_implicit_bindings(Node *pattern) {
  for (Node *part = pattern->items; part; part = part->next) {
    if (part->kind == N_EMPTY || part->b ||
        ((part->flags & F_REST) &&
         (pattern->kind == N_OBJECT || part == pattern->items))) {
      continue;
    }
    if (part->a->kind == N_NAME) {
      source_diagnostic(part->source, part->a->start,
                        "TS7031: binding element implicitly has an 'any' type");
    } else {
      frontend_implicit_bindings(part->a);
    }
  }
}

static Type *function(Check *c, Node *n, Type *expected) {
  expected = contextual_function(c, expected);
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
        check_pattern(c, p->a, expected->parameters[index], 1);
      }
    }
  }
  Type *t = frontend_infer(c->frontend, n->scope, n);
  if (n->flags & F_CHECKED) {
    return t;
  }
  Type *inferred_result = t->result;
  n->flags |= F_CHECKED;
  if ((n->flags & F_CLASS) && n->annotation && n->annotation->kind == N_TYPE_OBJECT) {
    Node *shape = n->annotation;
    if (shape->c && shape->c->type) {
      check_overrides(t->result, shape->c->type, n);
    }
    for (Node *implementation = shape->d; implementation;
         implementation = implementation->next) {
      Type *target = frontend_type(c->frontend, n->scope, implementation);
      if (!check_assignable(n->type->result, target, 0) &&
          !check_overrides(t->result, target, NULL)) {
        if (check_disjoint_weak_type(n->type->result, target)) {
          source_diagnostic(
              n->source, shape->name_start,
              "TS2559: The class has no properties in common with its target type.");
          continue;
        }
        int is_class = target->syntax && (target->syntax->flags & F_CLASS);
        source_diagnostic(n->source, shape->name_start,
                          is_class
                              ? "TS2720: Class incorrectly implements class '%s'."
                              : "TS2420: Class incorrectly implements interface '%s'.",
                          implementation->text ? implementation->text : "interface");
      }
    }
  }
  Check child = *c;
  check_enter_function(&child, n);
  size_t i = 0;
  Node *first = n->items;
  int implicit_receiver = 0;
  if (t->receiver) {
    if (t->implicit_receiver && expected && expected->kind == ZX_FUNCTION &&
        expected->receiver && !expected->implicit_receiver) {
      t->receiver = first->type = expected->receiver;
    } else if (!first->annotation) {
      if (expected && expected != t && expected->kind == ZX_FUNCTION &&
          expected->receiver && !expected->implicit_receiver) {
        t->receiver = first->type = expected->receiver;
      } else if (t->implicit_receiver) {
        implicit_receiver = 1;
      } else {
        source_diagnostic(first->source, first->start,
                          "TS7006: Parameter 'this' implicitly has an 'any' type.");
      }
    }
    check_pattern(&child, first->a, t->receiver, 1);
    first = first->next;
  }
  for (Node *p = first; p; p = p->next, i++) {
    Type *value = t->parameters[i];
    /* A default supplies a value on omission. A contextual parameter type
     * still governs both the initializer and subsequent uses in the body. */
    int contextual = !p->annotation && expected && (!p->b || expected->result) &&
                     expected != t && expected->kind == ZX_FUNCTION &&
                     (i < expected->arity || expected->rest);
    if (contextual) {
      value = t->parameters[i] =
          expected->parameters[i < expected->arity ? i : expected->arity - 1];
      if (p->b) {
        /* Contextual defaults widen literal parameters in the body. */
        value = t->parameters[i] = widen(value);
      }
    } else if (value->kind == TYPE_UNKNOWN && !p->annotation && expected &&
               expected->kind == TYPE_ANY && expected->name &&
               !strcmp(expected->name, "WebIDL")) {
      value = t->parameters[i] = expected;
    } else if (!p->annotation && !p->b &&
               (p->a->kind != N_NAME || value->kind == TYPE_UNKNOWN ||
                ((p->flags & F_OPTIONAL) && value->kind == TYPE_UNION &&
                 value->element->kind == TYPE_UNKNOWN))) {
      if (p->a->kind != N_NAME) {
        frontend_implicit_bindings(p->a);
      } else if (p->flags & F_REST) {
        source_diagnostic(p->source, p->start,
                          "TS7019: Rest parameter implicitly has an 'any[]' type.");
      } else {
        source_diagnostic(
            p->source, p->start,
            "TS7006: parameter requires a type or a contextual function type");
      }
      if (p->a->kind == N_NAME) {
        value = t->parameters[i] = primitive(c, TYPE_ANY);
      }
    }
    if (p->b) {
      /* Omission is legal at the call site, but does not add undefined
       * to an explicitly declared type when checking the default. */
      Type *declared =
          p->annotation ? frontend_type(c->frontend, n->scope, p->annotation) : value;
      /* The call signature stores a rest element. The initializer supplies
       * the entire binding, even when the parser has rejected its default. */
      if ((p->flags & F_REST) && !p->annotation) {
        declared = NULL;
        if (contextual) {
          declared = primitive(c, ZX_ARRAY);
          declared->element = value;
        }
      }
      Type *initial = check_expression(&child, p->b, declared);
      require_type(p, initial, declared);
      if ((p->flags & F_REST) && !p->annotation) {
        p->type = declared ? declared : initial;
      }
      Type *present = check_without(c->frontend, value, ZX_VOID);
      value = present ? present : initial;
    } else if ((p->flags & F_OPTIONAL) && p->a->kind != N_NAME && n->a) {
      source_diagnostic(p->source, p->a->start,
                        "TS2463: A binding pattern parameter cannot be optional in an "
                        "implementation signature.");
      value = check_without(c->frontend, value, ZX_VOID);
      if (!value) {
        value = primitive(c, TYPE_ANY);
      }
    }
    if (p->flags & F_REST) {
      if (!p->annotation && !p->b &&
          !(p->type && p->type->syntax && p->type->syntax->kind == N_TYPE_TUPLE)) {
        p->type = primitive(c, ZX_ARRAY);
        p->type->element = value;
      }
      value = p->type;
    }
    p->type = value;
    check_pattern(&child, p->a, value, p->annotation != NULL);
  }
  child.labels = NULL;
  child.result = NULL;
  /* Only arrows share the enclosing receiver. An ordinary function in a
   * class initializer cannot implicitly capture the class's this binding. */
  if (!(n->flags & F_ARROW)) {
    child.implicit_this =
        (n->flags & F_ORDINARY_FUNCTION) &&
        (implicit_receiver ||
         (!t->receiver &&
          !(expected && expected->kind == ZX_FUNCTION && expected->receiver)));
  }
  Type *yielded = NULL;
  if ((n->flags & F_GENERATOR) && expected && expected->kind == ZX_FUNCTION &&
      expected->result && expected->result->name &&
      (!strcmp(expected->result->name, "Iterable") ||
       !strcmp(expected->result->name, "Iterator") ||
       !strcmp(expected->result->name, "Generator"))) {
    child.yield_context = expected->result;
    child.yielded =
        n->annotation && (n->annotation->flags & F_GENERATOR) ? &yielded : NULL;
  } else if (!n->text || strcmp(n->text, "#resume")) {
    child.yield_context = NULL;
    child.yielded = NULL;
  }
  /* A generic callback is checked in its own parameter scope. Its inferred
   * result is compared with the contextual signature after instantiation. */
  child.expected_result =
      n->annotation ? t->result
      : !n->type_parameters && expected && expected->kind == ZX_FUNCTION
          ? expected->result
          : NULL;
  child.in_loop = 0;
  child.break_target = NULL;
  child.returns =
      c->invocation && c->invocation->function == n ? &c->invocation->exits : NULL;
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
    if (yielded && t->result && t->result->name &&
        !strcmp(t->result->name, "Generator")) {
      /* Compare the inferred generator at its binding, after all direct and
       * delegated yields have contributed their actual element types. */
      t->result->result = yielded;
    }
    if (child.returns && !terminal) {
      check_record_exit(&child, child.returns);
    }
    if ((n->flags & F_GETTER) && !terminal && !child.result) {
      source_diagnostic(n->source, n->name_start,
                        "TS2378: A 'get' accessor must return a value.");
    }
    if (n->annotation && !terminal && !child.result && child.expected_result &&
        !(n->flags & (F_GENERATOR | F_CLASS)) &&
        child.expected_result->kind != ZX_VOID &&
        child.expected_result->kind != TYPE_ANY &&
        (child.expected_result->kind == TYPE_UNKNOWN ||
         !check_assignable(frontend_undefined(c->frontend), child.expected_result,
                           0))) {
      source_diagnostic(n->annotation->source, n->annotation->start,
                        child.expected_result->kind == TYPE_NEVER
                            ? "TS2534: A function returning 'never' cannot have a "
                              "reachable end point."
                            : "TS2355: A function whose declared type is neither "
                              "'undefined', 'void', nor 'any' must return a value.");
    }
    if (!n->annotation) {
      t->result = child.result ? child.result : primitive(c, ZX_VOID);
      if (!terminal && child.result) {
        t->result =
            check_union(c->frontend, t->result, frontend_undefined(c->frontend));
      }
    }
  } else {
    Type *value = check_expression(&child, n->a, child.expected_result);
    if (child.in_async) {
      value = frontend_awaited(c->frontend, value);
    }
    if (child.expected_result && child.expected_result->kind != ZX_VOID &&
        child.expected_result != child.context_only &&
        (n->annotation || inferred_arrow(n))) {
      Node body = arrow_result(n);
      require_type(&body, value, child.expected_result);
    }
    if (!n->annotation) {
      t->result = value;
    }
  }
  if (child.returns && n->a->kind != N_BLOCK) {
    check_record_exit(&child, child.returns);
  }
  /* Checking literal expressions retains their values for flow analysis.
   * An unconstrained function return still uses its inferred primitive;
   * explicit literal annotations and const assertions stay narrow. */
  if (!n->annotation && !child.expected_result && inferred_result &&
      (inferred_result->kind == ZX_NUMBER || inferred_result->kind == ZX_STRING ||
       inferred_result->kind == ZX_BOOLEAN) &&
      (t->result->kind == TYPE_LITERAL || t->result->kind == TYPE_UNION) &&
      frontend_kind(t->result) == inferred_result->kind) {
    t->result = inferred_result;
  }
  if (n->flags & F_ASYNC) {
    if (n->annotation && t->result->kind != TYPE_PROMISE) {
      source_error(n->source, n->start,
                   "TS1064: the return type of an async function must be Promise<T>");
    }
    if (!n->annotation) {
      t->result =
          frontend_promise(c->frontend, frontend_awaited(c->frontend, t->result));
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
      expected = frontend_locales_argument(f);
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
      Type *actual = check_expression(c, arg, expected);
      if (!check_assignable(actual, expected, 0)) {
        source_diagnostic(
            arg->source, arg->start,
            "TS2345: Argument is not assignable to the string method parameter.");
      }
    }
  }
  return frontend_string_result(f, method);
}

/* An unannotated [] starts without element evidence. Store an independent
 * array per flow point, linked to the original literal. Reads snapshot its
 * elements, so an alias does not keep evolving with subsequent writes. */
static Type *array_flow(Check *c, Node *origin, Type *element) {
  Type *array = primitive(c, ZX_ARRAY);
  array->syntax = origin;
  array->element = element ? element : primitive(c, TYPE_NEVER);
  return array;
}

static void add_array_element(Check *c, Node *name, Type *element) {
  Node *origin = check_evolving_literal(name);
  Type *prior = origin ? check_known(c, name) : NULL;
  if (prior && prior->kind == ZX_ARRAY && prior->syntax == origin) {
    Type *items = check_union(c->frontend, prior->element, widen(element));
    check_assign(c, name, array_flow(c, origin, items));
  }
}

static Type *array_read(Check *c, Node *name, Type *flow, Type *declared) {
  Node *origin = check_evolving_literal(name);
  if (!origin || (flow && (flow->kind != ZX_ARRAY || flow->syntax != origin))) {
    return flow ? flow : declared;
  }
  if (c->array_target == name) {
    return declared;
  }
  int captured = 0;
  for (Scope *s = c->scope; s && s != name->symbol->scope; s = s->parent) {
    if (s->owner && s->owner->kind == N_FUNCTION) {
      captured = 1;
      break;
    }
  }
  if (!captured && !flow) {
    return declared;
  }
  if (captured || flow->element->kind == TYPE_NEVER) {
    Node *binding = name->symbol->declaration->a;
    source_diagnostic(binding->source, binding->start,
                      "TS7034: Variable '%s' implicitly has type 'any[]' in some "
                      "locations where its type cannot be determined.",
                      name->text);
    source_diagnostic(name->source, name->start,
                      "TS7005: Variable '%s' implicitly has an 'any[]' type.",
                      name->text);
    return declared;
  }
  Type *value = primitive(c, ZX_ARRAY);
  value->element = flow->element;
  return value;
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
  int kind = method->arguments, invalid_item = 0;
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
          source_diagnostic(arg->source, arg->start,
                            "TS2769: No overload matches this call.");
        }
      }
    } else if (kind == ARRAY_ITEMS || (kind == ARRAY_SEARCH && i == 0) ||
               (kind == ARRAY_REPLACE && i == 1) || (kind == ARRAY_SPLICE && i >= 2)) {
      Type *element;
      if ((arg->flags & F_SPREAD) && (kind == ARRAY_ITEMS || kind == ARRAY_SPLICE)) {
        Type *spread = check_expression(c, arg->a, NULL);
        element = frontend_iteration_element(f, spread);
        if (!element) {
          source_error(arg->source, arg->start, "TS2488: spread requires an iterable");
        }
      } else {
        element = check_expression(c, arg, item);
      }
      if (kind == ARRAY_ITEMS && n->a->kind == N_GET) {
        add_array_element(c, n->a->a, element);
      }
      /* Report the first incompatible argument per call, then continue
       * checking the remaining expressions and subsequent statements. */
      if (!invalid_item && !accepts_array_item(element, receiver)) {
        source_diagnostic(
            arg->source, arg->start,
            "TS2345: argument is not assignable to the array element type");
        invalid_item = 1;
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
    Type *context = NULL;
    if (id == ZX_BUILTIN_PROMISE_RESOLVE) {
      context = element                                      ? element
                : expected && expected->kind == TYPE_PROMISE ? expected->element
                                                             : NULL;
    }
    Type *prior = c->context_only;
    if (id == ZX_BUILTIN_PROMISE_RESOLVE && !context && expected && expected == prior &&
        expected->kind == TYPE_UNION && expected->result->kind == TYPE_PROMISE) {
      context = c->context_only = expected->result->element;
    }
    Type *value = check_expression(c, arg, context);
    c->context_only = prior;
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
    int invalid = 0;
    for (; arg; arg = arg->next) {
      Type *value = check_expression(c, arg, element);
      if (!element) {
        element = widen(value);
      } else if (!annotation &&
                 (value->kind == ZX_NULL || value->kind == ZX_VOID ||
                  element->kind == ZX_NULL || element->kind == ZX_VOID)) {
        element = check_union(f, element, widen(value));
      } else if (!invalid && !check_assignable(value, element, 0)) {
        source_diagnostic(
            arg->source, arg->start,
            "TS2345: Array element is not assignable to the inferred type.");
        invalid = 1;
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
static Type *promise_reaction(Check *c, Node *n, Type *receiver, Type *context) {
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
    /* The outer Promise supplies a return inference hint. A handler can
     * infer a different result, which is checked at the enclosing assignment. */
    Type *prior = c->context_only;
    Type *unknown = primitive(c, TYPE_UNKNOWN);
    fn->result = unknown;
    if (!cleanup && context && context->kind == TYPE_PROMISE) {
      fn->result = c->context_only = check_union(f, context->element, context);
    }
    Type *handler = check_expression(c, arg, fn);
    c->context_only = prior;
    fn->result = unknown;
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

static int check_nongeneric_arguments(Node *node, Type *callee) {
  Node *target = node->a;
  if (callee->kind == ZX_FUNCTION && !callee->next &&
      (!callee->syntax || !callee->syntax->type_parameters) && target->annotation &&
      (target->kind == N_NAME || target->kind == N_GET || target->kind == N_INDEX)) {
    source_diagnostic(node->source, target->annotation->start,
                      "TS2558: Expected 0 type arguments, but got %zu.",
                      argument_count(target->annotation));
    return 1;
  }
  return 0;
}

/* An invalid target still evaluates its arguments. A spread marker is a
 * list entry and only its operand is an expression. */
static Type *check_invalid_call(Check *c, Node *call) {
  for (Node *arg = call->items; arg; arg = arg->next) {
    check_expression(c, arg->flags & F_SPREAD ? arg->a : arg, NULL);
  }
  return primitive(c, TYPE_ANY);
}

/* For an immediately invoked function, the argument list supplies the
 * contextual parameter types before the body is checked. A rest parameter
 * takes the union of the remaining argument types, never for an empty list. */
static Type *invocation_context(Check *c, Node *fn, Node *arguments) {
  if (fn->type_parameters || (fn->flags & (F_CLASS | F_GENERATOR)) ||
      !(fn->flags & (F_ARROW | F_ORDINARY_FUNCTION))) {
    return NULL;
  }
  for (Node *arg = arguments; arg; arg = arg->next) {
    if (arg->flags & F_SPREAD) {
      return NULL;
    }
  }
  Node *first = fn->items;
  if (first && first->a->kind == N_NAME && !strcmp(first->a->text, "this")) {
    first = first->next;
  }
  int infer = 0;
  for (Node *p = first; p; p = p->next) {
    if (!p->annotation && !p->b) {
      infer = 1;
    }
  }
  if (!infer) {
    return NULL;
  }
  Type *context = primitive(c, ZX_FUNCTION);
  context->arity = argument_count(first);
  context->parameters =
      source_alloc(&c->frontend->arena, context->arity * sizeof *context->parameters);
  Node *arg = arguments;
  size_t i = 0;
  for (Node *p = first; p; p = p->next, i++) {
    Type *value = NULL;
    int rest = p->flags & F_REST;
    while (arg) {
      if (!p->annotation && !p->b) {
        Type *actual = frontend_infer(c->frontend, c->scope, arg);
        value = check_union(c->frontend, value, widen(actual));
      }
      arg = arg->next;
      if (!rest) {
        break;
      }
    }
    if (!value) {
      value = rest ? primitive(c, TYPE_NEVER) : frontend_undefined(c->frontend);
    }
    if (p->flags & F_OPTIONAL) {
      value = check_union(c->frontend, value, frontend_undefined(c->frontend));
    }
    context->parameters[i] = value;
  }
  return context;
}

static Type *parameter_context(Check *, Type *);

/* An independently typed callback is compared as one argument. Contextual
 * expression bodies can instead report a specific return-value mismatch. */
static Type *callback_context(Check *c, Node *arg, Type *target) {
  if (arg->kind != N_FUNCTION || arg->annotation || !target ||
      target->kind != ZX_FUNCTION || target == arg->type || target->syntax == arg ||
      (target->result && target->result->kind == ZX_FUNCTION)) {
    return target;
  }
  int typed = arg->items != NULL;
  for (Node *p = arg->items; p; p = p->next) {
    if (!p->annotation) {
      typed = 0;
    }
  }
  /* Methods on an object returned from a callback need their parameter types
   * even when another branch returns undefined. */
  if (arg->a->kind == N_BLOCK) {
    Type *result = strip_nullish(c->frontend, target->result);
    if (result && result->kind == ZX_OBJECT) {
      return target;
    }
  }
  if (typed ||
      (target->next && target->next->result && target->result &&
       !check_assignable(target->next->result, target->result, 0)) ||
      arg->a->kind == N_BLOCK) {
    return parameter_context(c, target);
  }
  if (arg->a->kind == N_NAME && arg->a->symbol && target->result &&
      target->result->kind != ZX_FUNCTION) {
    Type *returned = frontend_symbol_type(c->frontend, arg->a->symbol);
    if (returned && returned->kind == ZX_FUNCTION) {
      return parameter_context(c, target);
    }
  }
  return target;
}

/* A const initialized by Symbol() or Symbol.for() can name one property.
 * An explicit `symbol` annotation widens the key to a symbol index. */
static int unique_symbol_key(Node *key) {
  Node *decl = key->kind == N_NAME && key->symbol ? key->symbol->declaration : NULL;
  if (!decl || !(decl->flags & F_CONST)) {
    return 0;
  }
  if (decl->annotation) {
    return decl->annotation->kind == N_TYPE_NAME &&
           !strcmp(decl->annotation->text, "unique symbol");
  }
  if (!decl->b || decl->b->kind != N_CALL) {
    return 0;
  }
  int id = frontend_builtin(decl->b->a);
  return id == ZX_BUILTIN_SYMBOL || id == ZX_BUILTIN_SYMBOL_FOR;
}

static Type *call(Check *c, Node *n, Type *context) {
  if (n->a->kind == N_NAME && (n->a->flags & F_INVALID_SUPER)) {
    return check_invalid_call(c, n);
  }
  if (n->d && n->d->kind == N_TYPE_NAME && n->items && n->items->kind == N_FUNCTION) {
    for (Node *implementation = n->d; implementation;
         implementation = implementation->next) {
      frontend_type(c->frontend, n->items->scope, implementation);
    }
  }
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
  if ((n->flags & F_CONSTRUCT) &&
      (id == ZX_BUILTIN_BIGINT || id == ZX_BUILTIN_SYMBOL)) {
    source_diagnostic(n->source, n->start,
                      "TS7009: A new expression whose target lacks a construct "
                      "signature implicitly has an 'any' type.");
    return check_invalid_call(c, n);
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
    if (n->a->annotation) {
      for (Node *arg = n->a->annotation; arg; arg = arg->next) {
        frontend_type(c->frontend, c->scope, arg);
      }
      source_diagnostic(n->source, n->a->annotation->start,
                        "TS2558: Expected 0 type arguments, but got %zu.",
                        argument_count(n->a->annotation));
    }
    if (count > 7 || (id != ZX_BUILTIN_DATE && (n->flags & F_CONSTRUCT)) ||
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
  size_t target_diagnostics = n->source->arena->diagnostic_count;
  Type *target = NULL;
  if ((n->flags & F_CONSTRUCT) && id != ZX_BUILTIN_OBJECT && id != ZX_BUILTIN_NUMBER &&
      id != ZX_BUILTIN_BOOLEAN && id != 2) {
    target = check_expression(c, n->a, NULL);
    if (target->kind == TYPE_UNION) {
      target = frontend_call_signatures(c->frontend, n, target);
    }
    Type *callee = target;
    if (callee->kind == TYPE_UNKNOWN && !callee->syntax && !n->declaring_class) {
      present_operand(c, n->a, n->a->start, callee);
      return check_invalid_call(c, n);
    }
    if (n->declaring_class && callee->kind == TYPE_ANY && n->a->symbol) {
      Node *binding = n->a->symbol->declaration;
      if (binding && binding->kind == N_BIND && binding->b) {
        callee = declared_read(c, binding->b, callee);
      }
    }
    Type *bound = signature_bound(callee);
    if (bound && bound != callee && bound->constructor) {
      callee = bound;
    }
    if (!callee->constructor && callee->kind != TYPE_ANY) {
      if (n->declaring_class) {
        source_diagnostic(n->source, n->a->start,
                          "TS2507: Type is not a constructor function type.");
      } else if (callee->kind == ZX_FUNCTION) {
        check_nongeneric_arguments(n, callee);
        source_diagnostic(n->source, n->start,
                          "TS7009: A new expression whose target lacks a construct "
                          "signature implicitly has an 'any' type.");
      } else {
        source_diagnostic(n->source, n->name_start ? n->name_start : n->a->start,
                          "TS2351: This expression is not constructable.");
      }
      return check_invalid_call(c, n);
    }
    if (n->declaring_class && n->declaring_class->c &&
        (n->declaring_class->c->flags & F_FORWARD_CONSTRUCTOR) && callee->constructor &&
        callee->result) {
      /* The caller has already supplied the original constructor arguments. */
      check_expression(c, n->items->a, NULL);
      return callee->result;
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
      if (index == 1 && (n->flags & F_LITERAL_DESCRIPTOR) &&
          !frontend_property_key(value)) {
        source_diagnostic(n->source, n->name_start,
                          "TS2464: invalid computed property key");
      }
      if (id == ZX_BUILTIN_OBJECT_ASSIGN && !index) {
        /* The one-to-three-source overloads accept any non-nullish target.
         * The variadic signature requires a non-primitive object. */
        int generic = count >= 2 && count <= 4;
        Node empty = {.kind = N_TYPE_OBJECT};
        Type bound = {.kind = generic ? ZX_OBJECT : TYPE_NON_PRIMITIVE,
                      .syntax = generic ? &empty : NULL};
        if (!check_assignable(value, &bound, 0)) {
          source_diagnostic(a->source, a->start,
                            generic ? "TS2769: No overload matches this call."
                                    : "TS2345: expected an object target");
        }
      }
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
      if (name || (key->type && key->type->kind == TYPE_SYMBOL)) {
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
          if (name || unique_symbol_key(key)) {
            Symbol *member = source_alloc(&f->arena, sizeof *member);
            if (!name) {
              size_t length = strlen(key->text) + sizeof "[]";
              char *display = source_alloc(&f->arena, length);
              snprintf(display, length, "[%s]", key->text);
              name = display;
              member->declaration = source_node(key->source, N_PROPERTY, n->name_start);
              member->declaration->d = key;
            }
            member->name = name;
            member->type = field;
            member->next = result->properties;
            result->properties = member;
          } else {
            result->symbol_index = check_union(f, result->symbol_index, field);
          }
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
  /* A literal bracket call uses the library signature, but unlike a
   * named push/unshift it is a read of the array's current element type. */
  if (n->a->kind == N_INDEX && n->a->b->kind == N_STRING &&
      (frontend_string_method(n->a->b->text) || frontend_array_method(n->a->b->text))) {
    Type *receiver = check_part(c, n->a->a, NULL);
    const ArrayMethod *method = frontend_array_method(n->a->b->text);
    if (method && frontend_kind(receiver) == ZX_ARRAY && !receiver->numeric_view &&
        !frontend_declared_method(f, c->scope, receiver, method->name)) {
      Type *result =
          array_call(c, n, receiver, method, argument_count(n->items), context);
      n->a->kind = N_GET;
      n->a->text = method->name;
      n->a->name_start = n->a->b->start;
      n->a->b = NULL;
      n->a->type = primitive(c, ZX_FUNCTION);
      n->a->type->result = result;
      return result;
    }
    if (frontend_kind(receiver) == ZX_STRING && frontend_string_method(n->a->b->text)) {
      Type *result = string_call(c, n, n->a->b->text, argument_count(n->items));
      n->a->type = primitive(c, ZX_FUNCTION);
      n->a->type->result = result;
      return result;
    }
  }
  if (n->a->kind == N_GET) {
    Node *member = n->a;
    Node *saved = c->array_target;
    if (!strcmp(member->text, "push") || !strcmp(member->text, "unshift")) {
      c->array_target = member->a;
    }
    Type *receiver = check_part(c, member->a, NULL);
    c->array_target = saved;
    if (member->flags & F_OPTIONAL) {
      receiver = strip_nullish(f, receiver);
    } else if (nullish_parts(receiver)) {
      receiver = present_operand(c, member->a, member->start, receiver);
    }
    if (!receiver) {
      return check_invalid_call(c, n);
    }
    Type *bound = signature_bound(receiver);
    int kind = frontend_kind(receiver);
    if (frontend_kind(bound) == ZX_STRING || frontend_kind(bound) == ZX_NUMBER) {
      kind = frontend_kind(bound);
    }
    const char *method = member->text;
    if (receiver->kind == TYPE_PROMISE && !member->annotation &&
        (!strcmp(method, "then") || !strcmp(method, "catch") ||
         !strcmp(method, "finally")) &&
        argument_count(n->items) <= (!strcmp(method, "then") ? 2u : 1u)) {
      return promise_reaction(c, n, receiver, context);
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
    if ((kind == ZX_ARRAY || (kind == ZX_STRING && frontend_string_method(method)) ||
         (kind == ZX_NUMBER && !strcmp(method, "toLocaleString"))) &&
        !frontend_declared_method(f, c->scope, receiver, method)) {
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
          Type *locales = frontend_locales_argument(f);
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
  if (!target) {
    Type *callee = NULL;
    if (context && n->a->kind == N_FUNCTION && (n->a->flags & F_GENERATOR)) {
      /* The result of an immediately invoked generator provides the type
       * of its yielded values, without inventing parameter types. */
      callee = primitive(c, ZX_FUNCTION);
      callee->result = context;
    } else if (n->a->kind == N_FUNCTION && !(n->flags & F_CONSTRUCT)) {
      callee = invocation_context(c, n->a, n->items);
    }
    Invocation *outer = c->invocation;
    Invocation invocation = {
        .function = (n->flags & F_CONSTRUCT) ? NULL : check_invoked_function(n->a),
        .exits = {.collect = 1, .entry = c->flow}};
    if (invocation.function) {
      c->invocation = &invocation;
    }
    target = check_part(c, n->a, callee);
    c->invocation = outer;
    if (invocation.exits.reached) {
      c->flow = invocation.exits.flow;
    }
  }
  /* Retain the type parameters for inference even after an unassigned
   * callee was diagnosed. The inferred result may be unknown. */
  if ((n->a->flags & F_UNASSIGNED_READ) && !(n->flags & F_CONSTRUCT)) {
    Type *signature = declared_read(c, n->a, target);
    if (signature->kind == ZX_FUNCTION && !signature->next && signature->syntax &&
        signature->syntax->type_parameters) {
      target = signature;
    }
  }
  /* Instantiate only the callable branch. The chain boundary contributes
   * undefined to the result after inference, never to the signature. */
  if (n->flags & F_OPTIONAL) {
    target = strip_nullish(f, target);
    if (!target) {
      target = primitive(c, TYPE_NEVER);
    }
  }
  unsigned parts = n->flags & F_CONSTRUCT ? 0 : nullish_parts(target);
  if (parts) {
    source_diagnostic(
        n->source, n->start,
        parts == 1   ? "TS2721: Cannot invoke an object which is possibly 'null'."
        : parts == 2 ? "TS2722: Cannot invoke an object which is possibly 'undefined'."
                     : "TS2723: Cannot invoke an object which is possibly 'null' or "
                       "'undefined'.");
    target = strip_nullish(f, target);
    if (!target) {
      for (Node *arg = n->a->annotation; arg; arg = arg->next) {
        frontend_type(f, c->scope, arg);
      }
      return check_invalid_call(c, n);
    }
  }
  /* Instantiation errors recover with any. Only a genuinely untyped target
   * rejects explicit type arguments here. */
  if (n->a->annotation &&
      (n->a->kind == N_NAME || n->a->kind == N_GET || n->a->kind == N_INDEX)) {
    Type *declared = declared_read(c, n->a, target);
    if (n->declaring_class && declared->kind == TYPE_ANY) {
      /* The heritage query checked these arguments at class definition. */
      return check_invalid_call(c, n);
    }
    if (declared->kind == TYPE_ANY ||
        (declared->kind == ZX_FUNCTION && declared->name &&
         !strcmp(declared->name, "Function"))) {
      if (n->source->arena->diagnostic_count == target_diagnostics) {
        source_diagnostic(
            n->source, n->start,
            "TS2347: Untyped function calls may not accept type arguments.");
      }
      for (Node *arg = n->a->annotation; arg; arg = arg->next) {
        frontend_type(f, c->scope, arg);
      }
    } else if (check_nongeneric_arguments(n, target)) {
      return check_invalid_call(c, n);
    }
  }
  /* Resolve fixed tuple spreads before selecting an overload. A spread
   * expression remains a single evaluation in the lowered call. */
  target = frontend_call_signatures(f, n, target);
  int checked_spreads = target->kind == ZX_FUNCTION && target->next;
  if (checked_spreads) {
    for (Node *arg = n->items; arg; arg = arg->next) {
      if (arg->flags & F_SPREAD) {
        check_expression(c, arg->a, NULL);
      }
    }
  }
  if (context && check_optional_descent(n)) {
    context = check_without(f, context, ZX_VOID);
  }
  /* Generic inference runs before the argument walk. An uninitialized
   * variable without a declared type reads as undefined in its own execution.
   * Only consult bare names here, leaving expressions and writes in order. */
  if (!n->a->annotation && target->kind == ZX_FUNCTION &&
      (target->next || (target->syntax && target->syntax->type_parameters))) {
    for (Node *arg = n->items; arg; arg = arg->next) {
      Symbol *symbol = arg->kind == N_NAME ? arg->symbol : NULL;
      Node *decl = symbol ? symbol->declaration : NULL;
      if (!decl || decl->kind != N_BIND || decl->b || decl->annotation ||
          !check_tracks_assignment(decl) || check_assigned(c, arg)) {
        continue;
      }
      for (Scope *scope = c->scope; scope; scope = scope->parent) {
        if (scope == symbol->scope) {
          check_expression(c, arg, NULL);
          break;
        }
        if (scope == c->execution) {
          break;
        }
      }
    }
  }
  Type *fn = frontend_instantiate_call(f, c->scope, n, target, context);
  if (n->a->kind == N_GET && n->a->a->type) {
    Type *overload = frontend_atomic_overload(f, c->scope, n, n->a->a->type);
    if (overload) {
      fn = overload;
    }
  }
  if ((n->flags & F_CONSTRUCT) && fn->syntax && fn->syntax->kind == N_TYPE_PARAMETER) {
    Type *bound = signature_bound(fn);
    if (bound && bound->constructor) {
      fn = bound;
    }
  }
  if ((n->flags & F_CONSTRUCT) && n->name_start && fn->constructor && fn->result) {
    check_constructor_access(c, n, fn->result->syntax);
  }
  if ((n->flags & F_CONSTRUCT) && n->name_start && fn->abstract_constructor) {
    source_diagnostic(n->source, n->start,
                      "TS2511: Cannot create an instance of an abstract class.");
    return check_invalid_call(c, n);
  }
  if (fn->constructor && !fn->callable_constructor && !(n->flags & F_CONSTRUCT)) {
    source_diagnostic(n->source, n->start,
                      n->items && n->items->kind == N_ARRAY && n->items->b
                          ? "TS2349: Template tag is not callable."
                          : "TS2348: class constructor requires new");
    return check_invalid_call(c, n);
  }
  if (fn->kind == TYPE_ANY) {
    for (Node *a = n->items; a; a = a->next) {
      check_expression(c, a->flags & F_SPREAD ? a->a : a,
                       a->kind == N_FUNCTION || a->kind == N_OBJECT ? fn : NULL);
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
    Node *member = NULL;
    if (n->a->kind == N_GET && n->a->a->type) {
      for (Symbol *p = n->a->a->type->properties; p; p = p->next) {
        if (!strcmp(p->name, n->a->text)) {
          member = p->declaration;
          break;
        }
      }
    }
    if (member && member->c && member->b) {
      source_diagnostic(n->source, n->a->name_start,
                        "TS6234: This expression is not callable because it is a "
                        "'get' accessor. Did you mean to use it without '()'?");
    } else if (fn->kind == TYPE_UNKNOWN && !fn->syntax && !(n->flags & F_OPTIONAL) &&
               frontend_builtin(n->a) < 0) {
      present_operand(c, n->a, n->a->start, fn);
    } else {
      size_t at =
          fn->kind == TYPE_UNION && n->a->kind == N_GET ? n->a->name_start : n->start;
      source_diagnostic(n->source, at, "TS2349: expression is not callable");
    }
    return check_invalid_call(c, n);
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
  size_t overload_candidates = 0;
  Type *candidate = NULL;
  size_t minimum_required = count + 1, maximum_arity = 0;
  if (target->kind == ZX_FUNCTION && target->next) {
    Type *signature = target;
    if (signature->syntax && signature->syntax->kind == N_FUNCTION &&
        signature->syntax->c) {
      signature = signature->next;
    }
    for (; signature; signature = signature->next) {
      if (signature->required < minimum_required) {
        minimum_required = signature->required;
      }
      if (signature->arity > maximum_arity) {
        maximum_arity = signature->arity;
      }
      if (count >= signature->required &&
          (signature->rest || count <= signature->arity) &&
          (!n->a->annotation ||
           frontend_explicit_candidate(f, c->scope, n, signature))) {
        candidate = signature;
        overload_candidates++;
      }
    }
  }
  /* A tuple contributes its individual positions. An open-ended spread
   * cannot fill a required slot or start past the last fixed parameter. */
  size_t expanded = 0;
  Node *open_spread = NULL, *excess = NULL;
  for (Node *a = n->items; a; a = a->next) {
    if (open_spread && !(a->flags & F_SPREAD)) {
      continue;
    }
    size_t width = 1;
    if (a->flags & F_SPREAD) {
      Type *spread = checked_spreads ? a->a->type : check_expression(c, a->a, NULL);
      if (open_spread) {
        continue;
      }
      if (spread->syntax && spread->syntax->kind == N_TYPE_TUPLE) {
        width = spread->arity;
        if (spread->rest) {
          width--;
          open_spread = a;
        }
      } else {
        width = 0;
        open_spread = a;
      }
    }
    expanded += width;
    if (expanded > fn->arity && !excess) {
      excess = a;
    }
  }
  size_t required = fn->required;
  /* In an immediately invoked expression omitted, unannotated parameters
   * are inferred from the absent argument (undefined). */
  if (n->a->kind == N_FUNCTION && !(n->flags & F_CONSTRUCT) &&
      (n->a->flags & (F_ARROW | F_ORDINARY_FUNCTION)) && count < required) {
    size_t index = 0;
    required = 0;
    for (Node *p = n->a->items; p; p = p->next) {
      if (p == n->a->items && fn->receiver) {
        continue;
      }
      index++;
      if (p->annotation && !(p->flags & (F_OPTIONAL | F_REST))) {
        required = index;
      }
    }
  }
  while (required && required <= fn->arity &&
         check_accepts_void(fn->parameters[required - 1])) {
    required--;
  }
  /* A decorator may ignore either of the arguments supplied by the
   * language. All parameters it does declare still receive normal checks. */
  int invalid_arguments =
      expanded < required ||
      (!(n->flags & F_DECORATOR) && !fn->rest && !fn->takes_arguments &&
       (expanded > fn->arity || (open_spread && expanded == fn->arity)));
  if (invalid_arguments && open_spread) {
    source_diagnostic(open_spread->source, open_spread->start,
                      "TS2556: a spread argument must have a tuple type or be passed "
                      "to a rest parameter");
  } else if (invalid_arguments) {
    int overload_gap = !overload_candidates && expanded >= minimum_required &&
                       expanded <= maximum_arity;
    Node *at = !overload_gap && excess ? excess : n;
    size_t position = at == n && !(n->flags & F_CONSTRUCT) &&
                              (n->a->kind == N_GET || private_access(n->a)) &&
                              n->a->name_start
                          ? n->a->name_start
                          : at->start;
    /* An excess argument diagnostic spans the expression. A diagnostic
     * on the leading identifier sorts before the whole argument. */
    size_t end = at != n && at->kind == N_BINARY ? at->name_start : position;
    source_range_diagnostic(at->source, position, end,
                            overload_gap ? "TS2575: No overload expects this number of "
                                           "arguments."
                            : fn->rest   ? "TS2555: Expected more arguments."
                                         : "TS2554: invalid argument count");
  }
  /* An unbound call supplies void. A method call must satisfy the receiver
   * contract of every alternative that might be selected at runtime. */
  if (!invalid_arguments && !fn->implicit_receiver && fn->receiver &&
      fn->receiver->kind != ZX_VOID && !(n->flags & F_CONSTRUCT) &&
      !(fn->syntax && fn->syntax->kind == N_FUNCTION &&
        (fn->syntax->flags & (F_NEW_TARGET | F_CLASS)))) {
    Type *receiver = frontend_call_receiver(f, c->scope, n);
    if (!receiver) {
      receiver = primitive(c, ZX_VOID);
    }
    if (!check_assignable(receiver, fn->receiver, 0)) {
      if (fn->intersection_receiver ||
          !check_missing_properties(n, receiver, fn->receiver)) {
        source_diagnostic(
            n->source, n->start,
            "TS2684: The 'this' context is not assignable to the method receiver.");
      }
      invalid_arguments = 1;
    }
  }
  Type *implementation = NULL;
  Node *inferred = NULL;
  size_t i = 0;
  for (Node *a = n->items; a; a = a->next) {
    Type *expected = i < fn->arity ? fn->parameters[i]
                     : fn->rest    ? fn->parameters[fn->arity - 1]
                                   : NULL;
    if (a->flags & F_SPREAD) {
      Type *spread = a->a->type;
      Type *item = frontend_iteration_element(c->frontend, spread);
      if (!item) {
        source_diagnostic(a->source, a->start, "TS2488: spread requires an iterable");
        invalid_arguments = 1;
      }
      int tuple = spread->syntax && spread->syntax->kind == N_TYPE_TUPLE;
      Node *element = tuple ? spread->syntax->items : NULL;
      if (tuple && !element) {
        continue;
      }
      do {
        Type *parameter = i < fn->arity ? fn->parameters[i]
                          : fn->rest    ? fn->parameters[fn->arity - 1]
                                        : NULL;
        if (!invalid_arguments && parameter &&
            !check_assignable(element ? element->type : item, parameter, 0)) {
          source_diagnostic(
              a->source, a->start,
              "TS2345: spread argument is not assignable to the parameter");
          invalid_arguments = 1;
        }
        i++;
        element = element ? element->next : NULL;
      } while (element);
      continue;
    }
    i++;
    size_t before = f->arena.diagnostic_count;
    /* Later arguments still need context for callback parameters and
     * independent expression errors. Only the first incompatible argument
     * is compared against the signature. */
    Type *prior = c->context_only;
    /* A signature with too few parameters cannot contextually type a
     * callback. Its implicit parameters and its arity fail independently. */
    int excess_callback = a->kind == N_FUNCTION && expected &&
                          expected->kind == ZX_FUNCTION && !expected->next &&
                          !expected->rest &&
                          frontend_infer(f, a->scope, a)->required > expected->arity;
    Type *hint = excess_callback ? NULL : callback_context(c, a, expected);
    if (invalid_arguments && a->kind == N_FUNCTION && !a->annotation) {
      /* Inference has already typed inline callback parameters. A closed
       * alias can skip inference and first receive context during recovery. */
      Node *param = inferred;
      for (size_t slot = 1; param && slot < i; slot++) {
        param = param->next;
      }
      if (implementation && implementation->arity &&
          (i <= implementation->arity || implementation->rest) &&
          !(param && param->annotation && param->annotation->kind == N_TYPE_FUNCTION)) {
        size_t slot = i <= implementation->arity ? i - 1 : implementation->arity - 1;
        hint = implementation->parameters[slot];
      }
      hint = parameter_context(c, hint);
    }
    if (invalid_arguments && a->kind == N_OBJECT) {
      c->context_only = hint;
    }
    Type *value = check_expression(c, a, hint);
    c->context_only = prior;
    /* Report one incompatibility per call. A more specific error inside a
     * contextual object or array already identifies the offending value. */
    if (!invalid_arguments && expected && !check_assignable(value, expected, 0)) {
      /* After a single overload fails, TypeScript also checks whether its
       * implementation accepts the call. That can contextually type later
       * arguments, but the private signature is never selected. */
      if (overload_candidates == 1 && target->syntax &&
          target->syntax->kind == N_FUNCTION && target->syntax->c &&
          expanded >= target->required && (expanded <= target->arity || target->rest)) {
        implementation = n->a->annotation
                             ? frontend_explicit_candidate(f, c->scope, n, target)
                             : target;
        if (!n->a->annotation && candidate->syntax &&
            candidate->syntax->type_parameters &&
            (a->kind == N_FUNCTION || a->kind == N_CONDITIONAL)) {
          inferred = candidate->syntax->items;
          if (inferred && candidate->receiver) {
            inferred = inferred->next;
          }
        }
      }
      if (excess_callback || before == f->arena.diagnostic_count ||
          (a->kind != N_OBJECT && a->kind != N_ARRAY && a->kind != N_FUNCTION)) {
        if (overload_candidates <= 1 && check_missing_properties(a, value, expected)) {
          invalid_arguments = 1;
          continue;
        }
        /* bind(thisArg) matches both the receiver-only and partial
         * application overloads, unlike a call with bound arguments. */
        int bind_receiver = count == 1 && n->a->kind == N_GET &&
                            !strcmp(n->a->text, "bind") && n->a->a->type &&
                            n->a->a->type->kind == ZX_FUNCTION;
        source_diagnostic(
            a->source,
            bind_receiver && (n->a->a->type->rest ||
                              (n->a->a->type->receiver &&
                               n->a->a->type->receiver->kind == TYPE_LITERAL))
                ? n->start
            : a->name_start && (a->kind == N_FUNCTION || a->kind == N_CONDITIONAL ||
                                (a->kind == N_CALL && a->a->kind == N_FUNCTION &&
                                 !(a->flags & F_CONSTRUCT)))
                ? a->name_start
                : a->start,
            overload_candidates > 1 || bind_receiver
                ? "TS2769: No overload matches this call."
                : "TS2345: argument is not assignable to the parameter");
      }
      invalid_arguments = 1;
    }
  }
  Type *result = fn->result;
  if (n->a->kind == N_GET && n->a->a->type && n->a->a->type->kind == ZX_FUNCTION) {
    Type *target = n->a->a->type;
    if (!strcmp(n->a->text, "bind") && count) {
      result = frontend_bound_function(f, target, count - 1);
    } else if (!invalid_arguments && !strcmp(n->a->text, "apply") && count == 2 &&
               n->items->next->kind == N_ARRAY) {
      Node *list = n->items->next;
      size_t index = 0;
      for (Node *item = list->items; item; item = item->next, index++) {
        if (item->flags & F_SPREAD) {
          break;
        }
        if (index >= target->arity && !target->rest) {
          source_diagnostic(list->source, list->start,
                            "TS2345: Too many elements in the applied argument tuple.");
          break;
        }
        require_type(
            item, item->type,
            target->parameters[index < target->arity ? index : target->arity - 1]);
      }
      if (index < target->required && index == argument_count(list->items)) {
        source_diagnostic(list->source, list->start,
                          "TS2345: Too few elements in the applied argument tuple.");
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
    /* As in TypeScript, a tag with a dynamic type is a component whose
       props cannot be checked: `const Row: any = component(render)`. */
    } else if (fn->kind != ZX_FUNCTION && fn->kind != TYPE_ANY &&
               fn->kind != TYPE_NEVER) {
      source_error(n->source, n->start,
                   "TS2604: JSX element type '%s' does not have any "
                   "construct or call signatures",
                   n->text);
    } else if (fn->arity) {
      /* Infer generic components from the same props object a direct call
       * would receive, before checking callbacks against its concrete fields. */
      if (fn->syntax && fn->syntax->type_parameters) {
        Node *object = source_alloc(&c->frontend->arena, sizeof *object);
        *object = (Node){.kind = N_OBJECT,
                         .source = n->source,
                         .start = n->start,
                         .scope = n->scope};
        Node **tail = &object->items;
        for (Node *field = n->items; field; field = field->next) {
          if ((field->flags & F_SPREAD) || !field->a || field->a->kind == N_FUNCTION) {
            continue;
          }
          *tail = source_alloc(&c->frontend->arena, sizeof **tail);
          **tail = *field;
          tail = &(*tail)->next;
          *tail = NULL;
        }
        Node target = {
            .kind = N_NAME, .source = n->source, .start = n->start, .text = n->text};
        Node call = {.kind = N_CALL,
                     .source = n->source,
                     .start = n->start,
                     .a = n->b ? n->b : &target,
                     .items = object};
        Type *instance =
            frontend_instantiate_call(c->frontend, n->scope, &call, fn, NULL);
        if (instance && instance->kind == ZX_FUNCTION && instance->arity) {
          fn = instance;
        }
      }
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
                     .text = !strcmp(p->text, "onKeyDown") ||
                                     !strcmp(p->text, "onDocumentKeyDown")
                                 ? "KeyEvent"
                             : !strcmp(p->text, "onPinch")           ? "PinchEvent"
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

/* The same well-known symbol can be read with either member syntax. */
static int well_known_symbol_access(Node *access) {
  if (access->kind == N_INDEX && access->b->kind == N_STRING) {
    Node member = {.kind = N_GET, .a = access->a, .text = access->b->text};
    return frontend_builtin(&member) == ZX_BUILTIN_WELL_KNOWN_SYMBOL;
  }
  return access->kind == N_GET &&
         frontend_builtin(access) == ZX_BUILTIN_WELL_KNOWN_SYMBOL;
}

static int readonly_field(Frontend *f, Node *access, Type *object) {
  const char *key = access->kind == N_GET         ? access->text
                    : access->b->kind == N_STRING ? access->b->text
                                                  : NULL;
  char number[48];
  if (access->kind == N_INDEX && access->b->kind == N_NUMBER) {
    zx_format_number(access->b->number, number, sizeof number);
    key = number;
  }
  if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element) {
    return readonly_field(f, access, object->element);
  }
  if (well_known_symbol_access(access)) {
    return 1;
  }
  if (object->kind == ZX_ARRAY && object->readonly_array && object->syntax &&
      object->syntax->kind == N_TYPE_TUPLE && access->kind == N_INDEX &&
      access->b->kind == N_NUMBER && access->b->number >= 0 &&
      access->b->number < object->arity &&
      floor(access->b->number) == access->b->number) {
    return 1;
  }
  if (key && !strcmp(key, "disposed") && frontend_stack_type(object) >= 0) {
    return 1;
  }
  if (key && !strcmp(key, "globalThis") && object->library_name &&
      !strcmp(object->library_name, "globalThis")) {
    return 1;
  }
  if (object->kind == TYPE_UNION) {
    /* Only a property present on the entire union has a write constraint.
     * Nullish receivers are diagnosed separately at the point of access. */
    if (!key || !check_property(f, strip_nullish(f, object), key)) {
      return 0;
    }
    /* A named member provided by an index on another alternative is
     * readonly when that index prohibits writes. */
    if (check_declared_member(object, key) && frontend_readonly_index(object, access)) {
      return 1;
    }
    return readonly_field(f, access, object->element) ||
           readonly_field(f, access, object->result);
  }
  for (Symbol *member = object->properties; key && member; member = member->next) {
    if (strcmp(member->name, key)) {
      continue;
    }
    Node *decl = member->declaration;
    if (!decl || !(decl->flags & F_READONLY)) {
      return 0;
    }
    /* The generated this.field initializer defines an own property. It
     * has no source member token, unlike an assignment in user code. */
    if (access->kind == N_GET && !access->name_start && access->a->kind == N_NAME &&
        !strcmp(access->a->text, "this")) {
      return 0;
    }
    /* Only the declaring constructor can initialize its own instance
     * fields. Inherited members retain their original declarations. */
    Node *shape = object->syntax;
    if (shape && shape->kind == N_TYPE_OBJECT && (shape->flags & F_CLASS) && !decl->c &&
        access->a->kind == N_NAME && !strcmp(access->a->text, "this")) {
      Scope *scope = access->scope;
      while (scope && scope->owner && scope->owner->kind != N_FUNCTION) {
        scope = scope->parent;
      }
      if (scope && check_same_class(enclosing_class(scope), shape)) {
        for (Node *field = shape->items; field; field = field->next) {
          if (field == decl) {
            return 0;
          }
        }
      }
    }
    return 1;
  }
  return 0;
}

static int check_field_write(Frontend *f, Node *access, Type *object) {
  if (readonly_field(f, access, object)) {
    size_t at = access->kind == N_INDEX ? access->b->start : access->name_start;
    source_diagnostic(access->source, at ? at : access->start,
                      "TS2540: Cannot assign to a read-only property.");
    return 0;
  }
  if (!(access->kind == N_INDEX && class_key_reference(access->b)) &&
      frontend_readonly_index(object, access)) {
    size_t end = access->kind == N_GET ? access->name_start : access->b->start;
    source_range_diagnostic(access->source, access->start, end,
                            "TS2542: Index signature only permits reading.");
    /* The assigned value is still checked against the index's value type. */
  }
  return 1;
}

/* A function can run after its outer scope has initialized a captured var.
 * Diagnose direct reads in the declaring function only. Known assignments
 * and narrowing have already been handled by check_known. */
static int invalid_typeof_test(Node *operand, Node *literal) {
  if (operand->kind != N_UNARY || strcmp(operand->text, "typeof") ||
      literal->kind != N_STRING) {
    return 0;
  }
  const char *s = literal->text;
  return strcmp(s, "string") && strcmp(s, "number") && strcmp(s, "boolean") &&
         strcmp(s, "undefined") && strcmp(s, "function") && strcmp(s, "object") &&
         strcmp(s, "symbol") && strcmp(s, "bigint");
}

/* Inference can omit a self-read in a condition or an initializer's
 * discarded operand. Retain its cycle when the binding is finalized. */
static Type *circular_initializer(Check *c, Symbol *symbol) {
  Node *decl = symbol->declaration;
  source_diagnostic(decl->source, decl->a->start,
                    "TS7022: %s is referenced in its own initializer and needs a type",
                    symbol->name);
  symbol->type = primitive(c, TYPE_ANY);
  symbol->type->syntax = decl;
  return symbol->type;
}

/* A lexical binding is unavailable until its initializer finishes, even
 * for a plain write. A var binding is visible but may still lack a value.
 * Crossing a function boundary defers the access. */
static int early_binding_access(Check *c, Node *n, Type *read) {
  Symbol *symbol = n->symbol;
  Node *decl = symbol ? symbol->declaration : NULL;
  if (!decl || decl->kind != N_BIND || !decl->end || (decl->flags & F_AMBIENT) ||
      decl->a->kind != N_NAME || decl->source != n->source || n->start >= decl->end ||
      n->start == decl->a->start || frontend_javascript_source(n->source)) {
    return 0;
  }
  int self = n->start > decl->start && decl->b;
  if ((decl->flags & F_VAR) && (!self || !read || check_assigned(c, n))) {
    return 0;
  }
  for (Scope *s = c->scope; s != symbol->scope; s = s->parent) {
    if (!s || s == c->execution) {
      return 0;
    }
  }
  if (!(decl->flags & F_VAR)) {
    source_diagnostic(n->source, n->start,
                      "TS2448: Block-scoped variable '%s' used before its declaration.",
                      n->text);
  }
  if (self && !decl->annotation && decl->b->kind != N_CAST) {
    circular_initializer(c, symbol);
  } else if (read && !check_assignable(frontend_undefined(c->frontend), read, 0)) {
    source_diagnostic(n->source, n->start,
                      "TS2454: variable %s is used before being assigned", n->text);
    n->flags |= F_UNASSIGNED_READ;
  }
  return 1;
}

/* A variable of type void may be read without an initializer. In a union
 * only an explicit undefined constituent makes that value available. */
static int permits_unassigned(Type *type, Type *undefined) {
  if (type->kind == TYPE_UNION) {
    return permits_unassigned(type->element, undefined) ||
           permits_unassigned(type->result, undefined);
  }
  return type->kind == ZX_VOID ? type->name && !strcmp(type->name, "undefined")
                               : check_assignable(undefined, type, 0);
}

static Type *check_var_read(Check *c, Node *n, Type *type) {
  Symbol *symbol = n->symbol;
  Node *decl = symbol ? symbol->declaration : NULL;
  if (early_binding_access(c, n, type)) {
    return primitive(c, TYPE_ANY);
  }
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
  /* Namespace lowering materializes an export at its declaration token. */
  if (c->unreachable || c->in_member_name || !check_tracks_assignment(decl) ||
      check_assigned(c, n)) {
    return type;
  }
  if (decl->a && decl->a->source == n->source && decl->a->start == n->start) {
    if (!decl->annotation && !decl->b && decl->kind == N_BIND) {
      source_diagnostic(n->source, n->start,
                        "TS7005: Variable '%s' implicitly has an 'any' type.", n->text);
    }
    return type;
  }
  for (Scope *scope = c->scope; scope != symbol->scope; scope = scope->parent) {
    if (!scope || scope == c->execution) {
      if (scope && decl->kind == N_BIND && decl->end && !decl->b && decl->annotation &&
          check_unwritten_local(c, symbol)) {
        break;
      }
      if (decl->kind == N_BIND && !decl->annotation && !decl->b &&
          decl->a->kind == N_NAME && !frontend_javascript_source(n->source)) {
        source_diagnostic(
            decl->source, decl->start,
            "TS7034: Variable '%s' implicitly has type 'any' in some locations.",
            n->text);
        source_diagnostic(n->source, n->start,
                          "TS7005: Variable '%s' implicitly has an 'any' type.",
                          n->text);
      }
      return type;
    }
  }
  Node *owner = decl->scope ? decl->scope->owner : NULL;
  int iteration = owner && (owner->kind == N_FOR_OF || owner->kind == N_FOR_IN) &&
                  owner->a->items == decl;
  if (!iteration && decl->kind == N_BIND && !decl->b && !decl->annotation &&
      decl->a->kind == N_NAME && !frontend_javascript_source(n->source)) {
    return frontend_undefined(c->frontend);
  }
  /* A hoisted var may be read after its declaration on a path that
   * bypassed the initializer, including an exception entering catch. */
  int early =
      decl->kind == N_BIND && decl->a->kind == N_NAME && (decl->b || decl->annotation);
  if ((iteration && type->kind != TYPE_ANY && type->kind != ZX_VOID) ||
      (early && type->kind != ZX_VOID &&
       !permits_unassigned(type, frontend_undefined(c->frontend)))) {
    source_diagnostic(n->source, n->start,
                      "TS2454: variable %s is used before being assigned", n->text);
    n->flags |= F_UNASSIGNED_READ;
    /* An unassigned callable recovers at the use site. A library object
     * still provides its named properties for a subsequent member access. */
    if (frontend_kind(type) == ZX_FUNCTION && !type->library_name) {
      return primitive(c, TYPE_ANY);
    }
  }
  return type;
}

/* TypeScript diagnoses syntactically constant operands independently of flow
 * types. Boolean literals and the idiomatic 0 and 1 are exempt. */
static void check_truthiness(Node *n, size_t at) {
  if (n->kind == N_NULL || n->kind == N_UNDEFINED ||
      (n->kind == N_STRING && !*n->text) ||
      (n->kind == N_UNARY && !strcmp(n->text, "void"))) {
    source_diagnostic(n->source, at, "TS2873: this expression is always falsy");
    return;
  }
  if (n->kind == N_REGEXP || n->kind == N_OBJECT || n->kind == N_ARRAY ||
      n->kind == N_FUNCTION || n->kind == N_STRING ||
      (n->kind == N_NUMBER && n->number != 0 && n->number != 1)) {
    source_diagnostic(n->source, at, "TS2872: this expression is always truthy");
  }
}

/* Retain contextual parameter types while leaving the inferred return
 * type for the enclosing assertion or conditional to compare. */
static Type *parameter_context(Check *c, Type *expected) {
  if (!expected || expected->kind != ZX_FUNCTION) {
    return expected;
  }
  Type *signature = primitive(c, ZX_FUNCTION);
  *signature = *expected;
  signature->result = primitive(c, TYPE_ANY);
  return signature;
}

static void check_void_condition(Node *n, size_t at, Type *type) {
  if (type->kind == ZX_VOID && !nullish_parts(type)) {
    source_diagnostic(
        n->source, at,
        "TS1345: An expression of type void cannot be tested for truthiness.");
  }
}

void check_statement_condition(Check *c, Node *statement, Node *condition) {
  Type *value = check_expression(c, condition, NULL);
  size_t start = statement->name_start;
  /* Only parsed conditions have a source span. Exclude generated guards. */
  if (start) {
    check_truthiness(condition, start);
    check_void_condition(condition, start, value);
    if (statement->kind == N_IF) {
      check_callable_condition(statement, value);
    }
  }
}

/* The right operand observes the left on its short-circuit failure path. */
static Type *short_circuit_type(Frontend *f, Type *t, int nullish_only) {
  if (t->kind == TYPE_UNION) {
    return check_union(f, short_circuit_type(f, t->element, nullish_only),
                       short_circuit_type(f, t->result, nullish_only));
  }
  if (nullish_only) {
    return nullish_parts(t) ? t : NULL;
  }
  if (t->kind == TYPE_LITERAL) {
    int kind = frontend_kind(t);
    return (kind == ZX_STRING && !*t->name) ||
                   (kind == ZX_NUMBER && !strcmp(t->name, "0")) ||
                   (kind == ZX_BOOLEAN && !strcmp(t->name, "false"))
               ? t
               : NULL;
  }
  return t->kind == ZX_FUNCTION || t->kind == ZX_ARRAY || t->kind == ZX_OBJECT ? NULL
                                                                               : t;
}

/* The result of a conditional is discarded only when both alternatives
 * produce unused values, regardless of effects in the condition itself. */
static int unused_operand(Node *n) {
  switch (n->kind) {
  case N_FUNCTION:
    return 1;
  case N_CONDITIONAL:
    return unused_operand(n->b) && unused_operand(n->c);
  case N_BINARY:
    return !strcmp(n->text, ",") && unused_operand(n->b);
  case N_UNARY:
    return !strcmp(n->text, "-") || !strcmp(n->text, "+") || !strcmp(n->text, "!") ||
           !strcmp(n->text, "~") || !strcmp(n->text, "typeof");
  default:
    return n->kind == N_NUMBER || n->kind == N_BIGINT || n->kind == N_STRING ||
           n->kind == N_BOOL || n->kind == N_GET || n->kind == N_INDEX ||
           n->kind == N_NULL || n->kind == N_NAME || n->kind == N_UNDEFINED;
  }
}

static int boolean_condition(Node *n) {
  if (n->kind == N_BOOL) {
    return n->number ? 1 : -1;
  }
  if (n->kind == N_UNARY && !strcmp(n->text, "!")) {
    return -boolean_condition(n->a);
  }
  if (n->kind == N_BINARY && (!strcmp(n->text, "||") || !strcmp(n->text, "&&"))) {
    int first = boolean_condition(n->a);
    if (first == (!strcmp(n->text, "||") ? -1 : 1)) {
      return boolean_condition(n->b);
    }
    return first;
  }
  return 0;
}

static int const_assertion(Node *n) {
  return n->kind == N_CAST && n->annotation && n->annotation->text &&
         !strcmp(n->annotation->text, "const");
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
  /* Reading an index signature normally exposes its concrete constraint.
   * When checking against a dependent slot, preserve the identity of a
   * matching receiver and key, including after a prior rejected write. */
  if (expected && expected->kind == TYPE_INDEXED && n && n->kind == N_INDEX &&
      n->a->type == expected->element && n->b->type == expected->result &&
      t->kind != TYPE_NEVER && t->kind != TYPE_ANY) {
    t = expected;
  }
  if (n && (n->kind == N_GET || n->kind == N_INDEX || n->kind == N_CALL) &&
      check_optional_descent(n)) {
    t = check_union(c->frontend, t, frontend_undefined(c->frontend));
    n->type = t;
  }
  return t;
}

/* Only arrows capture the script receiver. An ordinary function without
 * an explicit this parameter still needs the implicit-any diagnostic. */
static void script_receiver(Check *c, Node *n) {
  int arrow = 0;
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    if (scope->owner && scope->owner->kind == N_FUNCTION) {
      if (!(scope->owner->flags & F_ARROW)) {
        return;
      }
      arrow = 1;
    }
  }
  if (arrow) {
    source_diagnostic(
        n->source, n->start,
        "TS7041: The containing arrow function captures the global value of 'this'.");
  }
  n->symbol = frontend_find(c->frontend->builtins, "globalThis", 0);
}

static int global_this_operand(Node *n) {
  return n->kind == N_NAME && !strcmp(n->text, "this") && n->symbol &&
         n->symbol->builtin == FRONTEND_WINDOW_MEMBER;
}

static int unknown_global(Check *c, Node *receiver, const char *key) {
  Type *object = receiver->type;
  if (!object || !object->library_name || strcmp(object->library_name, "globalThis") ||
      !object->scope || frontend_javascript_source(receiver->source)) {
    return 0;
  }
  Symbol *s = frontend_find(object->scope, key, 0);
  if (!s) {
    return 1;
  }
  return s->scope != c->frontend->builtins && s->declaration &&
                 s->declaration->kind != N_FUNCTION && !(s->declaration->flags & F_VAR)
             ? 2
             : 0;
}

/* Only an instance inherits its base's private slots. Static private
 * declarations belong to the constructor that introduced them. */
static Node *private_shape(Type *receiver) {
  Node *shape = receiver->syntax;
  if (receiver->constructor && shape && shape->kind == N_FUNCTION) {
    shape = shape->annotation;
  }
  while (shape && (shape->kind == N_TYPE || shape->kind == N_INTERFACE)) {
    shape = shape->annotation;
  }
  return shape;
}

/* An interface can inherit a private slot through any of its bases. Those
 * slots are not ordinary object keys and must retain their declaring class. */
static Node *private_base_owner(Node *base, const char *name, unsigned depth) {
  if (!base || depth >= 128) {
    return NULL;
  }
  if (base->kind == N_TYPE_INTERSECTION) {
    Node *owner = private_base_owner(base->a, name, depth + 1);
    return owner ? owner : private_base_owner(base->b, name, depth + 1);
  }
  Node *shape = base->type ? base->type->syntax : NULL;
  if (shape && shape->kind == N_INTERFACE) {
    return private_base_owner(shape->a, name, depth + 1);
  }
  if (shape && shape->kind == N_TYPE_OBJECT && (shape->flags & F_CLASS)) {
    for (Node *key = shape->b; key; key = key->next) {
      if (!(key->flags & F_CONSTRUCT) && !strcmp(key->text, name)) {
        return shape;
      }
    }
    return private_base_owner(shape->c, name, depth + 1);
  }
  return NULL;
}

static Node *private_owner(Type *receiver, const char *name) {
  Node *shape = receiver->syntax;
  if (shape && shape->kind == N_INTERFACE) {
    return private_base_owner(shape->a, name, 0);
  }
  shape = private_shape(receiver);
  if (!shape || shape->kind != N_TYPE_OBJECT || !(shape->flags & F_CLASS)) {
    return NULL;
  }
  int constructor =
      receiver->constructor && receiver->syntax && receiver->syntax->kind == N_FUNCTION;
  for (Node *key = shape->b; key; key = key->next) {
    if (!!(key->flags & F_CONSTRUCT) == constructor && !strcmp(key->text, name)) {
      return shape;
    }
  }
  return constructor ? NULL : private_base_owner(shape->c, name, 0);
}

static void check_private_receiver(Check *c, Node *n, Type *receiver) {
  if (!n->declaring_class || receiver->kind == TYPE_ANY) {
    return;
  }
  if (receiver->kind == TYPE_UNION) {
    check_private_receiver(c, n, receiver->element);
    check_private_receiver(c, n, receiver->result);
    return;
  }
  if (receiver->syntax && receiver->syntax->kind == N_TYPE_PARAMETER &&
      receiver->element) {
    check_private_receiver(c, n, receiver->element);
    return;
  }
  Node *shape = private_shape(receiver);
  Node *owner = private_owner(receiver, n->text);
  /* Direct this accesses were already validated in their static or instance
   * context before lowering. A derived instance retains its base slots even
   * if it introduces another private member with the same spelling. */
  if ((n->items->kind == N_NAME && !strcmp(n->items->text, "this") &&
       check_same_class(shape, n->declaring_class)) ||
      check_same_class(owner, n->declaring_class) ||
      (!(receiver->constructor && receiver->syntax &&
         receiver->syntax->kind == N_FUNCTION) &&
       owner && check_derives_from(owner, n->declaring_class))) {
    return;
  }
  if (!owner) {
    source_diagnostic(n->source, n->name_start,
                      "TS2339: Property '%s' does not exist on this type.", n->text);
    return;
  }
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    if (check_same_class(enclosing_class(scope), owner)) {
      source_diagnostic(
          n->source, n->name_start,
          "TS18014: The property '%s' cannot be accessed here because it is shadowed "
          "by another private identifier with the same spelling.",
          n->text);
      return;
    }
  }
  source_diagnostic(
      n->source, n->name_start,
      "TS18013: Property '%s' is not accessible outside its declaring class.", n->text);
}

static int tuple_alternatives(Type *t) {
  if (t->kind == TYPE_UNION) {
    return tuple_alternatives(t->element) && tuple_alternatives(t->result);
  }
  return t->kind == ZX_ARRAY && t->syntax && t->syntax->kind == N_TYPE_TUPLE;
}

/* A direct assignment extends a local function. Its public property type
 * includes all writes, while flow records the last write on this path. */
static Symbol *function_member(Check *c, Type *object, const char *name) {
  if (object->kind != ZX_FUNCTION || object->constructor) {
    return NULL;
  }
  Symbol *field = object->properties;
  while (field && strcmp(field->name, name)) {
    field = field->next;
  }
  if (field && field->declaration && field->declaration->kind == N_GET) {
    return field;
  }
  Type *type = NULL;
  Node *declaration = NULL;
  for (FunctionMember *m = c->function_members; m; m = m->next) {
    if (m->function->type != object || strcmp(m->target->text, name)) {
      continue;
    }
    if (m->target->kind == N_NAME) {
      type = frontend_symbol_type(c->frontend, m->target->symbol);
      declaration = m->value;
      break;
    }
    if (!field) {
      Type *value = frontend_infer(c->frontend, m->target->scope, m->value);
      type = check_union(c->frontend, type, widen(value));
      declaration = m->target;
    }
  }
  if (!declaration) {
    return NULL;
  }
  if (!field) {
    if (check_property(c->frontend, object, name)) {
      return NULL;
    }
    field = source_alloc(&c->frontend->arena, sizeof *field);
    field->name = name;
    field->next = object->properties;
    object->properties = field;
  }
  field->type = type;
  field->declaration = declaration;
  return field;
}

static void check_function_member_read(Check *c, Node *access, Type *object) {
  Symbol *field = function_member(c, object, access->text);
  if (!field || field->declaration->kind != N_GET || access->a->kind != N_NAME ||
      !access->a->symbol || access->a->symbol != field->declaration->a->symbol ||
      c->unreachable || check_assigned(c, access) ||
      permits_unassigned(field->type, frontend_undefined(c->frontend))) {
    return;
  }
  for (Scope *scope = c->scope; scope; scope = scope->parent) {
    if (scope == access->a->symbol->scope) {
      source_diagnostic(access->source, access->name_start,
                        "TS2565: Property '%s' is used before being assigned.",
                        access->text);
      break;
    }
    if (scope == c->execution) {
      break;
    }
  }
}

/* Spread elements can contribute zero or many positions. Compare the
 * resulting tuple first, then locate incompatible positions on the source
 * expressions. A length mismatch belongs to the enclosing assignment. */
static Type *spread_result(Check *c, Node *array, Node *tuple, Type *expected) {
  Type *source = frontend_type(c->frontend, c->scope, tuple);
  if (source->rest && !source->required) {
    /* An open spread alone supplies no fixed slot to diagnose. */
    Type *result = primitive(c, ZX_ARRAY);
    result->element = source->element;
    result->readonly_array = source->readonly_array;
    return result;
  }
  if (check_assignable(source, expected, 0)) {
    return source;
  }
  int diagnosed = 0;
  size_t index = 0;
  Node *slot = tuple->items;
  Type *open = NULL;
  for (Node *item = array->items; item; item = item->next, index++) {
    if (slot && slot->kind == N_TYPE_TUPLE_ITEM && (slot->flags & F_REST)) {
      /* Every later position may be supplied by the spread or its suffix. */
      for (; slot; slot = slot->next) {
        open = check_union(c->frontend, open, slot->type);
      }
    }
    Type *actual = open ? open : slot ? slot->type : frontend_undefined(c->frontend);
    slot = slot ? slot->next : NULL;
    Type *target = expected->element;
    if (expected->kind == ZX_OBJECT ||
        (expected->syntax && expected->syntax->kind == N_TYPE_TUPLE)) {
      char key[32];
      snprintf(key, sizeof key, "%zu", index);
      target = check_declared_member(expected, key)
                   ? check_property(c->frontend, expected, key)
                   : NULL;
      if (expected->rest && index + 1 >= expected->arity) {
        target = NULL;
      }
    }
    if (target && !check_assignable(actual, target, 0)) {
      require_type(item, actual, target);
      diagnosed = 1;
    }
  }
  return diagnosed ? expected : source;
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
    if (n->kind == N_NAME && n->symbol) {
      Type *declared =
          check_var_read(c, n, frontend_symbol_type(c->frontend, n->symbol));
      t = array_read(c, n, t, declared);
    } else if (n->kind == N_GET || n->kind == N_INDEX) {
      /* A known member type does not bypass the read of its receiver. */
      check_part(c, n->a, NULL);
      if (n->kind == N_INDEX) {
        check_expression(c, n->b, NULL);
      }
    }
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
  case N_YIELD:
    /* Valid generator bodies have already been lowered. An erroneous yield
     * has no usable result type for a contextual assignability check. */
    t = primitive(c, TYPE_ANY);
    break;
  case N_UNDEFINED:
    t = frontend_undefined(c->frontend);
    break;
  case N_NAME:
    n->type = NULL;
    /* Inference diagnoses unbound this, including through an arrow. A
     * lowered class receiver or private field can already have a symbol,
     * and a namespace receiver is diagnosed only by the checker. */
    if ((c->implicit_this && private_access(n)) ||
        (((c->implicit_this && n->symbol) || (n->flags & F_NAMESPACE)) &&
         !strcmp(n->text, "this"))) {
      source_diagnostic(
          n->source, n->start,
          "TS2683: 'this' implicitly has type 'any' without an annotation.");
      t = primitive(c, TYPE_ANY);
      break;
    }
    if (!n->symbol && !c->external_module && !strcmp(n->text, "this") &&
        !frontend_javascript_source(n->source)) {
      script_receiver(c, n);
    }
    t = frontend_infer(c->frontend, c->scope, n);
    t = check_var_read(c, n, t);
    t = array_read(c, n, NULL, t);
    break;
  case N_FUNCTION:
    t = function(c, n, expected);
    break;
  case N_ARRAY: {
    if (n->b) {
      t = frontend_template_strings(c->frontend);
      break;
    }
    int union_context = expected && expected->kind == TYPE_UNION;
    expected = strip_nullish(c->frontend, expected);
    /* A union of tuples supplies a union of contextual types at each
     * position. Check correlations on the complete source tuple. */
    int tuple_union =
        expected && expected->kind == TYPE_UNION && tuple_alternatives(expected);
    if (expected && expected->kind == TYPE_UNION && !tuple_union) {
      if (expected->element->kind == ZX_ARRAY && expected->result->kind != ZX_ARRAY) {
        expected = expected->element;
      } else if (expected->result->kind == ZX_ARRAY &&
                 expected->element->kind != ZX_ARRAY) {
        expected = expected->result;
      }
    }
    Type *element = expected && expected->kind == ZX_ARRAY ? expected->element
                    : expected && expected->kind == ZX_OBJECT
                        ? frontend_iteration_element(c->frontend, expected)
                        : NULL,
         *inferred = NULL;
    if (!element && expected && expected->kind == ZX_OBJECT) {
      element = expected->number_index;
    }
    int contextual_tuple =
        element && expected->syntax && expected->syntax->kind == N_TYPE_TUPLE;
    Node *position = contextual_tuple ? expected->syntax->items : NULL;
    int invalid_position = 0;
    /* A structural target declaring position zero also provides a tuple
     * context. Sparse later properties supply only their own element type. */
    int positional = 0;
    if (expected && expected->kind == ZX_OBJECT) {
      for (Symbol *p = expected->properties; p; p = p->next) {
        if (!strcmp(p->name, "0")) {
          positional = 1;
          break;
        }
      }
    }
    int spread_context = 0;
    if (!union_context && expected && (expected->kind == ZX_ARRAY || positional)) {
      for (Node *item = n->items; item; item = item->next) {
        spread_context |= !!(item->flags & F_SPREAD);
      }
    }
    size_t offset = 0;
    Node *tuple = contextual_tuple || tuple_union || positional || c->const_context ||
                          spread_context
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
          source_error(item->source, item->a->start,
                       "TS2488: spread requires an iterable");
        }
        if (spread_context) {
          if (spread->kind == ZX_ARRAY && spread->syntax &&
              spread->syntax->kind == N_TYPE_TUPLE) {
            for (Node *slot = spread->syntax->items; slot; slot = slot->next) {
              *tail = source_node(item->source, slot->kind, item->start);
              (*tail)->flags = slot->flags;
              (*tail)->type = slot->type;
              tail = &(*tail)->next;
              position = position ? position->next : NULL;
              offset++;
            }
          } else {
            *tail = source_node(item->source, N_TYPE_TUPLE_ITEM, item->start);
            (*tail)->flags = F_REST;
            (*tail)->type = item_element;
            tail = &(*tail)->next;
            position = NULL;
          }
          continue;
        }
        require_type(item, item_element, element);
        inferred = check_union(c->frontend, inferred, widen(item_element));
        position = tuple = NULL;
        continue;
      }
      Type *target = position                    ? position->type
                     : tuple && contextual_tuple ? expected->result
                                                 : element;
      if (tuple && tuple_union) {
        target = frontend_index_type(c->frontend, expected, offset++);
      } else if (tuple && positional) {
        char key[32];
        snprintf(key, sizeof key, "%zu", offset++);
        target = check_context_property(c->frontend, expected, key);
      }
      /* Indexing a union containing a fixed tuple gives undefined beyond
       * its end. Diagnose incompatible extras at the element itself. */
      int excess = union_context && tuple && contextual_tuple && !target;
      if (excess) {
        target = frontend_undefined(c->frontend);
      }
      Type *value = check_expression(c, item, target);
      /* A non-union rest is checked against the entire tuple. It has no
       * separate fixed property for an element diagnostic. */
      int rest = !union_context && tuple && contextual_tuple && expected->rest &&
                 (!position ||
                  (position->kind == N_TYPE_TUPLE_ITEM && (position->flags & F_REST)));
      if (!rest && !spread_context) {
        require_type(n->flags & F_GENERATOR ? n : item, value, target);
      }
      int invalid =
          !spread_context && tuple && target && !check_assignable(value, target, 0);
      if (excess && invalid) {
        continue;
      }
      if (tuple) {
        *tail = source_node(n->source, N_TYPE_NAME, item->start);
        /* An invalid member already has its own diagnostic. Preserve the
         * position for length checking without cascading to the whole tuple. */
        invalid_position |= invalid && !rest;
        (*tail)->type = invalid && invalid_position              ? target
                        : target && target->kind == TYPE_UNKNOWN ? widen(value)
                                                                 : value;
        tail = &(*tail)->next;
        position = position ? position->next : NULL;
      }
      inferred =
          check_union(c->frontend, inferred,
                      c->const_context || const_assertion(item) ? value : widen(value));
    }
    if (tuple) {
      t = spread_context ? spread_result(c, n, tuple, expected)
                         : frontend_type(c->frontend, c->scope, tuple);
      break;
    }
    t = primitive(c, ZX_ARRAY);
    t->element = element ? element : inferred ? inferred : primitive(c, TYPE_ANY);
    break;
  }
  case N_OBJECT: {
    int context_only = expected && expected == c->context_only;
    Node *excess = NULL;
    int conflict = 0;
    int has_spread = 0;
    for (Node *entry = n->items; entry; entry = entry->next) {
      has_spread |= !!(entry->flags & F_SPREAD);
    }
    Type *context = literal_context(c, n, expected);
    t = primitive(c, ZX_OBJECT);
    if (!n->items) {
      t->syntax = n;
    }
    for (Node *p = n->items; p; p = p->next) {
      if (p->flags & F_SPREAD) {
        // Object literals in a spread still receive contextual field types.
        // Extra keys are allowed and the final object determines which fields
        // are required, since later properties may override the spread.
        Check source = *c;
        source.context_only = context;
        Type *spread = check_expression(&source, p->a, context);
        if (spread->kind == TYPE_ANY && p->a->kind == N_NAME && p->a->symbol &&
            p->a->symbol->declaration && p->a->symbol->declaration->annotation &&
            check_tracks_assignment(p->a->symbol->declaration)) {
          spread = frontend_symbol_type(c->frontend, p->a->symbol);
        }
        c->flow = source.flow;
        if (frontend_kind(spread) != ZX_OBJECT) {
          p->flags |= F_OPTIONAL;
        }
        t = check_object_spread(c, n, p, t, spread);
        continue;
      }
      if (p->b) {
        Type *key = p->flags & F_METHOD_NAME ? check_member_name(c, p->b, NULL)
                                             : check_expression(c, p->b, NULL);
        if (p->b->kind == N_BINARY && !strcmp(p->b->text, ",") &&
            !(p->b->flags & F_ARROW)) {
          source_range_diagnostic(
              p->source, p->b->start, p->end,
              "TS1171: A comma expression is not allowed in a computed property name.");
        }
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
                check_object_property(c, t, prop);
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
                !target && !context->library_name && !context_only) {
              source_diagnostic(p->source, p->start,
                                "TS2353: Unknown property %s in object literal.", name);
            }
            Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
            prop->name = name;
            prop->declaration = p;
            prop->type = value;
            check_object_property(c, t, prop);
          }
          add_computed_property(c, t, name ? NULL : key, value,
                                frontend_disposal_key(p->b));
          continue;
        }
      }
      Type *target = check_context_property(c->frontend, context, p->text);
      if (!context_only && !excess && excess_field(context, target)) {
        excess = p;
      }
      /* A WebIDL dictionary can contain callbacks, just like an interface. */
      if (!target && context && context->kind == TYPE_ANY && context->name &&
          !strcmp(context->name, "WebIDL")) {
        target = context;
      }
      if (context && context->kind == ZX_OBJECT && context->receiver &&
          p->a->kind == N_FUNCTION && !(p->a->flags & F_ARROW) && target &&
          target->kind == ZX_FUNCTION) {
        Type *method = primitive(c, ZX_FUNCTION);
        *method = *target;
        method->receiver = context->receiver;
        method->implicit_receiver = 0;
        target = method;
      }
      if (context_only && p->a->kind == N_FUNCTION) {
        target = parameter_context(c, strip_nullish(c->frontend, target));
      }
      Type *value = check_expression(c, p->a, target);
      if (!context_only && !has_spread && target &&
          !check_assignable(value, target, 0)) {
        conflict = 1;
        if (value->constructor && context && context->element && !context->properties &&
            target->kind == ZX_OBJECT && target->properties) {
          Type statics = *value;
          statics.kind = ZX_OBJECT;
          if (!check_missing_properties(p->a, &statics, target)) {
            require_type(p, value, target);
          }
        } else {
          require_initializer(c, p, p->a, value, target);
        }
      }
      Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
      prop->name = p->text;
      prop->type =
          target || c->const_context || const_assertion(p->a) ? value : widen(value);
      check_object_property(c, t, prop);
    }
    /* A later spread can replace an explicit field. Validate only the
     * surviving initializer after all spread shapes have been checked. */
    if (!context_only && has_spread) {
      for (Node *entry = n->items; entry; entry = entry->next) {
        if (!(entry->flags & F_SPREAD) && (!entry->b || entry->b->kind == N_STRING) &&
            !check_object_overwritten(c->frontend, entry)) {
          Type *field = check_context_property(c->frontend, context, entry->text);
          if (field && !check_assignable(entry->a->type, field, 0)) {
            conflict = 1;
            require_initializer(c, entry, entry->a, entry->a->type, field);
          }
        }
      }
    }
    /* Incompatible known fields take precedence over excess keys. Finish
     * checking the literal so later reads see its actual properties. */
    if (excess && !conflict) {
      source_diagnostic(excess->source, excess->start,
                        "TS2353: unknown property %s in object literal", excess->text);
    }
    break;
  }
  case N_GET: {
    /* A namespace's exported variables are available inside its body
     * before the synthesized export object has been constructed. */
    Node *owner =
        n->a->kind == N_NAME && n->a->symbol ? n->a->symbol->declaration : NULL;
    if (owner && (owner->flags & F_NAMESPACE) && owner->kind == N_BIND && owner->b &&
        owner->b->kind == N_CALL) {
      Node *factory = owner->b->a;
      Symbol *local = frontend_find(c->scope, n->text, 0);
      Node *decl = local ? local->declaration : NULL;
      if (decl && decl->kind == N_BIND && (decl->flags & F_EXPORT) &&
          (local->scope->owner == factory || local->scope->owner == factory->a)) {
        Scope *scope = c->scope;
        while (scope && scope != local->scope && scope != c->execution) {
          scope = scope->parent;
        }
        t = scope == local->scope && !decl->annotation && decl->b &&
                    n->start >= decl->b->start && n->start < decl->end
                ? circular_initializer(c, local)
                : frontend_symbol_type(c->frontend, local);
        break;
      }
    }
    if (n->flags & F_PRIVATE) {
      Type *receiver = check_part(c, n->a, NULL);
      if (receiver->kind == TYPE_UNKNOWN) {
        present_operand(c, n->a, n->a->start, receiver);
      }
      if (private_owner(receiver, n->text)) {
        source_diagnostic(
            n->source, n->name_start,
            "TS18013: Property '%s' is not accessible outside its declaring class.",
            n->text);
      } else if ((receiver->kind == TYPE_ANY || receiver->kind == TYPE_UNKNOWN) &&
                 !(n->flags & F_CLASS)) {
        source_diagnostic(
            n->source, n->name_start,
            "TS18016: Private identifiers are not allowed outside class bodies.");
      } else {
        source_diagnostic(n->source, n->name_start,
                          "TS2339: Property '%s' does not exist on this type.",
                          n->text);
      }
      t = primitive(c, TYPE_ANY);
      break;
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
    Node *saved = c->array_target;
    if (!strcmp(n->text, "length")) {
      c->array_target = n->a;
    }
    Type *object = check_part(c, n->a, NULL);
    c->array_target = saved;
    /* Synthetic lookups added while lowering a class have no source member. */
    int missing_global = n->name_start ? unknown_global(c, n->a, n->text) : 0;
    if (missing_global) {
      if (missing_global == 2) {
        source_diagnostic(n->source, n->name_start,
                          "TS2339: Property '%s' does not exist on typeof globalThis.",
                          n->text);
      } else {
        source_diagnostic(n->source, n->name_start,
                          "TS7017: Element implicitly has an 'any' type because type "
                          "'typeof globalThis' has no index signature.");
      }
      t = primitive(c, TYPE_ANY);
      break;
    }
    if (object->kind == TYPE_ANY) {
      Type *declared = declared_read(c, n->a, object);
      if (declared->kind == TYPE_UNION && n->a->kind == N_NAME &&
          (n->a->flags & F_UNASSIGNED_READ)) {
        object = declared;
      }
      Type *field = check_property(c->frontend, declared, n->text);
      if (field && field->kind == ZX_ARRAY) {
        t = field;
        break;
      }
    }
    int optional = (n->flags & F_OPTIONAL) != 0;
    if (optional) {
      object = strip_nullish(c->frontend, object);
    }
    check_function_member_read(c, n, object);
    t = property(c, n, object, n->text);
    break;
  }
  case N_INDEX: {
    Type *object = check_part(c, n->a, NULL), *key = check_expression(c, n->b, NULL);
    object = declared_read(c, n->a, object);
    if (well_known_symbol_access(n)) {
      t = primitive(c, TYPE_SYMBOL);
      break;
    }
    if (object->kind == TYPE_UNKNOWN && !object->syntax && !(n->flags & F_OPTIONAL) &&
        frontend_builtin(n->a) < 0) {
      source_diagnostic(n->source, n->start,
                        n->a->kind == N_NAME || n->a->kind == N_GET
                            ? "TS18046: The value is of type 'unknown'."
                            : "TS2571: Object is of type 'unknown'.");
      t = primitive(c, TYPE_ANY);
      break;
    }
    if (n->b->kind == N_STRING && unknown_global(c, n->a, n->b->text)) {
      source_diagnostic(n->source, n->start,
                        "TS7053: Element implicitly has an 'any' type because this key "
                        "cannot index 'typeof globalThis'.");
      t = primitive(c, TYPE_ANY);
      break;
    }
    int optional = (n->flags & F_OPTIONAL) != 0;
    /* A nullable generic receiver must be checked against its constraint.
     * Keep non-null generic pairs symbolic so the read still has type T[K]. */
    if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element &&
        nullish_parts(object->element)) {
      Type *bound = object->element;
      if (!optional) {
        present_operand(c, n->a, n->start, bound);
      }
      Type *present = strip_nullish(c->frontend, bound);
      if (!present) {
        t = primitive(c, TYPE_ANY);
        break;
      }
      Type *refined = primitive(c, object->kind);
      *refined = *object;
      refined->element = present;
      object = refined;
    }
    if (optional) {
      object = strip_nullish(c->frontend, object);
    }
    int kind = frontend_kind(object);
    if (kind == ZX_STRING || kind == ZX_ARRAY) {
      /* Numeric literal keys and their canonical string forms address the
       * same tuple slot. Keep the original index for source locations. */
      Node number = {.kind = N_NUMBER};
      Node *index = n->b;
      if (key->kind == TYPE_LITERAL &&
          (key->element->kind == ZX_NUMBER || key->element->kind == ZX_STRING)) {
        char *end;
        number.number = strtod(key->name, &end);
        char spelling[48];
        zx_format_number(number.number, spelling, sizeof spelling);
        if (key->element->kind == ZX_NUMBER ||
            (*key->name && !*end && !strcmp(key->name, spelling))) {
          index = &number;
        } else if ((t = check_property(c->frontend, object, key->name)) ||
                   (t = frontend_primitive_member(c->frontend, c->scope, object,
                                                  key->name))) {
          break;
        }
      }
      if (index->kind != N_NUMBER && !numeric_loop_key(index) &&
          !check_assignable(widen(key), primitive(c, ZX_NUMBER), 0)) {
        if (!frontend_property_key(key)) {
          source_diagnostic(n->source, n->b->start,
                            "TS2538: This type cannot be used as an index type.");
        } else {
          source_diagnostic(n->source, n->b->start,
                            "TS7015: index expression is not of type number");
        }
        t = primitive(c, TYPE_ANY);
        break;
      }
      if (kind == ZX_ARRAY && index->kind == N_NUMBER &&
          index->number == floor(index->number)) {
        if (index->number < 0 && object->syntax &&
            object->syntax->kind == N_TYPE_TUPLE) {
          source_diagnostic(
              n->source, n->b->start,
              "TS2514: A tuple type cannot be indexed with a negative value.");
          t = frontend_undefined(c->frontend);
          break;
        }
        if (missing_tuple_index(object, index->number)) {
          source_diagnostic(
              n->source, n->b->start,
              object->kind == TYPE_UNION
                  ? "TS2339: Property '%.0f' does not exist on this union."
                  : "TS2493: Tuple has no element at index %.0f.",
              index->number);
          t = frontend_undefined(c->frontend);
          break;
        }
      }
      t = kind == ZX_STRING ? primitive(c, ZX_STRING)
                            : frontend_tuple_member(c->frontend, object, index);
    } else if (n->b->kind == N_STRING) {
      if (check_index_signature(object, ZX_NUMBER) &&
          !check_index_signature(object, ZX_STRING) &&
          !check_property(c->frontend, object, n->b->text)) {
        source_diagnostic(n->source, n->b->start,
                          "TS7015: index expression is not of type number");
        t = primitive(c, TYPE_ANY);
      } else {
        t = property(c, n, object, n->b->text);
      }
    } else {
      /* An index signature cannot make an invalid key into a property key. */
      int dependent = key->syntax && (key->syntax->kind == N_TYPE_PARAMETER ||
                                      key->syntax->kind == N_TYPE_KEYOF);
      if (!dependent && !class_key_reference(n->b) && !frontend_property_key(key)) {
        source_diagnostic(n->source, n->b->start,
                          "TS2538: This type cannot be used as an index type.");
        t = primitive(c, TYPE_ANY);
        break;
      }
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
      if (!t && key->kind == TYPE_SYMBOL && check_index_signature(object, ZX_STRING)) {
        source_diagnostic(n->source, n->b->start,
                          "TS2538: This type cannot be used as an index type.");
      } else if (!t && check_index_signature(object, ZX_NUMBER) &&
                 !check_index_signature(object, ZX_STRING)) {
        source_diagnostic(n->source, n->b->start,
                          "TS7015: index expression is not of type number");
      } else if (!t && key->syntax && key->syntax->kind == N_TYPE_KEYOF) {
        source_diagnostic(n->source, n->start,
                          "TS2536: Type cannot be used to index this object.");
      } else if (!t && object->syntax && object->syntax->kind == N_OBJECT &&
                 key->kind == TYPE_LITERAL && key->element->kind == ZX_NUMBER) {
        source_diagnostic(n->source, n->start,
                          "TS2339: Property '%s' does not exist on this object.",
                          key->name);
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
    if ((n->flags & F_PRIVATE_RECEIVER) && n->items && n->items->type) {
      Type *receiver = n->items->type;
      if (receiver->kind == TYPE_UNKNOWN) {
        present_operand(c, n->items, n->items->start, receiver);
      } else if (receiver->kind == TYPE_NEVER) {
        source_diagnostic(n->source, n->name_start,
                          "TS2339: Property '%s' does not exist on type 'never'.",
                          n->text);
      } else {
        check_private_receiver(c, n, receiver);
      }
    }
    break;
  case N_NON_NULL:
    t = check_expression(c, n->a, expected);
    t = strip_nullish(c->frontend, t);
    if (!t) {
      t = primitive(c, TYPE_NEVER);
    }
    break;
  case N_CAST: {
    Type *target = frontend_type(c->frontend, c->scope, n->annotation);
    /* A lowered accessor literal still has contextual data fields. Keep
     * their literal types when the parameter requires a discriminant. */
    if (expected && n->a->kind == N_CALL && (n->a->flags & F_LITERAL_DESCRIPTOR) &&
        n->annotation->kind == N_TYPE_OBJECT) {
      for (Symbol *p = target->properties; p; p = p->next) {
        Node *init = p->declaration ? p->declaration->b : NULL;
        if (!init || (init->kind != N_STRING && init->kind != N_BOOL &&
                      init->kind != N_NUMBER)) {
          continue;
        }
        Type *want = check_context_property(c->frontend, expected, p->name);
        if (want && !check_assignable(p->type, want, 0)) {
          p->type = frontend_literal(c->frontend, init, frontend_kind(p->type));
        }
      }
    }
    int assertion = target->kind == TYPE_UNKNOWN && const_assertion(n);
    int previous_const = c->const_context;
    c->const_context = assertion;
    int async_value = (n->flags & F_ASYNC) && !strcmp(n->text, "satisfies");
    Type *context = target;
    if (async_value && n->a->kind == N_CALL &&
        frontend_builtin(n->a->a) == ZX_BUILTIN_PROMISE_RESOLVE) {
      context = frontend_promise(c->frontend, target);
    }
    if (n->flags & F_GENERATOR) {
      context = target->kind == TYPE_ANY ? c->yield_context : target;
      if (c->yielded && n->a->kind == N_ARRAY) {
        context = NULL;
      }
    } else if (strcmp(n->text, "satisfies")) {
      context = (n->flags & F_ASSERTS) && n->a->kind == N_FUNCTION
                    ? parameter_context(c, target)
                    : NULL;
    }
    Type *value = check_expression(c, n->a, context);
    c->const_context = previous_const;
    /* The helper's slot annotation describes a statically known receiver.
     * Lookup on any stays dynamic. Unknown and never already report the
     * receiver error at the access itself. */
    if (n->a->kind == N_CALL && (n->a->flags & F_PRIVATE_RECEIVER) && n->a->items &&
        n->a->items->type &&
        (n->a->items->type->kind == TYPE_ANY ||
         n->a->items->type->kind == TYPE_UNKNOWN ||
         n->a->items->type->kind == TYPE_NEVER)) {
      t = primitive(c, TYPE_ANY);
      break;
    }
    if ((n->flags & F_GENERATOR) && !frontend_javascript_source(n->source)) {
      /* Validate the source of yield* before erasing its type for the
       * iterator protocol operations in the generated resume function. */
      Type *item = n->flags & F_ASYNC
                       ? frontend_async_iteration_element(c->frontend, value)
                       : frontend_iteration_element_at(c->frontend, value, n->a);
      if (!item) {
        source_diagnostic(n->source, n->a->start,
                          n->flags & F_ASYNC
                              ? "TS2504: yield* requires an async iterable."
                              : "TS2488: yield* requires an iterable.");
      } else if (c->yielded) {
        *c->yielded = check_union(c->frontend, *c->yielded, item);
      } else if (context && context->kind != ZX_ARRAY && context->result) {
        require_type(n->a, item, context->result);
      }
    }
    if (n->flags & F_GENERATOR) {
      /* The resume slot holds the operand and then its iterator. */
      t = primitive(c, TYPE_ANY);
    } else if (!strcmp(n->text, "satisfies")) {
      require_initializer(c, n, n->a,
                          async_value ? frontend_awaited(c->frontend, value) : value,
                          target);
      t = value;
    } else {
      if (!assertion && (n->flags & F_ASSERTS) && target->kind != TYPE_NEVER &&
          !operands_overlap(widen(value), target, 1, NULL)) {
        source_diagnostic(n->source, n->start,
                          "TS2352: Conversion may be a mistake because the types do "
                          "not sufficiently overlap.");
      }
      t = assertion ? value : target;
    }
    break;
  }
  case N_BINARY: {
    const char *op = n->text;
    if (!strcmp(op, ",")) {
      check_expression(c, n->a, NULL);
      if (unused_operand(n->a)) {
        source_range_diagnostic(
            n->source, n->start, n->name_start,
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
    if (assign && optional_target(n->a)) {
      check_expression(c, n->a, NULL);
      source_diagnostic(n->source, n->a->start,
                        n->flags & F_FOR_IN_WRITE
                            ? "TS2780: The left-hand side of a for-in statement may "
                              "not be an optional property access."
                        : n->flags & F_FOR_OF_WRITE
                            ? "TS2781: The left-hand side of a for-of statement may "
                              "not be an optional property access."
                            : "TS2779: The left-hand side of an assignment may not be "
                              "an optional property access.");
      t = check_expression(c, n->b, NULL);
      break;
    }
    if (assign && n->a->kind == N_NAME) {
      check_strict_write(c, n->a);
    }
    /* Direct writes can introduce properties on inferred empty objects and
     * locally declared functions. Annotated bindings keep their declared shape. */
    if (!strcmp(op, "=") && n->a->kind == N_GET && n->a->a->kind == N_NAME) {
      Symbol *receiver = frontend_resolve(n->a->a->symbol);
      Node *decl = receiver ? receiver->declaration : NULL;
      int empty_object = decl && decl->kind == N_BIND && !decl->annotation && decl->b &&
                         decl->b->kind == N_OBJECT && !decl->b->items;
      Node *function = decl && decl->kind == N_FUNCTION ? decl
                       : decl && decl->kind == N_BIND && !decl->annotation && decl->b &&
                               decl->b->kind == N_FUNCTION
                           ? decl->b
                           : NULL;
      int local_function = function && !(function->flags & (F_CLASS | F_AMBIENT)) &&
                           decl->source == n->source;
      if (empty_object || local_function) {
        Type *object = check_expression(c, n->a->a, NULL);
        Symbol *member = local_function ? function_member(c, object, n->a->text) : NULL;
        if (member && member->declaration->kind == N_BIND &&
            (member->declaration->flags & F_CONST)) {
          source_diagnostic(n->source, n->a->name_start,
                            "TS2540: Cannot assign to a read-only property.");
          n->a->type = member->type;
          t = check_expression(c, n->b, member->type);
          break;
        }
        if (member && member->declaration->kind == N_GET) {
          Type *value = check_expression(c, n->b, NULL);
          n->a->type = member->type;
          check_assign(c, n->a, widen(value));
          t = value;
          break;
        }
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
    if (!strcmp(op, "&&") || !strcmp(op, "||")) {
      check_truthiness(n->a, n->start);
    }
    Type *context = !strcmp(op, "||") || !strcmp(op, "??") ? expected : NULL;
    int write_index = !strcmp(op, "=") && n->a->kind == N_INDEX &&
                      n->a->b->kind != N_STRING && check_evolving_literal(n->a->a);
    Node *saved_target = c->array_target;
    if (write_index || (assign && (n->a->kind == N_GET || n->a->kind == N_INDEX) &&
                        n->a->a->kind == N_BINARY)) {
      c->array_target = n->a->a;
    }
    Type *a = write_var ? frontend_symbol_type(c->frontend, n->a->symbol)
                        : check_expression(c, n->a, context);
    c->array_target = saved_target;
    if (write_index && n->a->b->type && frontend_kind(n->a->b->type) != ZX_NUMBER) {
      /* A nonnumeric key does not contribute an element to the array. */
      Node *name = n->a->a;
      array_read(c, name, check_known(c, name), name->type);
    }
    if (write_var) {
      early_binding_access(c, n->a, NULL);
      n->a->type = a;
    }
    if (assign) {
      Type *read = a;
      if (n->a->kind == N_UNDEFINED) {
        t = check_expression(c, n->b, NULL);
        break;
      }
      if (n->a->kind == N_NAME) {
        Symbol *s = frontend_resolve(n->a->symbol);
        if (!s) {
          /* The left side has already reported an unresolved name. Do not
           * record an assignment for a binding that does not exist. */
          t = check_expression(c, n->b, NULL);
          if (strcmp(op, "=") && strncmp(op, "??", 2) && strncmp(op, "&&", 2) &&
              strncmp(op, "||", 2)) {
            t = arithmetic(c, n, read, t);
          }
          break;
        }
        if (immutable_binding(n->a, s)) {
          t = check_expression(c, n->b, NULL);
          break;
        }
        a = frontend_symbol_type(c->frontend, s);
      }
      if (n->a->kind == N_GET || n->a->kind == N_INDEX) {
        a = writable_member(c, n->a, a);
        if (!a) {
          t = check_expression(c, n->b, NULL);
          /* The readonly diagnostic concerns the write itself. The value
           * still narrows a compatible optional member on subsequent reads. */
          if (!strcmp(op, "=") && read->kind == TYPE_UNION &&
              check_assignable(t, read, 0)) {
            check_assign(c, n->a, assigned_union(c->frontend, read, t));
          }
          break;
        }
      }
      if ((n->flags & F_GENERATOR) && c->yield_context && c->yield_context->result) {
        if (c->yielded) {
          t = check_expression(c, n->b, c->yield_context->result);
          *c->yielded = check_union(c->frontend, *c->yielded, t);
          check_assign(c, n->a, t);
          break;
        }
        a = c->yield_context->result;
      }
      if (!strncmp(op, "??", 2) || !strncmp(op, "&&", 2) || !strncmp(op, "||", 2)) {
        Check branch = *c;
        if (op[0] != '?') {
          check_narrow(&branch, n->a, op[0] == '&');
        }
        Type *right = check_expression(&branch, n->b, a);
        require_type(n->a, right, a);
        Type *written = right;
        // Keep contextual element and field types when initializing an
        // empty collection. The left value may already have been narrowed.
        if (a->kind == ZX_ARRAY || a->kind == ZX_OBJECT) {
          right = a;
        } else if (a->kind == TYPE_UNION) {
          right = assigned_union(c->frontend, a, right);
        }
        t = frontend_logical(c->frontend, read, right, n);
        check_assign(c, n->a, t);
        if (op[0] == '&') {
          /* The expression includes the declared falsy alternatives, while
           * the binding keeps its control-flow narrowing after the write. */
          t = frontend_logical(c->frontend, a, assignment_value(c, n->b, written), n);
        }
        break;
      }
      if (strcmp(op, "=")) {
        Type *right = check_expression(c, n->b, NULL);
        if (read->kind == TYPE_ANY && a && n->a->kind == N_GET) {
          read = a;
        }
        t = arithmetic(c, n, declared_read(c, n->a, read), right);
        if (a && !(t->kind == ZX_NUMBER && frontend_kind(a) == ZX_NUMBER)) {
          require_type(n->a, t, a);
        }
        break;
      }
      /* A synthetic installation of a method belongs to its declaration.
       * Looking up this[key] may instead find another implementation, whose
       * inferred return type must not contextually type this method. */
      if ((n->flags & F_METHOD_INSTALL) && n->b->kind == N_FUNCTION) {
        a = frontend_infer(c->frontend, c->scope, n->b);
      } else if (n->annotation && n->annotation->type) {
        a = n->annotation->type;
      }
      Node *empty = write_var ? check_evolving_literal(n->a) : NULL;
      Type *context = empty ? NULL : a;
      if (context && context->kind == ZX_FUNCTION && n->b->kind == N_FUNCTION &&
          (n->b->flags & F_ORDINARY_FUNCTION) &&
          (!context->receiver || context->implicit_receiver) &&
          (n->a->kind == N_GET || n->a->kind == N_INDEX) && n->a->a->kind == N_GET &&
          !strcmp(n->a->a->text, "prototype") && n->a->a->type &&
          n->a->a->type->syntax && (n->a->a->type->syntax->flags & F_CLASS)) {
        /* A function installed on a class prototype receives the instance. */
        context = primitive(c, ZX_FUNCTION);
        *context = *a;
        context->receiver = n->a->a->type;
        context->implicit_receiver = 0;
      }
      t = check_expression(c, n->b, context);
      if (write_index &&
          (n->a->b->kind == N_NUMBER ||
           (n->a->b->type && frontend_kind(n->a->b->type) == ZX_NUMBER))) {
        add_array_element(c, n->a->a, t);
      }
      if ((n->flags & F_FOR_IN_WRITE) && a && !check_assignable(t, a, 0)) {
        source_diagnostic(n->source, n->a->start,
                          "TS2405: The left-hand side of a 'for...in' statement must "
                          "be of type 'string' or 'any'.");
      } else {
        /* Report a missing call on the function expression. Its result,
         * unlike the function itself, has the requested type. */
        Node *location = t->kind == ZX_FUNCTION && t->result && a &&
                                 a->kind != ZX_FUNCTION &&
                                 check_assignable(t->result, a, 0)
                             ? n->b
                             : n->a;
        Type *value = a && a->kind != ZX_FUNCTION &&
                              (n->b->flags & F_UNASSIGNED_READ) && n->b->symbol
                          ? frontend_symbol_type(c->frontend, n->b->symbol)
                          : t;
        /* The assignment span includes grouping parentheses. Binding errors
         * on an immutable name still refer to the name itself. */
        Node span = *location;
        if (location == n->a && n->start < location->start) {
          span.start = n->start;
        }
        /* A receiver-dependent field can hold only the current subtype,
         * even when the declared class happens to have the same shape. */
        if (a && a->kind == ZX_OBJECT && a->syntax && (a->syntax->flags & F_CLASS) &&
            value->kind != TYPE_ANY && value->kind != TYPE_NEVER &&
            !frontend_javascript_source(n->source) && check_receiver_value(n->a) &&
            !check_receiver_value(n->b)) {
          source_diagnostic(span.source, span.start,
                            "TS2322: Value is not assignable to type 'this'.");
        } else {
          require_initializer(c, &span, n->b, value, a);
        }
      }
      /* A successful write of a function to an optional callback establishes
         its declared signature. Keep the same type as the already-defined
         path so their join remains callable after lazy initialization. */
      if (a && a->kind == TYPE_UNION && t->kind == ZX_FUNCTION) {
        Type *present = strip_nullish(c->frontend, a);
        if (present && present->kind == ZX_FUNCTION) {
          a = present;
        }
      }
      /* An invalid write does not change the binding's declared type. In
       * particular, assigning U to T must not make the next read of T a U. */
      Type *known = a && ((a->syntax && (a->syntax->kind == N_TYPE_PARAMETER ||
                                         a->syntax->kind == N_TYPE_KEYOF)) ||
                          a->kind == TYPE_INDEXED || !check_assignable(t, a, 0))
                        ? a
                        : t;
      if (a && (a->kind == ZX_OBJECT || a->kind == ZX_ARRAY || a->kind == ZX_FUNCTION ||
                a->kind == TYPE_PROMISE)) {
        known = a;
      } else if (a && a->kind == TYPE_UNION && known != a) {
        known = assigned_union(c->frontend, a, t);
      }
      /* Only an unannotated binding evolves with each write. A write to
       * an explicit any also invalidates an earlier typeof narrowing. */
      if (a && a->kind == TYPE_ANY && n->a->kind == N_NAME && n->a->symbol &&
          n->a->symbol->declaration && n->a->symbol->declaration->annotation) {
        known = a;
      }
      if (empty && t->kind == ZX_ARRAY) {
        known = n->b->kind == N_ARRAY && !n->b->items ? array_flow(c, empty, NULL) : t;
      }
      if (a && a->kind == TYPE_INDEXED && n->a->kind == N_INDEX &&
          !check_assignable(t, a, 0)) {
        /* A rejected write through T[K] does not remove the readable
         * constraint of the property on the next access. */
        known = read;
      }
      /* A write through an unassigned receiver cannot establish a known
       * property value for subsequent reads of that receiver. */
      Node *base = n->a;
      while (base->kind == N_GET || base->kind == N_INDEX) {
        base = base->a;
      }
      if (!(base != n->a && base->kind == N_NAME &&
            (base->flags & F_UNASSIGNED_READ)) &&
          (n->a->kind != N_GET || (n->a->a->type && n->a->a->type->kind != TYPE_ANY)) &&
          ((n->a->kind != N_GET && n->a->kind != N_INDEX) ||
           !setter_parameter(n->a, n->a->a->type))) {
        check_assign(c, n->a, known);
      }
      t = assignment_value(c, n->b, t);
      break;
    }
    if (!strcmp(op, "&&") || !strcmp(op, "||") || !strcmp(op, "??")) {
      Check left = *c, branch = *c;
      Type *returned = frontend_logical_left(c->frontend, a, op);
      Type *continued = !strcmp(op, "&&")
                            ? frontend_logical_left(c->frontend, a, "||")
                            : short_circuit_type(c->frontend, a, !strcmp(op, "??"));
      if (returned) {
        check_remember(&left, n->a, returned);
      }
      if (strcmp(op, "??")) {
        check_void_condition(n->a, n->start, a);
        check_narrow(&branch, n->a, !strcmp(op, "&&"));
      }
      if (strcmp(op, "&&") && a->kind == TYPE_UNION) {
        check_remember(&branch, n->a,
                       short_circuit_type(c->frontend, a, !strcmp(op, "??")));
      }
      if (!context && strcmp(op, "&&") && n->b->kind == N_FUNCTION) {
        Type *declared = declared_read(c, n->a, a);
        context = strip_nullish(c->frontend, declared);
      }
      Narrow *entry = branch.flow;
      /* Only possible result values are checked against the assignment
       * target. Still check the right operand for its own errors. */
      Type *right_context = context ? context : expected;
      if (!continued && n->b->kind == N_OBJECT) {
        right_context = NULL;
      }
      Type *b = check_expression(&branch, n->b, right_context);
      t = !continued && returned ? returned : frontend_logical(c->frontend, a, b, n);
      /* Pure guards only narrow the right operand. Rejoining those facts
       * into the enclosing expression loses the original receiver type. */
      if (branch.flow == entry) {
        break;
      }
      if (!returned) {
        c->flow = branch.flow;
      } else if (!continued) {
        c->flow = left.flow;
      } else {
        check_join_flow(c, &left, &branch);
      }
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
    int ordered =
        !strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") || !strcmp(op, ">=");
    if (typed && !strcmp(op, "in")) {
      Type *key = present_operand(c, n->a, n->start, a);
      Type *object = present_operand(c, n->b, n->name_start, b);
      if (key && !property_key_operand(key)) {
        source_diagnostic(n->source, n->start,
                          "TS2322: The left operand of 'in' must be a property key.");
      }
      if (object && !object_operand(object)) {
        source_diagnostic(n->source, n->name_start,
                          "TS2322: The right operand of 'in' must be an object.");
      }
    } else if (typed && (equality || ordered)) {
      a = declared_read(c, n->a, a);
      b = declared_read(c, n->b, b);
      Type *left = equality ? a : present_operand(c, n->a, n->start, a);
      Type *right = equality ? b : present_operand(c, n->b, n->name_start, b);
      int null_test = equality && ((a->kind != TYPE_UNION && nullish_parts(a)) ||
                                   (b->kind != TYPE_UNION && nullish_parts(b)));
      if (ordered && (a->kind == TYPE_SYMBOL || b->kind == TYPE_SYMBOL)) {
        source_diagnostic(n->source, a->kind == TYPE_SYMBOL ? n->start : n->name_start,
                          "TS2469: a symbol cannot be used in an ordered comparison");
      } else if (!null_test && left && right &&
                 (!operands_overlap(left, right, equality, NULL) ||
                  (equality && (invalid_typeof_test(n->a, n->b) ||
                                invalid_typeof_test(n->b, n->a))))) {
        if (equality) {
          source_range_diagnostic(
              n->source, n->start, n->name_start,
              "TS2367: this comparison appears unintentional because the "
              "types have no overlap");
        } else {
          incompatible_operands(n);
        }
      }
    }
    if (!strcmp(op, "in") || !strcmp(op, "instanceof") || equality || ordered) {
      t = primitive(c, ZX_BOOLEAN);
    } else if (concatenation) {
      t = arithmetic(c, n, a, b);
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
    } else {
      t = arithmetic(c, n, a, b);
    }
    break;
  }
  case N_UNARY:
  case N_POSTFIX: {
    Node *operand = n->a;
    int member = operand->kind == N_GET || operand->kind == N_INDEX;
    /* A delete acts on the property when its receiver exists. Short-circuit
     * undefined belongs to a read of the chain, not to the property type. */
    Type *value = member && !strcmp(n->text, "delete")
                      ? check_part(c, operand, NULL)
                      : check_expression(c, operand, NULL);
    size_t at = n->name_start;
    if (!strcmp(n->text, "++") || !strcmp(n->text, "--")) {
      if (optional_target(operand)) {
        source_diagnostic(n->source, operand->start,
                          "TS2777: The operand of an increment or decrement operator "
                          "may not be an optional property access.");
        t = primitive(c, ZX_NUMBER);
        break;
      }
      Type *present = present_operand(c, operand, at, value);
      int immutable = 0;
      if (operand->kind == N_NAME) {
        check_strict_write(c, operand);
        immutable = immutable_binding(operand, frontend_resolve(operand->symbol));
      }
      if (global_this_operand(operand) ||
          (!immutable && present && !numeric_operand(c, present))) {
        source_diagnostic(
            n->source, at,
            "TS2356: An arithmetic operand must be a number, bigint, any or an enum.");
      } else if (!member && operand->kind != N_NAME && operand->kind != N_NON_NULL &&
                 operand->kind != N_CAST) {
        source_diagnostic(n->source, at,
                          "TS2357: The operand of an increment or decrement must be a "
                          "variable or a property access.");
      }
      if (member) {
        Type *object = check_expression(c, operand->a, NULL);
        check_field_write(c->frontend, operand, object);
        if (operand->kind == N_INDEX && operand->b->kind != N_STRING &&
            frontend_readonly_array(object)) {
          source_diagnostic(n->source, at, "TS2542: cannot write to a readonly array");
        }
      }
      t = present && present->kind == TYPE_BIGINT ? present : primitive(c, ZX_NUMBER);
    } else if (!strcmp(n->text, "delete")) {
      if (private_access(operand)) {
        if (value->kind != TYPE_ANY && value->kind != TYPE_UNKNOWN &&
            !check_assignable(frontend_undefined(c->frontend), value, 0)) {
          source_diagnostic(n->source, operand->start,
                            "TS2790: delete requires an optional property");
        }
        source_diagnostic(n->source, operand->start,
                          "TS18011: The operand of a 'delete' operator cannot be a "
                          "private identifier.");
      } else if (!member) {
        if (operand->kind == N_NAME && strcmp(operand->text, "this")) {
          source_diagnostic(
              n->source, operand->start,
              "TS1102: 'delete' cannot be called on an identifier in strict mode.");
        }
        source_diagnostic(n->source, operand->start,
                          "TS2703: expected a property access after delete");
      } else {
        Type *object = check_expression(c, operand->a, NULL);
        if (readonly_field(c->frontend, operand, object)) {
          source_diagnostic(n->source, operand->start,
                            "TS2704: Cannot delete a read-only property.");
        } else if ((operand->kind == N_GET || operand->b->kind == N_STRING) &&
                   value->kind != TYPE_ANY && value->kind != TYPE_UNKNOWN &&
                   !check_assignable(frontend_undefined(c->frontend), value, 0)) {
          source_diagnostic(n->source, operand->start,
                            "TS2790: delete requires an optional property");
        }
      }
      t = primitive(c, ZX_BOOLEAN);
    } else if (!strcmp(n->text, "!")) {
      check_truthiness(n->a, at);
      t = primitive(c, ZX_BOOLEAN);
    } else if (!strcmp(n->text, "void")) {
      t = frontend_undefined(c->frontend);
    } else if (!strcmp(n->text, "typeof")) {
      t = primitive(c, ZX_STRING);
    } else if (!present_operand(c, operand, at, value)) {
      t = primitive(c, ZX_NUMBER);
    } else if (value->kind == TYPE_SYMBOL) {
      source_diagnostic(n->source, at,
                        "TS2469: Operator '%s' cannot be applied to type 'symbol'.",
                        n->text);
      t = primitive(c, TYPE_ANY);
    } else if (contains_bigint(value)) {
      if (!strcmp(n->text, "+")) {
        source_diagnostic(n->source, at,
                          "TS2736: Unary '+' cannot be applied to a bigint.");
        t = primitive(c, ZX_NUMBER);
      } else {
        t = value;
      }
    } else if (n->a->kind == N_NUMBER && !strcmp(n->text, "-")) {
      Node negative = *n->a;
      negative.number = -negative.number;
      t = literal(c, &negative, ZX_NUMBER);
    } else if ((!strcmp(n->text, "+") || !strcmp(n->text, "-") ||
                !strcmp(n->text, "~")) &&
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
    check_truthiness(n->a, n->name_start);
    Type *test = check_expression(c, n->a, NULL);
    check_void_condition(n->a, n->name_start, test);
    check_callable_condition(n, test);
    Check yes = *c, no = *c;
    int condition = boolean_condition(n->a);
    yes.unreachable |= condition < 0;
    no.unreachable |= condition > 0;
    check_narrow(&yes, n->a, 1);
    check_narrow(&no, n->a, 0);
    if (n->b->kind == N_FUNCTION && n->c->kind == N_FUNCTION) {
      expected = parameter_context(c, expected);
    }
    Type *a = check_expression(&yes, n->b, expected),
         *b = check_expression(&no, n->c, expected);
    if (condition) {
      check_join_assignments(c, c->flow, condition > 0 ? &yes : &no, c->flow, NULL);
    } else {
      check_join_assignments(c, c->flow, &yes, c->flow, &no);
    }
    // As in TypeScript, a union with a dynamic branch is itself dynamic,
    // matching frontend_logical. `cond ? [] : untyped()` is any, not never[] | any.
    if (a->kind == TYPE_ANY || b->kind == TYPE_ANY) {
      t = a->kind == TYPE_ANY ? a : b;
    } else if (n->b->kind == N_ARRAY && !n->b->items && !n->b->b &&
               b->kind == ZX_ARRAY && !b->syntax && !b->readonly_array) {
      // Match array literal inference in frontend_infer. A bare empty branch
      // contributes no elements to the other branch's mutable array type.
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
    if (!c->in_async && !(n->flags & F_STATIC_BLOCK)) {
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
    check_assign(c, target, frontend_symbol_type(c->frontend, target->symbol));
    return;
  }
  for (Node *item = target->items; item; item = item->next) {
    if (item->kind != N_EMPTY) {
      remember_iteration(c, item->a);
    }
  }
}

static void check_redeclaration(Check *, Node *, Type *, Type *);

void check_iteration(Check *c, Node *n) {
  if (!n->a->items) {
    if (n->kind == N_FOR_OF && n->c) {
      check_expression(c, n->c, NULL);
      source_diagnostic(n->source, n->c->start,
                        "TS2487: The left-hand side of a 'for...of' statement must be "
                        "a variable or a property access.");
      check_expression(c, n->b, NULL);
    } else if (n->kind == N_FOR_IN) {
      if (n->c) {
        Type *target = check_expression(c, n->c, NULL);
        int valid_type = target->kind == TYPE_ANY || frontend_kind(target) == ZX_STRING;
        if (global_this_operand(n->c)) {
          valid_type = 0;
        }
        source_diagnostic(n->source, n->c->start,
                          valid_type
                              ? "TS2406: The left-hand side of a 'for...in' statement "
                                "must be a variable or a property access."
                              : "TS2405: The left-hand side of a 'for...in' statement "
                                "must be of type 'string' or 'any'.");
      }
      check_expression(c, n->b, NULL);
    }
    return;
  }
  /* A block-scoped loop variable is in its temporal dead zone while
   * computing the iterable, even when it shadows an outer binding. */
  Node *binding = n->a->items->a;
  Symbol *pending = binding && binding->kind == N_NAME && binding->symbol &&
                            binding->symbol->declaration == n->a->items &&
                            (!(n->a->flags & F_VAR) || !n->a->items->annotation)
                        ? binding->symbol
                        : NULL;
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
    if (source->syntax && source->syntax->kind == N_TYPE_PARAMETER) {
      /* for-in produces the string component of keyof T. */
      value->syntax = source_node(n->source, N_TYPE_KEYOF, n->start);
      value->syntax->a = source_node(n->source, N_TYPE_NAME, n->b->start);
      value->syntax->a->type = source;
    }
    if (!(source->syntax && source->syntax->kind == N_TYPE_PARAMETER) &&
        source->kind != TYPE_ANY && source->kind != TYPE_NON_PRIMITIVE &&
        kind != ZX_OBJECT && kind != ZX_ARRAY && kind != ZX_FUNCTION) {
      size_t start = n->b->kind == N_CONDITIONAL ? n->b->name_start : n->b->start;
      source_range_diagnostic(n->source, start, n->b->start,
                              "TS2407: for-in requires an object or array");
    }
    /* The loop body cannot run for a nullish receiver. The initial
     * read still diagnoses an unassigned variable, as does a later read
     * outside the loop (which may have had no iterations). */
    if (n->b->kind == N_NAME && n->b->symbol && for_in_target(n) == binding) {
      Type *declared = declared_read(c, n->b, source);
      check_assign(c, n->b, strip_nullish(c->frontend, declared));
    }
    if (n->a->items->a->kind != N_NAME) {
      source_diagnostic(n->source, binding->start,
                        "TS2491: for-in does not allow a destructuring pattern");
    }
  } else if (n->flags & F_ASYNC) {
    if (!c->in_async && !(n->flags & F_STATIC_BLOCK)) {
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
  } else if (!(value = frontend_iteration_element_at(c->frontend, source, n->b))) {
    source_diagnostic(n->source, n->b->start, "TS2488: for-of requires an iterable");
    value = primitive(c, TYPE_ANY);
  }
  Node *target = n->a->items->a;
  if ((n->a->flags & F_VAR) && target->kind == N_NAME &&
      target->symbol->declaration != n->a->items) {
    check_redeclaration(c, n->a->items,
                        frontend_symbol_type(c->frontend, target->symbol), value);
  } else {
    check_pattern(c, target, value, 0);
  }
  /* The parser reports multiple declarations in a loop head. Each binding
   * still takes its type from the iterable and checks its own key reads. */
  for (Node *extra = n->a->items->next; extra; extra = extra->next) {
    if (extra->b) {
      check_expression(c, extra->b, NULL);
    }
    check_pattern(c, extra->a, value, 0);
  }
  if (n->a->flags & F_VAR) {
    // The loop may execute zero times. Its body always has an element.
    remember_iteration(c, target);
  }
}

/* String concatenation can be a constant enum expression even where the
 * ordinary expression checker widens its result to string. */
static int enum_constant(Node *n) {
  if (n->kind == N_BINARY && !strcmp(n->text, "+")) {
    return enum_constant(n->a) && enum_constant(n->b);
  }
  return n->type && n->type->kind == TYPE_LITERAL &&
         (frontend_kind(n->type) == ZX_STRING || frontend_kind(n->type) == ZX_NUMBER);
}

/* A typeof query needs the binding's type now, including when it is a
 * generic argument. Members and signatures establish an object identity
 * first and can refer to that object recursively. */
typedef struct QueryPath {
  const struct QueryPath *outer;
  Symbol *symbol;
} QueryPath;

static Node *binding_annotation(Node *decl) {
  if (decl->annotation) {
    return decl->annotation;
  }
  return decl->b && decl->b->kind == N_CAST ? decl->b->annotation : NULL;
}

static int circular_query(Node *type, Scope *scope, Symbol *root,
                          const QueryPath *path) {
  if (!type) {
    return 0;
  }
  if (type->kind == N_TYPE_QUERY && !type->a) {
    Symbol *s = frontend_find(scope, type->text, 0);
    if (!s || !s->declaration || s->declaration->kind != N_BIND) {
      return 0;
    }
    if (s == root) {
      return 1;
    }
    for (const QueryPath *p = path; p; p = p->outer) {
      if (s == p->symbol) {
        return 0;
      }
    }
    QueryPath next = {path, s};
    return circular_query(binding_annotation(s->declaration), s->scope, root, &next);
  }
  if (type->kind == N_TYPE_ARRAY || type->kind == N_TYPE_UNION) {
    return circular_query(type->a, scope, root, path) ||
           circular_query(type->b, scope, root, path);
  }
  if (type->kind == N_TYPE_NAME && !type->items) {
    Symbol *s = frontend_resolve(frontend_find(scope, type->text, 1));
    Node *alias = s ? s->declaration : NULL;
    if (alias && alias->kind == N_TYPE && alias->annotation &&
        alias->annotation->kind == N_TYPE_QUERY && !alias->type_parameters) {
      for (const QueryPath *p = path; p; p = p->outer) {
        if (p->symbol == s) {
          return 0;
        }
      }
      QueryPath next = {path, s};
      if (circular_query(alias->annotation, s->scope, root, &next)) {
        source_diagnostic(alias->source, alias->name_start,
                          "TS2456: Type alias '%s' circularly references itself.",
                          s->name);
        return 1;
      }
    }
  }
  if (type->kind == N_TYPE_NAME || type->kind == N_TYPE_TUPLE) {
    for (Node *item = type->items; item; item = item->next) {
      if (circular_query(item, scope, root, path)) {
        return 1;
      }
    }
  }
  return 0;
}

/* Repeated declarations compare the constituents of a union. Mutual
 * assignability of the whole union would lose a subtype in Base | Derived.
 * Numeric and string literals, on the other hand, are absorbed by their
 * primitive, and boolean contributes both possible literals. */
typedef struct DeclarationMember {
  Type *type;
  struct DeclarationMember *next;
} DeclarationMember;

static int same_declaration_type(Check *, Type *, Type *, unsigned);

static int declaration_template(Type *type) {
  return type->syntax && type->syntax->kind == N_TYPE_TEMPLATE;
}

static int declaration_includes(Type *wide, Type *narrow) {
  if (narrow->kind == TYPE_LITERAL && narrow->element->kind == wide->kind) {
    return !declaration_template(wide) || check_assignable(narrow, wide, 0);
  }
  return wide->kind == ZX_STRING && !declaration_template(wide) &&
         declaration_template(narrow);
}

static void declaration_members(Check *c, Type *type, DeclarationMember **members,
                                unsigned depth) {
  if (type->kind == TYPE_UNION) {
    declaration_members(c, type->element, members, depth);
    declaration_members(c, type->result, members, depth);
    return;
  }
  if (type->kind == ZX_BOOLEAN) {
    for (int i = 0; i < 2; i++) {
      Type *value = primitive(c, TYPE_LITERAL);
      value->element = type;
      value->name = i ? "true" : "false";
      declaration_members(c, value, members, depth);
    }
    return;
  }
  DeclarationMember **slot = members;
  while (*slot) {
    Type *prior = (*slot)->type;
    if (prior == type || prior->kind == TYPE_ANY ||
        (prior->kind == TYPE_UNKNOWN && !prior->syntax && type->kind != TYPE_ANY) ||
        (prior->kind == type->kind &&
         (prior->kind <= ZX_STRING || prior->kind == ZX_NULL ||
          prior->kind == ZX_ARRAY) &&
         same_declaration_type(c, prior, type, depth + 1)) ||
        declaration_includes(prior, type) ||
        (type->kind == TYPE_LITERAL && prior->kind == TYPE_LITERAL &&
         type->element->kind == prior->element->kind && type->result == prior->result &&
         !strcmp(type->name, prior->name))) {
      return;
    }
    if (type->kind == TYPE_ANY || (type->kind == TYPE_UNKNOWN && !type->syntax) ||
        declaration_includes(type, prior)) {
      *slot = (*slot)->next;
    } else {
      slot = &(*slot)->next;
    }
  }
  DeclarationMember *member = source_alloc(&c->frontend->arena, sizeof *member);
  *member = (DeclarationMember){type, *members};
  *members = member;
}

static int same_declaration_type(Check *c, Type *left, Type *right, unsigned depth) {
  if (left == right) {
    return 1;
  }
  if (depth > 64) {
    return check_assignable(left, right, 0) && check_assignable(right, left, 0);
  }
  if (left->kind != TYPE_UNION && right->kind != TYPE_UNION) {
    if (left->kind == TYPE_ANY || right->kind == TYPE_ANY) {
      return left->kind == right->kind;
    }
    if (left->kind == ZX_ARRAY && right->kind == ZX_ARRAY && left->element &&
        right->element && !(left->syntax && left->syntax->kind == N_TYPE_TUPLE) &&
        !(right->syntax && right->syntax->kind == N_TYPE_TUPLE)) {
      return left->readonly_array == right->readonly_array &&
             same_declaration_type(c, left->element, right->element, depth + 1);
    }
    return check_assignable(left, right, 0) && check_assignable(right, left, 0);
  }
  DeclarationMember *a = NULL, *b = NULL;
  declaration_members(c, left, &a, depth);
  declaration_members(c, right, &b, depth);
  for (; a; a = a->next) {
    DeclarationMember **slot = &b;
    while (*slot) {
      Type *type = (*slot)->type;
      if (type->kind == a->type->kind &&
          same_declaration_type(c, a->type, type, depth + 1)) {
        break;
      }
      slot = &(*slot)->next;
    }
    if (!*slot) {
      return 0;
    }
    *slot = (*slot)->next;
  }
  return !b;
}

/* for-in infers Extract<keyof T, string> for a type parameter or the
 * polymorphic instance receiver. Retain the operand identity when comparing
 * declarations, even though the loop body uses its string constraint. */
static Node *declaration_key(Node *decl) {
  Node *loop = decl->scope ? decl->scope->owner : NULL;
  if (loop && loop->kind == N_FOR_IN && loop->a->items == decl) {
    Node *source = loop->b;
    Type *type = source->type;
    if (type && type->syntax && type->syntax->kind == N_TYPE_PARAMETER) {
      return type->syntax;
    }
    if (type && type->kind == ZX_OBJECT && type->syntax &&
        (type->syntax->flags & F_CLASS)) {
      for (unsigned i = 0; source && source->kind == N_NAME && source->symbol && i < 64;
           i++) {
        Node *binding = source->symbol->declaration;
        if (!binding || binding->kind != N_BIND || binding->annotation) {
          break;
        }
        if (!strcmp(source->text, "this")) {
          return type->syntax;
        }
        source = binding->b;
      }
    }
  }
  Node *name = decl->annotation;
  if (name && name->kind == N_TYPE_NAME && !strcmp(name->text, "Extract") &&
      name->items && name->items->kind == N_TYPE_KEYOF && name->items->next &&
      name->items->next->type && name->items->next->type->kind == ZX_STRING) {
    Type *operand = name->items->a->type;
    if (operand && operand->syntax && operand->syntax->kind == N_TYPE_PARAMETER) {
      return operand->syntax;
    }
  }
  return NULL;
}

/* Nested empty arrays have no element candidates. When a sibling supplies
 * an array type, it determines the element type of the containing literal. */
static Type *declaration_array(Check *c, Node *expr, Type *type) {
  if (!expr || expr->kind != N_ARRAY || type->kind != ZX_ARRAY || type->syntax) {
    return type;
  }
  Type *elements = NULL;
  int changed = 0;
  for (Node *item = expr->items; item; item = item->next) {
    if (!item->type || item->type->kind != ZX_ARRAY || item->flags & F_SPREAD) {
      return type;
    }
    if (item->kind == N_ARRAY && !item->items && !item->b) {
      changed = 1;
      continue;
    }
    Type *value = declaration_array(c, item, item->type);
    changed |= value != item->type;
    elements = check_union(c->frontend, elements, value);
  }
  if (!changed || !elements) {
    return type;
  }
  Type *array = primitive(c, ZX_ARRAY);
  array->element = elements;
  return array;
}

static void check_redeclaration(Check *c, Node *n, Type *previous, Type *next) {
  Node *first = n->a->symbol->declaration;
  if (!first->annotation) {
    previous = declaration_array(c, first->b, previous);
  }
  if (!n->annotation) {
    next = declaration_array(c, n->b, next);
  }
  /* Inference can join multiple anonymous expressions with the same
   * shape, or yield any while recovering an invalid initializer. Explicit
   * types, class alternatives and array elements retain their identity. */
  int exact = (first->annotation && n->annotation) ||
              (previous->kind == TYPE_ANY &&
               (first->annotation || !first->b || previous->syntax == first)) ||
              (next->kind == TYPE_ANY && (n->annotation || !n->b)) ||
              (previous->kind == ZX_ARRAY && next->kind == ZX_ARRAY) ||
              (previous->kind == ZX_OBJECT && previous->syntax &&
               (previous->syntax->flags & F_CLASS) && next->kind == TYPE_UNION) ||
              (next->kind == ZX_OBJECT && next->syntax &&
               (next->syntax->flags & F_CLASS) && previous->kind == TYPE_UNION);
  int identical = exact ? same_declaration_type(c, next, previous, 0)
                        : check_assignable(next, previous, 0) &&
                              check_assignable(previous, next, 0);
  if (!identical || declaration_key(first) != declaration_key(n) ||
      (next->kind == ZX_FUNCTION && previous->kind == ZX_FUNCTION &&
       next->arity != previous->arity)) {
    source_diagnostic(
        n->source, n->a->start,
        "TS2403: subsequent variable declarations must have the same type");
  }
}

void check_binding(Check *c, Node *n) {
  size_t before = c->frontend->arena.diagnostic_count;
  if (n->a->kind == N_NAME && n->a->symbol && n->a->symbol->declaration == n &&
      circular_query(binding_annotation(n), c->scope, n->a->symbol, NULL)) {
    source_diagnostic(
        n->source, n->a->start,
        n->annotation
            ? "TS2502: '%s' is referenced in its own type annotation."
            : "TS7022: '%s' is referenced in its own initializer and needs a type.",
        n->a->text);
    binding_annotation(n)->type = n->a->symbol->type = primitive(c, TYPE_ANY);
  }
  Type *declared =
           n->annotation ? frontend_type(c->frontend, c->scope, n->annotation) : NULL,
       *value = class_key_reference(n->a) ? check_member_name(c, n->b, declared)
                                          : check_expression(c, n->b, declared);
  if ((n->flags & F_AMBIENT) && (n->flags & F_TEMPLATE) && !n->b &&
      n->a->kind == N_NAME && n->annotation && n->annotation->kind == N_TYPE_FUNCTION) {
    /* Each declaration contributes a signature, rather than assigning over
     * the callable type collected from all declarations of this symbol. */
    frontend_symbol_type(c->frontend, n->a->symbol);
    return;
  }
  if (n->flags & F_CONST_ENUM_INITIALIZER) {
    double number;
    if (source_enum_number(n->b, &number) && !isfinite(number)) {
      source_diagnostic(
          n->source, n->b->start,
          isnan(number)
              ? "TS2478: 'const' enum member initializer was evaluated to NaN."
              : "TS2477: 'const' enum member initializer was evaluated to a non-finite "
                "value.");
    }
  }
  if ((n->flags & F_ENUM_INITIALIZER) &&
      !(frontend_kind(value) == ZX_STRING && enum_constant(n->b)) &&
      !check_assignable(value, primitive(c, ZX_NUMBER), 0)) {
    source_diagnostic(n->source, n->b->start,
                      "TS18033: Computed enum member value must be a number.");
    /* Avoid a second diagnostic on the generated reverse mapping. */
    value = primitive(c, ZX_NUMBER);
  }
  if (!declared && !n->b && (n->flags & F_AMBIENT) && n->a->kind == N_NAME) {
    source_diagnostic(n->source, n->a->start,
                      "TS7005: Variable '%s' implicitly has an 'any' type.",
                      n->a->text);
  }
  if (!declared && !n->b && n->a->kind != N_NAME &&
      (n->a->kind == N_ARRAY || n->a->kind == N_OBJECT)) {
    frontend_implicit_bindings(n->a);
    check_pattern(c, n->a, primitive(c, TYPE_ANY), 0);
    return;
  }
  /* A fresh Symbol() acquires the identity of the const declaration.
   * Assigning a previously created symbol must retain its original identity. */
  if (declared && declared->kind == TYPE_SYMBOL && declared->syntax == n->annotation &&
      (n->flags & F_CONST) && n->b && n->b->kind == N_CALL &&
      frontend_builtin(n->b->a) == ZX_BUILTIN_SYMBOL) {
    value = n->b->type = declared;
  }
  if (n->b) {
    /* Contextual object members report mismatches at their own keys. */
    int invalid_empty_pattern =
        n->a->kind == N_OBJECT && !n->a->items && declared &&
        (declared->kind == ZX_VOID || declared->kind == ZX_NULL);
    if (!invalid_empty_pattern && (n->a->kind == N_NAME || n->b->kind != N_OBJECT ||
                                   before == c->frontend->arena.diagnostic_count)) {
      require_initializer(c, n, n->b, value, declared);
    }
  } else if ((n->flags & F_CONST) && !(n->flags & F_AMBIENT)) {
    source_diagnostic(n->source, n->start,
                      "TS1155: 'const' declarations must be initialized.");
    if (!declared && n->a->kind == N_NAME) {
      source_diagnostic(n->source, n->a->start,
                        "TS7005: Variable '%s' implicitly has an 'any' type.",
                        n->a->text);
      value = primitive(c, TYPE_ANY);
    }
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
        return;
      }
      if (n->flags & F_AMBIENT) {
        return;
      }
      value = primitive(c, TYPE_ANY);
    }
    /* A same-named var declares an outer variable while its initializer
     * writes to the catch parameter. They are not merged declarations. */
    if (s->declaration->kind == N_TRY) {
      Symbol *outer = frontend_find(s->scope->parent, s->name, 0);
      if (outer && outer->declaration == n) {
        outer->type = declared ? declared : widen(value);
      }
      return;
    }
    if (s->declaration == n && s->type && s->type->kind == TYPE_ANY &&
        s->type->syntax == n) {
      value = s->type;
    }
    if (s->declaration != n) {
      /* A class/var collision is a duplicate identifier, not a pair of
       * variable declarations to compare for type identity. */
      if (s->declaration->kind == N_BIND && !(s->declaration->flags & F_VAR) &&
          parse_class_factory(s->declaration->b)) {
        return;
      }
      Type *previous = frontend_symbol_type(c->frontend, s);
      Type *next = declared ? declared : widen(value);
      check_redeclaration(c, n, previous, next);
      if (n->b) {
        /* Even an invalid redeclaration executes its initializer. Retain
         * the binding's declared type when that initializer is incompatible. */
        check_assign(c, n->a, check_assignable(next, previous, 0) ? next : previous);
      }
      return;
    }
  }
  if (!declared && !n->b && n->a->kind == N_NAME && !(n->flags & F_AMBIENT)) {
    // An unannotated let can take different types over its lifetime. Reads
    // see undefined until an assignment supplies its current value.
    check_pattern(c, n->a, primitive(c, TYPE_UNKNOWN), 0);
    check_remember(c, n->a, frontend_undefined(c->frontend));
    return;
  }
  // A const binding keeps its initializer's literal alternatives. Widen only
  // mutable bindings, whose later writes need the primitive type.
  if (!declared) {
    value = binding_source(c->frontend, c->scope, n->a, n->b,
                           (n->flags & F_CONST) ? value : widen(value), 0);
  }
  pattern(c, n->a, declared ? declared : value, declared != NULL,
          declared ? NULL : n->b);
  if (n->b && (n->flags & F_VAR) && n->a->kind == N_NAME) {
    check_assign(c, n->a, declared ? declared : value);
  }
  if (n->b && n->b == check_evolving_literal(n->a)) {
    check_assign(c, n->a, array_flow(c, n->b, NULL));
  }
  if (declared && declared->kind == TYPE_UNION && n->b && value->kind == ZX_ARRAY &&
      n->a->kind == N_NAME && check_assignable(value, declared, 0)) {
    check_remember(c, n->a, assigned_union(c->frontend, declared, value));
  }
}
