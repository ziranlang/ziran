#include "parser.h"
#include <ctype.h>
#include <string.h>

static Node *make(Parser *p, int kind) {
  return source_node(p->lex.source, kind, p->lex.token.start);
}

/* A named expression introduces a private scope. Bind its declaration there
 * so recursive references capture the inner name, even if the enclosing
 * variable is later reassigned. */
static Node *scoped_expression(Node *declaration, const char *name) {
  Source *source = declaration->source;
  size_t at = declaration->start;
  Node *call = source_node(source, N_CALL, at);
  call->a = source_node(source, N_FUNCTION, at);
  call->a->a = source_node(source, N_BLOCK, at);
  call->a->a->items = declaration;
  declaration->next = source_node(source, N_RETURN, at);
  declaration->next->a = source_node(source, N_NAME, at);
  declaration->next->a->text = name;
  return call;
}

#include "parse_generator.h"

static Node *function(Parser *p, int declaration, int is_async) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_FUNCTION);
  if (is_async) {
    n->flags |= F_ASYNC;
  }
  token_expect(l, "function");
  int generator = token_take(l, "*");
  if (l->token.kind == TOK_NAME) {
    n->text = parse_name(p);
  }
  n->type_parameters = parse_type_parameters(p);
  n->items = parse_parameters(p, 0);
  if (token_take(l, ":")) {
    n->annotation = parse_type(p);
  }
  int outer_generator = p->in_generator;
  p->in_generator = generator;
  n->a = parse_statement(p);
  p->in_generator = outer_generator;
  if (n->a->kind != N_BLOCK) {
    source_error(l->source, n->start, "expected function body");
  }
  if (generator) {
    generator_body(n);
  }
  return !declaration && n->text ? scoped_expression(n, n->text) : n;
}

static int arrow_ahead(Lexer from) {
  Lexer l = from;
  if (!token_is(&l, "(")) {
    return 0;
  }
  Lexer first = l;
  lex_next(&first);
  /* A parenthesized JSX expression is never an arrow parameter list.
     Its following ternary colon may precede an unrelated callback. */
  if (token_is(&first, "<")) {
    return 0;
  }
  unsigned depth = 0;
  do {
    if (token_is(&l, "(")) {
      depth++;
    }
    if (token_is(&l, ")")) {
      depth--;
    }
    lex_next(&l);
  } while (depth && l.token.kind != TOK_END);
  if (token_is(&l, "=>")) {
    return 1;
  }
  if (!token_is(&l, ":")) {
    return 0;
  }
  /* The actual parameter and return type grammar is checked by the parser. */
  while (l.token.kind != TOK_END && !token_is(&l, "=>") && !token_is(&l, ";") &&
         !token_is(&l, "=")) {
    lex_next(&l);
  }
  return token_is(&l, "=>");
}

static Node *arrow(Parser *p, int single, int is_async) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_FUNCTION);
  n->flags |= F_ARROW;
  if (is_async) {
    n->flags |= F_ASYNC;
  }
  if (single) {
    Node *param = make(p, N_PARAM);
    param->a = parse_pattern(p);
    n->items = param;
  } else {
    n->items = parse_parameters(p, 0);
  }
  if (token_take(l, ":")) {
    n->annotation = parse_type(p);
  }
  token_expect(l, "=>");
  n->a = token_is(l, "{") ? parse_statement(p) : parse_expression(p, 2);
  return n;
}

static Node *raw_chunk(Source *s, size_t from, size_t to) {
  Node *raw = source_node(s, N_STRING, from);
  char *bytes = source_alloc(s->arena, to - from + 1);
  raw->text = bytes;
  for (size_t i = from; i < to; i++) {
    char c = s->text[i];
    if (c == '\r') {
      if (i + 1 < to && s->text[i + 1] == '\n') {
        i++;
      }
      c = '\n';
    }
    bytes[raw->text_length++] = c;
  }
  return raw;
}

