#ifndef ZIRAN_CSS_EFFECT_H
#define ZIRAN_CSS_EFFECT_H
#include "numeric.h"
#include "color.h"
/* filter, mix-blend-mode and isolation. */
int css_effect_declaration(const char *property, const char *value, Style *,
                           const Style *parent, const CssNumericContext *);
#endif
