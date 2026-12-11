#ifndef ZIRAN_CSS_LOGICAL_H
#define ZIRAN_CSS_LOGICAL_H

#include "css.h"

enum {
  CSS_WRITING_HORIZONTAL,
  CSS_WRITING_VERTICAL_RL,
  CSS_WRITING_VERTICAL_LR,
  CSS_WRITING_SIDEWAYS_RL,
  CSS_WRITING_SIDEWAYS_LR
};

typedef struct {
  unsigned count;
  char properties[2][64];
  char values[2][512];
} CssLogicalExpansion;

/* Returns 0 for other properties, -1 for invalid syntax, 1 for valid values. */
int css_writing_value(const char *, const char *, const Style *, Style *);
int css_logical_expand(const char *, const char *, const Style *,
                       CssLogicalExpansion *);
void css_logical_parent(const Style *, const Style *, Style *);
void css_writing_declarations(const char *, Style *, const Style *, int important);

#endif
