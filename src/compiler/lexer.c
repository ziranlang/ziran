#include "source.h"
#include <ctype.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int hex(unsigned char c) {
  return c >= '0' && c <= '9'   ? c - '0'
         : c >= 'a' && c <= 'f' ? c - 'a' + 10
         : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                : -1;
}

static void utf8(char *out, size_t *n, uint32_t c) {
  if (c < 128) {
    out[(*n)++] = c;
  } else if (c < 2048) {
    out[(*n)++] = 192 | (c >> 6);
    out[(*n)++] = 128 | (c & 63);
  } else if (c < 65536) {
    out[(*n)++] = 224 | (c >> 12);
    out[(*n)++] = 128 | ((c >> 6) & 63);
    out[(*n)++] = 128 | (c & 63);
  } else {
    out[(*n)++] = 240 | (c >> 18);
    out[(*n)++] = 128 | ((c >> 12) & 63);
    out[(*n)++] = 128 | ((c >> 6) & 63);
    out[(*n)++] = 128 | (c & 63);
  }
}

static int line_terminator(const char *, size_t);

/* Only tagged templates preserve malformed escape sequences, exposing
 * undefined for the cooked chunk and the exact spelling in its raw array. */
char *source_template(Source *s, size_t from, size_t to, size_t *length, int tagged) {
  char *out = source_alloc(s->arena, (to - from) * 4 + 1);
  size_t n = 0;
  for (size_t i = from; i < to; i++) {
    unsigned char c = s->text[i];
    if (c == '\r') {
      if (i + 1 < to && s->text[i + 1] == '\n') {
        i++;
      }
      c = '\n';
    }
    if (c != '\\') {
      out[n++] = c;
      continue;
    }
    if (++i == to) {
      if (tagged) {
        return NULL;
      }
      source_syntax_diagnostic(s, i, "TS1002: Unterminated string literal.");
      break;
    }
    c = s->text[i];
    if (tagged &&
        ((c >= '1' && c <= '9') ||
         (c == '0' && i + 1 < to && isdigit((unsigned char)s->text[i + 1])))) {
      return NULL;
    }
    if (line_terminator(s->text + i, to - i)) {
      if (c == 0xe2) {
        i += 2;
      } else if (c == '\r' && i + 1 < to && s->text[i + 1] == '\n') {
        i++;
      }
      continue;
    }
    if (c == 'n') {
      c = '\n';
    } else if (c == 'r') {
      c = '\r';
    } else if (c == 't') {
      c = '\t';
    } else if (c == 'b') {
      c = '\b';
    } else if (c == 'f') {
      c = '\f';
    } else if (c == 'v') {
      c = '\v';
    } else if (c == '0') {
      c = 0;
    } else if (c == 'u' || c == 'x') {
      uint32_t value = 0;
      int digits = c == 'x' ? 2 : 4;
      if (c == 'u' && i + 1 < to && s->text[i + 1] == '{') {
        /* Consume only the hex run. An invalid escape must leave the next
         * character available to start another escape or close the token. */
        size_t first = i + 2;
        i++;
        while (i + 1 < to && hex(s->text[i + 1]) >= 0) {
          int h = hex(s->text[++i]);
          if (value <= 0x10ffff) {
            value = value * 16 + (uint32_t)h;
          }
        }
        int empty = i + 1 == first;
        int closed = i + 1 < to && s->text[i + 1] == '}';
        if (empty || value > 0x10ffff || !closed) {
          if (tagged) {
            return NULL;
          }
          if (empty) {
            source_syntax_diagnostic(s, first, "TS1125: Hexadecimal digit expected.");
          } else if (value > 0x10ffff) {
            source_syntax_diagnostic(
                s, first,
                "TS1198: An extended Unicode escape value must be between "
                "0x0 and 0x10FFFF inclusive.");
          } else {
            source_syntax_diagnostic(
                s, i + 1,
                i + 1 == s->length ? "TS1126: Unexpected end of text."
                                   : "TS1199: Unterminated Unicode escape sequence.");
          }
          i += closed;
          continue;
        }
        i++;
      } else {
        int read = 0;
        while (read < digits && i + 1 < to && hex(s->text[i + 1]) >= 0) {
          value = value * 16 + hex(s->text[++i]);
          read++;
        }
        if (read < digits) {
          if (tagged) {
            return NULL;
          }
          source_syntax_diagnostic(s, i + 1, "TS1125: Hexadecimal digit expected.");
          continue;
        }
      }
      utf8(out, &n, value);
      continue;
    }
    out[n++] = c;
  }
  if (length) {
    *length = n;
  }
  return out;
}

char *source_unescape(Source *s, size_t from, size_t to, size_t *length) {
  return source_template(s, from, to, length, 0);
}

