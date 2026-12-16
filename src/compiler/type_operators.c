#include "check.h"
#include <stdlib.h>
#include <string.h>

/* The primitive in a union subsumes its own literals, including every
 * member of a numeric enum. Mixed enums still have a distinct string arm. */
static int absorbs_literals(Type *primitive, Type *members) {
  if (primitive->syntax || primitive->name || primitive->properties ||
      (primitive->kind != ZX_NUMBER && primitive->kind != ZX_STRING &&
       primitive->kind != ZX_BOOLEAN && primitive->kind != TYPE_BIGINT)) {
    return 0;
  }
  if (members->kind == TYPE_UNION) {
    return absorbs_literals(primitive, members->element) &&
           absorbs_literals(primitive, members->result);
  }
  return members->kind == TYPE_LITERAL && members->element->kind == primitive->kind;
}

Type *frontend_union(Frontend *f, Type *a, Type *b) {
  if (!a || (b && a->kind == TYPE_NEVER)) {
    return b;
  }
  if (!b || b->kind == TYPE_NEVER || a == b) {
    return a;
  }
  if (absorbs_literals(a, b)) {
    return a;
  }
  if (absorbs_literals(b, a)) {
    return b;
  }
  if (a->kind == TYPE_LITERAL && b->kind == TYPE_LITERAL &&
      a->element->kind == ZX_BOOLEAN && b->element->kind == ZX_BOOLEAN &&
      strcmp(a->name, b->name)) {
    return frontend_primitive(f, ZX_BOOLEAN);
  }
  // Indexed reads from long tables can contribute the same primitive for
  // every row. Merge equal primitives before building a nested union.
  if (a->kind == b->kind && a->kind >= ZX_NUMBER && a->kind <= ZX_STRING &&
      !a->syntax && !b->syntax && !a->name && !b->name) {
    return a;
  }
  Type *t = frontend_primitive(f, TYPE_UNION);
  t->element = a;
  t->result = b;
  return t;
}

/* Values from the left operand which can actually be returned by a logical
 * operator. Nullish and false branches must not leak into `optional || {}`. */
Type *frontend_logical_left(Frontend *f, Type *t, const char *op) {
  if (!t) {
    return NULL;
  }
  if (t->kind == TYPE_UNION) {
    return frontend_union(f, frontend_logical_left(f, t->element, op),
                          frontend_logical_left(f, t->result, op));
  }
  if (!strncmp(op, "??", 2)) {
    return t->kind == ZX_VOID || t->kind == ZX_NULL ? NULL : t;
  }
  int truthy = strncmp(op, "&&", 2) != 0;
  if (t->kind == TYPE_LITERAL) {
    int kind = t->element->kind;
    int value = kind == ZX_STRING    ? *t->name != 0
                : kind == ZX_BOOLEAN ? !strcmp(t->name, "true")
                : kind == ZX_NUMBER  ? strtod(t->name, NULL) != 0
                                     : 1;
    return value == truthy ? t : NULL;
  }
  if (t->kind == ZX_VOID || t->kind == ZX_NULL) {
    return truthy ? NULL : t;
  }
  if (t->kind == ZX_OBJECT || t->kind == ZX_ARRAY || t->kind == ZX_FUNCTION ||
      t->kind == TYPE_ELEMENT) {
    return truthy ? t : NULL;
  }
  if (t->kind == ZX_BOOLEAN ||
      (!truthy && (t->kind == ZX_NUMBER || t->kind == ZX_STRING))) {
    Type *value = frontend_primitive(f, TYPE_LITERAL);
    value->element = t;
    value->name = t->kind == ZX_BOOLEAN  ? (truthy ? "true" : "false")
                  : t->kind == ZX_STRING ? ""
                                         : "0";
    return value;
  }
  return t;
}

