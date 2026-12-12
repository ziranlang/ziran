#include "supports.h"
#include "syntax.h"
#include "font.h"
#include "gradient.h"
#include <math.h>
#include <stdlib.h>
#include <stdint.h>
#include "grammar.h"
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
    if (!strcasecmp(function, "font-format")) {
      *value = css_value_matches(content, "woff|woff2|truetype|opentype|collection");
    } else if (!strcasecmp(function, "font-tech")) {
      *value = css_value_matches(
          content, "features-opentype|features-aat|variations|palettes|color-colrv0|"
                   "color-colrv1|color-svg|color-sbix|color-cbdt");
    } else if (!strcasecmp(function, "at-rule")) {
      *value = css_value_matches(content, "<at-rule>");
    } else if (!strcasecmp(function, "selector") && p->test) {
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
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  return css_font_families(text, names) > 0;
}

/* A declaration grammar consumes component values, keeping each function or
 * bracketed block together. Positions are sets so ambiguous prefixes (such as
 * a position followed by a size) never depend on a greedy choice. */

typedef uint64_t Positions;
#define POSITION(i) (UINT64_C(1) << (i))

typedef struct {
  CssLexeme token;
  unsigned after;
  const char *end;
} Component;

typedef struct {
  Component *items;
  unsigned count, steps;
} ValueParser;

static int components(ValueParser *p, const char **text, int close, unsigned depth) {
  if (depth > SUPPORTS_DEPTH) {
    return 0;
  }
  for (;;) {
    CssLexeme token;
    css_token_next(text, &token);
    int kind = token.kind;
    if (kind == CSS_TOKEN_WHITESPACE) {
      continue;
    }
    if (kind == close) {
      return 1;
    }
    if (!kind || kind == ')' || kind == ']' || kind == '}' || token.truncated ||
        kind == CSS_TOKEN_BAD_STRING || kind == CSS_TOKEN_BAD_URL || p->count >= 63) {
      return 0;
    }
    Component *c = &p->items[p->count++];
    c->token = token;
    if (kind == CSS_TOKEN_FUNCTION || kind == '(' || kind == '[' || kind == '{') {
      if (!components(p, text,
                      kind == '['   ? ']'
                      : kind == '{' ? '}'
                                    : ')',
                      depth + 1)) {
        return 0;
      }
    }
    c->after = p->count;
    c->end = *text;
  }
}

static int listed(const char *words, const char *name) {
  size_t n = strlen(name);
  while (*words) {
    size_t length = strcspn(words, " ");
    if (length == n && !strncasecmp(words, name, n)) {
      return 1;
    }
    words += length + !!words[length];
  }
  return 0;
}

static const char *production(const CssGrammar *rules, const char *name) {
  for (; rules->names; rules++) {
    if (listed(rules->names, name)) {
      return rules->pattern;
    }
  }
  return NULL;
}

