#include "c99.h"
#include <stdlib.h>
#include <string.h>

/* Type algebra for the portable C99 target: char 8-bit signed, short 16,
 * int 32, long 64, long long 64, pointer 8, float binary32, double binary64.
 * Layout follows the C alignment rules with natural scalar alignment. */
CType *c99_int_type(int kind) {
  /* Direct table lookup without a C99 handle: kinds map to fixed indices. */
  static CType types[15];
  static int ready = 0;
  if (!ready) {
    static const struct {
      int kind, is_unsigned;
    } specs[] = {{C_VOID, 0},   {C_BOOL, 1},  {C_CHAR, 0},   {C_SCHAR, 0},
                 {C_UCHAR, 1},  {C_SHORT, 0}, {C_USHORT, 1}, {C_INT, 0},
                 {C_UINT, 1},   {C_LONG, 0},  {C_ULONG, 1},  {C_LLONG, 0},
                 {C_ULLONG, 1}, {C_FLOAT, 0}, {C_DOUBLE, 0}};

    for (size_t i = 0; i < sizeof specs / sizeof *specs; i++) {
      types[i] = (CType){.kind = specs[i].kind, .is_unsigned = specs[i].is_unsigned};
    }
    ready = 1;
  }
  for (size_t i = 0; i < 15; i++) {
    if (types[i].kind == kind) {
      return &types[i];
    }
  }
  return NULL;
}

CType *c99_new_type(C99 *c, int kind) {
  CType *t = source_alloc(&c->frontend->arena, sizeof *t);
  *t = (CType){.kind = kind};
  return t;
}

int c99_is_integer(CType *t) {
  int k = t->kind;
  return k != C_VOID && k != C_FLOAT && k != C_DOUBLE && k != C_POINTER &&
         k != C_ARRAY && k != C_FUNCTION && k != C_RECORD;
}

int c99_is_arithmetic(CType *t) {
  return c99_is_integer(t) || t->kind == C_FLOAT || t->kind == C_DOUBLE;
}

int c99_is_wide_integer(CType *t) {
  return c99_is_integer(t) && c99_width(t) == 8;
}

int c99_is_scalar(CType *t) {
  return c99_is_arithmetic(t) || t->kind == C_POINTER;
}

size_t c99_width(CType *t) {
  switch (t->kind) {
  case C_BOOL:
  case C_CHAR:
  case C_SCHAR:
  case C_UCHAR:
    return 1;
  case C_SHORT:
  case C_USHORT:
    return 2;
  case C_INT:
  case C_UINT:
  case C_ENUM:
    return 4;
  case C_LONG:
  case C_ULONG:
  case C_LLONG:
  case C_ULLONG:
    return 8;
  case C_FLOAT:
    return 4;
  case C_DOUBLE:
    return 8;
  case C_POINTER:
  case C_FUNCTION:
    return 8;
  default:
    return 0;
  }
}

size_t c99_align(CType *t) {
  switch (t->kind) {
  case C_ARRAY:
    return c99_align(t->base);
  case C_RECORD:
    return t->record->align;
  default:
    return c99_width(t) ? c99_width(t) : 1;
  }
}

void c99_complete_record(C99 *c, CRecord *record) {
  (void)c;
  if (record->complete) {
    return;
  }
  size_t offset = 0, align = 1;
  for (CMember *m = record->members; m; m = m->next) {
    size_t member_align = c99_align(m->type);
    size_t member_size = c99_sizeof(c, m->type);
    if (member_align > align) {
      align = member_align;
    }
    if (record->is_union) {
      m->offset = 0;
      if (member_size > offset) {
        offset = member_size;
      }
    } else {
      offset = (offset + member_align - 1) / member_align * member_align;
      m->offset = offset;
      offset += member_size;
    }
  }
  record->size = (offset + align - 1) / align * align;
  record->align = align;
  record->complete = 1;
}

size_t c99_sizeof(C99 *c, CType *t) {
  switch (t->kind) {
  case C_VOID:
    c99_error(c, c->line, c->file, "sizeof(void) is not defined");
  case C_ARRAY:
    if (!t->count) {
      c99_error(c, c->line, c->file, "array size is not known");
    }
    return t->count * c99_sizeof(c, t->base);
  case C_RECORD:
    if (!t->record->complete) {
      c99_complete_record(c, t->record);
    }
    return t->record->size;
  default:
    return c99_width(t);
  }
}

/* Integer promotion: small types become int. */
CType *c99_promote(C99 *c, CType *t) {
  (void)c;
  switch (t->kind) {
  case C_BOOL:
  case C_CHAR:
  case C_SCHAR:
  case C_UCHAR:
  case C_SHORT:
  case C_USHORT:
    return c99_int_type(C_INT);
  case C_ENUM:
    return c99_int_type(C_INT);
  default:
    return t;
  }
}

static int integer_rank(CType *t) {
  switch (t->kind) {
  case C_LONG:
  case C_ULONG:
    return 2;
  case C_LLONG:
  case C_ULLONG:
    return 3;
  default:
    return 1;
  }
}

/* Usual arithmetic conversions after promotion. Long long has higher rank
 * than long even though both have the same width in the portable ABI. */
CType *c99_usual(C99 *c, CType *a, CType *b) {
  (void)c;
  a = c99_promote(c, a);
  b = c99_promote(c, b);
  if (a->kind == C_DOUBLE || b->kind == C_DOUBLE) {
    return c99_int_type(C_DOUBLE);
  }
  if (a->kind == C_FLOAT || b->kind == C_FLOAT) {
    return c99_int_type(C_FLOAT);
  }
  if (integer_rank(a) < integer_rank(b)) {
    CType *lower = a;
    a = b;
    b = lower;
  }
  if (a->is_unsigned || !b->is_unsigned || c99_width(a) > c99_width(b)) {
    return a;
  }
  if (integer_rank(a) == integer_rank(b)) {
    return b;
  }
  return c99_int_type(C_ULLONG);
}
