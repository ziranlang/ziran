#include "parser.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static char *jsx_text(Source *s, size_t from, size_t to) {
  char *out = source_alloc(s->arena, to - from + 1);
  size_t n = 0, at = from;
  int lines = 0;
  while (at < to) {
    size_t start = at;
    while (at < to && s->text[at] != '\n') {
      at++;
    }
    size_t end = at;
    if (lines) {
      while (start < end && isspace((unsigned char)s->text[start])) {
        start++;
      }
    }
    if (at < to) {
      while (end > start && isspace((unsigned char)s->text[end - 1])) {
        end--;
      }
    }
    if (end > start) {
      if (n && lines) {
        out[n++] = ' ';
      }
      for (size_t j = start; j < end; j++) {
        if (s->text[j] != '\r') {
          out[n++] = s->text[j];
        }
      }
    }
    if (at < to) {
      at++;
    }
    lines++;
  }
  return out;
}

static const char *attribute_name(Parser *p) {
  const char *name = parse_name(p);
  int qualified = 0;
  while (token_is(&p->lex, "-") || (!qualified && token_is(&p->lex, ":"))) {
    char separator = token_is(&p->lex, ":") ? ':' : '-';
    if (separator == ':') {
      qualified = 1;
    }
    lex_next(&p->lex);
    const char *part = parse_name(p);
    size_t a = strlen(name), b = strlen(part);
    char *joined = source_alloc(p->lex.source->arena, a + b + 2);
    memcpy(joined, name, a);
    joined[a] = separator;
    memcpy(joined + a + 1, part, b);
    name = joined;
  }
  return name;
}

/* Keep a qualified tag as an ordinary property access so lexical scope,
 * property diagnostics and evaluation work just as in a function call. */
static const char *tag_name(Parser *p, Node *element) {
  Lexer *l = &p->lex;
  size_t start = l->token.start;
  if (token_is(l, ">")) {
    return "";
  }
  const char *name = attribute_name(p);
  if (strchr(name, ':')) {
    return name;
  }
  Node *path = NULL;
  while (token_take(l, ".")) {
    if (element && !path) {
      path = source_node(l->source, N_NAME, start);
      path->text = name;
    }
    const char *part = parse_name(p);
    if (element) {
      Node *get = source_node(l->source, N_GET, start);
      get->a = path;
      get->text = part;
      path = get;
    }
    size_t a = strlen(name), b = strlen(part);
    char *joined = source_alloc(l->source->arena, a + b + 2);
    memcpy(joined, name, a);
    joined[a] = '.';
    memcpy(joined + a + 1, part, b + 1);
    name = joined;
  }
  if (element) {
    element->b = path;
  }
  return name;
}

Node *parse_jsx(Parser *p) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  Node *n = source_node(s, N_JSX, l->token.start);
  token_expect(l, "<");
  n->text = tag_name(p, n);
  Node *tail = NULL;
  while (!token_is(l, ">") && !token_is(l, "/")) {
    if (l->token.kind == TOK_END) {
      source_error(s, n->start, "unterminated JSX element");
    }
    Node *prop = source_node(s, N_PROPERTY, l->token.start);
    if (token_take(l, "{")) {
      token_expect(l, "...");
      prop->text = "";
      prop->flags |= F_SPREAD;
      prop->a = parse_expression(p, 2);
      token_expect(l, "}");
      parse_append(&n->items, &tail, prop);
      continue;
    }
    prop->text = attribute_name(p);
    if (token_take(l, "=")) {
      if (l->token.kind == TOK_STRING) {
        prop->a = source_node(s, N_STRING, l->token.start);
        prop->a->text = l->token.text;
        prop->a->text_length = l->token.text_length;
        lex_next(l);
      } else {
        token_expect(l, "{");
        prop->a = parse_expression(p, 2);
        prop->flags |= F_THUNK;
        token_expect(l, "}");
      }
    } else {
      prop->a = source_node(s, N_BOOL, prop->start);
      prop->a->number = 1;
    }
    parse_append(&n->items, &tail, prop);
  }
  if (token_take(l, "/")) {
    if (!token_is(l, ">")) {
      source_error(s, l->token.start, "expected JSX '/>'");
    }
    l->at = l->token.end;
    return n;
  }
  size_t at = l->token.end;
  Node *children = NULL, *last = NULL;
  for (;;) {
    if (at >= s->length) {
      source_error(s, n->start, "unterminated JSX element %s", n->text);
    }
    if (s->text[at] == '<' && at + 1 < s->length && s->text[at + 1] == '/') {
      l->at = at + 2;
      lex_next(l);
      const char *close = tag_name(p, NULL);
      if (strcmp(close, n->text)) {
        source_error(s, at, "expected closing JSX tag %s", n->text);
      }
      if (!token_is(l, ">")) {
        source_error(s, l->token.start, "expected JSX '>'");
      }
      l->at = l->token.end;
      break;
    }
    if (s->text[at] == '<') {
      l->at = at;
      lex_next(l);
      parse_append(&children, &last, parse_jsx(p));
      at = l->at;
      continue;
    }
    if (s->text[at] == '{') {
      l->at = at + 1;
      lex_next(l);
      if (!token_is(l, "}")) {
        Node *expr = source_node(s, N_JSX_EXPR, at);
        expr->a = parse_expression(p, 2);
        parse_append(&children, &last, expr);
      }
      if (!token_is(l, "}")) {
        source_error(s, l->token.start, "expected JSX '}'");
      }
      at = l->token.end;
      continue;
    }
    size_t start = at;
    while (at < s->length && s->text[at] != '<' && s->text[at] != '{') {
      at++;
    }
    char *text = jsx_text(s, start, at);
    if (*text) {
      Node *part = source_node(s, N_STRING, start);
      part->text = text;
      part->text_length = strlen(text);
      parse_append(&children, &last, part);
    }
  }
  n->a = children;
  return n;
}
