#include "c99.h"
#include "../packages.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The preprocessor runs translation phases 1-4 over the shared token array:
 * directives, conditional inclusion and macro expansion. Included files are
 * lexed and spliced into the same stream, so directives and macros nest
 * naturally. Output becomes the parser's token stream. */

typedef struct CHide CHide;

struct CHide {
  const char *name;
  CHide *next;
};

typedef struct CMacro CMacro;

struct CMacro {
  const char *name;
  int is_function;
  int variadic;
  const char **params;
  size_t param_count;
  CTok *body;
  size_t body_count;
  CMacro *next;
};

typedef struct {
  Arena *scratch;
  CMacro *macros;
  CTok *out;
  size_t out_count, out_capacity;
  int depth;
} CPreproc;

static void out_push(CPreproc *p, CTok t) {
  if (p->out_count == p->out_capacity) {
    p->out_capacity = p->out_capacity ? p->out_capacity * 2 : 256;
    p->out = realloc(p->out, p->out_capacity * sizeof *p->out);
    if (!p->out) {
      zx_error("out of memory");
    }
  }
  p->out[p->out_count++] = t;
}

static CMacro *macro_find(CPreproc *p, const char *name) {
  for (CMacro *m = p->macros; m; m = m->next) {
    if (!strcmp(m->name, name)) {
      return m;
    }
  }
  return NULL;
}

static int hidden(CTok *t, const char *name) {
  for (CHide *h = t->hideset; h; h = h->next) {
    if (!strcmp(h->name, name)) {
      return 1;
    }
  }
  return 0;
}

static CHide *hide_with(CPreproc *p, CHide *set, const char *name) {
  CHide *h = source_alloc(p->scratch, sizeof *h);
  h->name = name;
  h->next = set;
  return h;
}

/* Hideset union for the ## paste result per the standard algorithm. */
static CHide *hide_union(CPreproc *p, CHide *a, CHide *b) {
  CHide *out = a;
  for (; b; b = b->next) {
    int found = 0;
    for (CHide *h = a; h; h = h->next) {
      if (!strcmp(h->name, b->name)) {
        found = 1;
        break;
      }
    }
    if (!found) {
      out = hide_with(p, out, b->name);
    }
  }
  return out;
}

static CTok copy_token(CTok t) {
  CTok copy = t;
  copy.hideset = NULL;
  copy.hideset = t.hideset;
  return copy;
}

static char *join_spelling(C99 *c, const char *a, size_t a_length, const char *b,
                           size_t b_length) {
  char *text = source_alloc(&c->frontend->arena, a_length + b_length + 1);
  memcpy(text, a, a_length);
  memcpy(text + a_length, b, b_length);
  text[a_length + b_length] = 0;
  return text;
}

/* Relexes one pasted spelling into a single token (identifier, pp-number or
 * one punctuation mark). */
static int relex_single(C99 *c, const char *spelling, size_t line, const char *file,
                        CTok *out) {
  (void)c;
  size_t length = strlen(spelling);
  if (!length) {
    return 0;
  }
  memset(out, 0, sizeof *out);
  out->text = spelling;
  out->length = length;
  out->line = line;
  out->file = file;
  char first = spelling[0];
  if ((first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z') ||
      first == '_') {
    int all_name = 1;
    for (size_t i = 0; i < length; i++) {
      char ch = spelling[i];
      if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' ||
            (ch >= '0' && ch <= '9'))) {
        all_name = 0;
        break;
      }
    }
    if (all_name) {
      out->kind = C_TOK_NAME;
      return 1;
    }
    return 0;
  }
  if ((first >= '0' && first <= '9') ||
      (first == '.' && length > 1 && spelling[1] >= '0' && spelling[1] <= '9')) {
    return c99_number_token(out);
  }
  if (length == 1) {
    out->kind = (unsigned char)first;
    return 1;
  }
  return 0;
}

/* Rescans a substituted macro body into the output, expanding macros that are
 * not hidden. Arguments were substituted as raw token groups before this. */
static void expand_stream(C99 *c, CPreproc *p, CTok *tokens, size_t count);

static void define_macro(C99 *c, CPreproc *p, size_t *at, size_t end) {
  CTok *tokens = c->tokens;
  size_t i = *at;
  if (i >= end || tokens[i].kind != C_TOK_NAME) {
    c99_error(c, tokens[i].line, tokens[i].file, "#define needs a name");
  }
  CMacro *m = source_alloc(p->scratch, sizeof *m);
  m->name = tokens[i].text;
  i++;
  if (i < end && tokens[i].kind == '(' && tokens[i].line == tokens[*at].line &&
      tokens[i].column == tokens[*at].column + strlen(tokens[*at].text)) {
    /* Function-like only when '(' immediately follows the name. */
    m->is_function = 1;
    i++;
    size_t close = i;
    while (close < end && tokens[close].kind != ')') {
      close++;
    }
    m->params = source_alloc(p->scratch, (close - i) * sizeof *m->params);
    if (i < end && tokens[i].kind == ')') {
      i++;
    } else {
      while (i < end) {
        if (tokens[i].kind == C_TOK_ELLIPSIS) {
          m->variadic = 1;
          i++;
        } else if (tokens[i].kind != C_TOK_NAME) {
          c99_error(c, tokens[i].line, tokens[i].file,
                    "macro parameters must be names");
        } else {
          m->params[m->param_count++] = tokens[i].text;
          i++;
        }
        if (i < end && tokens[i].kind == ',') {
          i++;
          continue;
        }
        if (i < end && tokens[i].kind == ')') {
          i++;
          break;
        }
        c99_error(c, tokens[i].line, tokens[i].file, "bad macro parameter list");
      }
    }
  }
  m->body_count = end - i;
  if (m->body_count) {
    size_t bytes = m->body_count * sizeof *m->body;
    m->body = memcpy(source_alloc(p->scratch, bytes), tokens + i, bytes);
  }
  i = end;
  CMacro *existing = macro_find(p, m->name);
  if (existing) {
    if (existing->body_count && !existing->body->file) {
      c99_error(c, tokens[*at].line, tokens[*at].file,
                "cannot redefine predefined macro %s", m->name);
    }
    m->next = existing->next;
    *existing = *m;
  } else {
    m->next = p->macros;
    p->macros = m;
  }
  *at = i;
}