static int primitive(const char *type, const Component *c) {
  const CssLexeme *t = &c->token;
  int ident = t->kind == CSS_TOKEN_IDENT;
  if (!strcmp(type, "<ident>")) {
    return ident;
  }
  if (listed("<counter-name> <container-name> <change-name> <line-name>", type)) {
    if (!ident ||
        listed("initial inherit unset revert revert-layer default none", t->text)) {
      return 0;
    }
    if (!strcmp(type, "<change-name>")) {
      return !listed("auto will-change all", t->text);
    }
    if (!strcmp(type, "<container-name>")) {
      return !listed("and or not", t->text);
    }
    if (!strcmp(type, "<line-name>")) {
      return !listed("span auto", t->text);
    }
    return 1;
  }
  if (!strcmp(type, "<custom-ident>")) {
    return ident &&
           !listed("initial inherit unset revert revert-layer default", t->text);
  }
  if (!strcmp(type, "<dashed-ident>")) {
    return ident && !strncmp(t->text, "--", 2) && t->text[2];
  }
  if (!strcmp(type, "<string>")) {
    return t->kind == CSS_TOKEN_STRING;
  }
  if (!strcmp(type, "<tag>")) {
    if (t->kind != CSS_TOKEN_STRING || strlen(t->text) != 4) {
      return 0;
    }
    for (int j = 0; j < 4; j++) {
      if (t->text[j] < 32 || t->text[j] > 126) {
        return 0;
      }
    }
    return 1;
  }
  if (!strcmp(type, "<hash-id>")) {
    return t->kind == CSS_TOKEN_HASH && t->hash_id;
  }
  if (!strcmp(type, "<url-token>")) {
    return t->kind == CSS_TOKEN_URL;
  }
  if (!strcmp(type, "<integer>")) {
    return t->kind == CSS_TOKEN_NUMBER && t->integer && isfinite(t->number);
  }
  if (!strcmp(type, "<natural>")) {
    return t->kind == CSS_TOKEN_NUMBER && t->integer && isfinite(t->number) &&
           t->number >= 0;
  }
  if (!strcmp(type, "<positive>")) {
    return t->kind == CSS_TOKEN_NUMBER && t->integer && isfinite(t->number) &&
           t->number > 0;
  }
  if (!strcmp(type, "<flex>")) {
    return t->kind == CSS_TOKEN_DIMENSION && !strcasecmp(t->text, "fr") &&
           isfinite(t->number) && t->number >= 0;
  }
  if (!strcmp(type, "<semicolon>")) {
    return (int)t->kind == ';';
  }
  if (!strcmp(type, "<at-rule>")) {
    return t->kind == CSS_TOKEN_AT_KEYWORD &&
           listed("keyframes media supports layer container scope property function "
                  "custom-media custom-selector",
                  t->text);
  }
  char raw[SUPPORTS_SIZE];
  size_t n = (size_t)(c->end - t->start);
  if (n >= sizeof raw) {
    return 0;
  }
  memcpy(raw, t->start, n);
  raw[n] = 0;
  CssNumericContext context = {16, 16, 100, 100};
  if (!strcmp(type, "<base-color>")) {
    unsigned rgb, alpha;
    return css_color(raw, NULL, NULL, &rgb, &alpha);
  }
  if (!strcmp(type, "<gradient>")) {
    CssGradient gradient;
    return t->kind == CSS_TOKEN_FUNCTION &&
           css_gradient_read(raw, NULL, NULL, &context, &gradient);
  }
  if (t->kind != CSS_TOKEN_NUMBER && t->kind != CSS_TOKEN_PERCENTAGE &&
      t->kind != CSS_TOKEN_DIMENSION && t->kind != CSS_TOKEN_FUNCTION) {
    return 0;
  }
  CssNumeric number;
  if (!css_numeric_read(raw, &context, &number)) {
    return 0;
  }
  int zero = t->kind == CSS_TOKEN_NUMBER && !number.value;
  int length = number.unit == CSS_NUM_PX || zero;
  int percent = number.unit == CSS_NUM_PERCENT;
  if (!strcmp(type, "<length>")) {
    return length;
  }
  if (!strcmp(type, "<length-percentage>")) {
    return length || percent;
  }
  if (!strcmp(type, "<nonnegative-length>")) {
    return length && number.value >= 0;
  }
  if (!strcmp(type, "<nonnegative-lp>")) {
    return (length || percent) && number.value >= 0;
  }
  if (!strcmp(type, "<percentage>")) {
    return percent;
  }
  if (!strcmp(type, "<nonnegative-percent>")) {
    return percent && number.value >= 0;
  }
  if (!strcmp(type, "<weight>")) {
    return percent && number.value >= 0 && number.value <= 100;
  }
  if (!strcmp(type, "<number>")) {
    return number.unit == CSS_NUM_NUMBER;
  }
  if (!strcmp(type, "<miter-limit>")) {
    return number.unit == CSS_NUM_NUMBER && number.value >= 1;
  }
  if (!strcmp(type, "<nonnegative>")) {
    return number.unit == CSS_NUM_NUMBER && number.value >= 0;
  }
  if (!strcmp(type, "<angle>")) {
    return number.unit == CSS_NUM_DEG;
  }
  if (!strcmp(type, "<rotation>")) {
    return number.unit == CSS_NUM_DEG || zero;
  }
  if (!strcmp(type, "<time>")) {
    return number.unit == CSS_NUM_SECONDS;
  }
  if (!strcmp(type, "<duration>")) {
    return number.unit == CSS_NUM_SECONDS && number.value >= 0;
  }
  if (!strcmp(type, "<frequency>")) {
    return number.unit == CSS_NUM_HZ;
  }
  if (!strcmp(type, "<resolution>")) {
    return number.unit == CSS_NUM_DPPX && number.value > 0;
  }
  return 0;
}

static Positions pattern(ValueParser *, const char *, unsigned, unsigned, unsigned);

