/* Constant script sources can be compiled into the enclosing ZX image. No
 * document or runtime compiler is required by a standalone executable. */
#include "parser.h"

static Source *literal_source(Node *at, const char *text, size_t length) {
  Source *s = source_alloc(at->source->arena, sizeof *s);
  *s = (Source){at->source->path, text, length, at->source->arena};
  return s;
}

/* Await and yield are reserved in their respective formal parameters, but
 * functions inside an initializer supply their own grammar context. */
static void check_literal_parameter(Node *n, unsigned flags) {
  if (!n || n->kind == N_FUNCTION) {
    return;
  }
  if (n->kind == N_NAME && n->text &&
      ((flags & F_ASYNC && !strcmp(n->text, "await")) ||
       (flags & F_GENERATOR && !strcmp(n->text, "yield")))) {
    source_error(n->source, n->start, "TS1212: Invalid parameter identifier.");
  }
  check_literal_parameter(n->a, flags);
  check_literal_parameter(n->b, flags);
  check_literal_parameter(n->c, flags);
  for (Node *item = n->items; item; item = item->next) {
    check_literal_parameter(item, flags);
  }
}

static Node *literal_parameters(Node *call, Node *body, unsigned flags) {
  size_t length = 3;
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
  /* A trailing line comment must end before the closing delimiter. */
  text[at++] = '\n';
  text[at++] = ')';
  Parser p = {.lex = {.source = literal_source(call, text, at)},
              .script_literal = 1,
              .function_depth = 1};
  lex_next(&p.lex);
  Node *parameters = parse_parameters(&p, 1);
  if (p.lex.token.kind != TOK_END) {
    source_error(call->source, call->start, "TS1005: Invalid Function parameter list.");
  }
  for (Node *arg = parameters; arg; arg = arg->next) {
    check_literal_parameter(arg, flags);
    if (!arg->annotation) {
      arg->annotation = source_node(arg->source, N_TYPE_NAME, arg->start);
      arg->annotation->text = "any";
    }
  }
  return parameters;
}

/* Parse the entire script before binding it. A syntax error prevents even
 * statements earlier in the string from running. All partial nodes are owned
 * by the source arena and can be discarded together. */
static Node *literal_script(Node *call, Node *body, unsigned flags) {
  Source *s =
      literal_source(call, body ? body->text : "", body ? body->text_length : 0);
  Arena *arena = s->arena;
  jmp_buf syntax;
  jmp_buf *outer = arena->script_syntax;
  if (setjmp(syntax)) {
    arena->script_syntax = outer;
    return NULL;
  }
  arena->script_syntax = &syntax;
  if (flags) {
    Node *parameters = literal_parameters(call, body, flags);
    Node *fn = parse_function_literal(s, parameters, flags);
    arena->script_syntax = outer;
    return fn;
  }
  Parser p = {.lex = {.source = s}, .script_literal = 1};
  lex_next(&p.lex);
  Node *fn = source_node(s, N_FUNCTION, 0);
  fn->a = source_node(s, N_BLOCK, 0);
  Node *tail = NULL;
  while (p.lex.token.kind != TOK_END) {
    Node *item = parse_statement(&p);
    if (item->kind == N_IMPORT || item->kind == N_EXPORT || (item->flags & F_EXPORT) ||
        item->kind == N_RETURN) {
      source_error(s, item->start, "TS1128: Invalid statement in script.");
    }
    parse_append(&fn->a->items, &tail, item);
  }
  arena->script_syntax = outer;
  /* Direct eval sees local bindings. Its completion value is the result of
   * the final expression; other statements still execute in order. */
  if (tail && tail->kind == N_EXPR) {
    tail->kind = N_RETURN;
  }
  return fn;
}

/* Emit an immediate throw at the original call site. Bind the error against
 * the intrinsic scope even if the program shadows the name SyntaxError. */
static void literal_syntax_error(Frontend *f, SourceModule *m, Node *call) {
  Source *s = call->source;
  size_t at = call->start;
  call->flags &= ~F_CONSTRUCT;
  call->items = NULL;
  Node *fn = call->a = source_node(s, N_FUNCTION, at);
  fn->flags = F_ARROW;
  fn->a = source_node(s, N_BLOCK, at);
  Node *fail = fn->a->items = source_node(s, N_THROW, at);
  fail->a = source_node(s, N_CALL, at);
  fail->a->a = source_node(s, N_NAME, at);
  fail->a->a->text = "SyntaxError";
  Node *message = fail->a->items = source_node(s, N_STRING, at);
  message->text = "Invalid script syntax";
  message->text_length = strlen(message->text);
  bind_node(f, m, f->builtins, fn);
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
  Node *fn = literal_script(call, body, evaluate ? 0 : F_CONSTRUCT);
  if (!fn) {
    literal_syntax_error(f, m, call);
    return 1;
  }
  if (evaluate) {
    Source *s = fn->source;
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
    /* The body keeps its script source. Diagnostics about the function value
     * belong to the expression which constructed it in the enclosing file. */
    fn->source = call->source;
    fn->start = call->start;
    fn->end = call->end;
    fn->next = call->next;
    *call = *fn;
    bind_node(f, m, f->builtins, call);
  }
  return 1;
}