/* Evaluates a #if/#elif expression with C integer rules after expansion. */
typedef struct {
  CTok *tokens;
  size_t count, at;
  C99 *c;
  size_t line;
  const char *file;
} CEval;

static long long eval_binary(CEval *e, int min_precedence, int *is_unsigned);

static void eval_expect(CEval *e, int kind) {
  if (e->at >= e->count || e->tokens[e->at].kind != kind) {
    c99_error(e->c, e->line, e->file, "bad #if expression");
  }
  e->at++;
}

static long long eval_unary(CEval *e, int *is_unsigned) {
  if (e->at >= e->count) {
    c99_error(e->c, e->line, e->file, "bad #if expression");
  }
  CTok *t = &e->tokens[e->at];
  if (t->kind == '(') {
    e->at++;
    long long value = eval_binary(e, 0, is_unsigned);
    eval_expect(e, ')');
    return value;
  }
  if (t->kind == '-') {
    e->at++;
    int inner_unsigned = 0;
    long long value = eval_unary(e, &inner_unsigned);
    if (inner_unsigned) {
      *is_unsigned = 1;
      return (long long)(0ULL - (unsigned long long)value);
    }
    return -value;
  }
  if (t->kind == '+') {
    e->at++;
    return eval_unary(e, is_unsigned);
  }
  if (t->kind == '!') {
    e->at++;
    int inner = 0;
    long long value = eval_unary(e, &inner);
    return !value;
  }
  if (t->kind == '~') {
    e->at++;
    int inner = 0;
    long long value = eval_unary(e, &inner);
    if (inner) {
      *is_unsigned = 1;
      return (long long)~(unsigned long long)value;
    }
    return ~value;
  }
  if (t->kind == C_TOK_INT || t->kind == C_TOK_CHAR) {
    e->at++;
    /* In #if, all integer types have the width of intmax_t or uintmax_t. */
    *is_unsigned = t->kind == C_TOK_INT &&
                   (t->integer > INT64_MAX || (t->text && strpbrk(t->text, "uU")));
    return (long long)t->integer;
  }
  if (t->kind == C_TOK_NAME) {
    e->at++;
    return 0; /* unknown identifiers are 0 in #if */
  }
  c99_error(e->c, e->line, e->file, "bad #if expression");
}

static int eval_precedence(int kind) {
  switch (kind) {
  case '*':
  case '/':
  case '%':
    return 10;
  case '+':
  case '-':
    return 9;
  case C_TOK_SHIFT_LEFT:
  case C_TOK_SHIFT_RIGHT:
    return 8;
  case '<':
  case '>':
  case C_TOK_LESS_EQUAL:
  case C_TOK_GREATER_EQUAL:
    return 7;
  case C_TOK_EQUAL:
  case C_TOK_NOT_EQUAL:
    return 6;
  case '&':
    return 5;
  case '^':
    return 4;
  case '|':
    return 3;
  case C_TOK_LOGICAL_AND:
    return 2;
  case C_TOK_LOGICAL_OR:
    return 1;
  default:
    return 0;
  }
}

