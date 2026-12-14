#include "check.h"
#include <string.h>

/* Spread and rest copy own enumerable fields. Private class members and
 * prototype methods do not become public fields on the new object. */
Type *frontend_spread_member(Frontend *f, Type *owner, Symbol *member) {
  Node *declaration = member->declaration;
  Node *shape = owner->syntax;
  while (shape && (shape->kind == N_TYPE || shape->kind == N_INTERFACE)) {
    shape = shape->annotation;
  }
  if (declaration) {
    if (declaration->flags & (F_PRIVATE | F_PROTECTED)) {
      return NULL;
    }
    if (shape && (shape->flags & F_CLASS) &&
        ((declaration->flags & F_METHOD_NAME) || declaration->c)) {
      return NULL;
    }
    /* A setter's annotation describes writes. Copying reads undefined
     * when the property has no matching getter. */
    if (declaration->c && !declaration->b) {
      return frontend_undefined(f);
    }
  }
  return member->type;
}

static Symbol *spread_member(Type *type, const char *name) {
  for (Symbol *field = type->properties; field; field = field->next) {
    if (!strcmp(field->name, name)) {
      return field;
    }
  }
  return NULL;
}

static int spread_requires(Frontend *f, Type *type, const char *name) {
  if (type->kind == TYPE_UNION) {
    return spread_requires(f, type->element, name) &&
           spread_requires(f, type->result, name);
  }
  Symbol *member = spread_member(type, name);
  return member && !member->optional && frontend_spread_member(f, type, member);
}

int check_object_overwritten(Frontend *f, Node *entry) {
  for (Node *later = entry->next; later; later = later->next) {
    if ((later->flags & F_SPREAD) && later->a->type &&
        spread_requires(f, later->a->type, entry->text)) {
      return 1;
    }
  }
  return 0;
}

static void check_spread_overwrites(Frontend *f, Node *object, Node *spread,
                                    Type *type) {
  for (Node *prior = object->items; prior != spread; prior = prior->next) {
    if ((prior->flags & F_SPREAD) || (prior->b && prior->b->kind != N_STRING)) {
      continue;
    }
    const char *name = prior->b ? prior->b->text : prior->text;
    if (name && spread_requires(f, type, name)) {
      source_diagnostic(prior->source,
                        prior->name_start ? prior->name_start : prior->start,
                        "TS2783: '%s' is specified more than once, so this usage "
                        "will be overwritten.",
                        name);
    }
  }
}

/* A conditionally present object contributes optional fields. Collapse
 * its empty alternative before multiplying later spread shapes. */
static Type *optional_spread(Check *c, Type *type) {
  if (type->kind == TYPE_UNION) {
    return check_union(c->frontend, optional_spread(c, type->element),
                       optional_spread(c, type->result));
  }
  if (type->kind != ZX_OBJECT) {
    return type;
  }
  Type *out = frontend_primitive(c->frontend, ZX_OBJECT);
  *out = *type;
  out->properties = NULL;
  Symbol **tail = &out->properties;
  for (Symbol *p = type->properties; p; p = p->next) {
    Symbol *copy = source_alloc(&c->frontend->arena, sizeof *copy);
    *copy = *p;
    copy->optional = 1;
    copy->next = NULL;
    *tail = copy;
    tail = &copy->next;
  }
  return out;
}

static Type *spread_shape(Check *c, Type *type) {
  if (type->kind == TYPE_UNION) {
    Type *a = spread_shape(c, type->element), *b = spread_shape(c, type->result);
    return a && b ? check_union(c->frontend, a, b)
           : a    ? optional_spread(c, a)
           : b    ? optional_spread(c, b)
                  : NULL;
  }
  if (type->kind == ZX_NULL || type->kind == ZX_VOID ||
      (type->kind == TYPE_LITERAL &&
       ((frontend_kind(type) == ZX_BOOLEAN && !strcmp(type->name, "false")) ||
        (frontend_kind(type) == ZX_STRING && !*type->name) ||
        (frontend_kind(type) == ZX_NUMBER && !strcmp(type->name, "0"))))) {
    return NULL;
  }
  return type;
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
    Type *value = frontend_spread_member(c->frontend, spread, s);
    if (!value) {
      continue;
    }
    Symbol *prop = source_alloc(&c->frontend->arena, sizeof *prop);
    prop->name = s->name;
    prop->type = value;
    prop->optional = s->optional;
    // An optional override leaves an existing property in place when
    // absent. Its result is required if the earlier field was required.
    if (s->optional) {
      Symbol *prior = spread_member(t, s->name);
      if (prior) {
        prop->optional = prior->optional;
        prop->type = check_union(c->frontend, prior->type,
                                 check_without(c->frontend, value, ZX_VOID));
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
  Type *out = frontend_primitive(c->frontend, ZX_OBJECT);
  *out = *left;
  copy_spread(c, out, right);
  return out;
}

/* A property following a spread overrides the same key on every branch.
 * Check its initializer once even when there are many possible results. */
void check_object_property(Check *c, Type *t, Symbol *prop) {
  if (t->kind == TYPE_UNION) {
    Symbol *other = source_alloc(&c->frontend->arena, sizeof *other);
    *other = *prop;
    check_object_property(c, t->element, prop);
    check_object_property(c, t->result, other);
    return;
  }
  put_object_property(c, t, prop);
}

Type *check_object_spread(Check *c, Node *object, Node *entry, Type *result,
                          Type *spread) {
  if (spread->kind == TYPE_UNION) {
    Type *shape = spread_shape(c, spread);
    if (shape) {
      spread = shape;
    }
  }
  Type *present =
      check_without(c->frontend, check_without(c->frontend, spread, ZX_NULL), ZX_VOID);
  if (!present || (present->kind != TYPE_ANY && present->kind != TYPE_NON_PRIMITIVE &&
                   present->kind != ZX_FUNCTION && present->kind != ZX_ARRAY &&
                   frontend_kind(present) != ZX_OBJECT)) {
    source_error(entry->source, entry->start,
                 "TS2698: object spread requires an object type");
  }
  check_spread_overwrites(c->frontend, object, entry, spread);
  if (spread->kind == TYPE_UNION || result->kind == TYPE_UNION) {
    size_t count = 0;
    return spread_product(c, result, spread, entry, &count);
  }
  copy_spread(c, result, spread);
  return result;
}
