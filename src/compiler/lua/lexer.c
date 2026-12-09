#include "lua.h"
#include <stdlib.h>
#include <string.h>

static const char *const keywords[] = {
    "and",      "break",  "do",   "else", "elseif", "end",   "false", "for",
    "function", "goto",   "if",   "in",   "local",  "nil",   "not",   "or",
    "repeat",   "return", "then", "true", "until",  "while", NULL};

const char *lua_token_name(int kind) {
  static char single[256][4];
  if (kind < 256) {
    single[kind][0] = '\'';
    single[kind][1] = (char)kind;
    single[kind][2] = '\'';
    single[kind][3] = 0;
    return single[kind];
  }
  if (kind >= LUA_TOKEN_AND && kind <= LUA_TOKEN_WHILE) {
    return keywords[kind - LUA_TOKEN_AND];
  }
  switch (kind) {
  case LUA_TOKEN_END:
    return "end of file";
  case LUA_TOKEN_NAME:
    return "name";
  case LUA_TOKEN_NUMBER:
    return "number";
  case LUA_TOKEN_STRING:
    return "string";
  case LUA_TOKEN_CONCAT:
    return "'..'";
  case LUA_TOKEN_DOTS:
    return "'...'";
  case LUA_TOKEN_EQ:
    return "'=='";
  case LUA_TOKEN_GE:
    return "'>='";
  case LUA_TOKEN_LE:
    return "'<='";
  case LUA_TOKEN_NE:
    return "'~='";
  case LUA_TOKEN_LABEL:
    return "'::'";
  default:
    return "token";
  }
}

typedef struct {
  char *data;
  size_t length, capacity;
} Buffer;

static void put(Buffer *b, char c) {
  if (b->length == b->capacity) {
    b->capacity = b->capacity ? b->capacity * 2 : 64;
    b->data = realloc(b->data, b->capacity);
    if (!b->data) {
      zx_error("out of memory");
    }
  }
  b->data[b->length++] = c;
}

static int at(LuaLexer *l, size_t offset) {
  size_t i = l->at + offset;
  return i < l->source->length ? (unsigned char)l->source->text[i] : 0;
}