static Node *template(Parser *p, Node *tag) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  size_t start = l->at, at = start;
  Node *out = NULL, *args = NULL, *cooked = NULL, *raw = NULL;
  if (tag) {
    out = source_node(s, N_CALL, tag->start);
    out->a = tag;
    /* A template site owns both literal arrays. Substitutions remain
     * separate call arguments and are evaluated on each invocation. */
    out->items = args = make(p, N_ARRAY);
    args->a = make(p, N_ARRAY);
    args->b = make(p, N_ARRAY);
  }
  for (;;) {
    while (at < s->length && s->text[at] != '`' &&
           !(s->text[at] == '$' && at + 1 < s->length && s->text[at + 1] == '{')) {
      if (s->text[at] == '\\' && at + 1 < s->length) {
        at++;
      }
      at++;
    }
    if (at == s->length) {
      source_error(s, start, "unterminated template");
    }
    Node *part = source_node(s, N_STRING, start);
    part->text = source_template(s, start, at, &part->text_length, tag != NULL);
    if (tag) {
      if (!part->text) {
        part->kind = N_UNDEFINED;
      }
      parse_append(&out->items->a->items, &cooked, part);
      parse_append(&out->items->b->items, &raw, raw_chunk(s, start, at));
    } else if (!out) {
      out = part;
    } else {
      Node *add = source_node(s, N_BINARY, start);
      add->text = "+";
      add->a = out;
      add->b = part;
      out = add;
    }
    if (s->text[at] == '`') {
      l->at = at + 1;
      lex_next(l);
      return out;
    }
    l->at = at + 2;
    lex_next(l);
    Node *value = parse_expression(p, 1);
    if (!token_is(l, "}")) {
      source_error(s, l->token.start, "expected end of template expression");
    }
    if (tag) {
      parse_append(&out->items, &args, value);
    } else {
      Node *add = source_node(s, N_BINARY, start);
      add->text = "+";
      add->a = out;
      add->b = value;
      out = add;
    }
    start = at = l->token.end;
  }
}

#include "parse_class.h"

/* Web scripts have a host-supplied global environment and no TS declaration
 * file. Module scripts additionally have a per-script import.meta binding. */
static int web_script(Source *s) {
  size_t n = strlen(s->path);
  if (n >= 8 && !strcmp(s->path + n - 8, ".web.mjs")) {
    return 2;
  }
  return n >= 7 && !strcmp(s->path + n - 7, ".web.js");
}

/* A slash in an operand position starts a pattern. Leave all infix
 * slashes to the ordinary precedence parser, including division assignment. */
static Node *regexp_literal(Parser *p) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  const char *text = s->text;
  size_t start = l->token.start + 1, i = start;
  int escaped = 0, bracket = 0, groups = 0;
  for (; i < s->length; i++) {
    unsigned char c = text[i];
    if (c == '\n' || c == '\r' ||
        (c == 0xe2 && i + 2 < s->length && (unsigned char)text[i + 1] == 0x80 &&
         ((unsigned char)text[i + 2] == 0xa8 || (unsigned char)text[i + 2] == 0xa9))) {
      break;
    }
    if (escaped) {
      escaped = 0;
      continue;
    }
    if (c == '\\') {
      escaped = 1;
      continue;
    }
    if (bracket) {
      if (c == ']') {
        bracket = 0;
      }
      continue;
    }
    if (c == '[') {
      bracket = 1;
    }
    if (c == '(') {
      groups++;
    }
    if (c == ')' && --groups < 0) {
      source_error(s, i, "unmatched parenthesis in regular expression");
    }
    if (c == '/') {
      break;
    }
  }
  if (i == s->length || text[i] != '/' || bracket || escaped || groups) {
    source_error(s, start - 1, "unterminated regular expression");
  }
  Node *n = make(p, N_REGEXP);
  n->text_length = i - start;
  n->text = source_text(s->arena, text + start, i - start);
  start = ++i;
  const char *flags = "dgimsuvy";
  unsigned used = 0;
  int unicode_mode = 0;
  for (; i < s->length && (isalnum((unsigned char)text[i]) || text[i] == '_' ||
                           text[i] == '$' || (unsigned char)text[i] >= 128);
       i++) {
    const char *flag = strchr(flags, text[i]);
    if (!flag || (used & (1u << (flag - flags)))) {
      source_error(s, i, "invalid regular expression flag");
    }
    used |= 1u << (flag - flags);
    if ((text[i] == 'u' || text[i] == 'v') && ++unicode_mode > 1) {
      source_error(s, i, "regular expression flags u and v are mutually exclusive");
    }
  }
  n->a = source_node(s, N_STRING, start);
  n->a->text = source_text(s->arena, text + start, i - start);
  n->a->text_length = i - start;
  n->end = l->at = i;
  lex_next(l);
  return n;
}

