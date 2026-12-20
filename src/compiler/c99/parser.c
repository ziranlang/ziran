#include "c99.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Recursive-descent C99 parser producing typed expressions and statements.
 * Conversions required by the standard (promotions, usual arithmetic
 * conversions, array and function decay, assignment conversions) are inserted
 * here as explicit cast nodes so lowering stays mechanical. */

static CExpr *expression(C99 *c);
static CExpr *assignment_expression(C99 *c);
static CExpr *conditional_expression(C99 *c);
static CExpr *cast_expression(C99 *c);
static CExpr *unary_expression(C99 *c);
static CType *parse_type_name(C99 *c);
static CStmt *statement(C99 *c);
static CExpr *initializer(C99 *c);
static size_t initializer_count(CExpr *init);
static void declaration(C99 *c, CStmt *block);
static CExpr *constant_expression(C99 *c);
static void declarator(C99 *c, CType *base, const char **name, CType **out);
static int storage_of(int keyword);

static CTok *peek(C99 *c) {
  return c->at < c->count ? &c->tokens[c->at] : NULL;
}

static int kind(C99 *c) {
  return c->at < c->count ? c->tokens[c->at].kind : C_TOK_END;
}

static int next_kind(C99 *c) {
  return c->at + 1 < c->count ? c->tokens[c->at + 1].kind : C_TOK_END;
}

static int accept(C99 *c, int k) {
  if (kind(c) == k) {
    c->line = c->tokens[c->at].line;
    c->file = c->tokens[c->at].file;
    c->at++;
    return 1;
  }
  return 0;
}

static void expect(C99 *c, int k, const char *what) {
  if (!accept(c, k)) {
    CTok *t = peek(c);
    c99_error(c, c->line, c->file, "expected %s before %s", what,
              t && t->text ? t->text : "end of file");
  }
}

static void *node_memory(C99 *c, size_t size) {
  return source_alloc(&c->frontend->arena, size);
}

static CExpr *new_expr(C99 *c, int expr_kind) {
  CExpr *e = node_memory(c, sizeof *e);
  *e = (CExpr){.kind = expr_kind, .line = c->line, .file = c->file};
  return e;
}

static CStmt *new_stmt(C99 *c, int stmt_kind) {
  CStmt *s = node_memory(c, sizeof *s);
  *s = (CStmt){.kind = stmt_kind, .line = c->line, .file = c->file};
  return s;
}

static CScope *push_scope(C99 *c) {
  CScope *scope = node_memory(c, sizeof *scope);
  *scope = (CScope){.parent = c->scope};
  c->scope = scope;
  return scope;
}

static void pop_scope(C99 *c) {
  c->scope = c->scope->parent;
}

static CVar *declare_in(C99 *c, CScope *scope, const char *name, CType *type,
                        int storage) {
  for (CVar *v = scope->vars; v; v = v->next) {
    if (!strcmp(v->name, name)) {
      c99_error(c, c->line, c->file, "redeclaration of %s", name);
    }
  }
  CVar *v = node_memory(c, sizeof *v);
  *v = (CVar){
      .name = name, .type = type, .storage = storage, .slot = -1, .next = scope->vars};
  scope->vars = v;
  return v;
}

static CVar *declare(C99 *c, const char *name, CType *type, int storage) {
  return declare_in(c, c->scope, name, type, storage);
}

static CVar *lookup(C99 *c, const char *name) {
  for (CScope *s = c->scope; s; s = s->parent) {
    for (CVar *v = s->vars; v; v = v->next) {
      if (!strcmp(v->name, name)) {
        return v;
      }
    }
  }
  return NULL;
}

static CRecord *lookup_record(C99 *c, const char *tag) {
  for (CScope *s = c->scope; s; s = s->parent) {
    for (CRecord *r = s->records; r; r = r->next) {
      if (!strcmp(r->tag, tag)) {
        return r;
      }
    }
  }
  return NULL;
}

/* True when the current token can begin declaration-specifiers (C99 6.7.2
 * ambiguity rule: type keywords, storage classes and typedef names start a
 * declaration rather than an expression statement). */
static int is_type_kind(C99 *c) {
  switch (kind(c)) {
  case C_KW_VOID:
  case C_KW_CHAR:
  case C_KW_SHORT:
  case C_KW_INT:
  case C_KW_LONG:
  case C_KW_FLOAT:
  case C_KW_DOUBLE:
  case C_KW_SIGNED:
  case C_KW_UNSIGNED:
  case C_KW_COMPLEX:
  case C_KW_BOOL:
  case C_KW_VALUE:
  case C_KW_STRUCT:
  case C_KW_UNION:
  case C_KW_ENUM:
  case C_KW_CONST:
  case C_KW_VOLATILE:
  case C_KW_TYPEDEF:
  case C_KW_EXTERN:
  case C_KW_STATIC:
  case C_KW_AUTO:
  case C_KW_REGISTER:
  case C_KW_INLINE:
    return 1;
  case C_TOK_NAME: {
    CVar *v = lookup(c, c->tokens[c->at].text);
    return v && v->storage == 3;
  }
  default:
    return 0;
  }
}

/* Constant expression evaluation over typed trees. */

static uint64_t const_integer_bits(uint64_t value, CType *type) {
  switch (type->kind) {
  case C_BOOL:
    return value != 0;
  case C_CHAR:
  case C_SCHAR:
    return (uint64_t)(int8_t)value;
  case C_UCHAR:
    return (uint8_t)value;
  case C_SHORT:
    return (uint64_t)(int16_t)value;
  case C_USHORT:
    return (uint16_t)value;
  case C_INT:
  case C_ENUM:
    return (uint64_t)(int32_t)value;
  case C_UINT:
    return (uint32_t)value;
  default:
    return value;
  }
}

static uint64_t const_eval(C99 *c, CExpr *e);

static uint64_t const_binary(C99 *c, CExpr *e) {
  uint64_t a = const_eval(c, e->a);
  uint64_t b = const_eval(c, e->b);
  int is_unsigned = e->a->type->is_unsigned;
  int64_t sa = (int64_t)a, sb = (int64_t)b;
  switch (e->op) {
  case '+':
    return a + b;
  case '-':
    return a - b;
  case '*':
    return a * b;
  case '/':
  case '%':
    if (!b) {
      c99_error(c, e->line, e->file, "division by zero in constant expression");
    }
    if (!is_unsigned && sa == INT64_MIN && sb == -1) {
      c99_error(c, e->line, e->file, "integer overflow in constant expression");
    }
    if (is_unsigned) {
      return e->op == '/' ? a / b : a % b;
    }
    return (uint64_t)(e->op == '/' ? sa / sb : sa % sb);
  case C_TOK_SHIFT_LEFT:
  case C_TOK_SHIFT_RIGHT:
    if (b >= c99_width(e->a->type) * 8) {
      c99_error(c, e->line, e->file, "shift count out of range in constant expression");
    }
    if (e->op == C_TOK_SHIFT_LEFT) {
      return a << b;
    }
    return is_unsigned ? a >> b : (uint64_t)(sa >> b);
  case '&':
    return a & b;
  case '^':
    return a ^ b;
  case '|':
    return a | b;
  case '<':
    return is_unsigned ? a < b : sa < sb;
  case '>':
    return is_unsigned ? a > b : sa > sb;
  case C_TOK_LESS_EQUAL:
    return is_unsigned ? a <= b : sa <= sb;
  case C_TOK_GREATER_EQUAL:
    return is_unsigned ? a >= b : sa >= sb;
  case C_TOK_EQUAL:
    return a == b;
  case C_TOK_NOT_EQUAL:
    return a != b;
  default:
    c99_error(c, e->line, e->file, "not a constant expression");
  }
}

static uint64_t const_eval(C99 *c, CExpr *e) {
  if (!c99_is_integer(e->type)) {
    c99_error(c, e->line, e->file, "constant expression requires an integer");
  }
  switch (e->kind) {
  case CX_INT:
    return const_integer_bits(e->integer, e->type);
  case CX_CAST:
    if (e->a->kind == CX_FLOAT && e->type->kind == C_BOOL) {
      return e->a->number != 0;
    }
    if (e->a->kind == CX_FLOAT && e->a->number >= -0x1p63 && e->a->number < 0x1p64) {
      double value = e->a->number;
      uint64_t bits = value < 0 ? (uint64_t)(int64_t)value : (uint64_t)value;
      return const_integer_bits(bits, e->type);
    }
    return const_integer_bits(const_eval(c, e->a), e->type);
  case CX_UNARY: {
    uint64_t value = const_eval(c, e->a);
    switch (e->op) {
    case '+':
      return value;
    case '-':
      return const_integer_bits(0 - value, e->type);
    case '~':
      return const_integer_bits(~value, e->type);
    case '!':
      return !value;
    default:
      c99_error(c, e->line, e->file, "not a constant expression");
    }
  }
  case CX_BINARY:
    return const_integer_bits(const_binary(c, e), e->type);
  case CX_LOGICAL:
    if (e->op == C_TOK_LOGICAL_AND) {
      return const_eval(c, e->a) && const_eval(c, e->b);
    }
    return const_eval(c, e->a) || const_eval(c, e->b);
  case CX_CONDITIONAL:
    return const_eval(c, const_eval(c, e->a) ? e->b : e->c);
  case CX_SIZEOF_TYPE:
    return c99_sizeof(c, e->cast);
  default:
    c99_error(c, e->line, e->file, "not a constant expression");
  }
}

static long long const_int(C99 *c, CExpr *e) {
  return (long long)const_eval(c, e);
}

static CType *pointer_to(C99 *c, CType *base) {
  CType *t = c99_new_type(c, C_POINTER);
  t->base = base;
  return t;
}

static CType *array_of(C99 *c, CType *base, size_t count) {
  CType *t = c99_new_type(c, C_ARRAY);
  t->base = base;
  t->count = count;
  return t;
}

static CType *function_type(C99 *c, CType *result) {
  CType *t = c99_new_type(c, C_FUNCTION);
  t->base = result;
  return t;
}

