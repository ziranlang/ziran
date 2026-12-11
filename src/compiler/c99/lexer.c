#include "c99.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static const struct {
  const char *name;
  int kind;
} keywords[] = {{"auto", C_KW_AUTO},
                {"break", C_KW_BREAK},
                {"case", C_KW_CASE},
                {"char", C_KW_CHAR},
                {"const", C_KW_CONST},
                {"continue", C_KW_CONTINUE},
                {"default", C_KW_DEFAULT},
                {"do", C_KW_DO},
                {"double", C_KW_DOUBLE},
                {"else", C_KW_ELSE},
                {"enum", C_KW_ENUM},
                {"extern", C_KW_EXTERN},
                {"float", C_KW_FLOAT},
                {"for", C_KW_FOR},
                {"goto", C_KW_GOTO},
                {"if", C_KW_IF},
                {"inline", C_KW_INLINE},
                {"int", C_KW_INT},
                {"long", C_KW_LONG},
                {"register", C_KW_REGISTER},
                {"restrict", C_KW_RESTRICT},
                {"return", C_KW_RETURN},
                {"short", C_KW_SHORT},
                {"signed", C_KW_SIGNED},
                {"sizeof", C_KW_SIZEOF},
                {"static", C_KW_STATIC},
                {"struct", C_KW_STRUCT},
                {"switch", C_KW_SWITCH},
                {"typedef", C_KW_TYPEDEF},
                {"union", C_KW_UNION},
                {"unsigned", C_KW_UNSIGNED},
                {"void", C_KW_VOID},
                {"volatile", C_KW_VOLATILE},
                {"while", C_KW_WHILE},
                {"_Bool", C_KW_BOOL},
                {"_Complex", C_KW_COMPLEX},
                {"_Imaginary", C_KW_IMAGINARY},
                {"__zx_value", C_KW_VALUE}};

static void token(C99 *c, int kind, const char *text, size_t length, size_t column) {
  if (c->count == c->capacity_tokens) {
    c->capacity_tokens = c->capacity_tokens ? c->capacity_tokens * 2 : 256;
    c->tokens = realloc(c->tokens, c->capacity_tokens * sizeof *c->tokens);
    if (!c->tokens) {
      zx_error("out of memory");
    }
  }
  CTok *t = &c->tokens[c->count++];
  memset(t, 0, sizeof *t);
  t->kind = kind;
  t->text = text;
  t->length = length;
  t->line = c->line;
  t->column = column;
  t->file = c->file;
}

/* Decode the same spelling in the lexer and after preprocessor token pasting. */
int c99_number_token(CTok *t) {
  const char *spelling = t->text;
  char *end;
  errno = 0;
  unsigned long long value = strtoull(spelling, &end, 0);
  if (end != spelling && errno != ERANGE) {
    const char *suffix = end;
    int is_unsigned = *suffix == 'u' || *suffix == 'U';
    suffix += is_unsigned;
    int longs = 0;
    if (*suffix == 'l' || *suffix == 'L') {
      longs = 1;
      char letter = *suffix++;
      if (*suffix == letter) {
        longs++;
        suffix++;
      }
    }
    if (!is_unsigned && (*suffix == 'u' || *suffix == 'U')) {
      is_unsigned = 1;
      suffix++;
    }
    if (!*suffix) {
      if (!longs && !is_unsigned && value <= INT32_MAX) {
        t->literal_kind = C_INT;
      } else if (!longs && (is_unsigned || spelling[0] == '0') && value <= UINT32_MAX) {
        t->literal_kind = C_UINT;
      } else if (!is_unsigned && value <= INT64_MAX) {
        t->literal_kind = longs == 2 ? C_LLONG : C_LONG;
      } else if (is_unsigned || spelling[0] == '0') {
        t->literal_kind = longs == 2 ? C_ULLONG : C_ULONG;
      } else {
        return 0;
      }
      t->kind = C_TOK_INT;
      t->integer = value;
      return 1;
    }
  }

  int hex = spelling[0] == '0' && (spelling[1] == 'x' || spelling[1] == 'X');
  if (!strchr(spelling, '.') && !strpbrk(spelling, hex ? "pP" : "eE")) {
    return 0;
  }
  double floating = strtod(spelling, &end);
  if (end == spelling) {
    return 0;
  }
  int single = *end == 'f' || *end == 'F';
  if (single || *end == 'l' || *end == 'L') {
    end++;
  }
  if (*end) {
    return 0;
  }
  t->kind = C_TOK_FLOAT;
  t->literal_kind = single ? C_FLOAT : C_DOUBLE;
  t->number = single ? (double)strtof(spelling, NULL) : floating;
  return 1;
}

static char *copy_range(C99 *c, const char *at, size_t length) {
  char *out = source_alloc(&c->frontend->arena, length + 1);
  memcpy(out, at, length);
  out[length] = 0;
  return out;
}

