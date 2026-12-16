#ifndef ZIRAN_SELECT_H
#define ZIRAN_SELECT_H
#include "../bundle_internal.h"

typedef struct {
  char *id, *value;
  int ordinal;
} SelectValue;

typedef struct {
  char *id, *prefix;
  int open, hot, top, x, y, w, h, row, remainder, reveal;
  long long typed_at;
  SelectValue *values;
  size_t count;
} SelectMenu;

int select_tag(const Node *, const char *);
int select_flag(const Node *, int key);
const char *select_string(const Node *, int key);
void select_prepare(SelectMenu *, Bundle *);
const char *select_label(const Bundle *, const Node *);
void select_focus(SelectMenu *, Bundle *, int index, int open);
void select_store(SelectMenu *, Bundle *, int option);
void select_paint(SelectMenu *, Bundle *);
/* Returns true when the highlighted option changed. */
int select_hover(SelectMenu *, Bundle *, int x, int y);
/* 0: unrelated, 1: consumed, 2: commit the returned option node. */
int select_click(SelectMenu *, Bundle *, int x, int y, int *option);
int select_key(SelectMenu *, Bundle *, unsigned long key, const char *text,
               int *option);
int select_scroll(SelectMenu *, int pixels);
int select_focused(const SelectMenu *, const Bundle *);
void select_dispose(SelectMenu *);
#endif
