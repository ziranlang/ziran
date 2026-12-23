#ifndef ZIRAN_CSS_FONT_H
#define ZIRAN_CSS_FONT_H
#include "color.h"
#include "numeric.h"
int css_font_families(const char *, char[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME]);
int css_font_stack_register(
    const char *, int *, int[BUNDLE_MAX_FONTSTACKS],
    char[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME]);
void css_font_family_apply(Style *, const char *);
int css_font_declaration(const char *, const char *, Style *, const Style *,
                         const CssNumericContext *, int);
#endif
