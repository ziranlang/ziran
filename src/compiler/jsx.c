#include "parser.h"
#include "frontend.h"
#include "packages.h"
#include "../ui/html/document.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static Symbol *jsx_export(SourceModule *module, const char *name) {
  Symbol *symbol = module->scope ? frontend_find(module->scope, name, 1) : NULL;
  return symbol && symbol->scope == module->scope && symbol->declaration &&
                 (symbol->declaration->flags & F_EXPORT)
             ? symbol
             : NULL;
}

static const char *jsx_marker(Symbol *symbol) {
  Node *type = symbol ? symbol->declaration->annotation : NULL;
  return type && type->kind == N_TYPE_LITERAL && type->flags == TOK_STRING ? type->text
                                                                           : NULL;
}

static Symbol *preserved_jsx(SourceModule *module) {
  Symbol *symbol = jsx_export(module, "JSXRuntime");
  const char *mode = jsx_marker(symbol);
  return mode && !strcmp(mode, "preserve") ? symbol : NULL;
}

/* Resolve the same event types and element semantics when a component is
 * checked on its own. The project declaration never initializes a renderer. */
static Symbol *project_renderer(Frontend *f) {
  const char *root = package_find_root(&f->arena, f->entry_dir);
  if (!root) {
    return NULL;
  }
  ZxValue jsx = package_map(f->runtime, &f->arena, root, "jsx");
  ZxValue renderer = package_field(f->runtime, jsx, "renderer");
  if (renderer.type == ZX_VOID) {
    return NULL;
  }
  const char *name = package_string(f->runtime, &f->arena, renderer, "jsx.renderer");
  const char *path = package_resolve(f, name, PACKAGE_TYPES);
  SourceModule *module = frontend_load_path(f, path, 0);
  Symbol *symbol = preserved_jsx(module);
  if (!symbol) {
    zx_error("[jsx] renderer %s must export type JSXRuntime = \"preserve\"", name);
  }
  return symbol;
}

/* Without project configuration only value imports can select a renderer.
 * Resolve once for both the checker and lowering, even for a native ZX view. */
Symbol *frontend_jsx_runtime(Frontend *f) {
  if (f->jsx_resolved) {
    return f->jsx_renderer;
  }
  Symbol *configured = project_renderer(f);
  Symbol *renderer = configured;
  for (SourceModule *m = f->modules; m; m = m->next) {
    Symbol *symbol = m->index >= 0 ? preserved_jsx(m) : NULL;
    if (symbol) {
      if (configured && symbol != configured) {
        source_error(&m->source, 0,
                     "renderer conflicts with [jsx] renderer in ziran.toml");
      }
      renderer = symbol;
      if (!configured) {
        break;
      }
    }
  }
  f->jsx_renderer = renderer;
  f->jsx_resolved = 1;
  return renderer;
}

/* A view library that adapts intrinsic form events exports JSXFormEvent. Its
 * adapter delivers that object to onSubmit and to text onChange handlers. */
Symbol *frontend_jsx_form_event(Frontend *f) {
  for (SourceModule *m = f->modules; m; m = m->next) {
    Symbol *symbol = m->index >= 0 ? jsx_export(m, "JSXFormEvent") : NULL;
    if (symbol) {
      return symbol;
    }
  }
  return NULL;
}

/* A text input or textarea, as opposed to a choice or range control. */
int frontend_jsx_text_control(const Node *element) {
  if (!strcmp(element->text, "textarea")) {
    return 1;
  }
  if (strcmp(element->text, "input")) {
    return 0;
  }
  for (const Node *a = element->items; a; a = a->next) {
    if (!(a->flags & F_SPREAD) && !strcmp(a->text, "type") && a->a->kind == N_STRING &&
        (!strcmp(a->a->text, "checkbox") || !strcmp(a->a->text, "radio") ||
         !strcmp(a->a->text, "range"))) {
      return 0;
    }
  }
  return 1;
}

/* A JSX library may expose qualified public types alongside its named imports. */
Symbol *frontend_jsx_alias(Frontend *f, const char *name) {
  const char *dot = strchr(name, '.');
  for (SourceModule *m = f->modules; dot && m; m = m->next) {
    const char *prefix = jsx_marker(jsx_export(m, "JSXNamespace"));
    if (prefix && strlen(prefix) == (size_t)(dot - name) &&
        !strncmp(name, prefix, dot - name)) {
      return jsx_export(m, dot + 1);
    }
  }
  return NULL;
}

/* Decode JSX literals exactly once. Expressions in braces use ordinary JS
 * strings. A trailing semicolon is required even for names like amp. */
static void jsx_literal(Source *source, Node *node, const char *text, size_t length) {
  node->text = text;
  node->text_length = length;
  if (!memchr(text, '&', length)) {
    return;
  }
  // The shortest named reference is four bytes and can emit at most eight.
  if (length > (SIZE_MAX - 1) / 2) {
    source_error(source, node->start, "JSX literal is too long");
  }
  char *out = source_alloc(source->arena, length * 2 + 1);
  size_t n = 0;
  for (size_t i = 0; i < length; i++) {
    if (text[i] == '&') {
      char decoded[8];
      size_t bytes;
      size_t used =
          html_terminated_reference(text + i + 1, length - i - 1, decoded, &bytes);
      if (used) {
        memcpy(out + n, decoded, bytes);
        n += bytes;
        i += used;
        continue;
      }
    }
    out[n++] = text[i];
  }
  out[n] = 0;
  node->text = out;
  node->text_length = n;
}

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
        jsx_literal(s, prop->a, l->token.text, l->token.text_length);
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
      jsx_literal(s, part, text, strlen(text));
      parse_append(&children, &last, part);
    }
  }
  n->a = children;
  return n;
}
