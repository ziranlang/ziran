#include "check.h"
#include <stdlib.h>
#include <string.h>
#include "template_types.h"

Type *check_union(Frontend *f, Type *a, Type *b) {
  if (!a || (b && a->kind == TYPE_NEVER)) {
    return b;
  }
  if (!b || b->kind == TYPE_NEVER) {
    return a;
  }
  /* A join of dynamic values is still dynamic. Without this reduction
   * even two reads of the same untyped method can become non-callable. */
  if (a->kind == TYPE_ANY && b->kind == TYPE_ANY && !a->syntax && !b->syntax) {
    return a;
  }
  if (a->kind == ZX_OBJECT && b->kind == ZX_OBJECT) {
    if (a->element && !b->element && !b->properties) {
      return a;
    }
    if (b->element && !a->element && !a->properties) {
      return b;
    }
  }
  if (a == b || (a->kind == b->kind && a->kind <= ZX_STRING)) {
    return a;
  }
  Type *t = frontend_primitive(f, TYPE_UNION);
  t->element = a;
  t->result = b;
  return t;
}

Type *check_without(Frontend *f, Type *t, int kind) {
  if (!t) {
    return NULL;
  }
  if (t->kind == TYPE_UNION) {
    return check_union(f, check_without(f, t->element, kind),
                       check_without(f, t->result, kind));
  }
  return t->kind == kind ? NULL : t;
}

Type *check_property(Frontend *f, Type *t, const char *name) {
  if (!t) {
    return NULL;
  }
  t = frontend_expand_application(f, t);
  if (t->kind == TYPE_UNION) {
    Type *a = check_property(f, t->element, name),
         *b = check_property(f, t->result, name);
    return a && b ? check_union(f, a, b) : NULL;
  }
  /* A property read uses the constraint, while the expression retains T. */
  if (t->kind == TYPE_LITERAL || (t->syntax && t->syntax->kind == N_TYPE_PARAMETER)) {
    return check_property(f, t->element, name);
  }
  if (t->kind == TYPE_ANY) {
    return t;
  }
  for (Symbol *p = t->properties; p; p = p->next) {
    if (!strcmp(p->name, name)) {
      Type *value = frontend_expand_application(f, p->type);
      return p->optional ? check_union(f, value, frontend_primitive(f, ZX_VOID))
                         : value;
    }
  }
  if (t->kind == ZX_ARRAY && t->syntax && t->syntax->kind == N_TYPE_TUPLE && !t->rest &&
      !strcmp(name, "length")) {
    Type *length = NULL;
    for (size_t i = t->required; i <= t->arity; i++) {
      length = frontend_union(f, length,
                              frontend_literal(f, &(Node){.number = i}, ZX_NUMBER));
    }
    return length;
  }
  if ((t->kind == ZX_ARRAY || t->kind == ZX_STRING) && !strcmp(name, "length")) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  if (*name && (name[0] != '0' || !name[1]) && name[strspn(name, "0123456789")] == 0) {
    if (t->kind == ZX_STRING) {
      return frontend_primitive(f, ZX_STRING);
    }
    if (t->kind == ZX_OBJECT && t->number_index) {
      return t->number_index;
    }
    if (t->kind == ZX_ARRAY &&
        (!t->syntax || t->syntax->kind != N_TYPE_TUPLE || t->rest)) {
      return t->rest ? t->result : t->element;
    }
  }
  if (t->kind == ZX_OBJECT && t->element) {
    return t->element;
  }
  if (t->kind == ZX_FUNCTION) {
    return frontend_function_member(f, t, name);
  }
  return t->kind == ZX_OBJECT ? frontend_object_member(f, t, name) : NULL;
}

// Contextual object fields can belong to just one union member. Ordinary
// property access still requires the field on every possible member.
Type *check_context_property(Frontend *f, Type *t, const char *name) {
  if (t && t->kind == TYPE_UNION) {
    return check_union(f, check_context_property(f, t->element, name),
                       check_context_property(f, t->result, name));
  }
  return check_property(f, t, name);
}

