#ifndef ZIRAN_FIELDS_H
#define ZIRAN_FIELDS_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *text;
  int seen;
} FieldValue;

typedef struct {
  FieldValue *values;
  size_t count;
} FieldState;

void field_begin(FieldState *);
void field_end(FieldState *);
void field_prepare(FieldState *, Node *, const char *initial);
int field_store(FieldState *, Node *, const char *text);
void field_dispose(FieldState *);
#endif
