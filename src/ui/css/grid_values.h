#ifndef ZIRAN_CSS_GRID_VALUES_H
#define ZIRAN_CSS_GRID_VALUES_H
#include "css.h"
#include "grid.h"
/* Zero means unhandled, -1 invalid, +1 applied. */
int css_grid_declaration(const char *, const char *, Style *, const Style *,
                         const CssNumericContext *, int);
#endif