static long long eval_binary(CEval *e, int min_precedence, int *is_unsigned) {
  int left_unsigned = 0;
  long long left = eval_unary(e, &left_unsigned);
  while (e->at < e->count) {
    int kind = e->tokens[e->at].kind;
    int precedence = eval_precedence(kind);
    if (!precedence || precedence < min_precedence) {
      break;
    }
    e->at++;
    if (kind == C_TOK_LOGICAL_AND) {
      int right_unsigned = 0;
      long long right = eval_binary(e, precedence + 1, &right_unsigned);
      left = left && right;
      left_unsigned = 0;
      continue;
    }
    if (kind == C_TOK_LOGICAL_OR) {
      int right_unsigned = 0;
      long long right = eval_binary(e, precedence + 1, &right_unsigned);
      left = left || right;
      left_unsigned = 0;
      continue;
    }
    int right_unsigned = 0;
    long long right = eval_binary(e, precedence + 1, &right_unsigned);
    int unsigned_result = left_unsigned || right_unsigned;
    long long result = 0;
    switch (kind) {
    case '*':
      result = unsigned_result
                   ? (long long)((unsigned long long)left * (unsigned long long)right)
                   : left * right;
      break;
    case '/':
      if (!right) {
        c99_error(e->c, e->line, e->file, "division by zero in #if");
      }
      result = unsigned_result
                   ? (long long)((unsigned long long)left / (unsigned long long)right)
                   : left / right;
      break;
    case '%':
      if (!right) {
        c99_error(e->c, e->line, e->file, "division by zero in #if");
      }
      result = unsigned_result
                   ? (long long)((unsigned long long)left % (unsigned long long)right)
                   : left % right;
      break;
    case '+':
      result = unsigned_result
                   ? (long long)((unsigned long long)left + (unsigned long long)right)
                   : left + right;
      break;
    case '-':
      result = unsigned_result
                   ? (long long)((unsigned long long)left - (unsigned long long)right)
                   : left - right;
      break;
    case C_TOK_SHIFT_LEFT:
      result = unsigned_result ? (long long)((unsigned long long)left << right)
                               : left << right;
      break;
    case C_TOK_SHIFT_RIGHT:
      result = unsigned_result ? (long long)((unsigned long long)left >> right)
                               : left >> right;
      break;
    case '<':
      result = unsigned_result ? (unsigned long long)left < (unsigned long long)right
                               : left < right;
      left_unsigned = 0;
      break;
    case '>':
      result = unsigned_result ? (unsigned long long)left > (unsigned long long)right
                               : left > right;
      left_unsigned = 0;
      break;
    case C_TOK_LESS_EQUAL:
      result = unsigned_result ? (unsigned long long)left <= (unsigned long long)right
                               : left <= right;
      left_unsigned = 0;
      break;
    case C_TOK_GREATER_EQUAL:
      result = unsigned_result ? (unsigned long long)left >= (unsigned long long)right
                               : left >= right;
      left_unsigned = 0;
      break;
    case C_TOK_EQUAL:
      result = left == right;
      left_unsigned = 0;
      break;
    case C_TOK_NOT_EQUAL:
      result = left != right;
      left_unsigned = 0;
      break;
    case '&':
      result = unsigned_result
                   ? (long long)((unsigned long long)left & (unsigned long long)right)
                   : left & right;
      break;
    case '^':
      result = unsigned_result
                   ? (long long)((unsigned long long)left ^ (unsigned long long)right)
                   : left ^ right;
      break;
    case '|':
      result = unsigned_result
                   ? (long long)((unsigned long long)left | (unsigned long long)right)
                   : left | right;
      break;
    default:
      c99_error(e->c, e->line, e->file, "bad #if expression");
    }
    left = result;
    left_unsigned = unsigned_result;
  }
  *is_unsigned = left_unsigned;
  return left;
}

static long long eval_condition(C99 *c, CTok *tokens, size_t count, size_t line,
                                const char *file) {
  CEval e = {tokens, count, 0, c, line, file};
  int unused = 0;
  long long value = eval_binary(&e, 0, &unused);
  return value;
}

/* Expands `defined X` / `defined(X)` on one directive line, then macro-expands
 * the remaining tokens for evaluation. */
static long long condition_value(C99 *c, CPreproc *p, size_t start, size_t end) {
  CTok *tokens = c->tokens;
  CTok *work = malloc((end - start + 4) * sizeof *work);
  if (!work) {
    zx_error("out of memory");
  }
  size_t count = 0;
  for (size_t i = start; i < end; i++) {
    CTok t = tokens[i];
    if (t.kind == C_TOK_NAME && !strcmp(t.text, "defined")) {
      i++;
      int parenthesized = 0;
      if (i < end && tokens[i].kind == '(') {
        parenthesized = 1;
        i++;
      }
      if (i >= end || tokens[i].kind != C_TOK_NAME) {
        c99_error(c, t.line, t.file, "defined needs a name");
      }
      memset(&t, 0, sizeof t);
      t.kind = C_TOK_INT;
      t.literal_kind = C_INT;
      t.integer = macro_find(p, tokens[i].text) ? 1 : 0;
      t.line = tokens[i].line;
      t.file = tokens[i].file;
      i++;
      if (parenthesized) {
        if (i >= end || tokens[i].kind != ')') {
          c99_error(c, t.line, t.file, "missing ) after defined(");
        }
        i++;
      }
      work[count++] = t;
      i--; /* compensate the loop increment */
      continue;
    }
    work[count++] = t;
  }
  CPreproc sub = {.scratch = p->scratch, .macros = p->macros};
  expand_stream(c, &sub, work, count);
  long long value = sub.out_count
                        ? eval_condition(c, sub.out, sub.out_count,
                                         c->tokens[start].line, c->tokens[start].file)
                        : 0;
  free(sub.out);
  free(work);
  return value;
}

/* Expands one function-like macro invocation with substituted arguments. */
typedef struct {
  CTok *tokens;
  size_t count;
  int ready;
} CArgument;

static CTok *macro_argument(C99 *c, CPreproc *p, CTok *raw, size_t raw_count,
                            CArgument *expanded, int raw_only, size_t *count) {
  if (raw_only) {
    *count = raw_count;
    return raw;
  }
  if (!expanded->ready) {
    CPreproc sub = {.scratch = p->scratch, .macros = p->macros, .depth = p->depth + 1};
    expand_stream(c, &sub, raw, raw_count);
    expanded->tokens = sub.out;
    expanded->count = sub.out_count;
    expanded->ready = 1;
  }
  *count = expanded->count;
  return expanded->tokens;
}