static void add_param(C99 *c, CType *fn, CType *param) {
  size_t n = fn->param_count;
  if (!n || !(n & (n - 1))) {
    if (n > SIZE_MAX / 2 / sizeof *fn->params) {
      zx_error("too many function parameters");
    }
    CType **params = node_memory(c, (n ? 2 * n : 1) * sizeof *params);
    if (n) {
      memcpy(params, fn->params, n * sizeof *params);
    }
    fn->params = params;
    size_t *lines = node_memory(c, (n ? 2 * n : 1) * sizeof *lines);
    if (n) {
      memcpy(lines, fn->param_lines, n * sizeof *lines);
    }
    fn->param_lines = lines;
  }
  fn->param_lines[fn->param_count] = 0;
  fn->params[fn->param_count++] = param;
}

/* Parses one struct/union body after the keyword and optional tag. */
static CRecord *record_specifier(C99 *c, int is_union, const char *tag) {
  CRecord *record = NULL;
  if (tag) {
    record = lookup_record(c, tag);
    if (!record) {
      record = node_memory(c, sizeof *record);
      *record = (CRecord){.tag = tag, .is_union = is_union};
      record->next = c->scope->records;
      c->scope->records = record;
    } else if (record->is_union != is_union) {
      c99_error(c, c->line, c->file, "%s redeclared as %s", tag,
                is_union ? "union" : "struct");
    }
  } else {
    static int anonymous_count = 0;
    char tag_buffer[32];
    snprintf(tag_buffer, sizeof tag_buffer, "<anonymous.%d>", anonymous_count++);
    size_t length = strlen(tag_buffer);
    char *name = node_memory(c, length + 1);
    memcpy(name, tag_buffer, length + 1);
    record = node_memory(c, sizeof *record);
    *record = (CRecord){.tag = name, .is_union = is_union};
    record->next = c->scope->records;
    c->scope->records = record;
  }
  if (accept(c, '{')) {
    if (record->complete) {
      c99_error(c, c->line, c->file, "redefinition of %s %s",
                is_union ? "union" : "struct", tag ? tag : record->tag);
    }
    while (!accept(c, '}')) {
      /* Record declarations carry line annotations, so a member's line must
       * be the line its own tokens start on, not the previous token's. */
      size_t member_line = kind(c) == C_TOK_END ? c->line : peek(c)->line;
      CType *base = parse_type_name(c);
      if (!base) {
        c99_error(c, c->line, c->file, "member type expected");
      }
      for (;;) {
        CType *member_type = NULL;
        const char *member_name = NULL;
        declarator(c, base, &member_name, &member_type);
        int bit_field = accept(c, ':');
        unsigned bit_width = 0;
        if (bit_field) {
          long long width = const_int(c, constant_expression(c));
          size_t bits = c99_width(member_type) * 8;
          if (!c99_is_integer(member_type) || bits > 32 || width < 0 ||
              (unsigned long long)width > bits ||
              (member_type->kind == C_BOOL && width > 1) || (member_name && !width)) {
            c99_error(c, c->line, c->file, "invalid bit-field width or type");
          }
          bit_width = (unsigned)width;
        } else if (!member_name) {
          c99_error(c, c->line, c->file, "struct member needs a name");
        }
        for (CMember *m = record->members; m; m = m->next) {
          if (m->name && member_name && !strcmp(m->name, member_name)) {
            c99_error(c, c->line, c->file, "duplicate member %s", member_name);
          }
        }
        CMember *m = node_memory(c, sizeof *m);
        *m = (CMember){.name = member_name,
                       .type = member_type,
                       .bit_field = bit_field,
                       .bit_width = bit_width,
                       .line = member_line};
        if (!record->members) {
          record->members = m;
        } else {
          CMember *last = record->members;
          while (last->next) {
            last = last->next;
          }
          last->next = m;
        }
        if (accept(c, ',')) {
          continue;
        }
        expect(c, ';', "';'");
        break;
      }
    }
    c99_complete_record(c, record);
  }
  return record;
}

static CType *enum_specifier(C99 *c) {
  CType *type = c99_new_type(c, C_ENUM);
  const char *tag = NULL;
  if (kind(c) == C_TOK_NAME) {
    tag = c->tokens[c->at++].text;
  }
  if (accept(c, '{')) {
    CEnum *enumeration = node_memory(c, sizeof *enumeration);
    *enumeration = (CEnum){.tag = tag};
    type->enumeration = enumeration;
    if (tag) {
      for (CEnumTag *existing = c->scope->enums; existing; existing = existing->next) {
        if (!strcmp(existing->name, tag)) {
          c99_error(c, c->line, c->file, "redefinition of enum %s", tag);
        }
      }
      CEnumTag *entry = node_memory(c, sizeof *entry);
      *entry = (CEnumTag){tag, type, c->scope->enums};
      c->scope->enums = entry;
    }
    long long value = 0;
    while (!accept(c, '}')) {
      if (kind(c) != C_TOK_NAME) {
        c99_error(c, c->line, c->file, "enumerator name expected");
      }
      const char *name = c->tokens[c->at].text;
      size_t line = c->tokens[c->at].line;
      c->at++;
      if (accept(c, '=')) {
        value = const_int(c, constant_expression(c));
      }
      CVar *constant = declare(c, name, c99_int_type(C_INT), 4);
      constant->enum_value = value;
      CEnumerator *member = node_memory(c, sizeof *member);
      *member = (CEnumerator){name, value, enumeration->members, line};
      enumeration->members = member;
      enumeration->count++;
      value++;
      if (!accept(c, ',')) {
        expect(c, '}', "'}' or ','");
        break;
      }
    }
  } else if (tag) {
    for (CScope *scope = c->scope; scope; scope = scope->parent) {
      for (CEnumTag *entry = scope->enums; entry; entry = entry->next) {
        if (!strcmp(entry->name, tag)) {
          return entry->type;
        }
      }
    }
    c99_error(c, c->line, c->file, "unknown enum %s", tag);
  } else {
    c99_error(c, c->line, c->file, "enum definition expected");
  }
  return type;
}

static unsigned qualifier_token(int token) {
  switch (token) {
  case C_KW_CONST:
    return C_QUAL_CONST;
  case C_KW_VOLATILE:
    return C_QUAL_VOLATILE;
  case C_KW_RESTRICT:
    return C_QUAL_RESTRICT;
  default:
    return 0;
  }
}

static CType *qualified_type(C99 *c, CType *type, unsigned qualifiers) {
  if (!type || !qualifiers) {
    return type;
  }
  CType *qualified = node_memory(c, sizeof *qualified);
  *qualified = *type;
  if (type->kind == C_ARRAY) {
    qualified->base = qualified_type(c, type->base, qualifiers);
  } else {
    qualified->qualifiers |= qualifiers;
  }
  return qualified;
}

/* Parses declaration-specifiers into a base type; NULL when absent. */
static CType *parse_type_name(C99 *c) {
  int storage = 0, longs = 0, saw_complex = 0;
  unsigned qualifiers = 0;
  int saw_void = 0, saw_char = 0, saw_short = 0, saw_int = 0, saw_float = 0;
  int saw_double = 0, saw_signed = 0, saw_unsigned = 0, saw_bool = 0;
  CType *from_typedef = NULL;
  CType *record_type = NULL;
  CType *enum_type = NULL;
  for (;;) {
    int k = kind(c);
    if (k == C_KW_COMPLEX) {
      saw_complex = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_VALUE) {
      from_typedef = c99_new_type(c, C_VALUE);
      c->at++;
      continue;
    }
    if (k == C_KW_TYPEDEF || k == C_KW_EXTERN || k == C_KW_STATIC || k == C_KW_AUTO ||
        k == C_KW_REGISTER) {
      storage = k;
      c->at++;
      continue;
    }
    unsigned qualifier = qualifier_token(k);
    if (qualifier || k == C_KW_INLINE) {
      qualifiers |= qualifier;
      c->at++;
      continue;
    }
    if (k == C_KW_VOID) {
      saw_void = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_CHAR) {
      saw_char = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_SHORT) {
      saw_short = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_INT) {
      saw_int = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_LONG) {
      longs++;
      c->at++;
      continue;
    }
    if (k == C_KW_FLOAT) {
      saw_float = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_DOUBLE) {
      saw_double = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_SIGNED) {
      saw_signed = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_UNSIGNED) {
      saw_unsigned = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_BOOL) {
      saw_bool = 1;
      c->at++;
      continue;
    }
    if (k == C_KW_STRUCT || k == C_KW_UNION) {
      c->at++;
      const char *tag = NULL;
      if (kind(c) == C_TOK_NAME) {
        tag = c->tokens[c->at].text;
        c->at++;
      }
      record_type = c99_new_type(c, C_RECORD);
      record_type->record = record_specifier(c, k == C_KW_UNION, tag);
      continue;
    }
    if (k == C_KW_ENUM) {
      c->at++;
      enum_type = enum_specifier(c);
      continue;
    }
    if (k == C_TOK_NAME && !from_typedef && !record_type && !enum_type && !saw_void &&
        !saw_char && !saw_short && !saw_int && !longs && !saw_float && !saw_double &&
        !saw_signed && !saw_unsigned && !saw_bool) {
      CVar *v = lookup(c, c->tokens[c->at].text);
      if (v && v->storage == 3) {
        from_typedef = v->type;
        c->at++;
        continue;
      }
    }
    break;
  }
  c->storage_hint = storage_of(storage);
  if (saw_complex && ((!saw_float && !saw_double) || saw_unsigned || saw_signed)) {
    c99_error(c, c->line, c->file, "_Complex needs a floating type");
  }
  if (saw_int && (longs || saw_short)) {
    saw_int = 0;
  }
  /* The portable ABI represents long double with binary64. */
  if (saw_double && longs == 1 && !saw_unsigned && !saw_signed) {
    longs = 0;
  }
  int combos = (saw_void != 0) + (saw_char != 0) + (saw_short != 0) + (saw_int != 0) +
               (saw_float != 0) + (saw_double != 0) + (saw_bool != 0) +
               (from_typedef != 0) + (record_type != 0) + (enum_type != 0) +
               (longs != 0);
  if (combos > 1) {
    c99_error(c, c->line, c->file, "conflicting type specifiers");
  }
  if (longs && saw_double) {
    c99_error(c, c->line, c->file,
              "long double is not supported in the portable target");
  }
  CType *type = from_typedef ? from_typedef : record_type ? record_type : enum_type;
  if (!type) {
    int primitive;
    if (saw_void) {
      primitive = C_VOID;
    } else if (saw_bool) {
      primitive = C_BOOL;
    } else if (saw_char) {
      primitive = saw_unsigned ? C_UCHAR : saw_signed ? C_SCHAR : C_CHAR;
    } else if (saw_short) {
      primitive = saw_unsigned ? C_USHORT : C_SHORT;
    } else if (longs >= 2) {
      primitive = saw_unsigned ? C_ULLONG : C_LLONG;
    } else if (longs == 1) {
      primitive = saw_unsigned ? C_ULONG : C_LONG;
    } else if (saw_float) {
      primitive = saw_complex ? C_FLOAT_COMPLEX : C_FLOAT;
    } else if (saw_double) {
      primitive = saw_complex ? C_DOUBLE_COMPLEX : C_DOUBLE;
    } else if (saw_int || saw_signed || saw_unsigned) {
      primitive = saw_unsigned ? C_UINT : C_INT;
    } else {
      return NULL;
    }
    type = c99_int_type(primitive);
  }
  return qualified_type(c, type, qualifiers);
}

