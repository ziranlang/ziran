#include "check.h"
#include <string.h>

/* A broad field can satisfy either branch; a literal field can satisfy only
 * the matching comparison. A union-valued tag can retain both possibilities. */
static int possible(Type *field, Type *literal, int equal) {
  if (!field) {
    return !equal;
  }
  if (field->kind == TYPE_UNION) {
    return possible(field->element, literal, equal) ||
           possible(field->result, literal, equal);
  }
  if (field->kind == TYPE_ANY || field->kind == TYPE_UNKNOWN) {
    return 1;
  }
  if (literal->kind == ZX_NULL || literal->kind == ZX_VOID) {
    return (field->kind == literal->kind) == equal;
  }
  if (field->kind == TYPE_LITERAL) {
    return check_assignable(field, literal, 0) == equal;
  }
  return frontend_kind(field) == literal->element->kind || !equal;
}

static Type *select_tag(Frontend *f, Type *type, const char *name, Type *literal,
                        int equal) {
  if (!type) {
    return NULL;
  }
  /* A branch may refine the constraint without losing T. In particular
   * the original argument can still be returned from a function returning T. */
  if (type->syntax && type->syntax->kind == N_TYPE_PARAMETER && type->element &&
      type->element->kind == TYPE_UNION) {
    Type *bound = select_tag(f, type->element, name, literal, equal);
    if (!bound) {
      return NULL;
    }
    Type *refined = frontend_primitive(f, type->kind);
    *refined = *type;
    refined->element = bound;
    return refined;
  }
  if (type->kind == TYPE_UNION) {
    return check_union(f, select_tag(f, type->element, name, literal, equal),
                       select_tag(f, type->result, name, literal, equal));
  }
  if (!name && type->kind == ZX_BOOLEAN && literal->kind == TYPE_LITERAL &&
      literal->element->kind == ZX_BOOLEAN) {
    return equal
               ? literal
               : frontend_literal(f, &(Node){.number = !strcmp(literal->name, "false")},
                                  ZX_BOOLEAN);
  }
  Type *field = name ? check_property(f, type, name) : type;
  return possible(field, literal, equal) ? type : NULL;
}

/* A literal tag selects the contextual shape for all properties, even
 * those written before the tag. A missing key is not a discriminant. */
Type *check_object_context(Check *c, Node *object, Type *context) {
  for (Node *p = object->items; context && context->kind == TYPE_UNION && p;
       p = p->next) {
    if ((p->flags & F_SPREAD) || p->b || !p->text || !p->a ||
        (p->a->kind != N_STRING && p->a->kind != N_BOOL && p->a->kind != N_NUMBER) ||
        !check_property(c->frontend, context, p->text)) {
      continue;
    }
    Type *literal = check_expression(c, p->a, NULL);
    Type *selected = select_tag(c->frontend, context, p->text, literal, 1);
    if (selected) {
      context = selected;
    }
  }
  return context;
}

void check_discriminant(Check *c, Node *value, Type *literal, int equal) {
  if (!literal || (literal->kind != TYPE_LITERAL && literal->kind != ZX_NULL &&
                   literal->kind != ZX_VOID)) {
    return;
  }
  const char *name = NULL;
  Node *object = value;
  if (value->kind == N_GET) {
    name = value->text;
    object = value->a;
  } else if (value->kind == N_INDEX && value->b->kind == N_STRING) {
    name = value->b->text;
    object = value->a;
  } else if (value->kind != N_NAME) {
    return;
  }
  /* The result of a simple assignment is the value just stored. */
  if (object->kind == N_BINARY && !strcmp(object->text, "=") &&
      object->a->kind == N_NAME) {
    object = object->a;
  }
  Type *before = check_known(c, object);
  if (!before) {
    before = frontend_infer(c->frontend, c->scope, object);
  }
  Type *selected = select_tag(c->frontend, before, name, literal, equal);
  if (!selected && !equal) {
    selected = frontend_primitive(c->frontend, TYPE_NEVER);
  }
  check_remember(c, object, selected);
}