static void invoke_macro(C99 *c, CPreproc *p, CMacro *m, CTok name_token, CTok **args,
                         size_t *arg_counts, size_t argc, size_t *consumed,
                         CTok *tokens, size_t count, size_t at) {
  (void)consumed;
  (void)tokens;
  (void)count;
  (void)at;
  CTok *result = malloc((m->body_count + 64) * sizeof *result);
  if (!result) {
    zx_error("out of memory");
  }
  size_t result_count = 0;
  size_t capacity = m->body_count + 64;
  CHide *hideset = hide_with(p, name_token.hideset, m->name);
  CArgument *expanded = calloc(argc ? argc : 1, sizeof *expanded);
  if (!expanded) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < m->body_count; i++) {
    CTok t = m->body[i];
    if (t.kind == '#' && i + 1 < m->body_count) {
      /* Stringify: the parameter's spelling becomes one string token. */
      const char *param = m->body[i + 1].text;
      long slot = -1;
      for (size_t k = 0; k < m->param_count; k++) {
        if (!strcmp(m->params[k], param)) {
          slot = (long)k;
          break;
        }
      }
      if (slot >= 0) {
        /* Token text for literals has already been decoded. Stringification
         * needs the source spelling, and only whitespace between tokens. */
        size_t total = 0;
        for (size_t k = 0; k < arg_counts[slot]; k++) {
          CTok *arg = &args[slot][k];
          total += (arg->spelling ? arg->spelling_length : arg->length) + 1;
        }
        char *spelling = source_alloc(&c->frontend->arena, total + 1);
        size_t used = 0, previous_end = 0;
        for (size_t k = 0; k < arg_counts[slot]; k++) {
          CTok *arg = &args[slot][k];
          if (k && arg->column != previous_end) {
            spelling[used++] = ' ';
          }
          size_t n = arg->spelling ? arg->spelling_length : arg->length;
          memcpy(spelling + used, arg->spelling ? arg->spelling : arg->text, n);
          used += n;
          previous_end = arg->column + n;
        }
        spelling[used] = 0;
        CTok out = {0};
        out.kind = C_TOK_STRING;
        out.text = spelling;
        out.length = used;
        out.line = t.line;
        out.file = t.file;
        if (result_count == capacity) {
          capacity *= 2;
          result = realloc(result, capacity * sizeof *result);
          if (!result) {
            zx_error("out of memory");
          }
        }
        result[result_count++] = out;
        i++;
        continue;
      }
    }
    if (t.kind == C_TOK_NAME) {
      long slot = -1;
      for (size_t k = 0; k < m->param_count; k++) {
        if (!strcmp(m->params[k], t.text)) {
          slot = (long)k;
          break;
        }
      }
      if (slot >= 0) {
        int pasted = (i && m->body[i - 1].kind == C_TOK_HASH_HASH) ||
                     (i + 1 < m->body_count && m->body[i + 1].kind == C_TOK_HASH_HASH);
        size_t count;
        CTok *argument = macro_argument(c, p, args[slot], arg_counts[slot],
                                        &expanded[slot], pasted, &count);
        for (size_t k = 0; k < count; k++) {
          CTok copy = argument[k];
          copy.hideset = hide_union(p, copy.hideset, hideset);
          if (result_count == capacity) {
            capacity *= 2;
            result = realloc(result, capacity * sizeof *result);
            if (!result) {
              zx_error("out of memory");
            }
          }
          result[result_count++] = copy;
        }
        continue;
      }
      if (m->variadic && !strcmp(t.text, "__VA_ARGS__")) {
        for (size_t k = m->param_count; k < argc; k++) {
          if (k > m->param_count) {
            CTok comma = {0};
            comma.kind = ',';
            comma.text = ",";
            comma.length = 1;
            comma.line = t.line;
            comma.file = t.file;
            comma.hideset = hideset;
            if (result_count == capacity) {
              capacity *= 2;
              result = realloc(result, capacity * sizeof *result);
              if (!result) {
                zx_error("out of memory");
              }
            }
            result[result_count++] = comma;
          }
          int pasted =
              (i && m->body[i - 1].kind == C_TOK_HASH_HASH) ||
              (i + 1 < m->body_count && m->body[i + 1].kind == C_TOK_HASH_HASH);
          size_t count;
          CTok *argument = macro_argument(c, p, args[k], arg_counts[k], &expanded[k],
                                          pasted, &count);
          for (size_t a = 0; a < count; a++) {
            CTok copy = argument[a];
            copy.hideset = hide_union(p, copy.hideset, hideset);
            if (result_count == capacity) {
              capacity *= 2;
              result = realloc(result, capacity * sizeof *result);
              if (!result) {
                zx_error("out of memory");
              }
            }
            result[result_count++] = copy;
          }
        }
        continue;
      }
    }
    if (t.kind == C_TOK_HASH_HASH && result_count && i + 1 < m->body_count) {
      CTok right = m->body[i + 1];
      CTok left = result[result_count - 1];
      const char *right_text = right.text;
      if (right.kind == C_TOK_NAME) {
        long slot = -1;
        for (size_t k = 0; k < m->param_count; k++) {
          if (!strcmp(m->params[k], right_text)) {
            slot = (long)k;
            break;
          }
        }
        if (slot >= 0 && arg_counts[slot]) {
          right = args[slot][0];
        }
      }
      const char *paste =
          join_spelling(c, left.text, left.length, right.text, right.length);
      CTok merged;
      if (relex_single(c, paste, t.line, t.file, &merged)) {
        merged.hideset = hide_union(p, left.hideset, right.hideset);
        result[result_count - 1] = merged;
      }
      i++;
      continue;
    }
    CTok copy = copy_token(t);
    copy.hideset = hide_with(p, t.hideset, m->name);
    if (result_count == capacity) {
      capacity *= 2;
      result = realloc(result, capacity * sizeof *result);
      if (!result) {
        zx_error("out of memory");
      }
    }
    result[result_count++] = copy;
  }
  /* Splice the expansion back into the stream at the name position. */
  /* c->tokens holds the scan source; the caller manages indices. */
  p->depth++;
  expand_stream(c, p, result, result_count);
  p->depth--;
  free(result);
  for (size_t k = 0; k < argc; k++) {
    free(expanded[k].tokens);
    free(args[k]);
  }
  free(expanded);
  free(args);
  free(arg_counts);
}