static int storage_of(int keyword) {
  switch (keyword) {
  case C_KW_TYPEDEF:
    return 3;
  case C_KW_EXTERN:
    return 2;
  case C_KW_STATIC:
    return 1;
  default:
    return 0;
  }
}

/* C99 still permits identifier-list definitions. Keep the order of the
 * identifiers, independent of the order of the following declarations. */
static void identifier_parameters(C99 *c, CType *fn) {
  do {
    if (kind(c) != C_TOK_NAME) {
      c99_error(c, c->line, c->file, "expected parameter name");
    }
    declare(c, c->tokens[c->at++].text, NULL, 0);
    add_param(c, fn, NULL);
  } while (accept(c, ','));
  expect(c, ')', "')' after parameter names");
  while (is_type_kind(c)) {
    CType *base = parse_type_name(c);
    c->storage_hint = 0;
    do {
      const char *name = NULL;
      CType *type = NULL;
      declarator(c, base, &name, &type);
      CVar *v = c->scope->vars;
      while (v && name && strcmp(v->name, name)) {
        v = v->next;
      }
      if (!name || !v || v->type || !type || type->kind == C_VOID) {
        c99_error(c, c->line, c->file, "invalid parameter declaration");
      }
      if (type->kind == C_ARRAY) {
        type = pointer_to(c, type->base);
      } else if (type->kind == C_FUNCTION) {
        type = pointer_to(c, type);
      }
      v->type = type;
    } while (accept(c, ','));
    expect(c, ';', "';' after parameter declaration");
  }
  size_t i = fn->param_count;
  for (CVar *v = c->scope->vars; v; v = v->next) {
    if (v->storage != 0) {
      continue;
    }
    if (!v->type) {
      c99_error(c, c->line, c->file, "missing parameter type for %s", v->name);
    }
    fn->params[--i] = v->type;
  }
  if (kind(c) != '{') {
    c99_error(c, c->line, c->file, "identifier list requires a function body");
  }
}

/* Parameter list shared by function declarators. */
static void parameter_list(C99 *c, CType *fn) {
  if (accept(c, ')')) {
    return;
  }
  if (kind(c) == C_KW_VOID && next_kind(c) == ')') {
    c->at += 2;
    return;
  }
  push_scope(c);
  if (kind(c) == C_TOK_NAME && !is_type_kind(c)) {
    identifier_parameters(c, fn);
    return;
  }
  for (;;) {
    if (accept(c, ')')) {
      break;
    }
    if (accept(c, C_TOK_ELLIPSIS)) {
      if (!fn->param_count) {
        c99_error(c, c->line, c->file, "ellipsis requires a named parameter");
      }
      expect(c, ')', "')' after ellipsis");
      fn->variadic = 1;
      /* The named signature stays unchanged. C callers supply one additional
       * argument pointing to the promoted values in declaration order. */
      declare(c, "__c_va_base", pointer_to(c, c99_int_type(C_UCHAR)), 0);
      break;
    }
    /* Same rule as members: the parameter's own first token carries its line
     * for line annotations. Keep one annotated parameter per line. */
    size_t param_line = kind(c) == C_TOK_END ? c->line : peek(c)->line;
    CType *param_base = parse_type_name(c);
    if (!param_base) {
      c99_error(c, c->line, c->file, "parameter type expected");
    }
    const char *param_name = NULL;
    CType *param_type = NULL;
    declarator(c, param_base, &param_name, &param_type);
    if (!param_type) {
      c99_error(c, c->line, c->file, "parameter needs a type");
    }
    if (param_type->kind == C_ARRAY) {
      param_type = pointer_to(c, param_type->base);
    }
    if (param_type->kind == C_FUNCTION) {
      param_type = pointer_to(c, param_type);
    }
    if (param_name) {
      declare(c, param_name, param_type, 0);
    }
    add_param(c, fn, param_type);
    fn->param_lines[fn->param_count - 1] = param_line;
    if (accept(c, ',')) {
      continue;
    }
    expect(c, ')', "')' or ','");
    break;
  }
  if (kind(c) != '{') {
    /* No body follows (prototype or abstract declarator): the parameter
     * scope ends here. For a definition the external-declaration caller
     * pops it after the compound statement. */
    pop_scope(c);
  }
}

/* Declarator: pointers, then direct-declarator. Fills name (NULL for abstract
 * declarators) and builds the derived type over base. */
/* Parses trailing [ ] and ( ) suffixes over base, building nesting so the
 * first suffix read becomes the outer type (C builds types from the
 * identifier outward). */
static CType *type_suffix(C99 *c, CType *base) {
  if (accept(c, '[')) {
    size_t count = 0;
    if (kind(c) != ']') {
      long long bound = const_int(c, constant_expression(c));
      if (bound <= 0) {
        c99_error(c, c->line, c->file, "array size must be positive");
      }
      if ((unsigned long long)bound > SIZE_MAX) {
        c99_error(c, c->line, c->file, "array size exceeds the portable address range");
      }
      count = (size_t)bound;
    }
    expect(c, ']', "']'");
    CType *inner = type_suffix(c, base);
    return array_of(c, inner, count);
  }
  if (accept(c, '(')) {
    CType *fn = function_type(c, base);
    parameter_list(c, fn);
    return type_suffix(c, fn);
  }
  return base;
}

static void declarator(C99 *c, CType *base, const char **name, CType **out) {
  CType *type = base;
  while (accept(c, '*')) {
    type = pointer_to(c, type);
    unsigned qualifier;
    while ((qualifier = qualifier_token(kind(c)))) {
      type->qualifiers |= qualifier;
      c->at++;
    }
  }
  if (kind(c) == '(' && !is_type_kind(c) && next_kind(c) != ')') {
    /* Nested declarator: suffixes after the group apply inside the inner
     * pointer/array layers. Parse the inner over a placeholder and splice
     * the outer suffix chain at the placeholder position. */
    c->at++;
    const char *inner_name = NULL;
    CType *inner = NULL;
    CType placeholder = {.kind = C_VOID};
    declarator(c, &placeholder, &inner_name, &inner);
    expect(c, ')', "')'");
    CType *suffix = type_suffix(c, type);
    CType *link = inner;
    while (link && link->base != &placeholder) {
      link = link->base;
    }
    if (!link) {
      c99_error(c, c->line, c->file, "internal declarator splice failure");
    }
    link->base = suffix;
    *name = inner_name;
    *out = inner == &placeholder ? suffix : inner;
    return;
  }
  if (kind(c) == C_TOK_NAME) {
    *name = c->tokens[c->at].text;
    c->at++;
  }
  *out = type_suffix(c, type);
}

/* Expressions */

static CExpr *cast_expr(C99 *c, CExpr *e, CType *target) {
  if (e->type == target) {
    return e;
  }
  CExpr *cast = new_expr(c, CX_CAST);
  cast->type = target;
  cast->cast = target;
  cast->a = e;
  return cast;
}

static CType *decay(C99 *c, CExpr *e) {
  (void)c;
  if (e->type->kind == C_ARRAY) {
    e->type = pointer_to(c, e->type->base);
  } else if (e->type->kind == C_FUNCTION) {
    e->type = pointer_to(c, e->type);
  }
  return e->type;
}