Type *check_index(Frontend *f, Type *object, Type *key) {
  if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && key->syntax &&
      (key->syntax->kind == N_TYPE_PARAMETER || key->syntax->kind == N_TYPE_KEYOF)) {
    return frontend_indexed(f, object, key);
  }
  if (key->syntax && key->syntax->kind == N_TYPE_PARAMETER && key->element) {
    return check_index(f, object, key->element);
  }
  if (key->kind == TYPE_UNION) {
    Type *a = check_index(f, object, key->element),
         *b = check_index(f, object, key->result);
    return a && b ? check_union(f, a, b) : NULL;
  }
  if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element) {
    return check_index(f, object->element, key);
  }
  if (key->kind == TYPE_LITERAL &&
      (key->element->kind == ZX_STRING || key->element->kind == ZX_NUMBER)) {
    /* Literal types retain round-trip precision. Property names use the
     * shortest decimal spelling of the same numeric value. */
    char number[48];
    const char *name = key->name;
    if (key->element->kind == ZX_NUMBER) {
      zx_format_number(strtod(name, NULL), number, sizeof number);
      name = number;
    }
    Type *field = check_property(f, object, name);
    if (field || key->element->kind == ZX_STRING) {
      return field;
    }
  }
  if (object->kind == TYPE_ANY) {
    return object;
  }
  if (object->number_index &&
      (frontend_kind(key) == ZX_NUMBER || key->kind == TYPE_ANY)) {
    return object->number_index;
  }
  if (object->kind == ZX_OBJECT && key->kind == TYPE_SYMBOL) {
    return object->symbol_index;
  }
  if (object->kind == ZX_OBJECT && object->element) {
    return object->element;
  }
  return NULL;
}

/* A structural check of a fluent method can revisit the same receiver pair
 * through its return type. Only that recursive edge is already accounted for.
 * Other members and distinct type arguments still need to be checked. */
typedef struct TypePair {
  Type *from, *to;
  const struct TypePair *parent;
  Node *erased;
} TypePair;

static int assignable(Type *, Type *, unsigned, const TypePair *);

static int accepts_void(Type *type) {
  if (type && type->kind == TYPE_UNION) {
    return accepts_void(type->element) || accepts_void(type->result);
  }
  return type && type->kind == ZX_VOID && !type->name;
}

static int signature_assignable(Type *from, Type *to, unsigned depth,
                                const TypePair *path) {
  if (from->constructor && to->constructor && from->abstract_constructor &&
      !to->abstract_constructor) {
    return 0;
  }
  if (to->receiver && from->receiver &&
      !assignable(to->receiver, from->receiver, depth + 1, path)) {
    return 0;
  }
  /* Only a trailing run of void parameters may be omitted. An explicit
   * undefined parameter still requires an argument. */
  if (!to->rest) {
    for (size_t i = from->required; i > to->arity; i--) {
      if (i > from->arity || !accepts_void(from->parameters[i - 1])) {
        return 0;
      }
    }
  }
  Type *from_rest = from->rest ? from->parameters[from->arity - 1] : NULL;
  Type *to_rest = to->rest ? to->parameters[to->arity - 1] : NULL;
  size_t count = from->arity < to->arity ? from->arity : to->arity;
  for (size_t i = 0; i < count; i++) {
    if (!assignable(to->parameters[i], from->parameters[i], depth + 1, path)) {
      return 0;
    }
  }
  for (size_t i = count; from_rest && i < to->arity; i++) {
    if (!assignable(to->parameters[i], from_rest, depth + 1, path)) {
      return 0;
    }
  }
  if (from_rest && to_rest && !assignable(to_rest, from_rest, depth + 1, path)) {
    return 0;
  }
  return to->result->kind == ZX_VOID ||
         assignable(from->result, to->result, depth + 1, path);
}

/* In an overload set the relation compares erased source signatures. Erase
 * only parameters declared on the candidate, never an enclosing interface's
 * variables or a concrete return type. The original signatures remain intact
 * for inference when the function is called. */
static int erased_parameter(const TypePair *path, Type *type) {
  if (!type->syntax || type->syntax->kind != N_TYPE_PARAMETER) {
    return 0;
  }
  for (; path; path = path->parent) {
    for (Node *p = path->erased; p; p = p->next) {
      if (p == type->syntax) {
        return 1;
      }
    }
  }
  return 0;
}

static int signature_parameter(Type *fn, Type *type) {
  Node *decl = fn->syntax;
  if (!type->syntax || type->syntax->kind != N_TYPE_PARAMETER || !decl ||
      (decl->kind != N_FUNCTION && decl->kind != N_TYPE_FUNCTION)) {
    return 0;
  }
  for (Node *p = decl->type_parameters; p; p = p->next) {
    if (p == type->syntax) {
      return 1;
    }
  }
  return 0;
}