static int escape(int ch) {
  switch (ch) {
  case 'n':
    return '\n';
  case 't':
    return '\t';
  case 'r':
    return '\r';
  case 'a':
    return '\a';
  case 'b':
    return '\b';
  case 'f':
    return '\f';
  case 'v':
    return '\v';
  case 'e':
    return 27;
  case '0':
  case '1':
  case '2':
  case '3':
  case '4':
  case '5':
  case '6':
  case '7':
    return -1; /* octal handled by the caller */
  default:
    return ch;
  }
}

static int read_escape(C99 *c, const char *at, size_t length, size_t *used) {
  size_t i = 1;
  if (at[i] == 'x') {
    i++;
    unsigned value = 0;
    while (i < length && isxdigit((unsigned char)at[i])) {
      int digit = at[i] <= '9' ? at[i] - '0' : (at[i] | 32) - 'a' + 10;
      value = value * 16 + (unsigned)digit;
      i++;
    }
    if (i == 2) {
      source_error(&(Source){c->file, "", 0, NULL}, c->line,
                   "\\x used with no hex digits");
    }
    *used = i;
    return (int)(value & 0xff);
  }
  if (at[i] >= '0' && at[i] <= '7') {
    unsigned value = 0;
    int digits = 0;
    while (i < length && digits < 3 && at[i] >= '0' && at[i] <= '7') {
      value = value * 8 + (unsigned)(at[i] - '0');
      i++;
      digits++;
    }
    *used = i;
    return (int)(value & 0xff);
  }
  *used = 2;
  return escape(at[i]);
}

/* Reads an escaped string or character body into a byte buffer. */
static void read_bytes(C99 *c, const char *at, size_t length, int quote, char **out,
                       size_t *out_length) {
  size_t capacity = 16, used = 0;
  char *bytes = source_alloc(&c->frontend->arena, capacity);
  size_t i = 0;
  while (i < length) {
    if (at[i] == '\\') {
      size_t used_escape = 0;
      int value = read_escape(c, at + i, length - i, &used_escape);
      i += used_escape;
      if (used == capacity) {
        capacity *= 2;
        char *grown = source_alloc(&c->frontend->arena, capacity);
        memcpy(grown, bytes, used);
        bytes = grown;
      }
      bytes[used++] = (char)value;
      continue;
    }
    if (at[i] == quote) {
      break;
    }
    if (used == capacity) {
      capacity *= 2;
      char *grown = source_alloc(&c->frontend->arena, capacity);
      memcpy(grown, bytes, used);
      bytes = grown;
    }
    bytes[used++] = at[i++];
  }
  *out = bytes;
  *out_length = used;
}