static int is_name_start(int c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int is_digit(int c) {
  return c >= '0' && c <= '9';
}

static int is_hex(int c) {
  return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int hex_value(int c) {
  return is_digit(c) ? c - '0' : (c | 32) - 'a' + 10;
}

/* Returns the level of a long bracket starting at the current position, or
   -1 when the text is not [[ or [=*[. */
static int long_bracket(LuaLexer *l) {
  if (at(l, 0) != '[') {
    return -1;
  }
  int level = 0;
  while (at(l, 1 + level) == '=') {
    level++;
  }
  return at(l, 1 + level) == '[' ? level : -1;
}

static void long_string(LuaLexer *l, int level, Buffer *out, size_t start) {
  l->at += 2 + level;
  if (at(l, 0) == '\r' || at(l, 0) == '\n') {
    int first = at(l, 0);
    l->at++;
    if ((at(l, 0) == '\r' || at(l, 0) == '\n') && at(l, 0) != first) {
      l->at++;
    }
  }
  for (;;) {
    int c = at(l, 0);
    if (!c && l->at >= l->source->length) {
      source_error(l->source, start, "unfinished long string or comment");
    }
    if (c == ']') {
      int closing = 0;
      while (at(l, 1 + closing) == '=') {
        closing++;
      }
      if (closing == level && at(l, 1 + closing) == ']') {
        l->at += 2 + level;
        return;
      }
    }
    if (out) {
      put(out, (char)c);
    }
    l->at++;
  }
}

static void skip_space(LuaLexer *l) {
  for (;;) {
    int c = at(l, 0);
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v') {
      l->at++;
    } else if (c == '-' && at(l, 1) == '-') {
      l->at += 2;
      int level = long_bracket(l);
      if (level >= 0) {
        long_string(l, level, NULL, l->at);
      } else {
        while (l->at < l->source->length && at(l, 0) != '\n') {
          l->at++;
        }
      }
    } else {
      return;
    }
  }
}

static void utf8(Buffer *out, unsigned long c) {
  if (c < 0x80) {
    put(out, (char)c);
  } else if (c < 0x800) {
    put(out, (char)(0xc0 | (c >> 6)));
    put(out, (char)(0x80 | (c & 63)));
  } else if (c < 0x10000) {
    put(out, (char)(0xe0 | (c >> 12)));
    put(out, (char)(0x80 | ((c >> 6) & 63)));
    put(out, (char)(0x80 | (c & 63)));
  } else {
    put(out, (char)(0xf0 | (c >> 18)));
    put(out, (char)(0x80 | ((c >> 12) & 63)));
    put(out, (char)(0x80 | ((c >> 6) & 63)));
    put(out, (char)(0x80 | (c & 63)));
  }
}

static void quoted_string(LuaLexer *l, Buffer *out) {
  int quote = at(l, 0);
  size_t start = l->at;
  l->at++;
  for (;;) {
    int c = at(l, 0);
    if (c == quote) {
      l->at++;
      return;
    }
    if (l->at >= l->source->length || c == '\n' || c == '\r') {
      source_error(l->source, start, "unfinished string");
    }
    if (c != '\\') {
      put(out, (char)c);
      l->at++;
      continue;
    }
    l->at++;
    c = at(l, 0);
    switch (c) {
    case 'a':
      put(out, '\a');
      l->at++;
      break;
    case 'b':
      put(out, '\b');
      l->at++;
      break;
    case 'f':
      put(out, '\f');
      l->at++;
      break;
    case 'n':
      put(out, '\n');
      l->at++;
      break;
    case 'r':
      put(out, '\r');
      l->at++;
      break;
    case 't':
      put(out, '\t');
      l->at++;
      break;
    case 'v':
      put(out, '\v');
      l->at++;
      break;
    case '\\':
    case '"':
    case '\'':
      put(out, (char)c);
      l->at++;
      break;
    case '\n':
    case '\r': {
      put(out, '\n');
      int first = c;
      l->at++;
      if ((at(l, 0) == '\r' || at(l, 0) == '\n') && at(l, 0) != first) {
        l->at++;
      }
      break;
    }
    case 'x':
      if (!is_hex(at(l, 1)) || !is_hex(at(l, 2))) {
        source_error(l->source, l->at, "hexadecimal digit expected");
      }
      put(out, (char)(hex_value(at(l, 1)) * 16 + hex_value(at(l, 2))));
      l->at += 3;
      break;
    case 'z':
      l->at++;
      while (at(l, 0) == ' ' || (at(l, 0) >= '\t' && at(l, 0) <= '\r')) {
        l->at++;
      }
      break;
    case 'u': {
      if (at(l, 1) != '{') {
        source_error(l->source, l->at, "missing '{' in \\u{xxxx}");
      }
      l->at += 2;
      unsigned long code = 0;
      int digits = 0;
      while (is_hex(at(l, 0))) {
        code = code * 16 + (unsigned long)hex_value(at(l, 0));
        if (code > 0x10ffff) {
          source_error(l->source, l->at, "UTF-8 value too large");
        }
        l->at++;
        digits++;
      }
      if (!digits || at(l, 0) != '}') {
        source_error(l->source, l->at, "invalid \\u{xxxx} escape");
      }
      l->at++;
      utf8(out, code);
      break;
    }
    default:
      if (is_digit(c)) {
        int value = 0;
        for (int i = 0; i < 3 && is_digit(at(l, 0)); i++) {
          value = value * 10 + at(l, 0) - '0';
          l->at++;
        }
        if (value > 255) {
          source_error(l->source, l->at, "escape sequence too large");
        }
        put(out, (char)value);
        break;
      }
      source_error(l->source, l->at, "invalid escape sequence");
    }
  }
}

static void number(LuaLexer *l) {
  size_t start = l->at;
  if (at(l, 0) == '0' && (at(l, 1) == 'x' || at(l, 1) == 'X')) {
    l->at += 2;
    while (is_hex(at(l, 0)) || at(l, 0) == '.' ||
           ((at(l, 0) == 'p' || at(l, 0) == 'P') &&
            (is_digit(at(l, 1)) || at(l, 1) == '+' || at(l, 1) == '-'))) {
      if (at(l, 0) == 'p' || at(l, 0) == 'P') {
        l->at += 2;
      } else {
        l->at++;
      }
    }
  } else {
    while (is_digit(at(l, 0)) || at(l, 0) == '.' ||
           ((at(l, 0) == 'e' || at(l, 0) == 'E') &&
            (is_digit(at(l, 1)) ||
             ((at(l, 1) == '+' || at(l, 1) == '-') && is_digit(at(l, 2)))))) {
      if (at(l, 0) == 'e' || at(l, 0) == 'E') {
        l->at += at(l, 1) == '+' || at(l, 1) == '-' ? 2 : 1;
      } else {
        l->at++;
      }
    }
  }
  if (is_name_start(at(l, 0))) {
    source_error(l->source, start, "malformed number");
  }
  size_t length = l->at - start;
  char *text = malloc(length + 1);
  if (!text) {
    zx_error("out of memory");
  }
  memcpy(text, l->source->text + start, length);
  text[length] = 0;
  char *end;
  double value = strtod(text, &end);
  if (*end) {
    free(text);
    source_error(l->source, start, "malformed number");
  }
  free(text);
  l->token.kind = LUA_TOKEN_NUMBER;
  l->token.number = value;
}

static void scan(LuaLexer *l) {
  skip_space(l);
  LuaToken *t = &l->token;
  *t = (LuaToken){.start = l->at};
  if (l->at >= l->source->length) {
    t->kind = LUA_TOKEN_END;
    return;
  }
  int c = at(l, 0);
  if (is_name_start(c)) {
    size_t start = l->at;
    while (is_name_start(at(l, 0)) || is_digit(at(l, 0))) {
      l->at++;
    }
    t->text = l->source->text + start;
    t->length = l->at - start;
    t->kind = LUA_TOKEN_NAME;
    for (int i = 0; keywords[i]; i++) {
      if (strlen(keywords[i]) == t->length &&
          !memcmp(keywords[i], t->text, t->length)) {
        t->kind = LUA_TOKEN_AND + i;
        break;
      }
    }
    if (t->kind == LUA_TOKEN_NAME) {
      t->text = source_text(l->source->arena, t->text, t->length);
    }
    return;
  }
  if (is_digit(c) || (c == '.' && is_digit(at(l, 1)))) {
    number(l);
    return;
  }
  if (c == '"' || c == '\'' || (c == '[' && long_bracket(l) >= 0)) {
    Buffer out = {0};
    if (c == '[') {
      long_string(l, long_bracket(l), &out, t->start);
    } else {
      quoted_string(l, &out);
    }
    t->kind = LUA_TOKEN_STRING;
    t->text = source_text(l->source->arena, out.data ? out.data : "", out.length);
    t->length = out.length;
    free(out.data);
    return;
  }

  static const struct {
    const char *text;
    int kind;
  } operators[] = {{"...", LUA_TOKEN_DOTS}, {"..", LUA_TOKEN_CONCAT},
                   {"==", LUA_TOKEN_EQ},    {">=", LUA_TOKEN_GE},
                   {"<=", LUA_TOKEN_LE},    {"~=", LUA_TOKEN_NE},
                   {"::", LUA_TOKEN_LABEL}};

  for (size_t i = 0; i < sizeof operators / sizeof *operators; i++) {
    size_t n = strlen(operators[i].text);
    if (l->at + n <= l->source->length &&
        !memcmp(l->source->text + l->at, operators[i].text, n)) {
      l->at += n;
      t->kind = operators[i].kind;
      return;
    }
  }
  if (strchr("+-*/%^#<>=(){}[];:,.", c)) {
    l->at++;
    t->kind = c;
    return;
  }
  source_error(l->source, l->at, "unexpected symbol near '%c'", c);
}

void lua_lex_start(LuaLexer *l, Source *source) {
  *l = (LuaLexer){.source = source};
  if (source->length >= 1 && source->text[0] == '#') {
    while (l->at < source->length && source->text[l->at] != '\n') {
      l->at++;
    }
  }
  scan(l);
}

void lua_lex_next(LuaLexer *l) {
  if (l->has_ahead) {
    l->token = l->ahead;
    l->has_ahead = 0;
    return;
  }
  scan(l);
}

int lua_lex_peek(LuaLexer *l) {
  if (!l->has_ahead) {
    LuaToken current = l->token;
    scan(l);
    l->ahead = l->token;
    l->token = current;
    l->has_ahead = 1;
  }
  return l->ahead.kind;
}