static Node *primary(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_NAME);
  if (token_is(l, "/") || token_is(l, "/=")) {
    return regexp_literal(p);
  }
  if (token_is(l, "import") && web_script(l->source) == 2) {
    lex_next(l);
    if (token_is(l, "(")) {
      n->text = "import";
      return n;
    }
    token_expect(l, ".");
    token_expect(l, "meta");
    n->text = "import.meta";
    return n;
  }
  if (token_is(l, "class")) {
    return parse_class(p, 0);
  }
  if (token_take(l, "new")) {
    if (token_take(l, ".")) {
      token_expect(l, "target");
      if (!p->constructor) {
        source_error(l->source, n->start, "TS17013: new.target requires a constructor");
      }
      p->constructor->flags |= F_NEW_TARGET;
      n->text = "[[NewTarget]]";
      return n;
    }
    n->kind = N_CALL;
    n->flags |= F_CONSTRUCT;
    n->a = make(p, N_NAME);
    n->a->text = parse_name(p);
    while (token_take(l, ".")) {
      Node *member = source_node(l->source, N_GET, n->a->start);
      member->a = n->a;
      member->text = parse_name(p);
      n->a = member;
    }
    if (token_take(l, "<")) {
      Node *tail = NULL;
      do {
        parse_append(&n->a->annotation, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
    }
    if (token_take(l, "(")) {
      Node *tail = NULL;
      while (!token_take(l, ")")) {
        parse_append(&n->items, &tail, parse_expression(p, 2));
        if (!token_is(l, ")")) {
          token_expect(l, ",");
        }
      }
    }
    return n;
  }
  if (token_is(l, "async")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, "function")) {
      lex_next(l);
      return function(p, 0, 1);
    }
    int is_arrow = 0, single = 0;
    if (look.token.kind == TOK_NAME) {
      Lexer after = look;
      lex_next(&after);
      is_arrow = token_is(&after, "=>");
      single = 1;
    } else if (token_is(&look, "(")) {
      is_arrow = arrow_ahead(look);
    }
    if (is_arrow) {
      lex_next(l);
      return arrow(p, single, 1);
    }
  }
  if (token_is(l, "function")) {
    return function(p, 0, 0);
  }
  if (token_is(l, "<")) {
    size_t length = strlen(l->source->path);
    if (length >= 3 && !strcmp(l->source->path + length - 3, ".ts")) {
      lex_next(l);
      n->kind = N_CAST;
      n->text = "as";
      n->annotation = parse_type(p);
      token_expect(l, ">");
      n->a = parse_expression(p, 15);
      return n;
    }
    n = parse_jsx(p);
    lex_next(l);
    return n;
  }
  if (token_is(l, "`")) {
    return template(p, NULL);
  }
  if (token_is(l, "(")) {
    if (arrow_ahead(p->lex)) {
      return arrow(p, 0, 0);
    }
    lex_next(l);
    n = parse_expression(p, 1);
    token_expect(l, ")");
    return n;
  }
  if (token_take(l, "[")) {
    n->kind = N_ARRAY;
    Node *tail = NULL;
    while (!token_take(l, "]")) {
      if (token_is(l, ",")) {
        Node *hole = make(p, N_UNDEFINED);
        hole->flags |= F_OMITTED;
        parse_append(&n->items, &tail, hole);
        lex_next(l);
        continue;
      }
      Node *item = parse_expression(p, 2);
      if (token_take(l, "=")) {
        source_error(l->source, l->token.start,
                     "array literal default items are unsupported");
      }
      parse_append(&n->items, &tail, item);
      if (!token_is(l, "]")) {
        token_expect(l, ",");
      }
    }
    return n;
  }
  if (token_take(l, "{")) {
    n->kind = N_OBJECT;
    Node *tail = NULL;
    while (!token_take(l, "}")) {
      if (token_is(l, "...")) {
        Node *prop = make(p, N_PROPERTY);
        lex_next(l);
        prop->text = "";
        prop->flags |= F_SPREAD;
        prop->a = parse_expression(p, 2);
        parse_append(&n->items, &tail, prop);
        if (!token_is(l, "}")) {
          token_expect(l, ",");
        }
        continue;
      }
      Node *prop = make(p, N_PROPERTY);
      if (token_take(l, "[")) {
        prop->b = parse_expression(p, 2);
        token_expect(l, "]");
        prop->text = prop->b->kind == N_STRING ? prop->b->text : "";
      } else {
        prop->text = parse_name(p);
      }
      if (token_take(l, ":")) {
        prop->a = parse_expression(p, 2);
      } else if (token_is(l, "(")) {
        Node *method = make(p, N_FUNCTION);
        method->items = parse_parameters(p, 0);
        if (token_take(l, ":")) {
          method->annotation = parse_type(p);
        }
        method->a = parse_statement(p);
        if (method->a->kind != N_BLOCK) {
          source_error(l->source, method->start, "expected a method body");
        }
        prop->a = method;
      } else {
        if (prop->b) {
          source_error(l->source, prop->start, "a computed property needs a value");
        }
        prop->a = source_node(l->source, N_NAME, prop->start);
        prop->a->text = prop->text;
      }
      parse_append(&n->items, &tail, prop);
      if (!token_is(l, "}")) {
        token_expect(l, ",");
      }
    }
    return n;
  }
  if (l->token.kind == TOK_NUMBER) {
    n->kind = N_NUMBER;
    n->number = l->token.number;
    lex_next(l);
    return n;
  }
  if (l->token.kind == TOK_STRING || l->token.kind == TOK_BIGINT) {
    n->kind = l->token.kind == TOK_BIGINT ? N_BIGINT : N_STRING;
    n->text = l->token.text;
    n->text_length = l->token.text_length;
    lex_next(l);
    return n;
  }
  if (token_is(l, "true") || token_is(l, "false")) {
    n->kind = N_BOOL;
    n->number = token_is(l, "true");
    lex_next(l);
    return n;
  }
  if (token_take(l, "null")) {
    n->kind = N_NULL;
    return n;
  }
  if (token_take(l, "undefined")) {
    n->kind = N_UNDEFINED;
    return n;
  }
  if (l->token.kind == TOK_NAME) {
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, "=>")) {
      return arrow(p, 1, 0);
    }
    n->text = parse_name(p);
    return n;
  }
  source_error(l->source, l->token.start, "unsupported expression '%s'", l->token.text);
}

