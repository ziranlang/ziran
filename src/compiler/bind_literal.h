/* Constant script sources can be compiled into the enclosing ZX image. No
 * document or runtime compiler is required by a standalone executable. */
#include "parser.h"

static Source *literal_source(Node *at, const char *text, size_t length) {
  Source *s = source_alloc(at->source->arena, sizeof *s);
  *s = (Source){at->source->path, text, length, at->source->arena};
  return s;
}

static Node *literal_parameters(Node *call, Node *body) {
  size_t length = 2;
  for (Node *arg = call->items; arg != body; arg = arg->next) {
    length += arg->text_length + (arg != call->items);
  }
  char *text = source_alloc(call->source->arena, length + 1);
  size_t at = 0;
  text[at++] = '(';
  for (Node *arg = call->items; arg != body; arg = arg->next) {
    if (arg != call->items) {
      text[at++] = ',';
    }
    memcpy(text + at, arg->text, arg->text_length);
    at += arg->text_length;
  }
  text[at++] = ')';
  Parser p = {.lex = {.source = literal_source(call, text, at)}, .dynamic_script = 1};
  lex_next(&p.lex);
  Node *parameters = parse_parameters(&p, 0);
  if (p.lex.token.kind != TOK_END) {
    source_error(call->source, call->start, "invalid Function parameter list");
  }
  for (Node *arg = parameters; arg; arg = arg->next) {
    if (!arg->annotation) {
      arg->annotation = source_node(arg->source, N_TYPE_NAME, arg->start);
      arg->annotation->text = "any";
    }
  }
  return parameters;
}

static int bind_literal_call(Frontend *f, SourceModule *m, Scope *scope, Node *call,
                             int isolated) {
  if (call->a->kind != N_NAME || (m->tree->flags & F_WEB_SCRIPT)) {
    return 0;
  }
  const char *name = call->a->text;
  int evaluate = !strcmp(name, "eval");
  if (!evaluate && strcmp(name, "Function")) {
    return 0;
  }
  Symbol *target = frontend_find(scope, name, 0);
  if (!target || target->builtin != (evaluate ? FRONTEND_WINDOW_MEMBER
                                              : FRONTEND_WINDOW_CONSTRUCTOR)) {
    return 0;
  }
  if (evaluate && ((call->flags & F_CONSTRUCT) || !call->items || call->items->next)) {
    return 0;
  }
  Node *body = NULL;
  for (Node *arg = call->items; arg; arg = arg->next) {
    if (arg->kind != N_STRING) {
      return 0;
    }
    body = arg;
  }
  Source *s =
      literal_source(call, body ? body->text : "", body ? body->text_length : 0);
  Parser p = {.lex = {.source = s}, .dynamic_script = 1};
  lex_next(&p.lex);
  Node *fn = source_node(s, N_FUNCTION, 0);
  fn->a = source_node(s, N_BLOCK, 0);
  Node *tail = NULL;
  while (p.lex.token.kind != TOK_END) {
    Node *item = parse_statement(&p);
    if (item->kind == N_IMPORT || item->kind == N_EXPORT || (item->flags & F_EXPORT) ||
        (evaluate && item->kind == N_RETURN)) {
      source_error(s, item->start, "invalid statement in script");
    }
    parse_append(&fn->a->items, &tail, item);
  }
  if (evaluate) {
    /* Direct eval sees local bindings. Its completion value is the result of
     * the final expression; other statements still execute in order. */
    if (tail && tail->kind == N_EXPR) {
      tail->kind = N_RETURN;
    }
    if (isolated) {
      /* The realm supplies its own global object. The compiler must not
       * capture the lexical environment of the caller of evaluate(). */
      Node *global = fn->items = source_node(s, N_PARAM, 0);
      global->a = source_node(s, N_NAME, 0);
      global->a->text = "globalThis";
      global->annotation = source_node(s, N_TYPE_NAME, 0);
      global->annotation->text = "any";
    }
    fn->flags = F_ARROW;
    call->items = NULL;
    call->a = fn;
    bind_node(f, m, scope, fn);
  } else {
    /* Function creates a global function, never a closure over the caller. */
    fn->flags = F_CONSTRUCT;
    fn->items = literal_parameters(call, body);
    fn->next = call->next;
    *call = *fn;
    bind_node(f, m, f->builtins, call);
  }
  return 1;
}