Type *frontend_logical(Frontend *f, Type *left, Type *right, Node *expression) {
  /* Every symbol is truthy and non-nullish. The other operand of || or ??
   * cannot contribute its type, even when it is a new object literal. */
  if (left->kind == TYPE_SYMBOL) {
    return !strncmp(expression->text, "&&", 2) ? right : left;
  }
  Type *keep = frontend_logical_left(f, left, expression->text);
  // In TypeScript, a union with a dynamic result is itself dynamic.
  if (keep && keep->kind == TYPE_ANY) {
    return keep;
  }
  if (right->kind == TYPE_ANY) {
    return right;
  }
  // An empty array literal adds no possible elements to a typed array.
  // Keep a distinct empty branch for tuple and readonly array receivers.
  Node *other = expression->b;
  // Logical assignments already supply the target's contextual element type.
  if (expression->text[2] != '=' && frontend_kind(keep) == ZX_ARRAY &&
      other->kind == N_ARRAY && !other->items && !other->b && right->kind == ZX_ARRAY &&
      !right->syntax) {
    if (keep->kind == ZX_ARRAY && !keep->syntax && !keep->readonly_array &&
        !keep->numeric_view) {
      return keep;
    }
    right = frontend_primitive(f, ZX_ARRAY);
    right->element = frontend_primitive(f, TYPE_NEVER);
  }
  return frontend_union(f, keep, right);
}

/* Is every key of source also a key of target? For generic operands,
 * follow bounds and distribute the key set in the opposite direction
 * to the operand's union or intersection. */
static int key_subset(Type *source, Type *target, unsigned depth) {
  if (!source || !target || depth > 48) {
    return 0;
  }
  if (source == target || (source->syntax && source->syntax == target->syntax &&
                           source->syntax->kind == N_TYPE_PARAMETER)) {
    return 1;
  }
  Node *a = source->syntax, *b = target->syntax;
  if (target->kind == TYPE_UNION) {
    return key_subset(source, target->element, depth + 1) &&
           key_subset(source, target->result, depth + 1);
  }
  if (a && a->kind == N_TYPE_INTERSECTION) {
    return key_subset(a->a->type, target, depth + 1) &&
           key_subset(a->b->type, target, depth + 1);
  }
  if (source->kind == TYPE_UNION) {
    return key_subset(source->element, target, depth + 1) ||
           key_subset(source->result, target, depth + 1);
  }
  if (b && b->kind == N_TYPE_INTERSECTION) {
    return key_subset(source, b->a->type, depth + 1) ||
           key_subset(source, b->b->type, depth + 1);
  }
  return b && b->kind == N_TYPE_PARAMETER &&
         key_subset(source, target->element, depth + 1);
}

int frontend_key_subset(Type *source, Type *target) {
  return key_subset(source, target, 0);
}