static int precedence(const char *op) {
  if (!strcmp(op, "=") || !strcmp(op, "+=") || !strcmp(op, "-=") || !strcmp(op, "*=") ||
      !strcmp(op, "/=") || !strcmp(op, "%=") || !strcmp(op, "&=") ||
      !strcmp(op, "|=") || !strcmp(op, "^=") || !strcmp(op, "<<=") ||
      !strcmp(op, ">>=") || !strcmp(op, ">>>=")) {
    return 2;
  }
  if (!strcmp(op, "?")) {
    return 3;
  }
  if (!strcmp(op, "??") || !strcmp(op, "||")) {
    return 4;
  }
  if (!strcmp(op, "&&")) {
    return 5;
  }
  if (!strcmp(op, "|")) {
    return 6;
  }
  if (!strcmp(op, "^")) {
    return 7;
  }
  if (!strcmp(op, "&")) {
    return 8;
  }
  if (!strcmp(op, "===") || !strcmp(op, "!==") || !strcmp(op, "==") ||
      !strcmp(op, "!=")) {
    return 9;
  }
  if (!strcmp(op, "<") || !strcmp(op, ">") || !strcmp(op, "<=") || !strcmp(op, ">=") ||
      !strcmp(op, "in") || !strcmp(op, "instanceof")) {
    return 10;
  }
  if (!strcmp(op, "<<") || !strcmp(op, ">>") || !strcmp(op, ">>>")) {
    return 11;
  }
  if (!strcmp(op, "+") || !strcmp(op, "-")) {
    return 12;
  }
  if (!strcmp(op, "*") || !strcmp(op, "/") || !strcmp(op, "%")) {
    return 13;
  }
  if (!strcmp(op, "**")) {
    return 14;
  }
  return 0;
}

static int type_arguments_ahead(Parser *p) {
  Lexer l = p->lex;
  if (!token_take(&l, "<")) {
    return 0;
  }
  int depth = 1;
  while (l.token.kind != TOK_END && !token_is(&l, ";") && !token_is(&l, "=")) {
    if (token_is(&l, "||") || token_is(&l, "&&") || token_is(&l, "+") ||
        token_is(&l, "-") || token_is(&l, "===") || token_is(&l, "!==") ||
        token_is(&l, "?") || token_is(&l, ">=") || token_is(&l, "<=")) {
      return 0;
    }
    if (token_is(&l, "<")) {
      depth++;
    }
    if (token_is(&l, ">") || token_is(&l, ">>") || token_is(&l, ">>>")) {
      depth -= (int)strlen(l.token.text);
      if (depth <= 0) {
        lex_next(&l);
        return token_is(&l, "(");
      }
    }
    lex_next(&l);
  }
  return 0;
}