static CExpr *primary_expression(C99 *c) {
  int k = kind(c);
  if (k == '(') {
    c->at++;
    CExpr *e = expression(c);
    expect(c, ')', "')'");
    return e;
  }
  if (k == C_TOK_INT || k == C_TOK_CHAR) {
    CTok *t = &c->tokens[c->at++];
    CExpr *e = new_expr(c, CX_INT);
    e->integer = t->integer;
    e->type = c99_int_type(k == C_TOK_CHAR ? C_INT : t->literal_kind);
    return e;
  }
  if (k == C_TOK_FLOAT) {
    CTok *t = &c->tokens[c->at++];
    CExpr *e = new_expr(c, CX_FLOAT);
    e->number = t->number;
    e->type = c99_int_type(t->literal_kind);
    return e;
  }
  if (k == C_TOK_STRING) {
    CTok *t = &c->tokens[c->at++];
    CExpr *e = new_expr(c, CX_STRING);
    e->text = t->text;
    int wide = t->literal_kind == C_INT;
    size_t total = t->length;
    while (kind(c) == C_TOK_STRING) {
      CTok *more = &c->tokens[c->at++];
      wide |= more->literal_kind == C_INT;
      char *joined = node_memory(c, total + more->length);
      memcpy(joined, e->text, total);
      memcpy(joined + total, more->text, more->length);
      e->text = joined;
      total += more->length;
    }
    if (wide) {
      char *data = node_memory(c, 4 * total + 4);
      size_t written = 0;
      for (size_t at = 0; at < total;) {
        unsigned value = c99_scalar(c, e->text, total, &at);
        for (unsigned byte = 0; byte < 4; byte++) {
          data[written++] = (char)(value >> (8 * byte));
        }
      }
      e->text = data;
      total = written;
    }
    e->length = total;
    e->type =
        array_of(c, c99_int_type(wide ? C_INT : C_CHAR), total / (wide ? 4 : 1) + 1);
    return e;
  }
  if (k == C_TOK_NAME) {
    const char *name = c->tokens[c->at].text;
    c->at++;
    const CTok *location = &c->tokens[c->at - 1];
    if (!strcmp(name, "__c_tgmath")) {
      /* Select an overload from the unevaluated argument's type. Only the
       * selected call is emitted, even when its argument has side effects. */
      expect(c, '(', "'(' after __c_tgmath");
      CType *input = assignment_expression(c)->type;
      expect(c, ',', "',' before real expression");
      CExpr *real = assignment_expression(c);
      expect(c, ',', "',' before complex expression");
      CExpr *imaginary = assignment_expression(c);
      expect(c, ')', "')' after type-generic expression");
      CExpr *chosen = c99_is_complex(input) ? imaginary : real;
      if (!c99_is_arithmetic(input)) {
        c99_error(c, c->line, c->file, "expected arithmetic argument");
      }
      if (input->kind == C_FLOAT || input->kind == C_FLOAT_COMPLEX) {
        return cast_expr(
            c, chosen,
            c99_int_type(c99_is_complex(chosen->type) ? C_FLOAT_COMPLEX : C_FLOAT));
      }
      return chosen;
    }
    if (!strcmp(name, "__FILE__") || (c->function_name && !strcmp(name, "__func__"))) {
      CExpr *e = new_expr(c, CX_STRING);
      const char *value = c->function_name;
      if (!strcmp(name, "__FILE__")) {
        value = location->file;
        /* Compiler headers travel with the SDK. Their physical install path
         * must not become part of a portable program's string constants. */
        const char *root = c->frontend->compiler_root;
        size_t n = strlen(root);
        const char headers[] = "/src/compiler/c99/include/";
        if (!strncmp(value, root, n) &&
            !strncmp(value + n, headers, sizeof(headers) - 1)) {
          value += n + sizeof(headers) - 1;
        }
      }
      size_t length = strlen(value);
      char *text = node_memory(c, length);
      memcpy(text, value, length);
      e->text = text;
      e->length = length;
      e->type = array_of(c, c99_int_type(C_CHAR), length + 1);
      return e;
    }
    if (!strcmp(name, "__LINE__")) {
      CExpr *e = new_expr(c, CX_INT);
      e->integer = location->line;
      e->type = c99_int_type(C_INT);
      return e;
    }
    CVar *v = lookup(c, name);
    if (!v) {
      c99_error(c, c->line, c->file, "use of undeclared identifier %s", name);
    }
    if (v->storage == 4) {
      CExpr *e = new_expr(c, CX_INT);
      e->integer = (unsigned long long)v->enum_value;
      e->type = c99_int_type(C_INT);
      return e;
    }
    if (v->storage == 3) {
      c99_error(c, c->line, c->file, "unexpected type name %s", name);
    }
    CExpr *e = new_expr(c, CX_NAME);
    e->text = name;
    e->type = v->type;
    e->cast = (CType *)v; /* variable resolution travels with the node */
    return e;
  }
  c99_error(c, c->line, c->file, "expected expression");
}

static CExpr *postfix_expression(C99 *c) {
  CExpr *e = primary_expression(c);
  for (;;) {
    int k = kind(c);
    if (k == '[') {
      c->at++;
      CExpr *index = expression(c);
      expect(c, ']', "']'");
      CType *left = decay(c, e);
      CType *right = decay(c, index);
      if (left->kind != C_POINTER || !c99_is_integer(right)) {
        c99_error(c, e->line, e->file, "subscript requires pointer and integer");
      }
      CExpr *subscript = new_expr(c, CX_INDEX);
      subscript->a = e;
      subscript->b = index;
      subscript->type = left->base;
      e = subscript;
      continue;
    }
    if (k == '(' &&
        ((e->type->kind == C_POINTER && e->type->base->kind == C_FUNCTION) ||
         e->type->kind == C_FUNCTION)) {
      CType *fn = e->type->kind == C_FUNCTION ? e->type : e->type->base;
      c->at++;
      CExpr *call = new_expr(c, CX_CALL);
      call->a = e;
      call->type = fn->base;
      CExpr **tail = &call->args;
      size_t position = 0;
      if (!accept(c, ')')) {
        for (;;) {
          CExpr *argument = assignment_expression(c);
          CType *target;
          if (position < fn->param_count) {
            target = fn->params[position];
          } else if (fn->variadic) {
            CType *actual = decay(c, argument);
            target = actual->kind == C_FLOAT ? c99_int_type(C_DOUBLE)
                                             : c99_promote(c, actual);
          } else {
            c99_error(c, argument->line, argument->file, "too many arguments");
          }
          CType *source = argument->type;
          if (target->kind == C_ARRAY || target->kind == C_FUNCTION) {
            decay(c, argument);
          } else if (target->kind == C_POINTER &&
                     (source->kind == C_FUNCTION || source->kind == C_ARRAY)) {
            /* Function and array designators decay to pointers. */
            argument->type = decay(c, argument);
          } else if (c99_is_arithmetic(target) && c99_is_arithmetic(source)) {
            argument = cast_expr(c, argument, target);
          } else if (target->kind == C_POINTER &&
                     (source->kind == C_POINTER || source->kind == C_ARRAY)) {
            /* pointer pass-through */
          } else if (target->kind == C_POINTER && argument->kind == CX_INT &&
                     argument->integer == 0) {
            argument = cast_expr(c, argument, target);
          } else if (target->kind != source->kind) {
            c99_error(c, argument->line, argument->file,
                      "incompatible argument type for parameter %zu", position + 1);
          }
          position++;
          *tail = argument;
          tail = &argument->next;
          if (accept(c, ',')) {
            continue;
          }
          expect(c, ')', "')' or ','");
          break;
        }
      }
      if (position < fn->param_count) {
        c99_error(c, call->line, call->file, "too few arguments to function");
      }
      if (e->kind == CX_NAME &&
          (!strcmp(e->text, "__zxv_import") || !strcmp(e->text, "__zxv_load"))) {
        int side_effect = !strcmp(e->text, "__zxv_load");
        CExpr *path = call->args;
        if (position != (side_effect ? 1u : 2u) || path->kind != CX_STRING ||
            memchr(path->text, 0, path->length) ||
            (!side_effect && (path->next->kind != CX_STRING ||
                              memchr(path->next->text, 0, path->next->length)))) {
          c99_error(c, call->line, call->file, "imports require string literals");
        }
        const char *name = source_text(&c->frontend->arena, path->text, path->length);
        call->import = frontend_import(c->frontend, c->module, name);
      }
      e = call;
      continue;
    }
    if (k == '.') {
      c->at++;
      if (kind(c) != C_TOK_NAME) {
        c99_error(c, c->line, c->file, "member name expected");
      }
      const char *member = c->tokens[c->at].text;
      c->at++;
      if (e->type->kind != C_RECORD) {
        c99_error(c, e->line, e->file, "request for member %s in non-struct", member);
      }
      CMember *m = NULL;
      for (CMember *scan = e->type->record->members; scan; scan = scan->next) {
        if (scan->name && !strcmp(scan->name, member)) {
          m = scan;
          break;
        }
      }
      if (!m) {
        c99_error(c, c->line, c->file, "no member named %s", member);
      }
      CExpr *access = new_expr(c, CX_MEMBER);
      access->a = e;
      access->text = member;
      access->b = (CExpr *)m;
      access->type = m->type;
      e = access;
      continue;
    }
    if (k == C_TOK_ARROW) {
      c->at++;
      if (kind(c) != C_TOK_NAME) {
        c99_error(c, c->line, c->file, "member name expected");
      }
      const char *member = c->tokens[c->at].text;
      c->at++;
      CType *pointed = decay(c, e);
      if (pointed->kind != C_POINTER || pointed->base->kind != C_RECORD) {
        c99_error(c, e->line, e->file, "-> requires a pointer to struct");
      }
      CMember *m = NULL;
      for (CMember *scan = pointed->base->record->members; scan; scan = scan->next) {
        if (scan->name && !strcmp(scan->name, member)) {
          m = scan;
          break;
        }
      }
      if (!m) {
        c99_error(c, c->line, c->file, "no member named %s", member);
      }
      CExpr *access = new_expr(c, CX_MEMBER);
      access->op = 1;
      access->a = e;
      access->text = member;
      access->b = (CExpr *)m;
      access->type = m->type;
      e = access;
      continue;
    }
    if (k == C_TOK_INCREMENT || k == C_TOK_DECREMENT) {
      if (!c99_is_arithmetic(e->type) && e->type->kind != C_POINTER) {
        c99_error(c, e->line, e->file, "++/-- requires a scalar");
      }
      c->at++;
      CExpr *post = new_expr(c, CX_POSTFIX);
      post->op = k;
      post->a = e;
      post->type = e->type;
      e = post;
      continue;
    }
    break;
  }
  return e;
}

static int starts_type(C99 *c) {
  return is_type_kind(c);
}