Type *frontend_indexed(Frontend *f, Type *object, Type *key) {
  if (object->kind == TYPE_NEVER) {
    return object;
  }
  if (key->kind == TYPE_ANY &&
      (object->element || object->number_index || object->symbol_index) &&
      (object->kind == ZX_ARRAY || object->kind == ZX_OBJECT)) {
    return frontend_union(f, frontend_union(f, object->element, object->number_index),
                          object->symbol_index);
  }
  if (key->kind == TYPE_LITERAL && key->element->kind == ZX_STRING &&
      !strcmp(key->name, "toString")) {
    Type *method = check_property(f, object, key->name);
    return method ? method : frontend_object_member(f, object, key->name);
  }
  if (key->kind == TYPE_NEVER) {
    return key;
  }
  if (object->syntax && object->syntax->kind == N_PROPERTY &&
      (object->syntax->flags & F_MAPPED) && object->syntax->type && object->syntax->a &&
      object->syntax->a->type && check_assignable(key, object->syntax->a->type, 0)) {
    return object->syntax->type;
  }
  /* A dependent key remains tied to the object selected by the caller.
   * A constraint alone cannot establish the value for every such key. */
  Type *bound = key;
  for (int i = 0;
       i < 64 && bound && bound->syntax && bound->syntax->kind == N_TYPE_PARAMETER;
       i++) {
    Node *constraint = bound->syntax->annotation;
    if (constraint && constraint->kind == N_TYPE_KEYOF && constraint->a->type &&
        bound->element &&
        (bound->element->kind == TYPE_UNION ||
         (object->syntax && object->syntax->kind == N_TYPE_PARAMETER)) &&
        frontend_key_subset(constraint->a->type, object)) {
      Type *read = frontend_primitive(f, TYPE_INDEXED);
      read->element = object;
      read->result = key;
      return read;
    }
    bound = bound->element;
  }
  /* A deferred Pick<T, K> retains the indexed access T[K] in a generic
   * body. Other keys must still be checked against the projected set. */
  Node *projection = object->syntax;
  if (projection && projection->kind == N_TYPE_NAME &&
      !strcmp(projection->text, "Pick") && projection->items &&
      projection->items->next && projection->items->type &&
      projection->items->type != object &&
      check_assignable(key, projection->items->next->type, 0)) {
    return frontend_indexed(f, projection->items->type, key);
  }
  if (bound && bound->kind != TYPE_LITERAL && bound->syntax &&
      bound->syntax->kind == N_TYPE_KEYOF &&
      frontend_key_subset(bound->syntax->a->type, object)) {
    /* Keep the key's identity until instantiation. Two different keys of T
     * need not refer to properties with the same type. */
    Type *read = frontend_primitive(f, TYPE_INDEXED);
    read->element = object;
    read->result = key;
    return read;
  }
  if (bound && bound != key) {
    return frontend_indexed(f, object, bound);
  }
  if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element) {
    return frontend_indexed(f, object->element, key);
  }
  if (object->kind == TYPE_UNION) {
    Type *a = frontend_indexed(f, object->element, key),
         *b = frontend_indexed(f, object->result, key);
    if ((!a || !b) && (a || b) && frontend_kind(object) == ZX_ARRAY &&
        key->kind == TYPE_LITERAL && key->element->kind == ZX_NUMBER) {
      return frontend_union(f, a ? a : b, frontend_undefined(f));
    }
    return a && b ? frontend_union(f, a, b) : NULL;
  }
  if (key->kind == TYPE_UNION) {
    Type *a = frontend_indexed(f, object, key->element),
         *b = frontend_indexed(f, object, key->result);
    return a && b ? frontend_union(f, a, b) : NULL;
  }
  if (object->kind == TYPE_ANY) {
    return key->kind == TYPE_ANY || frontend_property_key(key) ? object : NULL;
  }
  if (key->kind == TYPE_SYMBOL) {
    return object->symbol_index;
  }
  int kind = key->kind == TYPE_LITERAL ? key->element->kind : key->kind;
  if (kind != ZX_STRING && kind != ZX_NUMBER) {
    return NULL;
  }
  if (key->kind == TYPE_LITERAL) {
    if (object->library_name && !strcmp(object->library_name, "globalThis")) {
      return check_property(f, object, key->name);
    }
    for (Symbol *p = object->properties; p; p = p->next) {
      if (!strcmp(p->name, key->name)) {
        return check_property(f, object, p->name);
      }
    }
  }
  if (object->kind == ZX_ARRAY && key->kind == TYPE_LITERAL &&
      !strcmp(key->name, "length")) {
    return check_property(f, object, "length");
  }
  if (object->kind == ZX_ARRAY && kind == ZX_NUMBER) {
    if (object->syntax && object->syntax->kind == N_TYPE_TUPLE) {
      return key->kind == TYPE_LITERAL ? object->result : object->element;
    }
    Type *items = NULL;
    if (object->properties) {
      // Tuple numeric indexing returns the union of its actual element types.
      if (key->kind == TYPE_LITERAL) {
        return NULL;
      }
      for (Symbol *p = object->properties; p; p = p->next) {
        items = frontend_union(f, items, p->type);
      }
    }
    return items ? items : object->element;
  }
  if (object->kind == ZX_STRING && kind == ZX_NUMBER) {
    return frontend_primitive(f, ZX_STRING);
  }
  if (kind == ZX_NUMBER && object->number_index) {
    return object->number_index;
  }
  if ((object->kind == ZX_OBJECT || object->kind == ZX_FUNCTION) && object->element) {
    return object->element;
  }
  return NULL;
}
