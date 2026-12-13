#ifndef ZIRAN_CSS_TREE_SELECTORS_H
#define ZIRAN_CSS_TREE_SELECTORS_H
#include "css.h"

const char *css_node_attribute(const CssNode *node, const char *name);
unsigned css_tree_flag(const char *, size_t);
unsigned css_tree_flags(const CssNode *, unsigned);
int css_tree_pseudo_known(const char *name, size_t length);
int css_tree_pseudo_valid(const char *name, size_t length, const char *argument);
int css_tree_pseudo_match(const CssNode *node, const char *name, size_t length,
                          const char *argument);
int css_nth_parse(const char *text, int *a, int *b);
int css_text_is_empty(const char *text);
#endif