static CExpr *unary_expression(C99 *c) {
  int k = kind(c);
  if (k == C_TOK_INCREMENT || k == C_TOK_DECREMENT) {
    c->at++;
    CExpr *operand = unary_expression(c);
    if (!c99_is_arithmetic(operand->type) && operand->type->kind != C_POINTER) {
      c99_error(c, operand->line, operand->file, "++/-- requires a scalar");
    }
    CExpr *e = new_expr(c, CX_UNARY);
    e->op = k;
    e->a = operand;
    e->type = operand->type;
    return e;
  }
  if (k == '&') {
    c->at++;
    CExpr *operand = cast_expression(c);
    if (operand->kind == CX_MEMBER && ((CMember *)operand->b)->bit_field) {
      c99_error(c, operand->line, operand->file,
                "cannot take the address of a bit-field");
    }
    if (operand->type->kind == C_FUNCTION) {
      /* Function address decays to the function pointer. */
      return operand;
    }
    CExpr *e = new_expr(c, CX_UNARY);
    e->op = '&';
    e->a = operand;
    e->type = pointer_to(c, operand->type);
    if (operand->kind == CX_NAME) {
      /* Mark address-taken so lowering allocates addressable storage. */
      CVar *v = (CVar *)operand->cast;
      v->address_taken = 1;
    }
    return e;
  }
  if (k == '*') {
    c->at++;
    CExpr *operand = cast_expression(c);
    CType *pointed = decay(c, operand);
    if (pointed->kind != C_POINTER) {
      c99_error(c, operand->line, operand->file, "cannot dereference non-pointer");
    }
    if (pointed->base->kind == C_FUNCTION) {
      return operand;
    }
    CExpr *e = new_expr(c, CX_UNARY);
    e->op = '*';
    e->a = operand;
    e->type = pointed->base;
    return e;
  }
  if (k == '+' || k == '-' || k == '~' || k == '!') {
    c->at++;
    CExpr *operand = cast_expression(c);
    if (k != '!' && !c99_is_arithmetic(operand->type)) {
      c99_error(c, operand->line, operand->file,
                "operator requires arithmetic operand");
    }
    if (k == '~' && !c99_is_integer(operand->type)) {
      c99_error(c, operand->line, operand->file, "~ requires an integer");
    }
    CExpr *e = new_expr(c, CX_UNARY);
    e->op = k;
    e->a = operand;
    if (k == '!') {
      decay(c, operand);
      e->type = c99_int_type(C_INT);
    } else {
      e->type = c99_promote(c, operand->type);
      e->a = cast_expr(c, operand, e->type);
    }
    return e;
  }
  if (k == C_KW_SIZEOF) {
    c->at++;
    CExpr *e = new_expr(c, CX_INT);
    e->type = c99_int_type(C_UINT); /* portable size_t */
    int type_operand = 0;
    if (kind(c) == '(') {
      c->at++;
      type_operand = starts_type(c);
      c->at--;
    }
    if (type_operand) {
      c->at++;
      CType *base = parse_type_name(c);
      if (!base) {
        c99_error(c, c->line, c->file, "type name expected");
      }
      const char *unused = NULL;
      CType *abstract = NULL;
      declarator(c, base, &unused, &abstract);
      expect(c, ')', "')'");
      e->integer = (unsigned long long)c99_sizeof(c, abstract);
    } else {
      CExpr *operand = unary_expression(c);
      if (operand->kind == CX_MEMBER && ((CMember *)operand->b)->bit_field) {
        c99_error(c, operand->line, operand->file,
                  "sizeof cannot be applied to a bit-field");
      }
      e->integer = (unsigned long long)c99_sizeof(c, operand->type);
    }
    return e;
  }
  if (k == C_TOK_NAME && !strcmp(c->tokens[c->at].text, "__c_offsetof")) {
    c->at++;
    expect(c, '(', "'('");
    CType *base = parse_type_name(c);
    const char *unused = NULL;
    CType *record = NULL;
    declarator(c, base, &unused, &record);
    expect(c, ',', "','");
    if (kind(c) != C_TOK_NAME) {
      c99_error(c, c->line, c->file, "offsetof needs a member name");
    }
    const char *member = c->tokens[c->at].text;
    c->at++;
    expect(c, ')', "')'");
    if (record->kind != C_RECORD) {
      c99_error(c, c->line, c->file, "offsetof requires a struct type");
    }
    for (CMember *m = record->record->members; m; m = m->next) {
      if (m->name && !strcmp(m->name, member)) {
        if (m->bit_field) {
          c99_error(c, c->line, c->file, "offsetof cannot be applied to a bit-field");
        }
        CExpr *e = new_expr(c, CX_INT);
        e->integer = (unsigned long long)m->offset;
        e->type = c99_int_type(C_ULONG);
        return e;
      }
    }
    c99_error(c, c->line, c->file, "no member named %s", member);
  }
  return postfix_expression(c);
}

static CExpr *cast_expression(C99 *c) {
  /* A type name can follow the opening parenthesis directly (a plain
   * cast) or arrive after one grouping level, as in ((T){...}). */
  int type_ahead = starts_type(c);
  if (!type_ahead && kind(c) == '(' && c->at + 1 < c->count) {
    c->at++;
    type_ahead = starts_type(c);
    c->at--;
  }
  if (kind(c) == '(' && type_ahead) {
    size_t saved = c->at;
    size_t saved_line = c->line;
    const char *saved_file = c->file;
    c->at++;
    CType *base = parse_type_name(c);
    const char *unused = NULL;
    CType *target = NULL;
    declarator(c, base, &unused, &target);
    if (kind(c) == ')' && target) {
      c->at++;
      if (kind(c) == '{') {
        /* Compound literal: an unnamed object; lowering allocates storage. */
        CExpr *e = new_expr(c, CX_COMPOUND);
        e->cast = target;
        e->type = target;
        e->b = initializer(c);
        if (target->kind == C_ARRAY && !target->count) {
          CExpr *string = c99_string_initializer(target, e->b);
          target->count = string ? string->type->count : initializer_count(e->b);
          if (!target->count) {
            c99_error(c, e->line, e->file,
                      "array size cannot be determined from the initializer");
          }
        }
        return e;
      }
      CExpr *operand = cast_expression(c);
      CExpr *e = new_expr(c, CX_CAST);
      e->cast = target;
      e->type = target;
      CType *source = operand->type;
      if (c99_is_arithmetic(target) && c99_is_arithmetic(source)) {
        e->a = operand;
        return e;
      }
      if (target->kind == C_POINTER &&
          (source->kind == C_POINTER || source->kind == C_ARRAY)) {
        e->a = operand;
        return e;
      }
      if ((c99_is_wide_integer(target) &&
           (source->kind == C_ARRAY ||
            (source->kind == C_POINTER && source->base->kind != C_FUNCTION))) ||
          (target->kind == C_POINTER && target->base->kind != C_FUNCTION &&
           c99_is_wide_integer(source))) {
        e->a = operand;
        return e;
      }
      if (target->kind == C_POINTER && operand->kind == CX_INT &&
          operand->integer == 0) {
        /* Null pointer constant: lowering emits the canonical {0, 0}. */
        e->a = operand;
        return e;
      }
      if (target->kind == C_BOOL && c99_is_scalar(source)) {
        e->a = operand;
        return e;
      }
      if (target->kind == C_VOID) {
        e->a = operand;
        return e;
      }
      if (target->kind == C_POINTER && source->kind == C_FUNCTION) {
        e->a = operand;
        return e;
      }
      if (target->kind == C_FUNCTION || source->kind == C_FUNCTION) {
        c99_error(
            c, e->line, e->file,
            "cannot cast between function and data pointers (documented limitation)");
      }
      c99_error(c, e->line, e->file,
                "unsupported cast: pointer-integer conversions are not part of the "
                "portable ABI yet (documented limitation)");
    }
    c->at = saved;
    c->line = saved_line;
    c->file = saved_file;
  }
  return unary_expression(c);
}

static const struct {
  int kind;
  int precedence;
} binary_operators[] = {{'*', 10},
                        {'/', 10},
                        {'%', 10},
                        {'+', 9},
                        {'-', 9},
                        {C_TOK_SHIFT_LEFT, 8},
                        {C_TOK_SHIFT_RIGHT, 8},
                        {'<', 7},
                        {'>', 7},
                        {C_TOK_LESS_EQUAL, 7},
                        {C_TOK_GREATER_EQUAL, 7},
                        {C_TOK_EQUAL, 6},
                        {C_TOK_NOT_EQUAL, 6},
                        {'&', 5},
                        {'^', 4},
                        {'|', 3},
                        {C_TOK_LOGICAL_AND, 2},
                        {C_TOK_LOGICAL_OR, 1}};

static int binary_precedence(int k) {
  for (size_t i = 0; i < sizeof binary_operators / sizeof *binary_operators; i++) {
    if (binary_operators[i].kind == k) {
      return binary_operators[i].precedence;
    }
  }
  return 0;
}

