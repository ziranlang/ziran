#include "check.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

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
  if (t->library_name && !strcmp(t->library_name, "globalThis") && t->scope) {
    if (!strcmp(name, "globalThis")) {
      return t;
    }
    Symbol *s = frontend_find(t->scope, name, 0);
    if (!s ||
        (s->scope != f->builtins && s->declaration &&
         s->declaration->kind != N_FUNCTION && !(s->declaration->flags & F_VAR))) {
      return NULL;
    }
    Node value = {.kind = N_NAME,
                  .text = name,
                  .symbol = s,
                  .source = s->declaration ? s->declaration->source : NULL};
    return frontend_infer(f, t->scope, &value);
  }
  for (Symbol *p = t->properties; p; p = p->next) {
    if (!strcmp(p->name, name)) {
      Type *value = frontend_expand_application(f, p->type);
      if (value->kind == ZX_FUNCTION && value->syntax &&
          value->syntax->kind == N_TYPE_FUNCTION && value->syntax->a &&
          value->syntax->a->kind == N_TYPE_NAME &&
          !strcmp(value->syntax->a->text, "this")) {
        Type *bound = frontend_primitive(f, ZX_FUNCTION);
        *bound = *value;
        bound->result = t;
        value = bound;
      }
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
    if ((t->kind == ZX_OBJECT || t->kind == ZX_FUNCTION) && t->number_index) {
      return t->number_index;
    }
    if (t->kind == ZX_ARRAY &&
        (!t->syntax || t->syntax->kind != N_TYPE_TUPLE || t->rest)) {
      return t->rest ? t->result : t->element;
    }
  }
  if ((t->kind == ZX_OBJECT || t->kind == ZX_FUNCTION) && t->element) {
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

/* Offer spelling suggestions only on the unknown-name error path. Keep
 * the edit distance bounded and exclude internal names and type aliases. */
const char *frontend_suggest_binding(Scope *scope, const char *name) {
  size_t length = strlen(name);
  if (length < 3 || length > 64) {
    return NULL;
  }
  /* Short names only get spelling suggestions for a case mismatch. */
  size_t best = length <= 3 ? 1 : length / 3 + 1;
  if (best > 4) {
    best = 4;
  }
  const char *suggestion = NULL;
  for (; scope; scope = scope->parent) {
    for (Symbol *s = scope->symbols; s; s = s->next) {
      if (s->is_type || !isalpha((unsigned char)*s->name)) {
        continue;
      }
      size_t size = strlen(s->name);
      if (size + best <= length || length + best <= size) {
        continue;
      }
      size_t row[65];
      for (size_t i = 0; i <= length; i++) {
        row[i] = i;
      }
      for (size_t j = 1; j <= size; j++) {
        size_t diagonal = row[0];
        row[0] = j;
        for (size_t i = 1; i <= length; i++) {
          size_t replace = diagonal + (tolower((unsigned char)name[i - 1]) !=
                                       tolower((unsigned char)s->name[j - 1]));
          size_t edit = (row[i] < row[i - 1] ? row[i] : row[i - 1]) + 1;
          diagonal = row[i];
          row[i] = replace < edit ? replace : edit;
        }
      }
      if (row[length] < best) {
        best = row[length];
        suggestion = s->name;
      }
    }
  }
  return suggestion;
}

const char *frontend_suggest_member(Frontend *f, Type *object, const char *name) {
  if (object->kind == TYPE_UNION) {
    const char *suggestion = frontend_suggest_member(f, object->element, name);
    if (!suggestion) {
      suggestion = frontend_suggest_member(f, object->result, name);
    }
    return suggestion && check_property(f, object, suggestion) ? suggestion : NULL;
  }
  if (object->syntax && object->syntax->kind == N_TYPE_PARAMETER && object->element) {
    return frontend_suggest_member(f, object->element, name);
  }
  return frontend_suggest_binding(&(Scope){.symbols = object->properties}, name);
}