void c99_lex(C99 *c, const char *path, const char *text, size_t length) {
  const char *saved_file = c->file;
  size_t saved_line = c->line;
  c->file = path;
  c->line = 1;
  size_t i = 0;
  while (i < length) {
    char ch = text[i];
    if (ch == '\n') {
      c->line++;
      i++;
      continue;
    }
    if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\v' || ch == '\f') {
      i++;
      continue;
    }
    if (ch == '\\' && i + 1 < length && text[i + 1] == '\n') {
      /* Line splicing joins the physical lines. */
      i += 2;
      c->line++;
      continue;
    }
    if (ch == '/' && i + 1 < length && text[i + 1] == '/') {
      while (i < length && text[i] != '\n') {
        i++;
      }
      continue;
    }
    if (ch == '/' && i + 1 < length && text[i + 1] == '*') {
      size_t start_line = c->line;
      i += 2;
      while (i + 1 < length && !(text[i] == '*' && text[i + 1] == '/')) {
        if (text[i] == '\n') {
          c->line++;
        }
        i++;
      }
      if (i + 1 >= length) {
        source_error(&(Source){path, "", 0, NULL}, start_line, "unterminated comment");
      }
      i += 2;
      continue;
    }
    if (isalpha((unsigned char)ch) || ch == '_') {
      size_t start = i;
      while (i < length && (isalnum((unsigned char)text[i]) || text[i] == '_')) {
        i++;
      }
      const char *name = text + start;
      size_t name_length = i - start;
      int kind = C_TOK_NAME;
      for (size_t k = 0; k < sizeof keywords / sizeof *keywords; k++) {
        if (strlen(keywords[k].name) == name_length &&
            !memcmp(keywords[k].name, name, name_length)) {
          kind = keywords[k].kind;
          break;
        }
      }
      token(c, kind, copy_range(c, name, name_length), name_length, start);
      continue;
    }
    if (isdigit((unsigned char)ch) ||
        (ch == '.' && i + 1 < length && isdigit((unsigned char)text[i + 1]))) {
      size_t start = i;
      int is_float = 0;
      if (ch == '0' && i + 1 < length && (text[i + 1] == 'x' || text[i + 1] == 'X')) {
        i += 2;
        while (i < length && (isxdigit((unsigned char)text[i]) || text[i] == '.')) {
          if (text[i] == '.') {
            is_float = 1;
          }
          i++;
        }
        if (i < length && (text[i] == 'p' || text[i] == 'P')) {
          is_float = 1;
          i++;
          if (i < length && (text[i] == '+' || text[i] == '-')) {
            i++;
          }
          while (i < length && isdigit((unsigned char)text[i])) {
            i++;
          }
        }
      } else {
        while (i < length && (isdigit((unsigned char)text[i]) || text[i] == '.')) {
          if (text[i] == '.') {
            is_float = 1;
          }
          i++;
        }
        if (i < length && (text[i] == 'e' || text[i] == 'E')) {
          size_t ahead = i + 1;
          if (ahead < length && (text[ahead] == '+' || text[ahead] == '-')) {
            ahead++;
          }
          if (ahead < length && isdigit((unsigned char)text[ahead])) {
            is_float = 1;
            i = ahead;
            while (i < length && isdigit((unsigned char)text[i])) {
              i++;
            }
          }
        }
      }
      if (is_float && i < length && (text[i] == 'f' || text[i] == 'F')) {
        i++;
      }
      while (i < length &&
             (text[i] == 'u' || text[i] == 'U' || text[i] == 'l' || text[i] == 'L')) {
        i++;
      }
      token(c, C_TOK_INT, copy_range(c, text + start, i - start), i - start, start);
      if (!c99_number_token(&c->tokens[c->count - 1])) {
        c99_error(c, c->line, c->file, "invalid numeric constant '%s'",
                  c->tokens[c->count - 1].text);
      }
      continue;
    }
    if (ch == '"' || ch == '\'') {
      int quote = ch;
      size_t start = i;
      i++;
      while (i < length && text[i] != quote) {
        if (text[i] == '\\') {
          i += 2;
          continue;
        }
        if (text[i] == '\n') {
          source_error(&(Source){path, "", 0, NULL}, c->line, "unterminated %s",
                       quote == '\'' ? "character constant" : "string literal");
        }
        i++;
      }
      if (i >= length) {
        source_error(&(Source){path, "", 0, NULL}, c->line, "unterminated %s",
                     quote == '\'' ? "character constant" : "string literal");
      }
      const char *body = text + start + 1;
      size_t body_length = i - start - 1;
      char *bytes = NULL;
      size_t bytes_length = 0;
      read_bytes(c, body, body_length, quote, &bytes, &bytes_length);
      i++;
      if (quote == '\'') {
        if (bytes_length != 1) {
          source_error(&(Source){path, "", 0, NULL}, c->line,
                       "character constants hold one byte");
        }
        token(c, C_TOK_CHAR, bytes, bytes_length, start);
        c->tokens[c->count - 1].integer = (unsigned char)bytes[0];
      } else {
        token(c, C_TOK_STRING, bytes, bytes_length, start);
      }
      continue;
    }

    /* Punctuation, longest first. */
    static const struct {
      const char *spelling;
      int kind;
    } operators[] = {{"<<=", C_TOK_SHIFT_LEFT_ASSIGN},
                     {">>=", C_TOK_SHIFT_RIGHT_ASSIGN},
                     {"...", C_TOK_ELLIPSIS},
                     {"->", C_TOK_ARROW},
                     {"++", C_TOK_INCREMENT},
                     {"--", C_TOK_DECREMENT},
                     {"<<", C_TOK_SHIFT_LEFT},
                     {">>", C_TOK_SHIFT_RIGHT},
                     {"&&", C_TOK_LOGICAL_AND},
                     {"||", C_TOK_LOGICAL_OR},
                     {"==", C_TOK_EQUAL},
                     {"!=", C_TOK_NOT_EQUAL},
                     {"<=", C_TOK_LESS_EQUAL},
                     {">=", C_TOK_GREATER_EQUAL},
                     {"+=", C_TOK_PLUS_ASSIGN},
                     {"-=", C_TOK_MINUS_ASSIGN},
                     {"*=", C_TOK_STAR_ASSIGN},
                     {"/=", C_TOK_SLASH_ASSIGN},
                     {"%=", C_TOK_PERCENT_ASSIGN},
                     {"&=", C_TOK_AND_ASSIGN},
                     {"|=", C_TOK_OR_ASSIGN},
                     {"^=", C_TOK_XOR_ASSIGN},
                     {"##", C_TOK_HASH_HASH}};

    int matched = 0;
    for (size_t k = 0; k < sizeof operators / sizeof *operators; k++) {
      size_t n = strlen(operators[k].spelling);
      if (i + n <= length && !memcmp(operators[k].spelling, text + i, n)) {
        token(c, operators[k].kind, operators[k].spelling, n, i);
        i += n;
        matched = 1;
        break;
      }
    }
    if (matched) {
      continue;
    }
    token(c, (unsigned char)ch, copy_range(c, text + i, 1), 1, i);
    i++;
  }
  c->file = saved_file;
  c->line = saved_line;
}

_Noreturn void c99_error(C99 *c, size_t line, const char *file, const char *format,
                         ...) {
  fprintf(stderr, "%s:%zu: ", file ? file : "<c>", line);
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  exit(1);
  (void)c;
}
