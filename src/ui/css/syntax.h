#ifndef ZIRAN_CSS_SYNTAX_H
#define ZIRAN_CSS_SYNTAX_H

#include <stddef.h>

typedef enum {
  CSS_TOKEN_EOF = 0,
  CSS_TOKEN_IDENT = 256,
  CSS_TOKEN_FUNCTION,
  CSS_TOKEN_AT_KEYWORD,
  CSS_TOKEN_HASH,
  CSS_TOKEN_STRING,
  CSS_TOKEN_BAD_STRING,
  CSS_TOKEN_URL,
  CSS_TOKEN_BAD_URL,
  CSS_TOKEN_DELIM,
  CSS_TOKEN_NUMBER,
  CSS_TOKEN_PERCENTAGE,
  CSS_TOKEN_DIMENSION,
  CSS_TOKEN_WHITESPACE,
  CSS_TOKEN_CDO,
  CSS_TOKEN_CDC
} CssTokenKind;

/* Punctuation tokens use their ASCII code as their kind. Source slices are
 * borrowed; decoded identifiers, strings and units use text. */
typedef struct {
  CssTokenKind kind;
  const char *start;
  size_t length;
  double number;
  int integer, hash_id, truncated;
  char text[512];
} CssLexeme;

void css_token_next(const char **, CssLexeme *);
const char *css_component_end(const char *, const char *);
int css_ident_read(const char **, char *, size_t);
int css_number_read(const char **, double *);

/* Split bounded declaration values while retaining functions and strings. */
int css_value_parts(const char *, char[][512], unsigned, int);

#endif
