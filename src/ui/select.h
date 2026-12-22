#ifndef ZIRAN_SELECT_H
#define ZIRAN_SELECT_H
#include "../bundle_internal.h"

/* An option chosen among several. Equal values are told apart by their order. */
typedef struct {
  char *value;
  int occurrence;
} SelectPick;

typedef struct {
  char *id, *value;
  int ordinal, many;
  SelectPick *picks;
  size_t picked;
} SelectValue;

/* What a click or key on an option does to the others of a list of several. */
typedef enum { SELECT_ONLY, SELECT_TOGGLE, SELECT_RANGE } SelectMode;

typedef struct {
  char *id, *prefix;
  int open, hot, top, x, y, w, h, row, remainder, reveal;
  int anchor, marked; /* where a range starts, and whether to show HOT */
  long long typed_at;
  SelectValue *values;
  size_t count;
} SelectMenu;

int select_tag(const Node *, const char *);
int select_flag(const Node *, int key);
const char *select_string(const Node *, int key);
void select_prepare(SelectMenu *, Bundle *);
const char *select_label(const Bundle *, const Node *);
/* The text of an option with its spaces collapsed, for the caller to free. */
char *select_option_text(const char *text);
void select_focus(SelectMenu *, Bundle *, int index, int open);
void select_store(SelectMenu *, Bundle *, int option);
/* The list box around an option, a group or the list itself, or -1. */
int select_list(const Bundle *, int index);
/* Whether the select takes several choices. */
int select_many(const Node *);
/* Picks OPTION in the focused list of several. Returns true for a new choice. */
int select_pick(SelectMenu *, Bundle *, int option, SelectMode);
void select_store_picks(SelectMenu *, Bundle *);
/* The option that arrow keys start from in the focused list box, or the select. */
int select_active(SelectMenu *, Bundle *);
void select_paint(SelectMenu *, Bundle *);
/* Returns true when the highlighted option changed. */
int select_hover(SelectMenu *, Bundle *, int x, int y);
/* 0: unrelated, 1: consumed, 2: commit the returned option node, 3: the choices of
 * a list changed. */
int select_click(SelectMenu *, Bundle *, int x, int y, int *option);
int select_key(SelectMenu *, Bundle *, unsigned long key, const char *text, SelectMode,
               int *option);
int select_scroll(SelectMenu *, int pixels);
int select_focused(const SelectMenu *, const Bundle *);
void select_dispose(SelectMenu *);
#endif