/* Declared-type annotations: the macros expand empty for a plain C build,
   so the preprocessor records where each expanded instead — the parser
   attaches the marker to the declaration on that line. */
static int annotation_name(const char *text) {
  return !strcmp(text, "ZX_OPTIONAL") || !strcmp(text, "ZX_ARRAY") ||
         !strcmp(text, "ZX_STRING_INDEX") || !strcmp(text, "ZX_NUMBER_INDEX") ||
         !strcmp(text, "ZX_UNDEFINED") || !strcmp(text, "ZX_NULL") ||
         !strcmp(text, "ZX_VOID") ||
         !strcmp(text, "ZX_ANY") || !strcmp(text, "ZX_UNKNOWN") ||
         !strcmp(text, "ZX_READONLY") ||
         !strcmp(text, "ZX_STRING") || !strcmp(text, "ZX_NUMBER") ||
         !strcmp(text, "ZX_BOOLEAN") || !strcmp(text, "ZX_BYTES") ||
         !strcmp(text, "ZX_TRUE") || !strcmp(text, "ZX_FALSE");
}

static void expand_stream(C99 *c, CPreproc *p, CTok *tokens, size_t count) {
  if (p->depth > 200) {
    c99_error(c, tokens[0].line, tokens[0].file, "macro expansion nested too deeply");
  }
  size_t i = 0;
  while (i < count) {
    CTok t = tokens[i];
    if (t.kind == C_TOK_NAME) {
      if (!strcmp(t.text, "_Pragma") && i + 3 < count && tokens[i + 1].kind == '(' &&
          tokens[i + 2].kind == C_TOK_STRING && tokens[i + 3].kind == ')') {
        /* As with #pragma, this target has no implementation-defined pragmas. */
        i += 4;
        continue;
      }
      if (!strcmp(t.text, "ZX_NAME") && i + 3 < count &&
          tokens[i + 1].kind == '(' && tokens[i + 2].kind == C_TOK_STRING &&
          tokens[i + 3].kind == ')') {
        /* The one annotation with an argument: the declared public name
           for a member whose C spelling had to differ. The argument is a
           plain string literal; its text is the field name. */
        const char *raw = tokens[i + 2].text;
        size_t len = strlen(raw);
        CAnnotation *a = malloc(sizeof *a);
        if (!a) {
          zx_error("out of memory");
        }
        if (len >= 2 && raw[0] == '"' && raw[len - 1] == '"') {
          len -= 2;
          raw += 1;
        }
        a->name = t.text;
        /* A bounded heap copy: strndup is not declared for the Windows
           toolchain's default feature macros. */
        char *value = malloc(len + 1);
        memcpy(value, raw, len);
        value[len] = 0;
        a->value = value;
        a->line = t.line;
        a->used = 0;
        a->next = NULL;
        if (c->annotations) {
          CAnnotation *last = c->annotations;
          while (last->next) {
            last = last->next;
          }
          last->next = a;
        } else {
          c->annotations = a;
        }
        i += 4;
        continue;
      }
      CMacro *m = macro_find(p, t.text);
      if (m && !hidden(&t, m->name)) {
        if (!m->is_function) {
          if (annotation_name(t.text)) {
            CAnnotation *a = malloc(sizeof *a);
            if (!a) {
              zx_error("out of memory");
            }
            a->name = t.text;
            a->value = NULL;
            a->line = t.line;
            a->used = 0;
            a->next = NULL;
            if (c->annotations) {
              CAnnotation *last = c->annotations;
              while (last->next) {
                last = last->next;
              }
              last->next = a;
            } else {
              c->annotations = a;
            }
            i++;
            continue;
          }
          /* Object-like: splice a copied body with the token's hideset plus
           * this macro, then rescan. */
          CTok *body = malloc((m->body_count + 1) * sizeof *body);
          if (!body) {
            zx_error("out of memory");
          }
          for (size_t k = 0; k < m->body_count; k++) {
            body[k] = copy_token(m->body[k]);
            body[k].hideset = hide_with(p, t.hideset, m->name);
            body[k].line = t.line;
            body[k].file = t.file;
          }
          p->depth++;
          expand_stream(c, p, body, m->body_count);
          p->depth--;
          free(body);
          i++;
          continue;
        }
        if (i + 1 < count && tokens[i + 1].kind == '(') {
          /* Collect arguments across balanced parentheses. */
          size_t argcap = 4, argc = 0;
          CTok **args = malloc(argcap * sizeof *args);
          size_t *arg_counts = malloc(argcap * sizeof *arg_counts);
          if (!args || !arg_counts) {
            zx_error("out of memory");
          }
          i += 2;
          size_t arg_capacity = 8;
          args[0] = malloc(arg_capacity * sizeof **args);
          if (!args[0]) {
            zx_error("out of memory");
          }
          arg_counts[0] = 0;
          argc = 1;
          int depth = 1;
          while (i < count && depth) {
            CTok a = tokens[i];
            if (a.kind == '(') {
              depth++;
            } else if (a.kind == ')') {
              depth--;
              if (!depth) {
                i++;
                break;
              }
            } else if (a.kind == ',' && depth == 1) {
              if (argc == argcap) {
                argcap *= 2;
                args = realloc(args, argcap * sizeof *args);
                arg_counts = realloc(arg_counts, argcap * sizeof *arg_counts);
                if (!args || !arg_counts) {
                  zx_error("out of memory");
                }
              }
              args[argc] = malloc(arg_capacity * sizeof **args);
              if (!args[argc]) {
                zx_error("out of memory");
              }
              arg_counts[argc] = 0;
              argc++;
              i++;
              continue;
            }
            if (arg_counts[argc - 1] == arg_capacity) {
              arg_capacity *= 2;
              for (size_t k = 0; k < argc; k++) {
                args[k] = realloc(args[k], arg_capacity * sizeof **args);
                if (!args[k]) {
                  zx_error("out of memory");
                }
              }
            }
            args[argc - 1][arg_counts[argc - 1]++] = a;
            i++;
          }
          if (m->variadic ? argc < m->param_count : argc != m->param_count) {
            if (m->param_count == 0 && argc == 1 && !arg_counts[0]) {
              argc = 0;
            } else {
              c99_error(c, t.line, t.file, "macro %s expects %zu arguments, got %zu",
                        m->name, m->param_count, argc);
            }
          }
          invoke_macro(c, p, m, t, args, arg_counts, argc, NULL, tokens, count, i);
          /* Argument collection already advanced past the closing paren. */
          continue;
        }
      }
    }
    out_push(p, t);
    i++;
  }
}