Node *parse_expression(Parser *p, int minimum) {
  Lexer *l = &p->lex;
  if (++p->depth > 512) {
    source_error(l->source, l->token.start, "expression nesting too deep");
  }
  Node *left;
  if (minimum == 2 && token_is(l, "...")) {
    left = make(p, N_EMPTY);
    lex_next(l);
    left->flags |= F_SPREAD;
    left->a = parse_expression(p, 2);
    p->depth--;
    left->end = l->token.start;
    return left;
  }
  if (p->in_generator && token_is(l, "yield")) {
    left = make(p, N_YIELD);
    lex_next(l);
    if (!token_is(l, ";") && !token_is(l, "}") && !token_is(l, ")") &&
        !token_is(l, ",")) {
      left->a = parse_expression(p, 2);
    }
    p->depth--;
    left->end = l->token.start;
    return left;
  }
  if (token_is(l, "await")) {
    left = make(p, N_AWAIT);
    lex_next(l);
    left->a = parse_expression(p, 15);
    p->depth--;
    left->end = l->token.start;
    return left;
  }
  if (token_is(l, "!") || token_is(l, "-") || token_is(l, "+") || token_is(l, "~") ||
      token_is(l, "++") || token_is(l, "--") || token_is(l, "typeof") ||
      token_is(l, "void") || token_is(l, "delete")) {
    left = make(p, N_UNARY);
    left->text = l->token.text;
    lex_next(l);
    left->a = parse_expression(p, 15);
  } else {
    left = primary(p);
  }
  for (;;) {
    if (token_is(l, "`")) {
      left = template(p, left);
      continue;
    }
    if (token_is(l, "?.")) {
      lex_next(l);
      if (token_is(l, "[")) {
        lex_next(l);
        Node *get = source_node(l->source, N_INDEX, left->start);
        get->flags |= F_OPTIONAL;
        get->a = left;
        get->b = parse_expression(p, 1);
        token_expect(l, "]");
        left = get;
        continue;
      }
      if (token_take(l, "(")) {
        Node *call = source_node(l->source, N_CALL, left->start);
        call->flags |= F_OPTIONAL;
        call->a = left;
        Node *tail = NULL;
        while (!token_take(l, ")")) {
          parse_append(&call->items, &tail, parse_expression(p, 2));
          if (!token_is(l, ")")) {
            token_expect(l, ",");
          }
        }
        left = call;
        continue;
      }
      Node *get = source_node(l->source, N_GET, left->start);
      get->flags |= F_OPTIONAL;
      get->a = left;
      get->text = parse_name(p);
      left = get;
      continue;
    }
    if (token_take(l, ".")) {
      if (token_take(l, "#")) {
        if (left->kind != N_NAME || strcmp(left->text, "this")) {
          source_error(l->source, left->start, "private field access requires this");
        }
        left = class_node(left, N_NAME, private_name(p));
        continue;
      }
      Node *get = source_node(l->source, N_GET, left->start);
      get->a = left;
      get->text = parse_name(p);
      left = get;
      continue;
    }
    if (token_take(l, "[")) {
      Node *get = source_node(l->source, N_INDEX, left->start);
      get->a = left;
      get->b = parse_expression(p, 1);
      token_expect(l, "]");
      left = get;
      continue;
    }
    if (token_is(l, "<") && type_arguments_ahead(p)) {
      lex_next(l);
      Node *types = NULL, *tail = NULL;
      do {
        parse_append(&types, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
      left->annotation = types;
    }
    if (token_take(l, "(")) {
      Node *call = source_node(l->source, N_CALL, left->start);
      call->a = left;
      Node *tail = NULL;
      while (!token_take(l, ")")) {
        parse_append(&call->items, &tail, parse_expression(p, 2));
        if (!token_is(l, ")")) {
          token_expect(l, ",");
        }
      }
      left = call;
      continue;
    }
    if (token_is(l, "++") || token_is(l, "--")) {
      Node *post = source_node(l->source, N_POSTFIX, left->start);
      post->text = l->token.text;
      post->a = left;
      lex_next(l);
      left = post;
      continue;
    }
    if (token_take(l, "!")) {
      Node *nonnull = source_node(l->source, N_NON_NULL, left->start);
      nonnull->a = left;
      left = nonnull;
      continue;
    }
    if (token_is(l, "as") || token_is(l, "satisfies")) {
      Node *cast = source_node(l->source, N_CAST, left->start);
      cast->text = l->token.text;
      lex_next(l);
      cast->a = left;
      cast->annotation = parse_type(p);
      left = cast;
      continue;
    }
    int level = l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
                        l->token.kind == TOK_BIGINT
                    ? 0
                    : precedence(l->token.text);
    if (!level || level < minimum) {
      break;
    }
    const char *op = l->token.text;
    size_t start = l->token.start;
    lex_next(l);
    if (!strcmp(op, "?")) {
      Node *conditional = source_node(l->source, N_CONDITIONAL, start);
      conditional->a = left;
      conditional->b = parse_expression(p, 2);
      token_expect(l, ":");
      conditional->c = parse_expression(p, 2);
      left = conditional;
      continue;
    }
    Node *binary = source_node(l->source, N_BINARY, start);
    binary->text = op;
    binary->a = left;
    binary->b = parse_expression(p, level + (level == 2 || level == 14 ? 0 : 1));
    left = binary;
  }
  p->depth--;
  left->end = l->token.start;
  return left;
}

void parse_semicolon(Parser *p) {
  Lexer *l = &p->lex;
  if (token_take(l, ";") || token_is(l, "}") || l->token.kind == TOK_END) {
    return;
  }
  size_t end = l->token.start;
  while (end && isspace((unsigned char)l->source->text[end - 1])) {
    if (l->source->text[--end] == '\n') {
      return;
    }
  }
  source_error(l->source, l->token.start, "expected ';'");
}

static Node *variables(Parser *p, int terminator) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_VARIABLES);
  if (token_is(l, "var")) {
    n->flags |= F_VAR;
  }
  if (token_is(l, "const")) {
    n->flags |= F_CONST;
  }
  lex_next(l);
  Node *tail = NULL;
  do {
    Node *b = make(p, N_BIND);
    b->flags = n->flags;
    b->a = parse_pattern(p);
    if (token_take(l, ":")) {
      b->annotation = parse_type(p);
    }
    if (token_take(l, "=")) {
      b->b = parse_expression(p, 2);
    }
    if ((n->flags & F_VAR) && !b->b && b->a->kind != N_NAME &&
        (terminator || (!token_is(l, "of") && !token_is(l, "in")))) {
      source_error(b->source, b->start,
                   "TS1182: a destructuring declaration must have an initializer");
    }
    parse_append(&n->items, &tail, b);
  } while (token_take(l, ","));
  if (terminator) {
    parse_semicolon(p);
  }
  return n;
}

