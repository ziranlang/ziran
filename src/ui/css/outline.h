#ifndef ZIRAN_CSS_OUTLINE_H
#define ZIRAN_CSS_OUTLINE_H
#include "border.h"
int css_outline_declaration(const char *, const char *, Style *, const Style *,
                            const CssNumericContext *);
int css_outline_prepare(const Style *, int, int, unsigned long, struct AppRect *);
#endif
