#ifndef ZIRAN_CSS_SUPPORTS_H
#define ZIRAN_CSS_SUPPORTS_H

#include <stddef.h>

typedef struct {
  char name[64], prelude[512];
  const char *body;
  size_t body_length;
} CssAtRule;

int css_at_rule_parse(const char *, CssAtRule *);
int css_at_rule_prelude(const char *, const char *, int);
int css_descriptor_matches(const char *, const char *, const char *);

typedef int (*CssSupportsTest)(const char *, const char *, void *);

/* Declaration and selector capability checks belong to their native parsers.
 * The condition parser has no stylesheet, font-host or selector-cache state. */
int css_supports_matches(const char *, CssSupportsTest, void *);
int css_supports_value_valid(const char *, int *);
int css_supports_font_family(const char *);
int css_value_matches(const char *, const char *);
int css_syntax_accepts(const char *, const char *);
int css_property_grammar(const char *, const char *);
int css_supports_declaration(const char *, const char *);
int css_selector_supported(const char *);

#endif