static Positions atom(ValueParser *p, char *name, unsigned at, unsigned end,
                      unsigned depth) {
  if (at >= end || depth > SUPPORTS_DEPTH || ++p->steps > 50000) {
    return 0;
  }
  Component *c = &p->items[at];
  CssLexeme *t = &c->token;
  if (*name == '<' && name[1]) {
    const char *rule = production(value_types, name);
    if (rule) {
      return pattern(p, rule, at, end, depth + 1);
    }
    return primitive(name, c) ? POSITION(c->after) : 0;
  }
  char *open = strchr(name, '(');
  if (open) {
    *open++ = 0;
    if (*name ? t->kind != CSS_TOKEN_FUNCTION || strcasecmp(name, t->text)
              : (int)t->kind != '[') {
      return 0;
    }
    size_t length = strlen(open);
    if (!length || open[length - 1] != ')') {
      return 0;
    }
    open[length - 1] = 0;
    Positions args =
        *open ? pattern(p, open, at + 1, c->after, depth + 1) : POSITION(at + 1);
    return args & POSITION(c->after) ? POSITION(c->after) : 0;
  }
  if (name[0] && !name[1] && strchr(",:<>/%+-*", name[0])) {
    return t->length == 1 && *t->start == name[0] ? POSITION(c->after) : 0;
  }
  return word(t, name) ? POSITION(c->after) : 0;
}

static Positions alternatives(ValueParser *p, const char *start, size_t n,
                              Positions input, unsigned end, unsigned depth) {
  Positions result = 0;
  while (n) {
    const char *bar = memchr(start, '|', n);
    size_t len = bar ? (size_t)(bar - start) : n;
    if (!len || len >= 96) {
      return 0;
    }
    for (unsigned i = 0; i < end; ++i) {
      if (!(input & POSITION(i))) {
        continue;
      }
      char name[96];
      memcpy(name, start, len);
      name[len] = 0;
      result |= atom(p, name, i, end, depth);
    }
    if (!bar) {
      break;
    }
    start = bar + 1;
    n -= len + 1;
  }
  return result;
}

/* An unordered group consumes one or more distinct slots. Alternatives in a
 * slot are mutually exclusive, e.g. both widths of a single OpenType feature. */
static Positions unordered(ValueParser *p, const char *rule, unsigned used,
                           Positions input, unsigned end, unsigned depth) {
  Positions result = 0;
  const char *s = rule;
  for (unsigned bit = 1; bit && *s && *s != ';'; bit <<= 1) {
    size_t n = strcspn(s, " ;");
    if (!(used & bit)) {
      Positions matched = alternatives(p, s, n, input, end, depth);
      if (matched) {
        result |= matched | unordered(p, rule, used | bit, matched, end, depth);
      }
    }
    s += n;
    if (*s == ' ') {
      s++;
    }
  }
  return result;
}

static Positions pattern(ValueParser *p, const char *rule, unsigned at, unsigned end,
                         unsigned depth) {
  if (depth > SUPPORTS_DEPTH) {
    return 0;
  }
  Positions result = 0;
  while (*rule) {
    Positions current = POSITION(at);
    if (*rule == '&') {
      current = unordered(p, rule + 2, 0, current, end, depth);
      rule += strcspn(rule, ";");
    }
    while (*rule && *rule != ';') {
      if (!current) {
        rule += strcspn(rule, ";");
        break;
      }
      size_t n = strcspn(rule, " ;");
      const char *start = rule;
      rule += n;
      if (*rule == ' ') {
        rule++;
      }
      if (!n) {
        continue;
      }
      unsigned min = 1, max = 1;
      int comma = 0;
      char suffix = start[n - 1];
      if (n > 1 && start[n - 2] != '|' && strchr("?+*#", suffix)) {
        n--;
        min = suffix == '?' || suffix == '*' ? 0 : 1;
        max = suffix == '?' ? 1 : 63;
        comma = suffix == '#';
      } else if (n >= 6 && suffix == '}' && start[n - 5] == '{') {
        min = start[n - 4] - '0';
        max = start[n - 2] - '0';
        n -= 5;
      }
      Positions repeated = current;
      current = min ? 0 : current;
      for (unsigned count = 1; count <= max && repeated; count++) {
        if (comma && count > 1) {
          repeated = alternatives(p, ",", 1, repeated, end, depth);
        }
        repeated = alternatives(p, start, n, repeated, end, depth);
        if (count >= min) {
          current |= repeated;
        }
      }
    }
    result |= current;
    if (*rule == ';') {
      rule++;
    }
  }
  return result;
}

int css_value_matches(const char *text, const char *grammar) {
  if (!grammar || !text || strlen(text) >= SUPPORTS_SIZE) {
    return 0;
  }
  size_t length = strlen(text);
  ValueParser parser = {.items =
                            calloc(length < 63 ? length + 1 : 63, sizeof(Component))};
  if (!parser.items) {
    return 0;
  }
  int match = components(&parser, &text, 0, 0) &&
              (pattern(&parser, grammar, 0, parser.count, 0) & POSITION(parser.count));
  free(parser.items);
  return match;
}

int css_property_grammar(const char *property, const char *value) {
  const char *rule = production(property_types, property);
  return rule && (listed("initial inherit unset revert revert-layer", value) ||
                  css_value_matches(value, rule));
}