static int name_start(unsigned char c) {
  return isalpha(c) || c == '_' || c == '$' || c >= 128;
}

/* ECMAScript whitespace outside the ASCII range, including the BOM. */
static size_t unicode_space(const unsigned char *p, size_t length) {
  if (length >= 2 && p[0] == 0xc2 && p[1] == 0xa0) {
    return 2;
  }
  if (length >= 3 && ((p[0] == 0xe2 && p[1] == 0x80 &&
                       ((p[2] >= 0x80 && p[2] <= 0x8a) || p[2] == 0xa8 ||
                        p[2] == 0xa9 || p[2] == 0xaf)) ||
                      (p[0] == 0xe2 && p[1] == 0x81 && p[2] == 0x9f) ||
                      (p[0] == 0xe1 && p[1] == 0x9a && p[2] == 0x80) ||
                      (p[0] == 0xe3 && p[1] == 0x80 && p[2] == 0x80) ||
                      (p[0] == 0xef && p[1] == 0xbb && p[2] == 0xbf))) {
    return 3;
  }
  return 0;
}

/* Latin-1 control and punctuation characters are not identifiers. The
 * ordinal indicators and micro sign are letters in this range. */
static int invalid_latin1(const unsigned char *p, size_t n) {
  return n >= 2 && ((p[0] == 0xc2 && p[1] != 0xaa && p[1] != 0xb5 && p[1] != 0xba) ||
                    (p[0] == 0xc3 && (p[1] == 0x97 || p[1] == 0xb7)));
}

/* Identifiers and regular expression flags stop at the same whitespace. */
int lex_identifier_part(const Source *s, size_t i) {
  const unsigned char *text = (const unsigned char *)s->text;
  if (i + 1 < s->length && text[i] == 0xc2 && text[i + 1] == 0xb7) {
    return 1; /* Middle dot is valid after an identifier start. */
  }
  return i < s->length && (name_start(text[i]) || isdigit(text[i])) &&
         !unicode_space(text + i, s->length - i) &&
         !invalid_latin1(text + i, s->length - i);
}

static int line_terminator(const char *p, size_t remaining) {
  return *p == '\r' || *p == '\n' ||
         (remaining >= 3 && (unsigned char)p[0] == 0xe2 &&
          (unsigned char)p[1] == 0x80 &&
          ((unsigned char)p[2] == 0xa8 || (unsigned char)p[2] == 0xa9));
}

/* Integer, fraction and exponent have separate digit runs. Separators
 * only connect valid digits in the same run, including in radix literals. */
static int digit_in_base(unsigned char c, int base) {
  int d = hex(c);
  return d >= 0 && d < base;
}

static size_t scan_digits(Source *s, size_t start, int base) {
  const char *p = s->text;
  size_t i = start;
  while (i < s->length && (digit_in_base(p[i], base) || p[i] == '_')) {
    if (p[i] == '_') {
      if (i > start && p[i - 1] == '_') {
        source_syntax_diagnostic(
            s, i, "TS6189: Multiple consecutive numeric separators are not permitted.");
      } else if (i == start || i + 1 == s->length ||
                 (p[i + 1] != '_' && !digit_in_base(p[i + 1], base))) {
        source_syntax_diagnostic(s, i,
                                 "TS6188: Numeric separators are not allowed here.");
      }
    }
    i++;
  }
  return i;
}