static CExpr *binary_expression(C99 *c, int min_precedence) {
  CExpr *left = cast_expression(c);
  for (;;) {
    int k = kind(c);
    int precedence = binary_precedence(k);
    if (!precedence || precedence < min_precedence) {
      return left;
    }
    c->at++;
    if (k == C_TOK_LOGICAL_AND || k == C_TOK_LOGICAL_OR) {
      CType *left_type = decay(c, left);
      if (!c99_is_scalar(left_type)) {
        c99_error(c, left->line, left->file, "logical operator requires scalars");
      }
      CExpr *right = binary_expression(c, precedence + 1);
      CType *right_type = decay(c, right);
      if (!c99_is_scalar(right_type)) {
        c99_error(c, right->line, right->file, "logical operator requires scalars");
      }
      CExpr *e = new_expr(c, CX_LOGICAL);
      e->op = k;
      e->a = left;
      e->b = right;
      e->type = c99_int_type(C_INT);
      left = e;
      continue;
    }
    CExpr *right = binary_expression(c, precedence + 1);
    CType *lt = decay(c, left), *rt = decay(c, right);
    CType *result = NULL;
    int compare = k == '<' || k == '>' || k == C_TOK_LESS_EQUAL ||
                  k == C_TOK_GREATER_EQUAL || k == C_TOK_EQUAL || k == C_TOK_NOT_EQUAL;
    if ((c99_is_complex(lt) || c99_is_complex(rt)) && k != '+' && k != '-' &&
        k != '*' && k != '/' && k != C_TOK_EQUAL && k != C_TOK_NOT_EQUAL) {
      c99_error(c, left->line, left->file, "invalid operator on complex values");
    }
    if (k == C_TOK_SHIFT_LEFT || k == C_TOK_SHIFT_RIGHT) {
      if (!c99_is_integer(lt) || !c99_is_integer(rt)) {
        c99_error(c, left->line, left->file, "shift requires integers");
      }
      CType *promoted = c99_promote(c, lt);
      left = cast_expr(c, left, promoted);
      right = cast_expr(c, right, c99_promote(c, rt));
      result = promoted;
    } else if (compare) {
      if (c99_is_arithmetic(lt) && c99_is_arithmetic(rt)) {
        CType *usual = c99_usual(c, lt, rt);
        left = cast_expr(c, left, usual);
        right = cast_expr(c, right, usual);
      } else if (lt->kind == C_POINTER && rt->kind == C_POINTER) {
        /* Pointer comparison including null literals. */
      } else if (lt->kind == C_POINTER && c99_is_integer(rt) && right->kind == CX_INT &&
                 right->integer == 0) {
        right = cast_expr(c, right, lt);
      } else if (rt->kind == C_POINTER && c99_is_integer(lt) && left->kind == CX_INT &&
                 left->integer == 0) {
        left = cast_expr(c, left, rt);
      } else if (lt->kind == C_POINTER && c99_is_integer(rt)) {
        c99_error(c, left->line, left->file,
                  "pointer-integer comparison is not part of the portable ABI yet "
                  "(documented limitation)");
      } else if (rt->kind == C_POINTER && c99_is_integer(lt)) {
        c99_error(c, left->line, left->file,
                  "pointer-integer comparison is not part of the portable ABI yet "
                  "(documented limitation)");
      } else {
        c99_error(c, left->line, left->file, "invalid comparison operands");
      }
      result = c99_int_type(C_INT);
    } else {
      int additive = k == '+' || k == '-';
      if (c99_is_arithmetic(lt) && c99_is_arithmetic(rt)) {
        CType *usual = c99_usual(c, lt, rt);
        left = cast_expr(c, left, usual);
        right = cast_expr(c, right, usual);
        result = usual;
      } else if (additive && lt->kind == C_POINTER && c99_is_integer(rt)) {
        right = cast_expr(c, right, c99_promote(c, rt));
        result = lt;
      } else if (k == '+' && rt->kind == C_POINTER && c99_is_integer(lt)) {
        left = cast_expr(c, left, c99_promote(c, lt));
        result = rt;
      } else if (k == '-' && lt->kind == C_POINTER && rt->kind == C_POINTER) {
        if (lt->base->kind != rt->base->kind) {
          c99_error(c, left->line, left->file, "incompatible pointer subtraction");
        }
        result = c99_int_type(C_INT); /* portable ptrdiff_t */
      } else {
        c99_error(c, left->line, left->file, "invalid operands to binary operator");
      }
    }
    CExpr *e = new_expr(c, CX_BINARY);
    e->op = k;
    e->a = left;
    e->b = right;
    e->type = result;
    left = e;
  }
}

static CExpr *conditional_expression(C99 *c) {
  CExpr *cond = binary_expression(c, 0);
  if (kind(c) != '?') {
    return cond;
  }
  c->at++;
  CExpr *then_branch = expression(c);
  expect(c, ':', "':'");
  CExpr *else_branch = conditional_expression(c);
  CType *cond_type = decay(c, cond);
  if (!c99_is_scalar(cond_type)) {
    c99_error(c, cond->line, cond->file, "?: requires a scalar condition");
  }
  CType *left = decay(c, then_branch), *right = decay(c, else_branch);
  CType *result = NULL;
  if (c99_is_arithmetic(left) && c99_is_arithmetic(right)) {
    result = c99_usual(c, left, right);
    then_branch = cast_expr(c, then_branch, result);
    else_branch = cast_expr(c, else_branch, result);
  } else if (left->kind == C_POINTER && right->kind == C_POINTER) {
    result = left;
  } else if (left->kind == C_POINTER && right->kind == C_ARRAY) {
    result = left;
  } else if (left->kind == C_ARRAY && right->kind == C_POINTER) {
    result = right;
  } else if (left->kind == C_RECORD && right->kind == C_RECORD &&
             left->record == right->record) {
    result = left;
  } else if (left->kind == C_VALUE && right->kind == C_VALUE) {
    result = left;
  } else if (left->kind == C_VOID && right->kind == C_VOID) {
    result = c99_int_type(C_VOID);
  } else {
    c99_error(c, then_branch->line, then_branch->file, "incompatible ?: branches");
  }
  CExpr *e = new_expr(c, CX_CONDITIONAL);
  e->a = cond;
  e->b = then_branch;
  e->c = else_branch;
  e->type = result;
  return e;
}

static CExpr *assignment_expression(C99 *c) {
  CExpr *left = conditional_expression(c);
  int k = kind(c);
  int compound = 0;
  int op = 0;
  switch (k) {
  case '=':
    break;
  case C_TOK_PLUS_ASSIGN:
    op = '+';
    compound = 1;
    break;
  case C_TOK_MINUS_ASSIGN:
    op = '-';
    compound = 1;
    break;
  case C_TOK_STAR_ASSIGN:
    op = '*';
    compound = 1;
    break;
  case C_TOK_SLASH_ASSIGN:
    op = '/';
    compound = 1;
    break;
  case C_TOK_PERCENT_ASSIGN:
    op = '%';
    compound = 1;
    break;
  case C_TOK_AND_ASSIGN:
    op = '&';
    compound = 1;
    break;
  case C_TOK_OR_ASSIGN:
    op = '|';
    compound = 1;
    break;
  case C_TOK_XOR_ASSIGN:
    op = '^';
    compound = 1;
    break;
  case C_TOK_SHIFT_LEFT_ASSIGN:
    op = C_TOK_SHIFT_LEFT;
    compound = 1;
    break;
  case C_TOK_SHIFT_RIGHT_ASSIGN:
    op = C_TOK_SHIFT_RIGHT;
    compound = 1;
    break;
  default:
    return left;
  }
  c->at++;
  CExpr *right = assignment_expression(c);
  CType *target = left->type;
  int is_lvalue = left->kind == CX_NAME || left->kind == CX_INDEX ||
                  left->kind == CX_MEMBER ||
                  (left->kind == CX_UNARY && left->op == '*');
  if (!is_lvalue) {
    c99_error(c, left->line, left->file, "expression is not assignable");
  }
  if (target->kind == C_ARRAY) {
    c99_error(c, left->line, left->file, "cannot assign to an array");
  }
  if (!compound) {
    CType *source = decay(c, right);
    if (target->kind == C_VALUE && source->kind == C_VALUE) {
      /* Opaque ZX values preserve their runtime representation. */
    } else if (target->kind == C_RECORD && source->kind == C_RECORD &&
               target->record == source->record) {
      /* Compatible aggregate assignment copies the record's stored value. */
    } else if (c99_is_arithmetic(target) && c99_is_arithmetic(source)) {
      right = cast_expr(c, right, target);
    } else if (target->kind == C_POINTER && source->kind == C_POINTER) {
      /* pointer assignment */
    } else if (target->kind == C_POINTER && source->kind == C_ARRAY) {
      /* decayed already */
    } else if (target->kind == C_POINTER && right->kind == CX_INT &&
               right->integer == 0) {
      /* Null pointer constant assignment. */
      right = cast_expr(c, right, target);
    } else if (target->kind == C_BOOL && c99_is_scalar(source)) {
      right = cast_expr(c, right, target);
    } else {
      c99_error(c, left->line, left->file, "incompatible assignment types");
    }
  } else {
    CType *lt = target;
    CType *rt = right->type;
    if (op == C_TOK_SHIFT_LEFT || op == C_TOK_SHIFT_RIGHT) {
      if (!c99_is_integer(lt) || !c99_is_integer(rt)) {
        c99_error(c, left->line, left->file, "shift requires integers");
      }
      right = cast_expr(c, right, c99_promote(c, rt));
    } else if (c99_is_arithmetic(lt) && c99_is_arithmetic(rt)) {
      CType *usual = c99_usual(c, lt, rt);
      right = cast_expr(c, right, usual);
    } else if ((op == '+' || op == '-') && lt->kind == C_POINTER &&
               c99_is_integer(rt)) {
      right = cast_expr(c, right, c99_promote(c, rt));
    } else {
      c99_error(c, left->line, left->file, "invalid compound assignment operands");
    }
  }
  CExpr *e = new_expr(c, CX_ASSIGN);
  e->op = compound ? op : '=';
  e->a = left;
  e->b = right;
  e->type = target;
  return e;
}

static CExpr *expression(C99 *c) {
  CExpr *e = assignment_expression(c);
  while (kind(c) == ',') {
    c->at++;
    CExpr *right = assignment_expression(c);
    CExpr *comma = new_expr(c, CX_COMMA);
    comma->a = e;
    comma->b = right;
    comma->type = right->type;
    e = comma;
  }
  return e;
}

static CExpr *constant_expression(C99 *c) {
  return conditional_expression(c);
}

/* Initializers: expressions or brace lists with designators. */
static CExpr *initializer(C99 *c) {
  if (accept(c, '{')) {
    CExpr *list = new_expr(c, CX_INITIALIZER);
    list->type = NULL;
    CExpr **tail = &list->args;
    if (!accept(c, '}')) {
      for (;;) {
        CExpr *item = NULL;
        if (kind(c) == '.' || kind(c) == '[') {
          CExpr *designated = new_expr(c, CX_DESIGNATED);
          if (accept(c, '.')) {
            if (kind(c) != C_TOK_NAME) {
              c99_error(c, c->line, c->file, "designator member expected");
            }
            designated->text = c->tokens[c->at].text;
            c->at++;
          } else {
            c->at++;
            designated->a = (CExpr *)(size_t)1; /* array designator marker */
            long long index = const_int(c, constant_expression(c));
            if (index < 0) {
              c99_error(c, c->line, c->file, "array designator cannot be negative");
            }
            if ((unsigned long long)index >= SIZE_MAX) {
              c99_error(c, c->line, c->file,
                        "array designator exceeds the address range");
            }
            designated->b = (CExpr *)(size_t)index;
            expect(c, ']', "']'");
          }
          expect(c, '=', "'='");
          designated->c = initializer(c);
          item = designated;
        } else {
          item = initializer(c);
        }
        *tail = item;
        tail = &item->next;
        if (accept(c, ',')) {
          if (accept(c, '}')) {
            break;
          }
          continue;
        }
        expect(c, '}', "'}' or ','");
        break;
      }
    }
    return list;
  }
  return assignment_expression(c);
}