#include "parse_declarations.h"

static Node *import(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_IMPORT);
  lex_next(l);
  Node *tail = NULL;
  if (l->token.kind == TOK_STRING) {
    n->text = l->token.text;
    lex_next(l);
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "type")) {
    n->flags |= F_TYPE_ONLY;
  }
  if (l->token.kind == TOK_NAME) {
    Node *name = make(p, N_BIND);
    name->text = "default";
    name->a = parse_pattern(p);
    if (token_take(l, "=")) {
      if (token_is(l, "require")) {
        source_error(
            l->source, n->start,
            "TS1202: import assignment to require is invalid in ECMAScript modules");
      }
      Node *target = make(p, N_NAME);
      target->text = parse_name(p);
      while (token_take(l, ".")) {
        Node *member = make(p, N_GET);
        member->text = parse_name(p);
        member->a = target;
        target = member;
      }
      parse_semicolon(p);
      return class_binding(name->a, target);
    }
    parse_append(&n->items, &tail, name);
    if (token_is(l, ",")) {
      lex_next(l);
    } else {
      goto from;
    }
  }
  if (token_take(l, "*")) {
    namespace_import(p, n, &tail, 0);
    goto from;
  }
  token_expect(l, "{");
  while (!token_take(l, "}")) {
    Node *name = make(p, N_BIND);
    if (token_take(l, "type")) {
      name->flags |= F_TYPE_ONLY;
    }
    name->text = parse_name(p);
    name->a = source_node(l->source, N_NAME, name->start);
    name->a->text = token_take(l, "as") ? parse_name(p) : name->text;
    parse_append(&n->items, &tail, name);
    if (!token_is(l, "}")) {
      token_expect(l, ",");
    }
  }
from:
  import_path(p, n);
  return n;
}