void lex_next(Lexer *l) {
  Source *s = l->source;
  const char *p = s->text;
  size_t n = s->length, i = l->at;
  int line_break = 0, invalid_before = 0;
  for (;;) {
    while (i < n && isspace((unsigned char)p[i])) {
      line_break |= line_terminator(p + i, n - i);
      i++;
    }
    size_t width = unicode_space((const unsigned char *)p + i, n - i);
    if (width) {
      line_break |= line_terminator(p + i, n - i);
      i += width;
      continue;
    }
    if (i < n && (!p[i] || (p[i] == '\\' && (i + 1 == n || p[i + 1] != 'u')) ||
                  invalid_latin1((const unsigned char *)p + i, n - i))) {
      invalid_before = 1;
      source_syntax_diagnostic(s, i, "TS1127: Invalid character.");
      i += (unsigned char)p[i] >= 0x80 ? 2 : 1;
      continue;
    }
    if (i + 1 < n && p[i] == '/' && p[i + 1] == '/') {
      while (i < n && !line_terminator(p + i, n - i)) {
        i++;
      }
      continue;
    }
    if (i + 1 < n && p[i] == '/' && p[i + 1] == '*') {
      size_t start = i;
      i += 2;
      while (i + 1 < n && !(p[i] == '*' && p[i + 1] == '/')) {
        line_break |= line_terminator(p + i, n - i);
        i++;
      }
      if (i + 1 >= n) {
        source_error(s, start, "TS1010: '*/' expected.");
      }
      i += 2;
      continue;
    }
    break;
  }
  Token t = {.start = i,
             .end = i,
             .kind = TOK_END,
             .text = "",
             .line_break_before = line_break,
             .invalid_before = invalid_before};
  if (i == n) {
    l->at = i;
    l->token = t;
    return;
  }
  if (name_start(p[i]) || (p[i] == '\\' && i + 1 < n && p[i + 1] == 'u')) {
    t.kind = TOK_NAME;
    size_t start = i;
    int escaped = 0;
    while (i < n) {
      if (p[i] == '\\' && i + 1 < n && p[i + 1] == 'u') {
        size_t at = i;
        i += 2;
        int braced = i < n && p[i] == '{';
        i += braced;
        size_t digits = i;
        uint32_t value = 0;
        while (i < n && (braced || i - digits < 4) && hex(p[i]) >= 0) {
          value = value * 16 + hex(p[i++]);
          if (value > 0x10ffff) {
            source_error(s, at, "Unicode escape out of range");
          }
        }
        if (braced ? (i == digits || i == n || p[i++] != '}') : i - digits != 4) {
          source_error(s, at, "invalid identifier escape");
        }
        if ((value < 128 && !name_start(value) && (at == start || !isdigit(value))) ||
            (value >= 0xd800 && value <= 0xdfff) ||
            (at == start && (value == 0x200c || value == 0x200d))) {
          source_error(s, at, "invalid identifier character");
        }
        escaped = 1;
      } else if (lex_identifier_part(s, i)) {
        i++;
      } else {
        break;
      }
    }
    t.escaped = escaped;
    t.text = escaped ? source_unescape(s, start, i, NULL)
                     : source_text(s->arena, p + start, i - start);
  } else if (isdigit((unsigned char)p[i]) ||
             (p[i] == '.' && i + 1 < n && isdigit((unsigned char)p[i + 1]))) {
    size_t start = i;
    t.kind = TOK_NUMBER;
    if (p[i] == '0' && i + 1 < n &&
        (p[i + 1] == 'x' || p[i + 1] == 'X' || p[i + 1] == 'b' || p[i + 1] == 'B' ||
         p[i + 1] == 'o' || p[i + 1] == 'O')) {
      int base = p[i + 1] == 'x' || p[i + 1] == 'X'   ? 16
                 : p[i + 1] == 'b' || p[i + 1] == 'B' ? 2
                                                      : 8;
      i += 2;
      size_t first = i;
      i = scan_digits(s, i, base);
      size_t digits = 0;
      double value = 0;
      for (size_t j = first; j < i; j++) {
        if (p[j] != '_') {
          value = value * base + hex(p[j]);
          digits++;
        }
      }
      if (!digits) {
        source_syntax_diagnostic(s, i,
                                 base == 2   ? "TS1177: Binary digit expected."
                                 : base == 8 ? "TS1178: Octal digit expected."
                                             : "TS1125: Hexadecimal digit expected.");
        /* Recover the malformed prefix as one number. */
        i = scan_digits(s, i, 10);
      }
      t.number = value;
    } else {
      i = scan_digits(s, i, 10);
      int legacy_octal = 0;
      if (!l->java_literals && p[start] == '0' && i > start + 1 &&
          p[start + 1] == '_') {
        source_syntax_diagnostic(s, start + 1,
                                 "TS6188: Numeric separators are not allowed here.");
      }
      if (!l->java_literals && p[start] == '0' && i > start + 1 &&
          isdigit((unsigned char)p[start + 1])) {
        size_t octal = start + 1;
        while (octal < i && p[octal] >= '0' && p[octal] <= '7') {
          octal++;
        }
        legacy_octal = octal == i;
        size_t at = legacy_octal && start && p[start - 1] == '-' ? start - 1 : start;
        source_syntax_diagnostic(
            s, at,
            legacy_octal ? "TS1121: Octal literals are not allowed. Use the 0o prefix."
                         : "TS1489: Decimals with leading zeros are not allowed.");
      }
      if (!legacy_octal && i < n && p[i] == '.') {
        i++;
        i = scan_digits(s, i, 10);
      }
      size_t number_end = i;
      if (!legacy_octal && i < n && (p[i] == 'e' || p[i] == 'E')) {
        i++;
        if (i < n && (p[i] == '+' || p[i] == '-')) {
          i++;
        }
        size_t exponent = i;
        i = scan_digits(s, i, 10);
        if (i == exponent) {
          source_syntax_diagnostic(s, i, "TS1124: Digit expected.");
        } else {
          number_end = i;
        }
      }
      char *text = source_text(s->arena, p + start, number_end - start);
      size_t k = 0;
      for (size_t j = 0; text[j]; j++) {
        if (text[j] != '_') {
          text[k++] = text[j];
        }
      }
      text[k] = 0;
      char *end;
      t.number = strtod(text, &end);
      if (*end) {
        source_error(s, start, "invalid numeric literal");
      }
    }
    char *raw = source_text(s->arena, p + start, i - start);
    if (i < n && p[i] == 'n') {
      int prefixed = i - start > 2 && raw[0] == '0' && strchr("bBoOxX", raw[1]);
      size_t first = prefixed ? 2 : 0, used = first;
      if ((!prefixed && raw[0] == '0' && i - start > 1) ||
          (i + 1 < n && (name_start(p[i + 1]) || isdigit((unsigned char)p[i + 1])))) {
        source_error(s, start, "TS1353: A bigint literal must be an integer.");
      }
      for (size_t j = first; raw[j]; j++) {
        if (raw[j] != '_') {
          if (!prefixed && !isdigit((unsigned char)raw[j])) {
            source_error(s, start, "TS1353: A bigint literal must be an integer.");
          }
          raw[used++] = raw[j];
        }
      }
      raw[used] = 0;
      t.kind = TOK_BIGINT;
      i++;
    }
    t.text = raw;
  } else if (l->java_literals && i + 2 < n && !memcmp(p + i, "\"\"\"", 3)) {
    size_t start = i + 3;
    i = start;
    while (i + 2 < n && memcmp(p + i, "\"\"\"", 3)) {
      i += p[i] == '\\' ? 2 : 1;
    }
    if (i + 2 >= n) {
      source_error(s, start, "unterminated Java text block");
    }
    t.kind = TOK_STRING;
    t.text_length = i - start;
    t.text = source_text(s->arena, p + start, t.text_length);
    i += 3;
  } else if (p[i] == '\'' || p[i] == '"') {
    char quote = p[i++];
    size_t start = i;
    t.kind = TOK_STRING;
    while (i < n && p[i] != quote) {
      if (p[i] == '\n' || p[i] == '\r') {
        break;
      }
      if (p[i] == '\\' && i + 1 < n) {
        i++;
        if (p[i] == '\r' && i + 1 < n && p[i + 1] == '\n') {
          i++;
        }
      }
      i++;
    }
    t.text = source_unescape(s, start, i, &t.text_length);
    if (i < n && p[i] == quote) {
      i++;
    } else {
      source_syntax_diagnostic(s, i, "TS1002: Unterminated string literal.");
    }
  } else {
    static const char *const ops[] = {">>>=",
                                      "&&=",
                                      "||=",
                                      "?"
                                      "?=",
                                      "===",
                                      "!==",
                                      "**=",
                                      "<<=",
                                      ">>=",
                                      ">>>",
                                      "...",
                                      "=>",
                                      "==",
                                      "!=",
                                      "<=",
                                      ">=",
                                      "++",
                                      "--",
                                      "+=",
                                      "-=",
                                      "*=",
                                      "/=",
                                      "%=",
                                      "&&",
                                      "||",
                                      "??",
                                      "?.",
                                      "**",
                                      "<<",
                                      ">>",
                                      "&=",
                                      "|=",
                                      "^=",
                                      NULL};
    t.kind = TOK_OPERATOR;
    size_t length = l->java_literals && i + 1 < n && !memcmp(p + i, "->", 2) ? 2 : 1;
    for (size_t j = 0; ops[j]; j++) {
      size_t k = strlen(ops[j]);
      if (!strcmp(ops[j], "?.") && i + 2 < n && isdigit((unsigned char)p[i + 2])) {
        continue;
      }
      if (i + k <= n && !memcmp(p + i, ops[j], k)) {
        length = k;
        break;
      }
    }
    t.text = source_text(s->arena, p + i, length);
    i += length;
  }
  if (t.kind != TOK_STRING) {
    t.text_length = strlen(t.text);
  }
  t.end = i;
  l->at = i;
  l->token = t;
}

int token_is(Lexer *l, const char *s) {
  return l->token.kind != TOK_STRING && l->token.kind != TOK_NUMBER &&
         l->token.kind != TOK_BIGINT && !strcmp(l->token.text, s);
}

int token_take(Lexer *l, const char *s) {
  if (!token_is(l, s)) {
    return 0;
  }
  lex_next(l);
  return 1;
}

void token_expect(Lexer *l, const char *s) {
  if (!token_take(l, s)) {
    source_syntax_error(l->source, l->token.start, "TS1005: '%s' expected, got '%s'", s,
                        l->token.text);
  }
}