/* Comparing <T>(x: T) => T with a concrete signature binds T from the
 * corresponding parameter. Apply that same choice inside the return type
 * without mutating the function before a later overload is tried. */
static Type *contextual_parameter(const TypePair *path, Type *type) {
  if (!type->syntax || type->syntax->kind != N_TYPE_PARAMETER) {
    return type;
  }
  for (; path; path = path->parent) {
    Type *fn = path->from, *target = path->to;
    if (!path->erased && fn->kind == ZX_FUNCTION && signature_parameter(fn, type)) {
      for (size_t i = 0; i < fn->arity && i < target->arity; i++) {
        if (fn->parameters[i]->syntax == type->syntax) {
          return target->parameters[i];
        }
      }
    }
  }
  return type;
}

static int assignable(Type *from, Type *to, unsigned depth, const TypePair *path) {
  if (!from || !to) {
    return 0;
  }
  if (erased_parameter(path, from) || erased_parameter(path, to)) {
    return 1;
  }
  from = contextual_parameter(path, from);
  to = contextual_parameter(path, to);
  if (from->kind == TYPE_NEVER) {
    return 1;
  }
  if (to->kind == TYPE_NEVER && from->kind != TYPE_UNION) {
    return 0;
  }
  if (to->syntax && to->syntax->kind == N_TYPE_PARAMETER) {
    /* The constraint supplies an upper bound, not a concrete substitute for
     * the target. U extends T is assignable to T, including via V extends U. */
    if (from == to || from->kind == TYPE_ANY) {
      return 1;
    }
    return depth < 64 && from->syntax && from->syntax->kind == N_TYPE_PARAMETER &&
           from->element && assignable(from->element, to, depth + 1, path);
  }
  if (to->kind == TYPE_UNION && to->syntax && to->syntax->kind == N_TYPE_KEYOF) {
    if (from == to || from->kind == TYPE_ANY ||
        (from->syntax && from->syntax->kind == N_TYPE_KEYOF &&
         from->syntax->a->type == to->syntax->a->type)) {
      return 1;
    }
    return depth < 64 && from->syntax && from->syntax->kind == N_TYPE_PARAMETER &&
           assignable(from->element, to, depth + 1, path);
  }
  if (from == to || to->kind == TYPE_UNKNOWN || to->kind == TYPE_ANY ||
      from->kind == TYPE_ANY) {
    return 1;
  }
  if (to->kind == TYPE_INDEXED) {
    return from->kind == TYPE_INDEXED && from->element == to->element && depth < 64 &&
           assignable(from->result, to->result, depth + 1, path);
  }
  if (frontend_same_application(from, to)) {
    return 1;
  }
  if (depth > 64) {
    return 0;
  }
  if (from->kind == TYPE_UNION) {
    return assignable(from->element, to, depth + 1, path) &&
           assignable(from->result, to, depth + 1, path);
  }
  if (to->kind == TYPE_UNION) {
    /* Preserve identity in T | null, but compare the entire constraint when
     * its alternatives span several members of the target union. */
    if (assignable(from, to->element, depth + 1, path) ||
        assignable(from, to->result, depth + 1, path)) {
      return 1;
    }
    return from->syntax && from->syntax->kind == N_TYPE_PARAMETER && from->element &&
           from->element->kind == TYPE_UNION &&
           assignable(from->element, to, depth + 1, path);
  }
  if (from->syntax && from->syntax->kind == N_TYPE_PARAMETER) {
    return assignable(from->element, to, depth + 1, path);
  }
  if (to->syntax && to->syntax->kind == N_TYPE_TEMPLATE) {
    return from->kind == TYPE_LITERAL && from->element->kind == ZX_STRING &&
           matches_template(to->syntax->items, from->name);
  }
  if (from->kind == TYPE_LITERAL) {
    if (to->kind == TYPE_LITERAL) {
      return from->element->kind == to->element->kind && !strcmp(from->name, to->name);
    }
    return assignable(from->element, to, depth + 1, path);
  }
  /* An empty structural type, including a class with no instance members,
   * admits every non-nullish value. Enum objects retain their identity. */
  if (to->kind == ZX_OBJECT && to->syntax &&
      (to->syntax->kind == N_TYPE_OBJECT || to->syntax->kind == N_OBJECT) &&
      !to->syntax->items && !to->syntax->a && !(to->syntax->flags & F_ENUM) &&
      !to->properties && !to->element && !to->number_index && !to->symbol_index) {
    return from->kind != ZX_NULL && from->kind != ZX_VOID && from->kind != TYPE_UNKNOWN;
  }
  if (to->kind == TYPE_SYMBOL && to->syntax && to->syntax->kind == N_TYPE_NAME &&
      !strcmp(to->syntax->text, "unique symbol")) {
    return from->kind == TYPE_SYMBOL && from->syntax == to->syntax;
  }
  if (from->kind == TYPE_SYMBOL && to->kind == ZX_OBJECT && to->library_name &&
      !strcmp(to->library_name, "Symbol")) {
    return 1;
  }
  if (to->kind == ZX_OBJECT && to->name) {
    if (!strcmp(to->name, "Iterable") && to->result) {
      if (from->kind == ZX_STRING) {
        return assignable(from, to->result, depth + 1, path);
      }
      if (from->kind == ZX_ARRAY) {
        return assignable(from->element, to->result, depth + 1, path);
      }
      if (from->name && from->result &&
          (!strcmp(from->name, "Generator") || !strcmp(from->name, "ArrayIterator") ||
           !strcmp(from->name, "Set") || !strcmp(from->name, "Map") ||
           !strcmp(from->name, "Iterable"))) {
        return assignable(from->result, to->result, depth + 1, path);
      }
    }
    if (!strcmp(to->name, "Object")) {
      /* A declared member can hide the inherited Object method. */
      for (Symbol *p = from->properties; p; p = p->next) {
        if (!strcmp(p->name, "toString")) {
          Type text = {.kind = ZX_STRING};
          Type method = {.kind = ZX_FUNCTION, .result = &text};
          return assignable(p->type, &method, depth + 1, path);
        }
      }
      return from->kind != ZX_NULL && from->kind != ZX_VOID &&
             from->kind != TYPE_UNKNOWN;
    }
    int scalar = !strcmp(to->name, "Number")    ? ZX_NUMBER
                 : !strcmp(to->name, "String")  ? ZX_STRING
                 : !strcmp(to->name, "Boolean") ? ZX_BOOLEAN
                                                : 0;
    if (scalar) {
      return from->kind == scalar ||
             (from->kind == ZX_OBJECT && from->name && !strcmp(from->name, to->name));
    }
  }
  /* Strings and arrays structurally satisfy length-only views. */
  if ((from->kind == ZX_STRING || from->kind == ZX_ARRAY) && to->kind == ZX_OBJECT &&
      !to->name && !to->library_name && !to->element && !to->symbol_index &&
      !to->number_index && to->properties && !to->properties->next &&
      !strcmp(to->properties->name, "length")) {
    Type length = {.kind = ZX_NUMBER};
    return assignable(&length, to->properties->type, depth + 1, path);
  }
  if (to->kind == TYPE_NON_PRIMITIVE) {
    return from->kind == TYPE_NON_PRIMITIVE || from->kind == ZX_OBJECT ||
           from->kind == ZX_ARRAY || from->kind == ZX_FUNCTION ||
           from->kind == TYPE_ELEMENT || from->kind == TYPE_PROMISE;
  }
  if (to->number_index && to->name &&
      (from->kind == ZX_ARRAY || from->kind == ZX_STRING)) {
    if (!strcmp(to->name, "ArrayLike")) {
      return assignable(from->kind == ZX_ARRAY ? from->element : from, to->number_index,
                        depth + 1, path);
    }
    if (!strcmp(to->name, "ConcatArray") && from->kind == ZX_ARRAY &&
        !from->numeric_view) {
      return assignable(from->element, to->number_index, depth + 1, path);
    }
  }
  int primitive =
      from->kind == ZX_STRING || from->kind == ZX_NUMBER || from->kind == ZX_BOOLEAN;
  if (to->properties &&
      ((primitive && to->kind == from->kind) ||
       ((from->kind == ZX_FUNCTION || (primitive && from->properties)) &&
        to->kind == ZX_OBJECT && !to->name))) {
    /* Functions and branded primitives must supply the required fields
     * of the target, even when both operands have the same runtime kind. */
    for (Symbol *field = to->properties; field; field = field->next) {
      Symbol *actual = from->properties;
      while (actual && strcmp(actual->name, field->name)) {
        actual = actual->next;
      }
      if ((!field->optional && (!actual || actual->optional)) ||
          (actual && !assignable(actual->type, field->type, depth + 1, path))) {
        return 0;
      }
    }
    return 1;
  }
  if (from->kind != to->kind) {
    return 0;
  }
  if (from->kind == ZX_ARRAY) {
    if (from->numeric_view != to->numeric_view ||
        (from->readonly_array && !to->readonly_array)) {
      return 0;
    }
    /* An element union alone cannot distinguish [X, Y] from [Y, X] or
     * require that an array actually has the target's fixed positions. */
    if (to->syntax && to->syntax->kind == N_TYPE_TUPLE) {
      Node *target = to->syntax->items;
      Node *source =
          from->syntax && from->syntax->kind == N_TYPE_TUPLE ? from->syntax : NULL;
      if (!source) {
        /* Iterator entries and interfaces can provide fixed numeric slots
         * without using tuple syntax. */
        if (target && target->kind == N_TYPE_TUPLE_ITEM && (target->flags & F_REST)) {
          return !target->next &&
                 assignable(from->element, target->type, depth + 1, path);
        }
        size_t count = 0;
        for (Symbol *field = from->properties; field; field = field->next) {
          if (!*field->name || field->name[strspn(field->name, "0123456789")]) {
            continue;
          }
          size_t index = strtoul(field->name, NULL, 10);
          Node *slot = target;
          while (slot && index > 0) {
            index--;
            slot = slot->next;
          }
          if (!slot || !assignable(field->type, slot->type, depth + 1, path)) {
            return 0;
          }
          count++;
        }
        return count && count == to->arity;
      }
      for (Node *item = source->items; item; item = item->next) {
        if (!target || !assignable(item->type, target->type, depth + 1, path)) {
          return 0;
        }
        if (target->kind != N_TYPE_TUPLE_ITEM || !(target->flags & F_REST)) {
          if (item->kind == N_TYPE_TUPLE_ITEM &&
              ((item->flags & F_REST) || target->kind != N_TYPE_TUPLE_ITEM)) {
            return 0;
          }
          target = target->next;
        }
      }
      if (target && target->kind != N_TYPE_TUPLE_ITEM) {
        return 0;
      }
    }
    /* Numeric views get their members from the view kind above, apart from
     * those an interface declares on top of one. Tuple positions are indexed
     * elements, not additional named properties. */
    int declared = to->syntax && to->syntax->kind == N_INTERFACE;
    for (Symbol *field = to->numeric_view && !declared ? NULL : to->properties; field;
         field = field->next) {
      if (field->name[0] && !field->name[strspn(field->name, "0123456789")]) {
        continue;
      }
      if (!strcmp(field->name, "length") && from->syntax &&
          from->syntax->kind == N_TYPE_TUPLE && field->type->kind == TYPE_LITERAL &&
          !from->rest && from->arity == from->required &&
          strtod(field->type->name, NULL) == from->arity) {
        continue;
      }
      Symbol *actual = from->properties;
      while (actual && strcmp(actual->name, field->name)) {
        actual = actual->next;
      }
      if ((!field->optional && (!actual || actual->optional)) ||
          (actual && !assignable(actual->type, field->type, depth + 1, path))) {
        return 0;
      }
    }
    return assignable(from->element, to->element, depth + 1, path);
  }
  if (from->kind == TYPE_PROMISE && to->kind == TYPE_PROMISE) {
    return assignable(from->element, to->element, depth + 1, path);
  }
  if (from->kind == ZX_FUNCTION) {
    if (to->name && !strcmp(to->name, "Function")) {
      return 1;
    }
    /* The implementation is private to an overload set, including when
     * the overloaded function is supplied as an argument. */
    if (from->next && from->syntax && from->syntax->kind == N_FUNCTION &&
        from->syntax->c) {
      from = from->next;
    }
    if (to->next && to->syntax && to->syntax->kind == N_FUNCTION && to->syntax->c) {
      to = to->next;
    }
    if (!from->next && !to->next) {
      if (!from->syntax || !from->syntax->type_parameters) {
        return signature_assignable(from, to, depth, path);
      }
      TypePair pair = {from, to, path, NULL};
      for (size_t i = 0; i < from->arity && i < to->arity; i++) {
        Type *param = from->parameters[i];
        if (signature_parameter(from, param) && param->syntax->annotation &&
            !assignable(to->parameters[i], param->element, depth + 1, &pair)) {
          return 0;
        }
      }
      return signature_assignable(from, to, depth, &pair);
    }
    for (Type *required = to; required; required = required->next) {
      Type *candidate = from;
      for (; candidate; candidate = candidate->next) {
        Node *decl = candidate->syntax;
        Node *erased =
            decl && (decl->kind == N_TYPE_FUNCTION || decl->kind == N_FUNCTION)
                ? decl->type_parameters
                : NULL;
        TypePair pair = {candidate, required, path, erased};
        if (candidate->constructor == required->constructor &&
            signature_assignable(candidate, required, depth, &pair)) {
          break;
        }
      }
      if (!candidate) {
        return 0;
      }
    }
    return 1;
  }
  if (from->kind == ZX_OBJECT) {
    for (const TypePair *seen = path; seen; seen = seen->parent) {
      if (seen->from == from && seen->to == to) {
        return 1;
      }
    }
    TypePair pair = {from, to, path, NULL};
    path = &pair;
    for (int i = 0; i < 2; i++) {
      if (to->disposal[i] &&
          !assignable(from->disposal[i], to->disposal[i], depth + 1, path)) {
        return 0;
      }
    }
    for (Symbol *p = to->properties; p; p = p->next) {
      Symbol *q = from->properties;
      for (; q; q = q->next) {
        if (!strcmp(p->name, q->name)) {
          break;
        }
      }
      if (q && q->declaration != p->declaration &&
          ((p->declaration && (p->declaration->flags & F_PRIVATE)) ||
           (q->declaration && (q->declaration->flags & F_PRIVATE)))) {
        return 0;
      }
      if (q && q->optional && !p->optional) {
        return 0;
      }
      Type text = {.kind = ZX_STRING};
      Type method = {.kind = ZX_FUNCTION, .result = &text};
      Type *value = q                              ? q->type
                    : !strcmp(p->name, "toString") ? &method
                                                   : from->element;
      if (!value) {
        if (!p->optional) {
          return 0;
        }
        continue;
      }
      // Optional properties accept an explicitly supplied undefined value
      // under the frontend's strict (non-exact-optional) TypeScript rules.
      Type absent = {.kind = ZX_VOID},
           optional = {.kind = TYPE_UNION, .element = p->type, .result = &absent};
      if (!assignable(value, p->optional ? &optional : p->type, depth + 1, path)) {
        return 0;
      }
    }
    if (to->number_index) {
      Type *index = from->number_index ? from->number_index : from->element;
      if (index && !assignable(index, to->number_index, depth + 1, path)) {
        return 0;
      }
      for (Symbol *p = from->properties; p; p = p->next) {
        if (p->name[0] && !p->name[strspn(p->name, "0123456789")] &&
            !assignable(p->type, to->number_index, depth + 1, path)) {
          return 0;
        }
      }
    }
    if (to->element) {
      // Interfaces can gain fields through declaration merging; unlike object
      // literals, their named fields do not imply a string index signature.
      if (!from->element && from->syntax && from->syntax->kind == N_INTERFACE &&
          to->element->kind != TYPE_ANY) {
        return 0;
      }
      if (from->element && !assignable(from->element, to->element, depth + 1, path)) {
        return 0;
      }
      for (Symbol *p = from->properties; p; p = p->next) {
        if (!assignable(p->type, to->element, depth + 1, path)) {
          return 0;
        }
      }
    }
  }
  return 1;
}

int check_assignable(Type *from, Type *to, unsigned depth) {
  return assignable(from, to, depth, NULL);
}

int check_implementation(Type *implementation, Type *overload) {
  Type from = *implementation, to = *overload;
  TypePair impl = {&from, &to, NULL, from.syntax ? from.syntax->type_parameters : NULL};
  TypePair sig = {&from, &to, &impl, to.syntax ? to.syntax->type_parameters : NULL};
  if (to.result->kind != ZX_VOID && !assignable(from.result, to.result, 0, &sig) &&
      !assignable(to.result, from.result, 0, &sig)) {
    return 0;
  }
  /* Implementations may return a union of their overload results. Parameter
   * compatibility still follows the ordinary signature relation. */
  from.result = to.result;
  from.next = to.next = NULL;
  return signature_assignable(&from, &to, 0, &sig);
}