Node *parse_statement(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_EMPTY);
  if (token_take(l, ";")) {
    return n;
  }
  if (token_take(l, "{")) {
    n->kind = N_BLOCK;
    Node *outer_classes = p->local_classes;
    Node *tail = NULL;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated block");
      }
      parse_append(&n->items, &tail, parse_statement(p));
    }
    p->local_classes = outer_classes;
    return n;
  }
  if (token_take(l, "debugger")) {
    parse_semicolon(p);
    return n;
  }
  if (token_is(l, "with")) {
    source_error(l->source, n->start,
                 "TS1101: with statements are not allowed in strict mode");
  }
  if (token_take(l, "export")) {
    if (token_is(l, "as")) {
      source_error(l->source, n->start,
                   "TS1315: global module exports require a declaration file");
    }
    if (token_take(l, "default")) {
      if (token_is(l, "function")) {
        n = function(p, 1, 0);
        n->flags |= F_EXPORT | F_DEFAULT;
        return n;
      }
      n->kind = N_EXPORT;
      n->flags = F_EXPORT | F_DEFAULT;
      n->a = parse_expression(p, 2);
      parse_semicolon(p);
      return n;
    }
    if (token_take(l, "*")) {
      Node *tail = NULL;
      n->kind = N_IMPORT;
      namespace_import(p, n, &tail, 1);
      import_path(p, n);
      return n;
    }
    Lexer export_look = *l;
    lex_next(&export_look);
    int type_only = token_is(l, "type") && token_is(&export_look, "{");
    if (type_only) {
      lex_next(l);
    }
    if (token_take(l, "{")) {
      n->kind = N_EXPORT;
      n->flags = F_EXPORT | (type_only ? F_TYPE_ONLY : 0);
      Node *tail = NULL;
      while (!token_take(l, "}")) {
        Node *name = make(p, N_NAME);
        name->text = parse_name(p);
        name->a = source_node(l->source, N_NAME, name->start);
        name->a->text = token_take(l, "as") ? parse_name(p) : name->text;
        parse_append(&n->items, &tail, name);
        if (!token_is(l, "}")) {
          token_expect(l, ",");
        }
      }
      if (!type_only && token_is(l, "from")) {
        return value_reexports(p, n);
      }
      if (token_take(l, "from")) {
        if (l->token.kind != TOK_STRING) {
          source_error(l->source, l->token.start, "expected module string");
        }
        n->text = l->token.text;
        lex_next(l);
      }
      parse_semicolon(p);
      return n;
    }
    n = parse_statement(p);
    n->flags |= F_EXPORT;
    return n;
  }
  if (token_take(l, "@")) {
    Node *decorator = parse_expression(p, 2);
    if (!token_is(l, "class")) {
      source_error(l->source, n->start,
                   "TS1146: expected a declaration after decorator");
    }
    return decorate_class(parse_class(p, 1), decorator);
  }
  if (token_is(l, "class")) {
    return parse_class(p, 1);
  }
  if (token_is(l, "import")) {
    Lexer look = *l;
    lex_next(&look);
    if (!token_is(&look, "(")) {
      return import(p);
    }
  }
  if (token_is(l, "async")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, "function")) {
      lex_next(l);
      return function(p, 1, 1);
    }
  }
  if (token_is(l, "function")) {
    return function(p, 1, 0);
  }
  if (token_is(l, "const") || token_is(l, "let") || token_is(l, "var")) {
    return variables(p, 1);
  }
  Lexer type_look = *l;
  lex_next(&type_look);
  if (l->token.kind == TOK_NAME && token_is(&type_look, ":")) {
    const char *label = parse_name(p);
    token_expect(l, ":");
    Node *target = parse_statement(p);
    if (target->kind != N_FOR && target->kind != N_WHILE && target->kind != N_DO &&
        target->kind != N_FOR_OF && target->kind != N_FOR_IN &&
        target->kind != N_SWITCH) {
      source_error(l->source, n->start, "expected a labeled loop or switch");
    }
    target->text = label;
    return target;
  }
  if (token_is(l, "type") && type_look.token.kind == TOK_NAME) {
    lex_next(l);
    n->kind = N_TYPE;
    n->text = parse_name(p);
    n->type_parameters = parse_type_parameters(p);
    token_expect(l, "=");
    n->annotation = parse_type(p);
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "interface")) {
    n->kind = N_INTERFACE;
    n->text = parse_name(p);
    n->type_parameters = parse_type_parameters(p);
    if (token_take(l, "extends")) {
      n->a = parse_type(p);
      while (token_take(l, ",")) {
        source_error(l->source, n->start, "multiple interface bases are unsupported");
      }
    }
    n->annotation = parse_type(p);
    return n;
  }
  if (token_take(l, "return")) {
    n->kind = N_RETURN;
    if (!token_is(l, ";") && !token_is(l, "}")) {
      n->a = parse_expression(p, 2);
    }
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "throw")) {
    n->kind = N_THROW;
    n->a = parse_expression(p, 2);
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "try")) {
    n->kind = N_TRY;
    n->a = parse_statement(p);
    if (n->a->kind != N_BLOCK) {
      source_error(l->source, n->start, "try requires a block body");
    }
    if (token_take(l, "catch")) {
      if (token_take(l, "(")) {
        n->b = parse_pattern(p);
        token_expect(l, ")");
      }
      n->c = parse_statement(p);
      if (n->c->kind != N_BLOCK) {
        source_error(l->source, n->start, "catch requires a block body");
      }
    }
    if (token_take(l, "finally")) {
      n->d = parse_statement(p);
      if (n->d->kind != N_BLOCK) {
        source_error(l->source, n->start, "finally requires a block body");
      }
    }
    if (!n->c && !n->d) {
      source_error(l->source, n->start, "try requires a catch or finally clause");
    }
    return n;
  }
  if (token_take(l, "if")) {
    n->kind = N_IF;
    token_expect(l, "(");
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    n->b = parse_statement(p);
    if (token_take(l, "else")) {
      n->c = parse_statement(p);
    }
    return n;
  }
  if (token_take(l, "switch")) {
    n->kind = N_SWITCH;
    token_expect(l, "(");
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    n->b = make(p, N_BLOCK);
    token_expect(l, "{");
    Node *tail = NULL;
    int has_default = 0;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated switch");
      }
      if (token_is(l, "case") || token_is(l, "default")) {
        Node *label = make(p, N_CASE);
        if (token_take(l, "case")) {
          label->a = parse_expression(p, 1);
        } else {
          if (has_default) {
            source_error(l->source, label->start, "TS1113: duplicate default clause");
          }
          has_default = 1;
          lex_next(l);
        }
        token_expect(l, ":");
        parse_append(&n->b->items, &tail, label);
      } else {
        if (!tail) {
          source_error(l->source, l->token.start, "expected case or default");
        }
        parse_append(&n->b->items, &tail, parse_statement(p));
      }
    }
    return n;
  }
  if (token_take(l, "do")) {
    n->kind = N_DO;
    n->b = parse_statement(p);
    token_expect(l, "while");
    token_expect(l, "(");
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    token_take(l, ";");
    return n;
  }
  if (token_take(l, "while")) {
    n->kind = N_WHILE;
    token_expect(l, "(");
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    n->b = parse_statement(p);
    return n;
  }
  if (token_take(l, "for")) {
    n->kind = N_FOR;
    token_expect(l, "(");
    if (!token_is(l, ";")) {
      n->a = token_is(l, "let") || token_is(l, "const") || token_is(l, "var")
                 ? variables(p, 0)
                 : parse_expression(p, 1);
    }
    if (token_is(l, "of") || token_is(l, "in")) {
      n->kind = token_is(l, "of") ? N_FOR_OF : N_FOR_IN;
      if (!n->a || n->a->kind != N_VARIABLES || n->a->items->next || n->a->items->b ||
          n->a->items->annotation) {
        source_error(l->source, n->start,
                     "iteration requires a single uninitialized binding");
      }
      lex_next(l);
      n->b = parse_expression(p, 1);
      token_expect(l, ")");
      n->d = parse_statement(p);
      return n;
    }
    token_expect(l, ";");
    if (!token_is(l, ";")) {
      n->b = parse_expression(p, 1);
    }
    token_expect(l, ";");
    if (!token_is(l, ")")) {
      n->c = parse_expression(p, 1);
    }
    token_expect(l, ")");
    n->d = parse_statement(p);
    return n;
  }
  if (token_is(l, "break") || token_is(l, "continue")) {
    n->kind = token_is(l, "break") ? N_BREAK : N_CONTINUE;
    size_t end = l->token.end;
    lex_next(l);
    if (l->token.kind == TOK_NAME &&
        !memchr(l->source->text + end, '\n', l->token.start - end) &&
        !memchr(l->source->text + end, '\r', l->token.start - end)) {
      n->text = parse_name(p);
    }
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "enum")) {
    return parse_enum(p);
  }
  if (type_look.token.kind == TOK_NAME &&
      (token_take(l, "namespace") || token_take(l, "module"))) {
    return parse_namespace(p);
  }
  static const char *const unsupported[] = {"declare", NULL};
  for (size_t i = 0; unsupported[i]; i++) {
    if (token_is(l, unsupported[i])) {
      source_error(l->source, n->start, "unsupported statement '%s'", l->token.text);
    }
  }
  n->kind = N_EXPR;
  n->a = parse_expression(p, 2);
  parse_semicolon(p);
  return n;
}

