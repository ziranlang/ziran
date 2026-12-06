#ifndef TAO_CSS_H
#define TAO_CSS_H

#include "bundle_format.h"

typedef struct CssNode {
    const char *tag;
    const char *id;
    const char *classes;
    const struct CssNode *parent;
} CssNode;

void css_add_file(const char *path);
void css_compute(const CssNode *node, TaoStyle *style);
void css_apply_inline(const char *text, TaoStyle *style);

#endif
