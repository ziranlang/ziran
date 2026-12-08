#ifndef ZIRAN_CHOICE_H
#define ZIRAN_CHOICE_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *group;
  int checked, controlled, radio, seen;
} ChoiceValue;

typedef struct {
  ChoiceValue *values;
  size_t count;
} ChoiceState;

int choice_kind(const Node *);
void choice_begin(ChoiceState *);
void choice_end(ChoiceState *);
int choice_prepare(ChoiceState *, const char *id, const char *group, int radio,
                   int controlled, int checked);
int choice_store(ChoiceState *, const char *id);
void choice_dispose(ChoiceState *);
#endif