/* Web module specifiers belong to the document's module map, not the
 * filesystem package resolver. Keep the bindings in the script's closure. */
static Node *web_import(Node *item) {
  Node *call = class_node(item, N_CALL, NULL);
  call->a = class_node(item, N_NAME, "[[ImportSync]]");
  call->items = class_node(item, N_STRING, item->text);
  call->items->text_length = strlen(item->text);
  return call;
}

static void web_module_statement(Node *item) {
  if (item->kind == N_IMPORT) {
    if (!item->items) {
      item->kind = N_EXPR;
      item->a = web_import(item);
    } else {
      item->kind = N_VARIABLES;
      item->flags = F_CONST;
      for (Node *b = item->items; b; b = b->next) {
        b->flags = F_CONST;
        b->b = class_node(b, N_GET, b->text);
        b->b->a = web_import(item);
      }
    }
  } else if (item->kind == N_EXPORT && (item->flags & F_DEFAULT)) {
    Node *assignment = class_node(item, N_BINARY, "=");
    assignment->a = class_node(item, N_GET, "default");
    assignment->a->a = class_node(item, N_NAME, "[[ModuleExports]]");
    assignment->b = item->a;
    item->a = assignment;
    item->kind = N_EXPR;
    item->flags = 0;
  }
}

Node *source_parse(Source *s) {
  Parser p = {.lex = {.source = s}};
  lex_next(&p.lex);
  Node *root = source_node(s, N_BLOCK, 0), *tail = NULL;
  size_t length = strlen(s->path);
  if (length >= 5 && !strcmp(s->path + length - 5, ".json")) {
    /* load_module validates the entire input as JSON before parsing the
     * literal, which lets type inference retain its actual object shape. */
    Node *value = root->items = make(&p, N_EXPORT);
    value->flags = F_DEFAULT | F_EXPORT;
    value->a = parse_expression(&p, 2);
    if (p.lex.token.kind != TOK_END) {
      source_error(s, p.lex.token.start, "invalid JSON module");
    }
    return root;
  }
  while (p.lex.token.kind != TOK_END) {
    parse_append(&root->items, &tail, parse_statement(&p));
  }
  parse_append(&root->items, &tail, p.type_imports);
  if (web_script(s)) {
    Node *body = root;
    root = source_node(s, N_BLOCK, 0);
    root->flags = F_WEB_SCRIPT;
    Node *entry = root->items = source_node(s, N_FUNCTION, 0);
    entry->text = "main";
    entry->flags = F_EXPORT;
    entry->a = body;
    /* Closures retain the realm in which they were defined, even if another
     * document is active when a timer or handler runs. */
    Node *global = class_node(entry, N_NAME, "[[GlobalObject]]");
    Node *binding = class_binding(global, class_node(entry, N_NAME, "[[HostGlobal]]"));
    binding->next = body->items;
    body->items = binding;
    for (Node *item = body->items; item; item = item->next) {
      if (web_script(s) == 2) {
        web_module_statement(item);
      }
      if (item->kind == N_IMPORT || item->kind == N_EXPORT ||
          (item->flags & F_EXPORT)) {
        source_error(s, item->start, "external script modules are unsupported");
      }
    }
  }
  return root;
}