/* A designator can move the next position in either direction. */
static size_t initializer_count(CExpr *init) {
  if (init->kind != CX_INITIALIZER) {
    return 0;
  }
  size_t count = 0, position = 0;
  for (CExpr *item = init->args; item; item = item->next) {
    if (item->kind == CX_DESIGNATED && item->a) {
      position = (size_t)item->b;
    }
    if (++position > count) {
      count = position;
    }
  }
  return count;
}

/* Statements */

static CStmt *compound_statement(C99 *c);

static CStmt *statement(C99 *c) {
  int k = kind(c);
  if (k == '{') {
    return compound_statement(c);
  }
  if (k == C_KW_IF) {
    c->at++;
    expect(c, '(', "'('");
    CStmt *s = new_stmt(c, CS_IF);
    s->expr = expression(c);
    decay(c, s->expr);
    if (!c99_is_scalar(s->expr->type)) {
      c99_error(c, s->expr->line, s->file, "if requires a scalar condition");
    }
    expect(c, ')', "')'");
    s->body = statement(c);
    if (accept(c, C_KW_ELSE)) {
      s->else_body = statement(c);
    }
    return s;
  }
  if (k == C_KW_WHILE) {
    c->at++;
    expect(c, '(', "'('");
    CStmt *s = new_stmt(c, CS_WHILE);
    s->expr = expression(c);
    decay(c, s->expr);
    if (!c99_is_scalar(s->expr->type)) {
      c99_error(c, s->expr->line, s->file, "while requires a scalar condition");
    }
    expect(c, ')', "')'");
    s->body = statement(c);
    return s;
  }
  if (k == C_KW_DO) {
    c->at++;
    CStmt *s = new_stmt(c, CS_DO);
    s->body = statement(c);
    expect(c, C_KW_WHILE, "while");
    expect(c, '(', "'('");
    s->expr = expression(c);
    decay(c, s->expr);
    if (!c99_is_scalar(s->expr->type)) {
      c99_error(c, s->expr->line, s->file, "do/while requires a scalar condition");
    }
    expect(c, ')', "')'");
    expect(c, ';', "';'");
    return s;
  }
  if (k == C_KW_FOR) {
    c->at++;
    expect(c, '(', "'('");
    CStmt *s = new_stmt(c, CS_FOR);
    push_scope(c);
    if (kind(c) != ';') {
      CStmt *init;
      if (is_type_kind(c)) {
        init = new_stmt(c, CS_DECL);
        declaration(c, init);
      } else {
        init = new_stmt(c, CS_EXPR);
        init->expr = expression(c);
        expect(c, ';', "';'");
      }
      s->list = init;
    } else {
      c->at++;
    }
    if (kind(c) != ';') {
      s->expr = expression(c);
      decay(c, s->expr);
      if (s->expr && !c99_is_scalar(s->expr->type)) {
        c99_error(c, s->expr->line, s->file, "for requires a scalar condition");
      }
    }
    expect(c, ';', "';'");
    if (kind(c) != ')') {
      s->else_body = new_stmt(c, CS_EXPR);
      s->else_body->expr = expression(c);
    }
    expect(c, ')', "')'");
    s->body = statement(c);
    pop_scope(c);
    return s;
  }
  if (k == C_KW_SWITCH) {
    c->at++;
    expect(c, '(', "'('");
    CStmt *s = new_stmt(c, CS_SWITCH);
    s->expr = expression(c);
    if (!c99_is_integer(s->expr->type)) {
      c99_error(c, s->expr->line, s->file, "switch requires an integer");
    }
    s->expr = cast_expr(c, s->expr, c99_promote(c, s->expr->type));
    expect(c, ')', "')'");
    s->body = statement(c);
    return s;
  }
  if (k == C_KW_CASE) {
    c->at++;
    CStmt *s = new_stmt(c, CS_CASE);
    CExpr *value = constant_expression(c);
    s->case_value = const_eval(c, value);
    expect(c, ':', "':'");
    return s;
  }
  if (k == C_KW_DEFAULT) {
    c->at++;
    expect(c, ':', "':'");
    return new_stmt(c, CS_DEFAULT);
  }
  if (k == C_KW_BREAK) {
    c->at++;
    expect(c, ';', "';'");
    return new_stmt(c, CS_BREAK);
  }
  if (k == C_KW_CONTINUE) {
    c->at++;
    expect(c, ';', "';'");
    return new_stmt(c, CS_CONTINUE);
  }
  if (k == C_KW_RETURN) {
    c->at++;
    CStmt *s = new_stmt(c, CS_RETURN);
    if (kind(c) != ';') {
      s->expr = expression(c);
    }
    expect(c, ';', "';'");
    return s;
  }
  if (k == C_KW_GOTO) {
    c->at++;
    if (kind(c) != C_TOK_NAME) {
      c99_error(c, c->line, c->file, "label name expected");
    }
    CStmt *s = new_stmt(c, CS_GOTO);
    s->text = c->tokens[c->at].text;
    c->at++;
    expect(c, ';', "';'");
    return s;
  }
  if (k == C_TOK_NAME && next_kind(c) == ':') {
    CStmt *s = new_stmt(c, CS_LABEL);
    s->text = c->tokens[c->at].text;
    c->at += 2;
    return s;
  }
  if (k == ';') {
    c->at++;
    return new_stmt(c, CS_EMPTY);
  }
  CStmt *s = new_stmt(c, CS_EXPR);
  s->expr = expression(c);
  expect(c, ';', "';'");
  return s;
}

static CStmt *compound_statement(C99 *c) {
  expect(c, '{', "'{'");
  CStmt *block = new_stmt(c, CS_BLOCK);
  CStmt **tail = &block->list;
  push_scope(c);
  while (kind(c) != '}' && kind(c) != C_TOK_END) {
    if (is_type_kind(c)) {
      /* Type keyword, storage class or typedef name: a declaration. */
      CStmt *decl = new_stmt(c, CS_DECL);
      declaration(c, decl);
      if (decl->list) {
        *tail = decl;
        tail = &decl->next;
      }
      continue;
    }
    *tail = statement(c);
    tail = &(*tail)->next;
  }
  pop_scope(c);
  expect(c, '}', "'}'");
  return block;
}

/* Declarations. Appends CVar nodes to the block statement list. */
static void declaration(C99 *c, CStmt *block) {
  size_t line = c->line;
  const char *file = c->file;
  CType *base = parse_type_name(c);
  if (!base) {
    c99_error(c, line, file, "type name expected in declaration");
  }
  /* parse_type_name consumed the storage class and recorded it. */
  int storage = c->storage_hint;
  c->storage_hint = 0;
  if (accept(c, ';')) {
    return; /* bare struct/enum definition */
  }
  for (;;) {
    const char *name = NULL;
    CType *type = NULL;
    declarator(c, base, &name, &type);
    if (!type) {
      c99_error(c, line, file, "declarator expected");
    }
    if (!name) {
      c99_error(c, line, file, "declaration name expected");
    }
    CVar *visible = storage == 2 ? lookup(c, name) : NULL;
    CVar *var = declare(c, name, type, storage);
    var->is_global = c->scope->parent == NULL;
    if (visible && visible->is_global) {
      if (!c99_compatible_type(visible->type, type, 1) || kind(c) == '=') {
        c99_error(c, line, file, "incompatible extern declaration of '%s'", name);
      }
      var->is_global = 1;
      var->definition = visible->definition ? visible->definition : visible;
      /* Keep a file-local object referenced by a block extern addressable. */
      if (var->definition->storage == 1) {
        var->definition->address_taken = 1;
      }
      var->function = visible->function;
    }
    if (accept(c, '=')) {
      var->init = initializer(c);
      if (type->kind == C_ARRAY && type->count == 0) {
        /* Incomplete array declarator: the element count comes from the
         * brace list, or from a char-array string literal plus terminator. */
        CExpr *string = c99_string_initializer(type, var->init);
        type->count = string ? string->type->count : initializer_count(var->init);
        if (!type->count) {
          c99_error(c, line, file,
                    "array size cannot be determined from the initializer");
        }
      }
      if (var->init->kind == CX_INITIALIZER && c99_is_scalar(type)) {
        c99_error(c, line, file, "scalar initialized with a brace list");
      }
      if (var->init->kind != CX_INITIALIZER && type->kind != C_ARRAY &&
          type->kind != C_RECORD) {
        if (type->kind == C_VALUE && var->init->type->kind == C_VALUE) {
          /* Opaque ZX value initializer. */
        } else if (c99_is_arithmetic(type) && c99_is_arithmetic(var->init->type)) {
          var->init = cast_expr(c, var->init, type);
        } else if (type->kind == C_BOOL && c99_is_scalar(var->init->type)) {
          var->init = cast_expr(c, var->init, type);
        } else if (type->kind == C_POINTER && (var->init->type->kind == C_POINTER ||
                                               var->init->type->kind == C_ARRAY ||
                                               (type->base->kind == C_FUNCTION &&
                                                var->init->type->kind == C_FUNCTION))) {
          /* pointer initializer */
        } else if (type->kind == C_POINTER && var->init->kind == CX_INT &&
                   var->init->integer == 0) {
          var->init = cast_expr(c, var->init, type);
        } else if (type->kind == C_RECORD || type->kind == C_ARRAY) {
          /* aggregate copy */
        } else {
          c99_error(c, line, file, "incompatible initializer");
        }
      }
    }
    if (storage == 3) {
      /* typedef: no initializer allowed, no runtime object. Keep the
         declaring line and unit so the declared-type pass can tell the
         module's own typedefs from an included unit's. */
      var->storage = 3;
      var->line = line;
      var->file = file;
    }
    CStmt *entry = new_stmt(c, CS_DECL);
    entry->expr = (CExpr *)var;
    entry->list = block->list;
    if (!block->list) {
      block->list = entry;
    } else {
      CStmt *last = block->list;
      while (last->next) {
        last = last->next;
      }
      last->next = entry;
    }
    if (accept(c, ',')) {
      continue;
    }
    expect(c, ';', "';'");
    break;
  }
}

/* Translation unit */

