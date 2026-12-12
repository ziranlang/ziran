#include "syntax.h"
#include "../../numeric_text.h"
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>

static int whitespace(unsigned char c) {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

static int newline(unsigned char c) {
  return c == '\n' || c == '\r' || c == '\f';
}

static int name_start(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 128;
}

static int name_character(unsigned char c) {
  return name_start(c) || (c >= '0' && c <= '9') || c == '-';
}

static int valid_escape(const char *text) {
  return text[0] == '\\' && text[1] && !newline((unsigned char)text[1]);
}

static int ident_start(const char *text) {
  if (*text == '-') {
    return name_start((unsigned char)text[1]) || text[1] == '-' ||
           valid_escape(text + 1);
  }
  return name_start((unsigned char)*text) || valid_escape(text);
}

static void append(char *out, size_t capacity, size_t *used, unsigned char c) {
  if (*used + 1 < capacity) {
    out[*used] = (char)c;
  }
  (*used)++;
}

static void escaped(const char **cursor, char *out, size_t capacity, size_t *used) {
  const char *p = *cursor + 1;
  if (isxdigit((unsigned char)*p)) {
    uint32_t value = 0;
    for (unsigned i = 0; i < 6 && isxdigit((unsigned char)*p); i++, p++) {
      unsigned char c = (unsigned char)*p;
      value = value * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    if (whitespace((unsigned char)*p)) {
      if (*p++ == '\r' && *p == '\n') {
        p++;
      }
    }
    if (!value || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
      value = 0xfffd;
    }
    if (value < 0x80) {
      append(out, capacity, used, value);
    } else if (value < 0x800) {
      append(out, capacity, used, 0xc0 | (value >> 6));
      append(out, capacity, used, 0x80 | (value & 63));
    } else if (value < 0x10000) {
      append(out, capacity, used, 0xe0 | (value >> 12));
      append(out, capacity, used, 0x80 | ((value >> 6) & 63));
      append(out, capacity, used, 0x80 | (value & 63));
    } else {
      append(out, capacity, used, 0xf0 | (value >> 18));
      append(out, capacity, used, 0x80 | ((value >> 12) & 63));
      append(out, capacity, used, 0x80 | ((value >> 6) & 63));
      append(out, capacity, used, 0x80 | (value & 63));
    }
  } else {
    append(out, capacity, used, (unsigned char)*p++);
  }
  *cursor = p;
}

static int finish(char *out, size_t capacity, size_t used) {
  if (capacity) {
    out[used < capacity ? used : capacity - 1] = 0;
  }
  return used < capacity;
}

static int name_read(const char **cursor, char *out, size_t capacity) {
  const char *p = *cursor;
  size_t used = 0;
  while (name_character((unsigned char)*p) || valid_escape(p)) {
    if (*p == '\\') {
      escaped(&p, out, capacity, &used);
    } else {
      append(out, capacity, &used, (unsigned char)*p++);
    }
  }
  *cursor = p;
  return finish(out, capacity, used);
}

int css_ident_read(const char **cursor, char *out, size_t capacity) {
  if (!ident_start(*cursor)) {
    return 0;
  }
  return name_read(cursor, out, capacity);
}

static const char *number_end(const char *text, int *integer) {
  const char *p = text;
  if (*p == '+' || *p == '-') {
    p++;
  }
  int digits = 0;
  while (isdigit((unsigned char)*p)) {
    p++;
    digits++;
  }
  *integer = 1;
  if (*p == '.' && isdigit((unsigned char)p[1])) {
    *integer = 0;
    do {
      p++;
      digits++;
    } while (isdigit((unsigned char)*p));
  }
  if (!digits) {
    return text;
  }
  if (*p == 'e' || *p == 'E') {
    const char *exponent = p + 1;
    if (*exponent == '+' || *exponent == '-') {
      exponent++;
    }
    if (isdigit((unsigned char)*exponent)) {
      *integer = 0;
      do {
        exponent++;
      } while (isdigit((unsigned char)*exponent));
      p = exponent;
    }
  }
  return p;
}

static double number_value(const char *start, const char *end) {
  size_t length = (size_t)(end - start);
  char local[128];
  char *text = length < sizeof local ? local : malloc(length + 1);
  if (!text) {
    fputs("css: cannot allocate number token\n", stderr);
    exit(1);
  }
  memcpy(text, start, length);
  text[length] = 0;
  double value = ascii_strtod(text, NULL);
  if (text != local) {
    free(text);
  }
  return value;
}

int css_number_read(const char **cursor, double *out) {
  int integer;
  const char *end = number_end(*cursor, &integer);
  if (end == *cursor) {
    return 0;
  }
  double value = number_value(*cursor, end);
  if (!isfinite(value)) {
    return 0;
  }
  *out = value;
  *cursor = end;
  return 1;
}

static void string_read(const char **cursor, CssLexeme *token) {
  const char *p = *cursor;
  char quote = *p++;
  size_t used = 0;
  token->kind = CSS_TOKEN_STRING;
  while (*p && *p != quote) {
    if (newline((unsigned char)*p)) {
      token->kind = CSS_TOKEN_BAD_STRING;
      break;
    }
    if (*p == '\\') {
      if (!p[1]) {
        p++;
        break;
      }
      if (newline((unsigned char)p[1])) {
        p++;
        if (*p++ == '\r' && *p == '\n') {
          p++;
        }
      } else {
        escaped(&p, token->text, sizeof token->text, &used);
      }
    } else {
      append(token->text, sizeof token->text, &used, (unsigned char)*p++);
    }
  }
  if (*p == quote) {
    p++;
  }
  token->truncated = !finish(token->text, sizeof token->text, used);
  *cursor = p;
}

static void bad_url(const char **cursor) {
  const char *p = *cursor;
  while (*p && *p != ')') {
    if (valid_escape(p)) {
      size_t used = 0;
      char ignored[8];
      escaped(&p, ignored, sizeof ignored, &used);
    } else {
      p++;
    }
  }
  *cursor = *p ? p + 1 : p;
}

static void url_read(const char **cursor, CssLexeme *token) {
  const char *p = *cursor;
  while (whitespace((unsigned char)*p)) {
    p++;
  }
  size_t used = 0;
  token->kind = CSS_TOKEN_URL;
  while (*p && *p != ')') {
    if (whitespace((unsigned char)*p)) {
      do {
        p++;
      } while (whitespace((unsigned char)*p));
      if (!*p || *p == ')') {
        break;
      }
      token->kind = CSS_TOKEN_BAD_URL;
      bad_url(&p);
      *cursor = p;
      token->text[0] = 0;
      return;
    }
    unsigned char c = (unsigned char)*p;
    if (c == '"' || c == '\'' || c == '(' || c < 0x20 || c == 0x7f ||
        (c == '\\' && !valid_escape(p))) {
      token->kind = CSS_TOKEN_BAD_URL;
      bad_url(&p);
      *cursor = p;
      token->text[0] = 0;
      return;
    }
    if (c == '\\') {
      escaped(&p, token->text, sizeof token->text, &used);
    } else {
      append(token->text, sizeof token->text, &used, (unsigned char)*p++);
    }
  }
  token->truncated = !finish(token->text, sizeof token->text, used);
  *cursor = *p ? p + 1 : p;
}

void css_token_next(const char **cursor, CssLexeme *token) {
  const char *p = *cursor;
  while (p[0] == '/' && p[1] == '*') {
    const char *end = strstr(p + 2, "*/");
    p = end ? end + 2 : p + strlen(p);
  }
  *token = (CssLexeme){.start = p};
  if (!*p) {
    token->kind = CSS_TOKEN_EOF;
  } else if (whitespace((unsigned char)*p)) {
    token->kind = CSS_TOKEN_WHITESPACE;
    do {
      p++;
    } while (whitespace((unsigned char)*p));
  } else if (*p == '"' || *p == '\'') {
    string_read(&p, token);
  } else if (!strncmp(p, "<!--", 4)) {
    token->kind = CSS_TOKEN_CDO;
    p += 4;
  } else if (!strncmp(p, "-->", 3)) {
    token->kind = CSS_TOKEN_CDC;
    p += 3;
  } else {
    int integer;
    const char *end = number_end(p, &integer);
    if (end != p) {
      token->kind = CSS_TOKEN_NUMBER;
      token->integer = integer;
      token->number = number_value(p, end);
      p = end;
      if (ident_start(p)) {
        token->kind = CSS_TOKEN_DIMENSION;
        token->truncated = !name_read(&p, token->text, sizeof token->text);
      } else if (*p == '%') {
        token->kind = CSS_TOKEN_PERCENTAGE;
        p++;
      }
    } else if ((*p == '#' &&
                (name_character((unsigned char)p[1]) || valid_escape(p + 1))) ||
               (*p == '@' && ident_start(p + 1))) {
      token->kind = *p++ == '#' ? CSS_TOKEN_HASH : CSS_TOKEN_AT_KEYWORD;
      token->hash_id = token->kind == CSS_TOKEN_HASH && ident_start(p);
      token->truncated = !name_read(&p, token->text, sizeof token->text);
    } else if (ident_start(p)) {
      token->kind = CSS_TOKEN_IDENT;
      token->truncated = !name_read(&p, token->text, sizeof token->text);
      if (*p == '(') {
        p++;
        token->kind = CSS_TOKEN_FUNCTION;
        if (!strcasecmp(token->text, "url")) {
          const char *next = p;
          while (whitespace((unsigned char)*next)) {
            next++;
          }
          if (*next != '"' && *next != '\'') {
            url_read(&p, token);
          }
        }
      }
    } else if (strchr(":;,()[]{}", *p)) {
      token->kind = (CssTokenKind)(unsigned char)*p++;
    } else {
      token->kind = CSS_TOKEN_DELIM;
      token->text[0] = *p++;
    }
  }
  token->length = (size_t)(p - token->start);
  *cursor = p;
}

/* Split at top-level spaces; preserve functions and quoted color arguments. */
int css_value_parts(const char *text, char out[][512], unsigned limit, int slash) {
  const char *p = text, *start = NULL, *end = NULL;
  int count = 0, depth = 0;
  for (;;) {
    CssLexeme t;
    css_token_next(&p, &t);
    int is_slash = t.kind == CSS_TOKEN_DELIM && !strcmp(t.text, "/");
    int separator = !depth && (t.kind == CSS_TOKEN_WHITESPACE || (slash && is_slash));
    if (!t.kind || separator) {
      if (start) {
        size_t size = (size_t)(end - start);
        if ((unsigned)count == limit || size >= 512) {
          return 0;
        }
        memcpy(out[count], start, size);
        out[count++][size] = 0;
        start = NULL;
      }
      if (!t.kind) {
        return depth ? 0 : count;
      }
      if (is_slash) {
        if ((unsigned)count == limit) {
          return 0;
        }
        strcpy(out[count++], "/");
      }
      continue;
    }
    if (t.truncated || t.kind == CSS_TOKEN_BAD_STRING || t.kind == CSS_TOKEN_BAD_URL) {
      return 0;
    }
    if (!start) {
      start = t.start;
    }
    if (t.kind == CSS_TOKEN_FUNCTION || t.kind == '(') {
      depth++;
    }
    if (t.kind == ')') {
      if (!depth) {
        return 0;
      }
      depth--;
    }
    if (t.kind == '[' || t.kind == '{' || t.kind == ']' || t.kind == '}') {
      return 0;
    }
    end = t.start + t.length;
  }
}

/* Find a delimiter in a list of component values. The returned pointer is
 * borrowed and still points at the delimiter (or the terminating NUL). */
const char *css_component_end(const char *s, const char *delimiters) {
  int depth = 0;
  for (;;) {
    CssLexeme t;
    css_token_next(&s, &t);
    if (!t.kind || (!depth && t.length == 1 && strchr(delimiters, *t.start))) {
      return t.start;
    }
    if (t.kind == CSS_TOKEN_FUNCTION || (int)t.kind == '(' || (int)t.kind == '[' ||
        (int)t.kind == '{') {
      depth++;
    } else if (depth &&
               ((int)t.kind == ')' || (int)t.kind == ']' || (int)t.kind == '}')) {
      depth--;
    }
  }
}
