#include "supports.h"
#include "syntax.h"
#include <ctype.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>

enum { SUPPORTS_SIZE = 512, SUPPORTS_DEPTH = 32 };

typedef struct {
  const char *cursor;
  CssLexeme token;
  CssSupportsTest test;
  void *context;
  unsigned depth;
} Parser;

static void next(Parser *p) {
  do {
    css_token_next(&p->cursor, &p->token);
  } while (p->token.kind == CSS_TOKEN_WHITESPACE);
}

static int word(const CssLexeme *token, const char *text) {
  return token->kind == CSS_TOKEN_IDENT && !strcasecmp(token->text, text);
}

/* Consume one balanced block, respecting strings, comments and escaped tokens.
 * The closing token is consumed; its byte address bounds the borrowed content. */
static int block(Parser *p, const char **begin, const char **end) {
  int closing[SUPPORTS_DEPTH], depth = 1;
  closing[0] = p->token.kind == '[' ? ']' : p->token.kind == '{' ? '}' : ')';
  *begin = p->cursor;
  for (;;) {
    next(p);
    int kind = p->token.kind;
    if (!kind || kind == CSS_TOKEN_BAD_STRING || kind == CSS_TOKEN_BAD_URL ||
        p->token.truncated) {
      return 0;
    }
    if (kind == '(' || kind == '[' || kind == '{' || kind == CSS_TOKEN_FUNCTION) {
      if (depth == SUPPORTS_DEPTH) {
        return 0;
      }
      closing[depth++] = kind == '[' ? ']' : kind == '{' ? '}' : ')';
    } else if (kind == ')' || kind == ']' || kind == '}') {
      if (kind != closing[depth - 1]) {
        return 0;
      }
      if (!--depth) {
        *end = p->token.start;
        next(p);
        return 1;
      }
    }
  }
}

static int condition(Parser *, int *);

static int in_parens(Parser *p, int *value) {
  int kind = p->token.kind;
  char function[512];
  if (p->token.truncated || (kind != '(' && kind != CSS_TOKEN_FUNCTION)) {
    return 0;
  }
  memcpy(function, p->token.text, sizeof function);
  const char *begin, *end;
  if (!block(p, &begin, &end) || end - begin >= SUPPORTS_SIZE ||
      p->depth >= SUPPORTS_DEPTH) {
    return 0;
  }
  char content[SUPPORTS_SIZE];
  memcpy(content, begin, (size_t)(end - begin));
  content[end - begin] = 0;
  *value = 0;
  if (kind == CSS_TOKEN_FUNCTION) {
    if (!strcasecmp(function, "selector") && p->test) {
      *value = p->test("selector()", content, p->context);
    }
    return 1; /* Unknown balanced functions are general-enclosed: false. */
  }
  Parser nested = {
      .cursor = content, .test = p->test, .context = p->context, .depth = p->depth + 1};
  next(&nested);
  if (condition(&nested, value) && nested.token.kind == CSS_TOKEN_EOF) {
    return 1;
  }
  *value = 0;
  nested.cursor = content;
  next(&nested);
  if (nested.token.kind == CSS_TOKEN_IDENT && !nested.token.truncated) {
    char name[512];
    memcpy(name, nested.token.text, sizeof name);
    next(&nested);
    if (nested.token.kind == ':') {
      const char *text = nested.cursor;
      int variable;
      if (css_supports_value_valid(text, &variable) && p->test) {
        *value = p->test(name, text, p->context);
      }
    }
  }
  return 1;
}

static int condition(Parser *p, int *value) {
  if (word(&p->token, "not")) {
    next(p);
    if (!in_parens(p, value)) {
      return 0;
    }
    *value = !*value;
    return 1;
  }
  if (!in_parens(p, value)) {
    return 0;
  }
  int operation = 0;
  while (word(&p->token, "and") || word(&p->token, "or")) {
    int current = word(&p->token, "and") ? 1 : 2;
    if (operation && operation != current) {
      return 0;
    }
    operation = current;
    next(p);
    int right;
    if (!in_parens(p, &right)) {
      return 0;
    }
    *value = current == 1 ? *value && right : *value || right;
  }
  return 1;
}

int css_supports_matches(const char *text, CssSupportsTest test, void *context) {
  if (!text || strlen(text) >= SUPPORTS_SIZE) {
    return 0;
  }
  Parser p = {.cursor = text, .test = test, .context = context};
  next(&p);
  int value;
  return condition(&p, &value) && p.token.kind == CSS_TOKEN_EOF && value;
}

int css_supports_value_valid(const char *text, int *variable) {
  Parser p = {.cursor = text};
  int closing[SUPPORTS_DEPTH], depth = 0, count = 0;
  *variable = 0;
  for (;;) {
    next(&p);
    int kind = p.token.kind;
    if (!kind) {
      return !depth && count;
    }
    if (kind == CSS_TOKEN_BAD_STRING || kind == CSS_TOKEN_BAD_URL ||
        p.token.truncated || (!depth && kind == ';')) {
      return 0;
    }
    if (kind == CSS_TOKEN_FUNCTION && !strcasecmp(p.token.text, "var")) {
      const char *cursor = p.cursor;
      CssLexeme name;
      do {
        css_token_next(&cursor, &name);
      } while (name.kind == CSS_TOKEN_WHITESPACE);
      if (name.kind != CSS_TOKEN_IDENT || name.truncated ||
          strncmp(name.text, "--", 2) || !name.text[2]) {
        return 0;
      }
      CssLexeme after;
      do {
        css_token_next(&cursor, &after);
      } while (after.kind == CSS_TOKEN_WHITESPACE);
      if (after.kind != ')' && after.kind != ',') {
        return 0;
      }
      *variable = 1;
    }
    if (kind == '(' || kind == '[' || kind == '{' || kind == CSS_TOKEN_FUNCTION) {
      if (depth == SUPPORTS_DEPTH) {
        return 0;
      }
      closing[depth++] = kind == '[' ? ']' : kind == '{' ? '}' : ')';
    } else if (kind == ')' || kind == ']' || kind == '}') {
      if (!depth || kind != closing[--depth]) {
        return 0;
      }
    }
    count++;
  }
}

int css_supports_font_family(const char *text) {
  Parser p = {.cursor = text};
  int parts = 0, quoted = 0;
  for (;;) {
    next(&p);
    int kind = p.token.kind;
    if (!kind) {
      return parts != 0;
    }
    if (p.token.truncated) {
      return 0;
    }
    if (kind == ',') {
      if (!parts) {
        return 0;
      }
      parts = quoted = 0;
    } else if (kind == CSS_TOKEN_STRING) {
      if (parts) {
        return 0;
      }
      quoted = 1;
      parts++;
    } else if (kind == CSS_TOKEN_IDENT && !quoted) {
      if (word(&p.token, "initial") || word(&p.token, "inherit") ||
          word(&p.token, "unset") || word(&p.token, "revert") ||
          word(&p.token, "revert-layer") || word(&p.token, "default")) {
        return 0;
      }
      parts++;
    } else {
      return 0;
    }
  }
}
