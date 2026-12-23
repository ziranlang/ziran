#ifndef ZIRAN_CHOICE_H
#define ZIRAN_CHOICE_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *group;
  int checked, controlled, radio, seen;
  int details; /* open is checked; of those in one group, one is open */
  int given;   /* the open property of a details element */
  int told;    /* whether the page last heard that it is open */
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
int choice_unfold(ChoiceState *, const char *id, const char *group, int open);
int choice_unfolded(const ChoiceState *, const char *id);
/* Whether the page hasn't heard yet that a details element opened or closed. */
int choice_untold(ChoiceState *, const char *id);
int choice_store(ChoiceState *, const char *id);
void choice_dispose(ChoiceState *);
#endif
