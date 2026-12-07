#include "check.h"
#include <string.h>

Type *check_union(Frontend *f, Type *a, Type *b) {
  if (!a)
    return b;
  if (!b)
    return a;
  if (a->kind == ZX_OBJECT && b->kind == ZX_OBJECT) {
    if (a->element && !b->element && !b->properties)
      return a;
    if (b->element && !a->element && !a->properties)
      return b;
  }
  if (a == b || (a->kind == b->kind && a->kind <= ZX_STRING))
    return a;
  Type *t = frontend_primitive(f, TYPE_UNION);
  t->element = a;
  t->result = b;
  return t;
}
Type *check_without(Frontend *f, Type *t, int kind) {
  if (!t)
    return NULL;
  if (t->kind == TYPE_UNION)
    return check_union(f, check_without(f, t->element, kind),
                       check_without(f, t->result, kind));
  return t->kind == kind ? NULL : t;
}
Type *check_property(Frontend *f, Type *t, const char *name) {
  if (!t)
    return NULL;
  if (t->kind == TYPE_UNION) {
    Type *a = check_property(f, t->element, name),
         *b = check_property(f, t->result, name);
    return a && b ? check_union(f, a, b) : NULL;
  }
  if (t->kind == TYPE_LITERAL)
    return check_property(f, t->element, name);
  if (t->kind == TYPE_ANY)
    return t;
  for (Symbol *p = t->properties; p; p = p->next)
    if (!strcmp(p->name, name))
      return p->optional
                 ? check_union(f, p->type, frontend_primitive(f, ZX_VOID))
                 : p->type;
  if ((t->kind == ZX_ARRAY || t->kind == ZX_STRING) && !strcmp(name, "length"))
    return frontend_primitive(f, ZX_NUMBER);
  if (t->kind == ZX_OBJECT && t->element)
    return t->element;
  return NULL;
}
Type *check_index(Frontend *f,Type *object,Type *key) {
  if(key->kind==TYPE_UNION) {
    Type *a=check_index(f,object,key->element),*b=check_index(f,object,key->result);
    return a && b?check_union(f,a,b):NULL;
  }
  if(key->kind==TYPE_LITERAL && key->element->kind==ZX_STRING)
    return check_property(f,object,key->name);
  if(object->kind==TYPE_ANY) return object;
  if(object->kind==ZX_OBJECT && object->element) return object->element;
  return NULL;
}
int check_assignable(Type *from, Type *to, unsigned depth) {
  if (!from || !to)
    return 0;
  if (from == to || to->kind == TYPE_UNKNOWN || to->kind == TYPE_ANY ||
      from->kind == TYPE_ANY)
    return 1;
  if (depth > 64)
    return 0;
  if (from->kind == TYPE_UNION)
    return check_assignable(from->element, to, depth + 1) &&
           check_assignable(from->result, to, depth + 1);
  if (to->kind == TYPE_UNION)
    return check_assignable(from, to->element, depth + 1) ||
           check_assignable(from, to->result, depth + 1);
  if (from->kind == TYPE_LITERAL) {
    if (to->kind == TYPE_LITERAL)
      return from->element->kind == to->element->kind &&
             !strcmp(from->name, to->name);
    return check_assignable(from->element, to, depth + 1);
  }
  if (from->kind != to->kind)
    return 0;
  if (from->kind == ZX_ARRAY)
    return check_assignable(from->element, to->element, depth + 1);
  if (from->kind == ZX_FUNCTION) {
    if (from->required > to->arity)
      return 0;
    size_t count = from->arity < to->arity ? from->arity : to->arity;
    for (size_t i = 0; i < count; i++)
      if (!check_assignable(to->parameters[i], from->parameters[i], depth + 1))
        return 0;
    return to->result->kind == ZX_VOID ||
           check_assignable(from->result, to->result, depth + 1);
  }
  if (from->kind == ZX_OBJECT) {
    for (Symbol *p = to->properties; p; p = p->next) {
      Symbol *q = from->properties;
      for (; q; q = q->next)
        if (!strcmp(p->name, q->name))
          break;
      if (q && q->optional && !p->optional)
        return 0;
      Type *value = q ? q->type : from->element;
      if (!value) {
        if (!p->optional)
          return 0;
        continue;
      }
      if (!check_assignable(value, p->type, depth + 1))
        return 0;
    }
    if (to->element) {
      if (from->element &&
          !check_assignable(from->element, to->element, depth + 1))
        return 0;
      for (Symbol *p = from->properties; p; p = p->next)
        if (!check_assignable(p->type, to->element, depth + 1))
          return 0;
    }
  }
  return 1;
}
static int same(Node *a, Node *b) {
  if (a == b)
    return 1;
  if (!a || !b || a->kind != b->kind)
    return 0;
  if (a->kind == N_NAME)
    return frontend_resolve(a->symbol) == frontend_resolve(b->symbol);
  if (a->kind == N_GET)
    return !strcmp(a->text, b->text) && same(a->a, b->a);
  if (a->kind == N_INDEX && a->b->kind == N_STRING && b->b->kind == N_STRING)
    return a->b->text_length == b->b->text_length &&
           !memcmp(a->b->text, b->b->text, a->b->text_length) &&
           same(a->a, b->a);
  return 0;
}
void check_remember(Check *c, Node *n, Type *t) {
  if (!n || !t)
    return;
  Narrow *value = source_alloc(&c->frontend->arena, sizeof *value);
  *value = (Narrow){n, t, c->flow};
  c->flow = value;
}
Type *check_known(Check *c, Node *n) {
  for (Narrow *v = c->flow; v; v = v->next)
    if (same(v->expression, n))
      return v->type;
  return NULL;
}
static Type *select_kind(Frontend *f, Type *t, int kind, int match) {
  if (!t)
    return NULL;
  if (t->kind == TYPE_UNION)
    return check_union(f, select_kind(f, t->element, kind, match),
                       select_kind(f, t->result, kind, match));
  int actual = frontend_kind(t);
  if (t->kind == TYPE_ANY)
    return t;
  if (t->kind == TYPE_UNKNOWN)
    return match ? frontend_primitive(f, kind) : t;
  return (actual == kind) == match ? t : NULL;
}
void check_narrow(Check *c, Node *n, int truth) {
  if (!n)
    return;
  Frontend *f = c->frontend;
  if (n->kind == N_UNARY && !strcmp(n->text, "!")) {
    check_narrow(c, n->a, !truth);
    return;
  }
  if (n->kind == N_BINARY) {
    const char *op = n->text;
    if ((!strcmp(op, "&&") && truth) || (!strcmp(op, "||") && !truth)) {
      check_narrow(c, n->a, truth);
      check_narrow(c, n->b, truth);
      return;
    }
    if (!strcmp(op, "===") || !strcmp(op, "!==")) {
      int equal = truth == !strcmp(op, "===");
      Node *value = n->a, *literal = n->b;
      if (value->kind == N_NULL || value->kind == N_UNDEFINED ||
          value->kind == N_STRING) {
        Node *swap = value;
        value = literal;
        literal = swap;
      }
      Type *type = check_known(c, value);
      if (!type)
        type = frontend_infer(f, c->scope, value);
      if (value->kind == N_UNARY && !strcmp(value->text, "typeof") &&
          literal->kind == N_STRING) {
        int kind = !strcmp(literal->text, "string")      ? ZX_STRING
                   : !strcmp(literal->text, "number")    ? ZX_NUMBER
                   : !strcmp(literal->text, "boolean")   ? ZX_BOOLEAN
                   : !strcmp(literal->text, "undefined") ? ZX_VOID
                   : !strcmp(literal->text, "function")  ? ZX_FUNCTION
                                                         : ZX_OBJECT;
        value = value->a;
        type = check_known(c, value);
        if (!type)
          type = frontend_infer(f, c->scope, value);
        check_remember(c, value, select_kind(f, type, kind, equal));
        return;
      }
      if (literal->kind == N_NULL || literal->kind == N_UNDEFINED) {
        int kind = literal->kind == N_NULL ? ZX_NULL : ZX_VOID;
        check_remember(c, value,
                       equal ? select_kind(f, type, kind, 1)
                             : check_without(f, type, kind));
        return;
      }
    }
  }
  if (n->kind == N_CALL && truth && n->items) {
    if (frontend_builtin(n->a) == 20) {
      Type *array = frontend_primitive(f, ZX_ARRAY);
      array->element = frontend_primitive(f, TYPE_ANY);
      check_remember(c, n->items, array);
      return;
    }
    Symbol *symbol =
        n->a->kind == N_NAME ? frontend_resolve(n->a->symbol) : NULL;
    if (symbol && symbol->declaration->kind == N_FUNCTION) {
      Node *fn = symbol->declaration, *annotation = fn->annotation;
      if (annotation && annotation->a && annotation->b) {
        Node *parameter = fn->items, *argument = n->items;
        for (; parameter && argument;
             parameter = parameter->next, argument = argument->next)
          if (parameter->a->kind == N_NAME &&
              !strcmp(parameter->a->text, annotation->b->text)) {
            check_remember(c, argument,
                           frontend_type(f, fn->scope, annotation->a));
            return;
          }
      }
    }
  }
  if (truth && (n->kind == N_NAME || n->kind == N_GET || n->kind == N_INDEX)) {
    Type *t = check_known(c, n);
    if (!t)
      t = frontend_infer(f, c->scope, n);
    check_remember(c, n,
                   check_without(f, check_without(f, t, ZX_VOID), ZX_NULL));
  }
}