/* The declarator retains a parameter scope only for a function body. */
static void function_definition(C99 *c, CScope *file_scope, CVar *var, CType *type,
                                size_t line, const char *file) {
  if (var->defined) {
    c99_error(c, line, file, "redefinition of %s", var->name);
  }
  var->defined = 1;
  CFn *fn = node_memory(c, sizeof *fn);
  *fn = (CFn){.name = var->name,
              .type = type,
              .line = line,
              .file = file,
              .slot = -1,
              .defined = 1,
              .is_static = var->storage == 1,
              .next = c->functions};
  c->functions = fn;
  var->function = fn;
  c->function_name = fn->name;
  fn->body = compound_statement(c);
  c->function_name = NULL;
  if (c->scope != file_scope) {
    CVar *reversed = NULL;
    for (CVar *v = c->scope->vars; v;) {
      CVar *next = v->next;
      if (v->storage == 0) {
        v->next = reversed;
        reversed = v;
      }
      v = next;
    }
    fn->params = reversed;
    pop_scope(c);
  }
}

static void object_declaration(C99 *c, CVar *var, CType *type, int storage, size_t line,
                               const char *file) {
  if (type->kind == C_VOID) {
    c99_error(c, line, file, "object '%s' has type void", var->name);
  }
  if (accept(c, '=')) {
    if (var->defined) {
      c99_error(c, line, file, "redefinition of %s", var->name);
    }
    var->defined = 1;
    var->init = initializer(c);
    if (type->kind == C_ARRAY && !type->count) {
      CExpr *string = c99_string_initializer(type, var->init);
      if (var->type->count) {
        type->count = var->type->count;
      } else {
        type->count = string ? string->type->count : initializer_count(var->init);
      }
      if (!type->count) {
        c99_error(c, line, file,
                  "array size cannot be determined from the initializer");
      }
    }
  } else if (storage != 2) {
    var->tentative = 1;
  }
  if (var->type->kind == C_ARRAY) {
    if (var->type->count && type->count && var->type->count != type->count) {
      c99_error(c, line, file, "incompatible declarations of '%s'", var->name);
    }
    if (!var->type->count) {
      var->type->count = type->count;
    }
  }
}

static CVar *file_declare(C99 *c, CScope *scope, const char *name, CType *type,
                          int storage, size_t line, const char *file) {
  for (CVar *var = scope->vars; var; var = var->next) {
    if (strcmp(var->name, name)) {
      continue;
    }
    if (var->storage >= 3 ||
        (type->kind == C_FUNCTION ? var->type->kind != C_FUNCTION ||
                                        var->type->base->kind != type->base->kind
                                  : !c99_compatible_type(var->type, type, 1))) {
      c99_error(c, line, file, "incompatible declarations of '%s'", name);
    }
    if ((storage == 1 && var->storage != 1) ||
        (storage == 0 && var->storage == 1 && type->kind != C_FUNCTION)) {
      c99_error(c, line, file, "conflicting linkage for '%s'", name);
    }
    return var;
  }
  CVar *var = declare_in(c, scope, name, type, storage == 1 ? 1 : 2);
  var->is_global = 1;
  var->unit = c;
  var->line = line;
  var->file = file;
  return var;
}

static void external_declaration(C99 *c) {
  size_t line = peek(c)->line;
  const char *file = peek(c)->file;
  CScope *scope = c->scope;
  CType *base = parse_type_name(c);
  if (!base) {
    c99_error(c, line, file, "type name expected at file scope");
  }
  int storage = c->storage_hint;
  c->storage_hint = 0;
  if (accept(c, ';')) {
    return;
  }
  do {
    const char *name = NULL;
    CType *type = NULL;
    declarator(c, base, &name, &type);
    if (!name) {
      c99_error(c, line, file, "declaration name expected");
    }
    if (storage == 3) {
      /* typedef: no initializer and no runtime object. Keep the declaring
         line and unit so the declared-type pass can tell the module's own
         typedefs from an included unit's. */
      CVar *var = declare_in(c, scope, name, type, storage);
      var->line = line;
      var->file = file;
      continue;
    }
    if (type->kind == C_ARRAY && !type->count && type == base) {
      /* Completing a declaration through an incomplete array typedef does
       * not change the typedef or other objects declared with it. */
      type = node_memory(c, sizeof *type);
      *type = *base;
    }
    CVar *var = file_declare(c, scope, name, type, storage, line, file);
    if (type->kind == C_FUNCTION) {
      if (kind(c) == '{') {
        /* A definition supplies the parameters omitted by an earlier f(). */
        var->type = type;
        function_definition(c, scope, var, type, line, file);
        return;
      }
    } else {
      object_declaration(c, var, type, storage, line, file);
    }
  } while (accept(c, ','));
  expect(c, ';', "';'");
}

/* The compiler calls this before lexing to reset per-module state. */
void c99_frontend(C99 *c) {
  c->scope = NULL;
  c->file_scope = NULL;
  c->functions = NULL;
  c->at = 0;
  c->count = 0;
  c->capacity_tokens = 0;
  c->tokens = NULL;
  c->storage_hint = 0;
  c->typedef_names = 0;
  c->typedef_table = NULL;
  c->line = 1;
  c->file = NULL;
  c->return_slot = NULL;
  c->annotations = NULL;
  c->declared_public = 0;
}

/* The ZX launcher supplies no application arguments. Adapt the two-argument
 * hosted form with an ordinary call to the original function. Its C signature
 * and any calls made from C stay intact. argv[0] is the required null sentinel. */
static void adapt_main(C99 *c) {
  CVar *var = lookup(c, "main");
  if (!var || !var->function || var->storage == 1) {
    return;
  }
  CType *type = var->type;
  if (type->param_count != 2 || type->variadic || type->base->kind != C_INT ||
      type->params[0]->kind != C_INT || type->params[1]->kind != C_POINTER ||
      type->params[1]->base->kind != C_POINTER ||
      type->params[1]->base->base->kind != C_CHAR) {
    return;
  }
  CExpr *callee = new_expr(c, CX_NAME);
  callee->text = var->name;
  callee->type = type;
  callee->cast = (CType *)var;
  CExpr *call = new_expr(c, CX_CALL);
  call->a = callee;
  call->type = type->base;
  call->args = new_expr(c, CX_INT);
  call->args->type = type->params[0];
  CExpr *argv = new_expr(c, CX_COMPOUND);
  argv->type = argv->cast = array_of(c, type->params[1]->base, 1);
  argv->b = new_expr(c, CX_INITIALIZER);
  call->args->next = argv;
  CStmt *body = new_stmt(c, CS_RETURN);
  body->expr = call;
  CFn *entry = node_memory(c, sizeof *entry);
  *entry = (CFn){.name = "main",
                 .type = function_type(c, type->base),
                 .line = var->line,
                 .file = var->file,
                 .slot = -1,
                 .defined = 1,
                 .body = body,
                 .next = c->functions};
  var->function->is_static = 1;
  var->function->name = "__c_main";
  c->functions = entry;
}

/* Only direct statements in the initializer declare exports. This keeps names
 * and slots static even when the value is a closure or a mutable object. */
static const char *binding_literal(C99 *c, CExpr *arg) {
  if (arg->kind != CX_STRING || !arg->length || memchr(arg->text, 0, arg->length)) {
    c99_error(c, arg->line, arg->file, "expected a non-empty string literal");
  }
  return source_text(&c->frontend->arena, arg->text, arg->length);
}

static void module_bindings(C99 *c, CFn *fn) {
  if (!fn->is_static || fn->type->base->kind != C_VOID || fn->type->param_count ||
      fn->type->variadic) {
    c99_error(c, fn->line, fn->file, "expected static void zx_module_init(void)");
  }
  c->initializer = fn;
  CExport **next = &c->exports;
  for (CStmt *s = fn->body->list; s; s = s->next) {
    CExpr *call = s->expr;
    if (s->kind != CS_EXPR || !call || call->kind != CX_CALL ||
        call->a->kind != CX_NAME) {
      continue;
    }
    if (!strcmp(call->a->text, "__zxv_declared_public")) {
      if (c->declared_public) {
        c99_error(c, call->line, call->file, "duplicate declared-public marker");
      }
      c->declared_public = 1;
      call->integer = 1;
    } else if (!strcmp(call->a->text, "__zxv_type_source")) {
      if (c->type_source) {
        c99_error(c, call->line, call->file, "duplicate module type declarations");
      }
      /* Join separate literal arguments so each declaration can stay within
         the C99 string literal limit, even for large module interfaces. */
      size_t size = 1;
      for (CExpr *arg = call->args; arg; arg = arg->next) {
        size += arg->length + 2;
      }
      char *text = node_memory(c, size);
      c->type_source = text;
      for (CExpr *arg = call->args; arg; arg = arg->next) {
        memcpy(text, binding_literal(c, arg), arg->length);
        text += arg->length;
        *text++ = '\n';
        if (arg->next) {
          *text++ = '\n';
        }
      }
      *text = 0;
      call->integer = 1;
    } else if (!strcmp(call->a->text, "__zxv_export")) {
      CExport *binding = node_memory(c, sizeof *binding);
      binding->call = call;
      binding->name = binding_literal(c, call->args);
      if (!call->args->next) {
        c99_error(c, call->line, call->file, "expected __zxv_export(name, value)");
      }
      for (const char *p = binding->name; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_' ||
              (p != binding->name && *p >= '0' && *p <= '9'))) {
          c99_error(c, call->line, call->file, "invalid export name '%s'",
                    binding->name);
        }
      }
      *next = binding;
      next = &binding->next;
    }
  }
}

void c99_parse(C99 *c) {
  push_scope(c);
  c->file_scope = c->scope;
  while (kind(c) != C_TOK_END) {
    external_declaration(c);
  }
  adapt_main(c);
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !strcmp(fn->name, "zx_module_init")) {
      module_bindings(c, fn);
    }
  }
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->tentative && !var->defined) {
      var->defined = 1;
      if (var->type->kind == C_ARRAY && !var->type->count) {
        if (var->storage == 1) {
          c99_error(c, var->line, var->file, "incomplete static array '%s'", var->name);
        }
        var->type->count = 1;
      }
    }
  }
  /* The syntax tree retains spellings, all owned by the frontend arena. */
  free(c->tokens);
  c->tokens = NULL;
  c->capacity_tokens = c->count = c->at = 0;
  pop_scope(c);
}