static char *read_file(C99 *c, const char *path) {
  FILE *file = frontend_open(c->frontend, path);
  if (!file) {
    return NULL;
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  if (size < 0) {
    fclose(file);
    return NULL;
  }
  char *text = source_alloc(&c->frontend->arena, (size_t)size + 1);
  size_t read = fread(text, 1, (size_t)size, file);
  fclose(file);
  text[read] = 0;
  if (read != (size_t)size) {
    c->frontend->include_inputs = NULL;
  }
  SourceOverlay **inputs = c->frontend->include_inputs;
  if (inputs) {
    /* Headers can occur repeatedly, even within a single translation unit.
       Never publish an image built from two versions of the same path. */
    for (SourceOverlay *h = *inputs; h; h = h->next) {
      if (!strcmp(h->path, path)) {
        if (read != h->length || memcmp(text, h->text, read)) {
          c->frontend->include_inputs = NULL;
        }
        return text;
      }
    }
    SourceOverlay *h = source_alloc(&c->frontend->arena, sizeof *h);
    *h = (SourceOverlay){path, text, read, *inputs};
    *inputs = h;
  }
  return text;
}

static char *directory_of(C99 *c, const char *path) {
  const char *slash = strrchr(path, '/');
  if (!slash) {
    return source_text(&c->frontend->arena, ".", 1);
  }
  return source_text(&c->frontend->arena, path, (size_t)(slash - path));
}

/* Quoted includes reach sibling directories with "..", and every recorded
   header name must stay traversal-free, so collapse the join lexically.
   Module paths resolve their symlinks before reaching this file, which is
   what makes the collapse name the same file the preprocessor opens. */
static char *collapse_include(Arena *arena, const char *dir, const char *spelling) {
  char *joined = package_path(arena, dir, spelling), *path, *save;
  host_normalize(joined);
  size_t root = host_root_length(joined), length = root;
  path = source_alloc(arena, strlen(joined) + 2);
  memcpy(path, joined, root);
  for (char *part = strtok_r(joined + root, "/", &save); part;
       part = strtok_r(NULL, "/", &save)) {
    if (!strcmp(part, ".")) {
      continue;
    }
    if (!strcmp(part, "..")) {
      while (length > root && path[length - 1] != '/') {
        length--;
      }
      if (length > root) {
        length--;
      }
      continue;
    }
    if (length > root) {
      path[length++] = '/';
    }
    size_t n = strlen(part);
    memcpy(path + length, part, n);
    length += n;
  }
  path[length] = 0;
  return path;
}

/* Reads and lexes an included file, appending its tokens to the scan source. */
static char *include_source(C99 *c, const char *spelling, size_t line, const char *from,
                            int angle, const char **resolved) {
  Arena *arena = &c->frontend->arena;
  const char *root = c->frontend->compiler_root;
  if (!angle) {
    const char *relative = collapse_include(arena, directory_of(c, from), spelling);
    char *text = read_file(c, relative);
    if (text) {
      *resolved = relative;
      return text;
    }
    /* A new relative file could shadow a compiler header on the next run. */
    c->frontend->include_inputs = NULL;
  }
  const char *prefix = "ziran/dependencies/";
  size_t prefix_size = strlen(prefix);
  int dependency = angle && !strncmp(spelling, prefix, prefix_size);
  const char *path;
  if (dependency) {
    const char *name = spelling + prefix_size;
    if (!package_subpath(name)) {
      c99_error(c, line, from, "invalid SDK dependency include %s", spelling);
    }
    const char *cache = package_project_cache(arena, root);
    path = package_path(arena, package_path(arena, cache, "dependencies"), name);
  } else {
    const char *headers = package_path(arena, root, "src/compiler/c99/include");
    path = package_path(arena, headers, spelling);
  }
  char *text = read_file(c, path);
  if (!text && strchr(spelling, '/') && strchr(strchr(spelling, '/') + 1, '/')) {
    /* A package-quoted include addresses a locked dependency's sources by
       name, exactly like a dotted import: the owner/package prefix picks
       the package through the same resolver the imports use, and the rest
       of the spelling names the published file. */
    path = package_resolve(c->frontend, spelling, PACKAGE_SOURCE);
    text = read_file(c, path);
  }
  if (!text) {
    c99_error(c, line, from,
              dependency ? "cannot find %s in the SDK cache; prepare the dependency"
                         : "cannot find included file %s",
              spelling);
  }
  *resolved = path;
  return text;
}

typedef enum { BRANCH_WAITING, BRANCH_ACTIVE, BRANCH_PAST } CBranch;

void c99_preprocess(C99 *c) {
  /* All expansion streams share macros and hide sets. Their lifetime ends
     before parsing, including definitions removed by #undef or replaced. */
  Arena scratch = {0};
  CPreproc p = {.scratch = &scratch};
  /* ZX is a freestanding C99 target. Predefined macros participate in #if,
   * defined(), and argument expansion exactly like ordinary object macros. */
  const char *names[] = {"__STDC__", "__STDC_VERSION__", "__STDC_HOSTED__"};
  const char *values[] = {"1", "199901L", "0"};
  CTok constants[3] = {0};
  CMacro predefined[3] = {0};
  for (int n = 0; n < 3; n++) {
    constants[n].text = values[n];
    constants[n].length = strlen(values[n]);
    c99_number_token(&constants[n]);
    predefined[n].name = names[n];
    predefined[n].body = &constants[n];
    predefined[n].body_count = 1;
    predefined[n].next = p.macros;
    p.macros = &predefined[n];
  }
  CTok *body = malloc((c->count + 1) * sizeof *body);
  size_t body_count = 0, body_capacity = c->count + 1;
  if (!body) {
    zx_error("out of memory");
  }
  CBranch *skip = NULL;
  size_t skip_count = 0, skip_capacity = 0;
  size_t i = 0;
  while (i < c->count) {
    CTok *tokens = c->tokens;
    CTok t = tokens[i];
    /* Directives start at the beginning of a logical line; the file must
     * match too, because included tokens splice in with their own lines. */
    if (t.kind == '#' &&
        (i == 0 || tokens[i - 1].file != t.file || tokens[i - 1].line != t.line)) {
      /* Expand with the definitions active at this point, before a directive
       * changes them. Delaying until EOF loses #undef and redefinition scope. */
      expand_stream(c, &p, body, body_count);
      body_count = 0;
      /* Directive: find the end of the logical line. */
      size_t end = i + 1;
      while (end < c->count && tokens[end].file == t.file &&
             tokens[end].line == t.line) {
        end++;
      }
      int skipping = skip_count && skip[skip_count - 1] != BRANCH_ACTIVE;
      CTok *word = i + 1 < end ? &tokens[i + 1] : NULL;
      int word_kind = word ? word->kind : 0;
      const char *word_text = word ? word->text : NULL;
      /* #if and #else use C keywords; other directives are plain names. */
      int word_is_word = word_kind == C_TOK_NAME ||
                         (word_kind >= C_KW_AUTO && word_kind <= C_KW_IMAGINARY);
      int conditional =
          word_is_word && (!strcmp(word_text, "if") || !strcmp(word_text, "ifdef") ||
                           !strcmp(word_text, "ifndef"));
      int else_like =
          word_is_word && (!strcmp(word_text, "else") || !strcmp(word_text, "elif"));
      int endif_like = word_is_word && !strcmp(word_text, "endif");
      if (skipping && !conditional && !else_like && !endif_like) {
        i = end;
        continue;
      }
      if (conditional) {
        int value = 0;
        if (skipping) {
          value = 0;
        } else if (!strcmp(word_text, "if")) {
          value = condition_value(c, &p, i + 2, end) != 0;
        } else if (!strcmp(word_text, "ifdef")) {
          value = i + 2 < end && tokens[i + 2].kind == C_TOK_NAME &&
                  macro_find(&p, tokens[i + 2].text) != NULL;
        } else {
          value = !(i + 2 < end && tokens[i + 2].kind == C_TOK_NAME &&
                    macro_find(&p, tokens[i + 2].text) != NULL);
        }
        if (skip_count == skip_capacity) {
          skip_capacity = skip_capacity ? skip_capacity * 2 : 8;
          skip = realloc(skip, skip_capacity * sizeof *skip);
          if (!skip) {
            zx_error("out of memory");
          }
        }
        skip[skip_count++] =
            skipping ? BRANCH_PAST : (value ? BRANCH_ACTIVE : BRANCH_WAITING);
        i = end;
        continue;
      }
      if (else_like) {
        if (!skip_count) {
          c99_error(c, t.line, t.file, "#%s without #if", word_text);
        }
        CBranch *branch = &skip[skip_count - 1];
        if (*branch != BRANCH_WAITING) {
          *branch = BRANCH_PAST;
        } else if (!strcmp(word_text, "else") ||
                   condition_value(c, &p, i + 2, end) != 0) {
          *branch = BRANCH_ACTIVE;
        }
        i = end;
        continue;
      }
      if (endif_like) {
        if (!skip_count) {
          c99_error(c, t.line, t.file, "#endif without #if");
        }
        skip_count--;
        i = end;
        continue;
      }
      if (word_is_word && !strcmp(word_text, "define")) {
        size_t at = i + 2;
        define_macro(c, &p, &at, end);
        i = end;
        continue;
      }
      if (word_is_word && !strcmp(word_text, "undef")) {
        if (i + 2 < end && tokens[i + 2].kind == C_TOK_NAME) {
          CMacro **link = &p.macros;
          while (*link) {
            if (!strcmp((*link)->name, tokens[i + 2].text)) {
              *link = (*link)->next;
              break;
            }
            link = &(*link)->next;
          }
        }
        i = end;
        continue;
      }
      if (word_is_word && !strcmp(word_text, "error")) {
        char message[512] = {0};
        size_t used = 0;
        for (size_t k = i + 2; k < end && used + 2 < sizeof message; k++) {
          size_t n = tokens[k].length;
          if (used + n + 1 >= sizeof message) {
            break;
          }
          if (k > i + 2) {
            message[used++] = ' ';
          }
          memcpy(message + used, tokens[k].text, n);
          used += n;
        }
        message[used] = 0;
        c99_error(c, t.line, t.file, "#error %s", message);
      }
      if (word_is_word && !strcmp(word_text, "line")) {
        CPreproc sub = {.scratch = &scratch, .macros = p.macros};
        expand_stream(c, &sub, tokens + i + 2, end - i - 2);
        if (!sub.out_count || sub.out_count > 2 || sub.out[0].kind != C_TOK_INT ||
            !sub.out[0].integer || sub.out[0].integer > 2147483647 ||
            (sub.out_count == 2 && sub.out[1].kind != C_TOK_STRING)) {
          c99_error(c, t.line, t.file, "invalid #line directive");
        }
        const char *file = t.file;
        if (sub.out_count == 2) {
          char *path = source_alloc(&c->frontend->arena, sub.out[1].length + 1);
          memcpy(path, sub.out[1].text, sub.out[1].length);
          path[sub.out[1].length] = 0;
          file = path;
        }
        for (size_t j = end; j < c->count && tokens[j].file == t.file; j++) {
          tokens[j].line = (tokens[j].line - t.line - 1) + sub.out[0].integer;
          tokens[j].file = file;
        }
        free(sub.out);
        i = end;
        continue;
      }
      if (!word || (word_is_word &&
                    (!strcmp(word_text, "warning") || !strcmp(word_text, "pragma")))) {
        i = end;
        continue;
      }
      if (word_is_word && !strcmp(word_text, "include")) {
        if (i + 2 >= end) {
          c99_error(c, t.line, t.file, "#include needs a file");
        }
        CTok *target = &tokens[i + 2];
        char *spelling = NULL;
        int angle = 0;
        if (target->kind == C_TOK_STRING) {
          spelling = source_alloc(&c->frontend->arena, target->length + 1);
          memcpy(spelling, target->text, target->length);
          spelling[target->length] = 0;
        } else if (target->kind == '<') {
          size_t k = i + 3;
          size_t total = 0;
          while (k < end && tokens[k].kind != '>') {
            total += tokens[k].length;
            k++;
          }
          if (k >= end) {
            c99_error(c, t.line, t.file, "missing > after #include");
          }
          spelling = source_alloc(&c->frontend->arena, total + 1);
          size_t used = 0;
          for (size_t n = i + 3; n < k; n++) {
            memcpy(spelling + used, tokens[n].text, tokens[n].length);
            used += tokens[n].length;
          }
          spelling[used] = 0;
          angle = 1;
        } else {
          /* Computed include: macro-expand the rest of the line. */
          CPreproc sub = {.scratch = &scratch, .macros = p.macros};
          expand_stream(c, &sub, &tokens[i + 2], end - i - 2);
          if (!sub.out_count ||
              (sub.out[0].kind == '<'
                   ? sub.out_count < 3 || sub.out[sub.out_count - 1].kind != '>'
                   : sub.out_count != 1 || sub.out[0].kind != C_TOK_STRING)) {
            c99_error(c, t.line, t.file, "bad #include form");
          }
          angle = sub.out[0].kind == '<';
          size_t stop = angle ? sub.out_count - 1 : 1;
          size_t total = 0;
          for (size_t k = angle ? 1 : 0; k < stop; k++) {
            total += sub.out[k].length;
          }
          spelling = source_alloc(&c->frontend->arena, total + 1);
          size_t used = 0;
          for (size_t k = angle ? 1 : 0; k < stop; k++) {
            memcpy(spelling + used, sub.out[k].text, sub.out[k].length);
            used += sub.out[k].length;
          }
          spelling[used] = 0;
          free(sub.out);
        }
        /* Lex the included file and splice its tokens in place of the
         * directive so the scan continues through them. */
        const char *resolved = NULL;
        char *text = include_source(c, spelling, t.line, t.file, angle, &resolved);
        C99 nested = {0};
        nested.frontend = c->frontend;
        c99_lex(&nested, resolved, text, strlen(text));
        size_t insert = end;
        size_t needed = c->count + nested.count;
        if (needed > c->capacity_tokens) {
          c->capacity_tokens = needed * 2;
          c->tokens = realloc(c->tokens, c->capacity_tokens * sizeof *c->tokens);
          if (!c->tokens) {
            zx_error("out of memory");
          }
          tokens = c->tokens;
        }
        memmove(c->tokens + insert + nested.count, c->tokens + insert,
                (c->count - insert) * sizeof *c->tokens);
        memcpy(c->tokens + insert, nested.tokens, nested.count * sizeof *c->tokens);
        free(nested.tokens);
        c->count += nested.count;
        i = end;
        continue;
      }
      if (!skipping) {
        c99_error(c, t.line, t.file, "unknown preprocessor directive #%s",
                  word_text ? word_text : "?");
      }
      i = end;
      continue;
    }
    if (skip_count && skip[skip_count - 1] != BRANCH_ACTIVE) {
      i++;
      continue;
    }
    if (body_count == body_capacity) {
      body_capacity *= 2;
      body = realloc(body, body_capacity * sizeof *body);
      if (!body) {
        zx_error("out of memory");
      }
    }
    body[body_count++] = t;
    i++;
  }
  free(skip);
  /* Flush the last source span using its active macro definitions. */
  expand_stream(c, &p, body, body_count);
  free(body);
  free(c->tokens);
  for (size_t k = 0; k < p.out_count; k++) {
    p.out[k].hideset = NULL;
  }
  source_free(&scratch);
  c->tokens = p.out;
  c->count = p.out_count;
  c->capacity_tokens = p.out_capacity;
  c->at = 0;
}
