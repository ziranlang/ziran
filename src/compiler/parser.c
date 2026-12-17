#include "parser.h"
#include "frontend.h"
#include <ctype.h>
#include <math.h>
#include <string.h>
#include <strings.h>

static Node *make(Parser *p, int kind) {
  return source_node(p->lex.source, kind, p->lex.token.start);
}

/* A shorthand initializer can be nested several levels inside the target
 * of an assignment or for-of. Only assignment_pattern converts the object's
 * properties into bindings. Reject any that remained ordinary literals. */
typedef struct CoverInitializer {
  Node *object;
  int shorthand_default;
  struct CoverInitializer *next;
} CoverInitializer;

/* Check only source keys. Spreads and dynamic computed names can overwrite
 * fields at run time. Keep embedded NULs in string keys significant. */
static const char *literal_key(Node *prop, char number[48], size_t *length) {
  if (prop->flags & F_SPREAD) {
    return NULL;
  }
  if (!prop->b) {
    *length = strlen(prop->text);
    return prop->text;
  }
  if (prop->b->kind == N_STRING) {
    *length = prop->b->text_length;
    return prop->b->text;
  }
  if (prop->b->kind == N_NUMBER) {
    zx_format_number(prop->b->number, number, 48);
    *length = strlen(number);
    return number;
  }
  return NULL;
}

static void check_literal_keys(Node *object) {
  size_t count = 0, capacity = 16;
  for (Node *p = object->items; p; p = p->next) {
    count++;
  }
  while (capacity < 2 * count) {
    capacity *= 2;
  }
  Node *small[16] = {0};
  Node **keys = capacity == 16
                    ? small
                    : source_alloc(object->source->arena, capacity * sizeof *keys);
  for (Node *prop = object->items; prop; prop = prop->next) {
    char spelling[48];
    size_t length;
    const char *key = literal_key(prop, spelling, &length);
    if (!key) {
      continue;
    }
    size_t hash = 2166136261u;
    for (size_t i = 0; i < length; i++) {
      hash = (hash ^ (unsigned char)key[i]) * 16777619u;
    }
    for (size_t slot = hash & (capacity - 1);; slot = (slot + 1) & (capacity - 1)) {
      Node *prior = keys[slot];
      if (!prior) {
        keys[slot] = prop;
        break;
      }
      char other[48];
      size_t size;
      const char *name = literal_key(prior, other, &size);
      if (!name || size != length || memcmp(key, name, length)) {
        continue;
      }
      if (prior->c && prop->c) {
        break;
      }
      int method = prop->flags & F_METHOD_NAME, previous = prior->flags & F_METHOD_NAME;
      if (!method && !previous) {
        source_diagnostic(prop->source, prop->name_start,
                          "TS1117: An object literal cannot have multiple properties "
                          "with the same name.");
      } else {
        if (method != previous) {
          source_diagnostic(prop->source, prop->name_start,
                            "TS1119: An object literal cannot have property and "
                            "accessor with the same name.");
        }
        if (!prior->c && !prop->c) {
          source_diagnostic(prior->source, prior->name_start,
                            "TS2300: Duplicate identifier '%s'.", key);
          source_diagnostic(prop->source, prop->name_start,
                            "TS2300: Duplicate identifier '%s'.", key);
        }
      }
      break;
    }
  }
}

static void check_initializers(Parser *p, CoverInitializer *outer) {
  while (p->cover_initializers != outer) {
    CoverInitializer *entry = p->cover_initializers;
    p->cover_initializers = entry->next;
    Node *object = entry->object;
    /* Assignment patterns can read a key more than once. */
    if (object->items && object->items->kind == N_BIND) {
      continue;
    }
    if (entry->shorthand_default) {
      if (frontend_javascript_source(object->source)) {
        source_error(
            object->source, object->start,
            "TS1312: shorthand property initializers require an assignment pattern");
      }
      for (Node *prop = object->items; prop; prop = prop->next) {
        Node *value = prop->a;
        if (value && value->kind == N_BINARY && !strcmp(value->text, "=") &&
            (value->a->flags & F_SHORTHAND)) {
          source_diagnostic(object->source, value->name_start,
                            "TS1312: Did you mean to use a ':'? An '=' can only follow "
                            "a property name when the containing object literal is "
                            "part of a destructuring assignment.");
          prop->a = value->b;
        }
      }
    }
    check_literal_keys(object);
  }
}

static int web_script(Source *s);

/* A named expression introduces a private scope. Bind its declaration there
 * so recursive references capture the inner name, even if the enclosing
 * variable is later reassigned. A JavaScript function expression owns an
 * immutable binding of its name, so write lowering can reject strict writes
 * and ignore sloppy ones while a same-name local still shadows normally. */
static Node *scoped_expression(Node *declaration, const char *name) {
  Source *source = declaration->source;
  size_t at = declaration->start;
  Node *call = source_node(source, N_CALL, at);
  if (declaration->kind == N_FUNCTION && declaration->text) {
    call->name_start = declaration->name_start;
  }
  call->a = source_node(source, N_FUNCTION, at);
  call->a->a = source_node(source, N_BLOCK, at);
  if (declaration->kind == N_FUNCTION && declaration->text &&
      frontend_javascript_source(source) && !web_script(source)) {
    Node *vars = source_node(source, N_VARIABLES, at);
    vars->flags = F_CONST;
    Node *binding = vars->items = source_node(source, N_BIND, at);
    binding->flags = F_CONST;
    binding->text = "[[FunctionName]]";
    binding->a = source_node(source, N_NAME, at);
    binding->a->text = name;
    binding->b = declaration;
    call->a->a->items = vars;
    vars->next = source_node(source, N_RETURN, at);
    vars->next->a = source_node(source, N_NAME, at);
    vars->next->a->text = name;
    return call;
  }
  call->a->a->items = declaration;
  while (declaration->next) {
    declaration = declaration->next;
  }
  declaration->next = source_node(source, N_RETURN, at);
  declaration->next->a = source_node(source, N_NAME, at);
  declaration->next->a->text = name;
  return call;
}

#include "parse_generator.h"

/* A 'use strict' directive requires every parameter to be a simple binding. */
static int simple_parameters(Node *params) {
  for (Node *param = params; param; param = param->next) {
    if (param->b || (param->flags & (F_REST | F_PARAMETER_PROPERTY))) {
      return 0;
    }
    if (param->a && param->a->kind != N_NAME) {
      return 0;
    }
  }
  return 1;
}

/* Preserve the directive before generator lowering replaces the body. */
static void check_strict_parameters(Node *function, Node *body) {
  if (body->kind != N_BLOCK) {
    return;
  }
  for (Node *n = body->items; n && n->kind == N_EXPR && n->a && n->a->kind == N_STRING;
       n = n->next) {
    if (n->a->text && !strcmp(n->a->text, "use strict")) {
      if (!frontend_javascript_source(function->source)) {
        for (Node *param = function->items; param; param = param->next) {
          if (param->b || (param->flags & F_REST) || param->a->kind != N_NAME) {
            source_diagnostic(
                param->source, param->start,
                "TS1346: This parameter is not allowed with a 'use strict' directive.");
            source_diagnostic(n->source, n->start,
                              "TS1347: 'use strict' directive cannot be used with "
                              "non-simple parameter list.");
          }
        }
        return;
      }
      function->flags |= F_STRICT_BODY;
      if (!simple_parameters(function->items)) {
        source_error(
            n->source, n->start,
            "TS1192: A directive cannot be used with a non-simple parameter list.");
      }
      break;
    }
  }
}

static Node *function_body(Parser *p, Node *function, int generator, int expression) {
  if (p->class_depth) {
    function->flags |= F_STRICT_BODY;
  }
  /* A function parameter can shadow a class in the outer scope. Keep
   * the value binding visible even inside nested class expressions. */
  Node *outer_classes = p->local_classes;
  for (Node *param = function->items; outer_classes && param; param = param->next) {
    if (!param->a || param->a->kind != N_NAME) {
      continue;
    }
    for (Node *local = outer_classes; local; local = local->next) {
      if (!strcmp(local->text, param->a->text)) {
        Node *shadow = source_node(param->source, N_NAME, param->start);
        shadow->text = local->text;
        shadow->next = p->local_classes;
        p->local_classes = shadow;
        break;
      }
    }
  }
  Node *outer_generator = p->generator;
  int outer_yield_scope = p->yield_scope;
  p->yield_scope = YIELD_BODY;
  int outer_namespace = p->namespace_body;
  int outer_enum = p->enum_initializer;
  if (!(function->flags & F_ARROW)) {
    p->enum_initializer = 0;
  }
  int outer_computed = p->computed_name;
  int outer_async = p->async_body;
  int outer_static = p->static_block;
  unsigned outer_loops = p->loop_depth, outer_switches = p->switch_depth;
  p->async_body = !!(function->flags & F_ASYNC);
  p->generator = generator ? function : NULL;
  p->namespace_body = p->computed_name = 0;
  /* Function bodies reset the static block context, loop stack and
   * statement nesting of the surrounding code. */
  p->static_block = 0;
  p->loop_depth = p->switch_depth = 0;
  p->function_depth++;
  p->jump_depth++;
  p->statement_depth++;
  Node *body;
  Lexer *l = &p->lex;
  if (expression && !frontend_javascript_source(l->source) &&
      (token_is(l, "var") || token_is(l, "const") || token_is(l, "return") ||
       token_is(l, "throw"))) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1005: '{' expected.");
    p->syntax_error = 1;
    body = make(p, N_BLOCK);
    Node *last = NULL;
    while (l->token.kind != TOK_END && !token_take(l, "}")) {
      parse_append(&body->items, &last, parse_statement(p));
    }
    expression = 0;
  } else {
    body = expression ? parse_expression(p, 2) : parse_statement(p);
  }
  p->statement_depth--;
  p->jump_depth--;
  p->function_depth--;
  p->local_classes = outer_classes;
  p->generator = outer_generator;
  p->yield_scope = outer_yield_scope;
  p->async_body = outer_async;
  p->namespace_body = outer_namespace;
  p->enum_initializer = outer_enum;
  p->computed_name = outer_computed;
  p->static_block = outer_static;
  p->loop_depth = outer_loops;
  p->switch_depth = outer_switches;
  if (!expression) {
    check_strict_parameters(function, body);
  }
  return body;
}

static Node *ambient_binding(Node *name, Node *annotation) {
  Node *vars = source_node(name->source, N_VARIABLES, name->start);
  vars->flags = F_AMBIENT | F_CONST;
  Node *binding = vars->items = source_node(name->source, N_BIND, name->start);
  binding->flags = vars->flags;
  binding->a = name;
  binding->annotation = annotation;
  return vars;
}

void signature_parameters(Node *params, int function_type) {
  for (Node *param = params; param; param = param->next) {
    /* Signatures have no function body scope in which to bind parameters. */
    if (param->a->kind == N_NAME) {
      for (Node *prior = params; prior != param; prior = prior->next) {
        if (prior->a->kind == N_NAME && !strcmp(prior->a->text, param->a->text)) {
          source_diagnostic(prior->source, prior->a->start,
                            "TS2300: Duplicate identifier '%s'.", prior->a->text);
          source_diagnostic(param->source, param->a->start,
                            "TS2300: Duplicate identifier '%s'.", param->a->text);
          break;
        }
      }
    }
    if (param->flags & F_PARAMETER_PROPERTY) {
      source_diagnostic(param->source, param->start,
                        "TS2369: A parameter property is only allowed in a constructor "
                        "implementation.");
    }
    if (param->b) {
      source_diagnostic(
          param->source, param->start,
          "TS2371: A parameter initializer is only allowed in an implementation.");
    }
    if (!param->annotation && !param->b) {
      if (param->a->kind != N_NAME) {
        frontend_implicit_bindings(param->a);
      } else if (function_type) {
        /* A parameter named after a type receives a more specific suggestion.
         * Resolve it after local type declarations have been bound. */
        param->flags |= F_SIGNATURE_PARAMETER;
      } else {
        source_diagnostic(param->source, param->start,
                          param->flags & F_REST
                              ? "TS7019: Rest parameter implicitly has an 'any[]' type."
                              : "TS7006: Parameter implicitly has an 'any' type.");
      }
      param->annotation = source_node(param->source, N_TYPE_NAME, param->start);
      param->annotation->text = "any";
    }
  }
}

/* Generator defaults are parsed with yield as a keyword, but cannot
 * suspend. A nested function body gets its own yield scope. */
static Node *function_parameters(Parser *p, Node *fn, int generator) {
  Node *outer = p->generator;
  int scope = p->yield_scope;
  p->generator = generator ? fn : NULL;
  p->yield_scope = YIELD_PARAMETER;
  Node *params = parse_parameters(p, 1);
  p->yield_scope = scope;
  p->generator = outer;
  return params;
}

enum { OPTIONAL_DECLARATION_NAME = 2 };

static Node *function(Parser *p, int declaration, int is_async) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_FUNCTION);
  Node *outer_home = p->home;
  p->home = NULL;
  if (is_async) {
    n->flags |= F_ASYNC;
  }
  token_expect(l, "function");
  if (!frontend_javascript_source(l->source)) {
    n->flags |= F_ORDINARY_FUNCTION;
  }
  size_t generator_start = l->token.start;
  int generator = token_take(l, "*");
  if (!is_async && !generator && frontend_javascript_source(l->source)) {
    n->flags |= F_CONSTRUCT;
  }
  /* Function declarations are never single-statement bodies: the Annex B
   * grammar extension covers plain declarations as sloppy if, while and do
   * bodies and as labelled items in statement-list position only. */
  if (declaration && frontend_javascript_source(l->source) && p->single_statement) {
    int placement = p->single_statement;
    if (is_async || generator || placement == 3 || placement == 5) {
      source_error(l->source, n->start,
                   "TS1179: Function declarations are not allowed here.");
    } else if (p->strict) {
      if (placement == 4) {
        source_error(l->source, n->start, "TS1344: A label is not allowed here.");
      } else {
        source_error(l->source, n->start,
                     "TS1179: Function declarations are not allowed here.");
      }
    }
  }
  size_t name_start = n->start;
  if (l->token.kind == TOK_NAME) {
    parse_binding_name(p);
    name_start = l->token.start;
    n->text = parse_name(p);
  }
  if (declaration == 1 && !n->text && token_is(l, "(") &&
      !frontend_javascript_source(l->source)) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1003: Identifier expected.");
    p->syntax_error = 1;
  }
  if (declaration && !n->text && token_is(l, "=>")) {
    source_syntax_error(l->source, l->token.start, "TS1003: Identifier expected.");
  }
  n->name_start = name_start;
  int outer_this = p->this_type_context;
  p->this_type_context = THIS_TYPE_INVALID;
  n->type_parameters = parse_type_parameters(p);
  n->items = function_parameters(p, n, generator);
  if (token_take(l, ":")) {
    n->annotation = parse_type(p);
    if (!l->token.line_break_before && token_is(l, "is")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1144: '{' or ';' expected.");
      p->syntax_error = 1;
      lex_next(l);
      if (l->token.kind == TOK_NAME) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1434: Unexpected keyword or identifier.");
        parse_type(p);
      }
    }
  }
  if (declaration && n->text && !token_is(l, "{") && !token_is(l, "=>")) {
    p->home = outer_home;
    p->this_type_context = outer_this;
    parse_semicolon(p);
    if (generator) {
      source_diagnostic(
          l->source, generator_start,
          p->ambient
              ? "TS1221: Generators are not allowed in an ambient context."
              : "TS1222: An overload signature cannot be declared as a generator.");
    }
    signature_parameters(n->items, 0);
    if (p->ambient && !n->annotation) {
      source_diagnostic(
          l->source, name_start,
          "TS7010: '%s' lacks a return-type annotation and implicitly has an "
          "'any' return type.",
          n->text);
      /* Keep the ambient function available to later declarations. */
      n->annotation = source_node(n->source, N_TYPE_NAME, name_start);
      n->annotation->text = "any";
    }
    if (p->ambient) {
      Node *name = source_node(n->source, N_NAME, n->start);
      name->text = n->text;
      n->kind = N_TYPE_FUNCTION;
      n->a = n->annotation;
      n->annotation = NULL;
      Node *binding = ambient_binding(name, n);
      /* On bindings F_TEMPLATE marks an ambient function declaration, whose
       * repeated names merge into one overload chain. */
      binding->flags |= F_TEMPLATE;
      binding->items->flags |= F_TEMPLATE;
      return binding;
    }
    /* Keep the signature until the whole statement list is available. Only
     * then can an adjacent declaration be identified as its implementation. */
    Node *signature = source_alloc(l->source->arena, sizeof *signature);
    *signature = *n;
    signature->kind = N_TYPE_FUNCTION;
    signature->a = n->annotation;
    signature->annotation = NULL;
    if (!signature->a) {
      n->flags |= F_OMITTED;
      signature->a = source_node(n->source, N_TYPE_NAME, name_start);
      signature->a->text = "any";
    }
    n->kind = N_EMPTY;
    n->start = name_start;
    n->flags |= F_FUNCTION_SIGNATURE;
    n->annotation = signature;
    n->items = n->type_parameters = NULL;
    return n;
  }
  if (!token_is(l, "{")) {
    source_error(l->source, l->token.start, "TS1144: '{' or ';' expected.");
  }
  if (p->ambient) {
    source_diagnostic(
        l->source, l->token.start,
        "TS1183: An implementation cannot be declared in ambient contexts.");
  }
  Node *outer_constructor = p->constructor;
  p->constructor = !generator && !is_async ? n : NULL;
  n->a = function_body(p, n, generator, 0);
  p->constructor = outer_constructor;
  p->home = outer_home;
  p->this_type_context = outer_this;
  if (n->flags & F_NEW_TARGET) {
    /* The runtime supplies the actual new target in a hidden leading slot,
     * leaving the declared arity and arguments object unchanged. */
    Node *param = source_node(n->source, N_PARAM, n->start);
    param->a = source_node(n->source, N_NAME, n->start);
    param->a->text = "[[NewTarget]]";
    param->annotation = source_node(n->source, N_TYPE_NAME, n->start);
    param->annotation->text = "any";
    param->next = n->items;
    n->items = param;
  }
  if (generator) {
    generator_body(n);
  }
  return !declaration && n->text ? scoped_expression(n, n->text) : n;
}

/* Parentheses in a template, including regexp character classes inside a
 * substitution, do not close an enclosing arrow parameter list. */
static void template_ahead(Lexer *l, unsigned depth) {
  Source *s = l->source;
  if (depth > 512) {
    source_error(s, l->token.start, "template nesting too deep");
  }
  while (l->at < s->length) {
    char c = s->text[l->at++];
    if (c == '`') {
      lex_next(l);
      return;
    }
    if (c == '\\' && l->at < s->length) {
      l->at++;
    } else if (c == '$' && l->at < s->length && s->text[l->at] == '{') {
      l->at++;
      lex_next(l);
      unsigned braces = 1;
      while (l->token.kind != TOK_END) {
        if (token_is(l, "`")) {
          template_ahead(l, depth + 1);
          continue;
        }
        if (token_is(l, "{")) {
          braces++;
        } else if (token_is(l, "}") && !--braces) {
          break;
        }
        lex_next(l);
      }
    }
  }
  source_error(s, s->length, "TS1160: Unterminated template literal.");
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
  int bare_parameters = 1, binding_start = 1;
  do {
    if (depth == 1 && bare_parameters) {
      /* Parenthesized expressions cannot bind a parameter. Keep such a
       * comma expression in the expression grammar, even before an arrow. */
      if (binding_start && token_is(&l, "(")) {
        return 0;
      }
      if (token_is(&l, ",")) {
        binding_start = 1;
      } else if (l.token.kind == TOK_NAME) {
        binding_start = 0;
      } else {
        bare_parameters = 0;
      }
    }
    if (token_is(&l, "`")) {
      template_ahead(&l, 1);
      continue;
    }
    if (token_is(&l, "(")) {
      depth++;
    }
    if (token_is(&l, ")")) {
      depth--;
    }
    lex_next(&l);
  } while (depth && l.token.kind != TOK_END);
  if (first.token.kind == TOK_NAME && !frontend_javascript_source(l.source)) {
    Lexer after = first;
    lex_next(&after);
    if (token_is(&after, ":") && (depth || token_is(&l, ":"))) {
      return 1;
    }
  }
  if (token_is(&l, "=>")) {
    return 1;
  }
  int empty = token_is(&first, ")");
  if (!token_is(&l, ":")) {
    return 0;
  }
  /* The actual parameter and return type grammar is checked by the parser.
     Members of an object type in the return type end with semicolons. */
  unsigned nested = 0;
  while (l.token.kind != TOK_END) {
    int closes = token_is(&l, "}") || token_is(&l, ")") || token_is(&l, "]");
    if (!nested &&
        (closes || token_is(&l, "=>") || token_is(&l, ";") || token_is(&l, "="))) {
      break;
    }
    if (token_is(&l, "{") || token_is(&l, "(") || token_is(&l, "[")) {
      nested++;
    } else if (closes) {
      nested--;
    }
    lex_next(&l);
  }
  return empty || token_is(&l, "=>");
}

static int generic_ahead(Lexer l, int arrow);

static Node *arrow(Parser *p, int single, int is_async) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_FUNCTION);
  n->flags |= F_ARROW;
  if (is_async) {
    n->flags |= F_ASYNC;
  }
  n->type_parameters = parse_type_parameters(p);
  if (single) {
    Node *param = make(p, N_PARAM);
    param->a = parse_pattern(p);
    n->items = param;
  } else {
    n->items = parse_parameters(p, 1);
  }
  size_t colon = l->token.start;
  if (token_take(l, ":")) {
    if (token_is(l, "=>")) {
      source_syntax_diagnostic(l->source, colon, "TS1005: ',' expected.");
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
      p->syntax_error = 1;
    } else {
      n->annotation = parse_type(p);
    }
  }
  if (l->token.line_break_before && token_is(l, "=>") &&
      !frontend_javascript_source(l->source)) {
    source_diagnostic(l->source, l->token.start,
                      "TS1200: Line terminator not permitted before arrow.");
  }
  if (token_is(l, ";") && !frontend_javascript_source(l->source)) {
    parse_expected(p, "=>");
    n->a = make(p, N_BLOCK);
    return n;
  }
  token_expect(l, "=>");
  /* Parentheses are erased from the expression AST. Keep the opening
   * location for contextual return diagnostics, independently of the
   * property name recorded in name_start for object literal members. */
  if (token_is(l, "(")) {
    n->text_length = l->token.start;
  }
  n->a = function_body(p, n, 0, !token_is(l, "{"));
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

static void check_yield_result(Parser *, Node *);

static Node *template(Parser *p, Node *tag) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  size_t opening = l->token.start;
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
      source_error(s, s->length, "TS1160: Unterminated template literal.");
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
      add->flags = F_TEMPLATE;
      add->a = out;
      add->b = part;
      out = add;
    }
    if (s->text[at] == '`') {
      l->at = at + 1;
      if (!tag) {
        /* The lowered concatenation represents the entire literal. */
        out->start = opening;
      }
      out->end = l->at;
      lex_next(l);
      return out;
    }
    l->at = at + 2;
    lex_next(l);
    size_t value_start = l->token.start;
    Node *value = parse_expression(p, 1);
    check_yield_result(p, value);
    if (!token_is(l, "}")) {
      source_syntax_error(s, l->token.start, "TS1005: '}' expected.");
    }
    if (tag) {
      parse_append(&out->items, &args, value);
    } else {
      Node *add = source_node(s, N_BINARY, start);
      add->text = "+";
      add->flags = F_TEMPLATE;
      add->a = out;
      add->b = value;
      add->name_start = value_start;
      out = add;
    }
    start = at = l->token.end;
  }
}

/* Without a declared generator result or a contextual type, a consumed
 * yield has no type for the value supplied by the next call. */
static void check_yield_result(Parser *p, Node *value) {
  if (value && value->kind == N_YIELD && !value->text && p->generator &&
      !p->generator->annotation && !frontend_javascript_source(value->source)) {
    source_diagnostic(value->source, value->start,
                      "TS7057: 'yield' implicitly results in an 'any' type because its "
                      "containing generator lacks a return-type annotation.");
  }
}

/* The state-machine transform splits a generator declaration from its
 * initializer. Check reads of its own binding before that split. */
static int initializer_reads(Node *expr, const char *name, unsigned depth) {
  if (!expr || depth > 512 || expr->kind == N_FUNCTION) {
    return 0;
  }
  if (expr->kind == N_NAME && !strcmp(expr->text, name)) {
    return 1;
  }
  for (Node *part = expr->items; part; part = part->next) {
    if (initializer_reads(part, name, depth + 1)) {
      return 1;
    }
  }
  return initializer_reads(expr->a, name, depth + 1) ||
         initializer_reads(expr->b, name, depth + 1) ||
         initializer_reads(expr->c, name, depth + 1);
}

/* Predefined type identifiers are legal value names. Only the reserved
 * keywords in this list cause a parse error at a type declaration. */
static int predefined_type_name(Lexer *l) {
  static const char *const reserved[] = {
      "any",       "number", "string",  "boolean", "symbol", "bigint", "object",
      "undefined", "never",  "unknown", "void",    "null",   NULL};
  if (frontend_javascript_source(l->source)) {
    return 0;
  }
  for (size_t i = 0; reserved[i]; i++) {
    if (token_is(l, reserved[i])) {
      return 1;
    }
  }
  return 0;
}

static void call_arguments(Parser *, Node *);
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

#include "parse_regexp.h"

/* A slash in an operand position starts a pattern. Leave all infix
 * slashes to the ordinary precedence parser, including division assignment. */
static Node *regexp_literal(Parser *p) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  const char *text = s->text;
  size_t start = l->token.start + 1, i = start;
  int escaped = 0, bracket = 0;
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
    if (c == '/') {
      break;
    }
  }
  if (i == s->length || text[i] != '/' || bracket || escaped) {
    source_error(s, start - 1, "TS1161: Unterminated regular expression literal.");
  }
  Node *n = make(p, N_REGEXP);
  n->text_length = i - start;
  n->text = source_text(s->arena, text + start, i - start);
  start = ++i;
  const char *flags = "dgimsuvy";
  unsigned used = 0;
  int unicode_mode = 0;
  for (; lex_identifier_part(s, i); i++) {
    const char *flag = strchr(flags, text[i]);
    const char *error = NULL;
    if (!flag) {
      error = "TS1499: Unknown regular expression flag.";
    } else if (used & (1u << (flag - flags))) {
      error = "TS1500: Duplicate regular expression flag.";
    } else {
      used |= 1u << (flag - flags);
      if ((text[i] == 'u' || text[i] == 'v') && ++unicode_mode > 1) {
        error = "TS1502: Regular expression flags u and v are mutually exclusive.";
      }
    }
    if (error) {
      if (frontend_javascript_source(s)) {
        source_error(s, i, "%s", error);
      }
      /* Invalid flags do not change the type or end of the literal. */
      source_diagnostic(s, i, "%s", error);
      while (i + 1 < s->length && ((unsigned char)text[i + 1] & 0xc0) == 0x80) {
        i++;
      }
    }
  }
  n->a = source_node(s, N_STRING, start);
  n->a->text = source_text(s->arena, text + start, i - start);
  n->a->text_length = i - start;
  regexp_validate(n);
  n->end = l->at = i;
  lex_next(l);
  return n;
}

/* A literal accessor is enumerable and configurable. Use the same descriptor
 * operations as classes, leaving evaluation of each key in source order. */
static Node *object_call(Node *at, const char *method, Node *argument) {
  Node *call = class_node(at, N_CALL, NULL);
  call->a = class_node(at, N_GET, method);
  call->a->a = class_node(at, N_NAME, "Object");
  call->items = argument;
  return call;
}

static void descriptor_flag(Node *descriptor, const char *name) {
  Node *flag = class_node(descriptor, N_PROPERTY, name);
  flag->a = class_node(descriptor, N_BOOL, NULL);
  flag->a->number = 1;
  flag->next = descriptor->items;
  descriptor->items = flag;
}

/* Data properties remain writable when the literal also has accessors. */
static void literal_field(Node *field, Node *value) {
  const char *primitive = value->kind == N_NUMBER   ? "number"
                          : value->kind == N_STRING ? "string"
                          : value->kind == N_BOOL   ? "boolean"
                                                    : NULL;
  field->b = value;
  if (primitive) {
    field->annotation = class_node(value, N_TYPE_NAME, primitive);
  }
}

/* An arrow uses the surrounding method's receiver. An inner ordinary
 * function instead owns its own this binding. */
static int literal_uses_receiver(Node *n, unsigned depth) {
  if (!n || depth > 512 || (n->kind == N_FUNCTION && !(n->flags & F_ARROW))) {
    return 0;
  }
  if (n->kind == N_NAME && n->text && !strcmp(n->text, "this")) {
    return 1;
  }
  for (Node *item = n->items; item; item = item->next) {
    if (literal_uses_receiver(item, depth + 1)) {
      return 1;
    }
  }
  return literal_uses_receiver(n->a, depth + 1) ||
         literal_uses_receiver(n->b, depth + 1) ||
         literal_uses_receiver(n->c, depth + 1) ||
         literal_uses_receiver(n->d, depth + 1);
}

/* Ordinary functions assigned to a property and concise methods both
 * receive the object at invocation. Only a method that uses this needs
 * the implicit parameter, except for computed and JavaScript methods. */
static void literal_method_receiver(Node *object, Node *prop, Node *home,
                                    Node **receiver) {
  Node *method = prop->a;
  if (!method || method->kind != N_FUNCTION || prop->c ||
      (method->flags & (F_ARROW | F_NEW_TARGET)) ||
      !(prop->flags & F_METHOD_NAME || method->flags & F_ORDINARY_FUNCTION)) {
    return;
  }
  Node *first = method->items ? method->items->a : NULL;
  if (first && first->kind == N_NAME && first->text && !strcmp(first->text, "this")) {
    return;
  }
  int dynamic = frontend_javascript_source(object->source) || home->text;
  if (!dynamic && !prop->b && !literal_uses_receiver(method->a, 0)) {
    return;
  }
  Node *self = class_node(prop, N_PARAM, NULL);
  self->a = class_node(prop, N_NAME, "this");
  if (dynamic) {
    self->annotation = class_node(prop, N_TYPE_NAME, "any");
  } else {
    /* Fill in the complete literal, including data fields declared later. */
    if (!*receiver) {
      *receiver = class_node(object, N_TYPE_OBJECT, NULL);
    }
    self->annotation = *receiver;
    self->start = method->start;
  }
  self->next = method->items;
  method->items = self;
}

static void literal_receiver_fields(Node *receiver, Node *object, Node *prototype) {
  Node *last_field = NULL;
  for (Node *prop = object->items; prop; prop = prop->next) {
    if (prop != prototype && !prop->c && !(prop->flags & F_SPREAD) &&
        (!prop->b || prop->b->kind == N_STRING)) {
      Node *field = class_node(prop, N_PROPERTY, prop->text);
      literal_field(field, prop->a);
      parse_append(&receiver->items, &last_field, field);
    }
  }
}

/* Dynamic computed names are evaluated independently. Only statically
 * identical keys supply a getter's contextual type to a setter. */
static int literal_accessor_pair(Node *a, Node *b) {
  if ((!a || a->kind == N_STRING) && (!b || b->kind == N_STRING)) {
    return 1;
  }
  if (!a || !b || a->kind != b->kind) {
    return 0;
  }
  if (a->kind == N_NUMBER) {
    return a->number == b->number;
  }
  return a->kind == N_GET && a->a->kind == N_NAME && b->a->kind == N_NAME &&
         !strcmp(a->a->text, "Symbol") && !strcmp(b->a->text, "Symbol") &&
         !strcmp(a->text, b->text);
}

static Node *literal_accessors(Node *object, Node *prototype) {
  Node *shape = class_node(object, N_TYPE_OBJECT, NULL), *last = NULL;
  Node *result = object, **end = &object->items;
  Node *receiver = class_node(object, N_TYPE_OBJECT, NULL);
  literal_receiver_fields(receiver, object, prototype);
  int explicit_shape = 1;
  while (*end) {
    Node *prop = *end;
    if (prop == prototype) {
      /* Keep the prototype setter between the preceding and following
       * property definitions, including computed keys and accessors. */
      *end = prop->next;
      Node *set = class_node(prop, N_OBJECT, NULL);
      set->a = result;
      set->b = prop->a;
      result = set;
      explicit_shape = 0;
      continue;
    }
    Node *descriptor = prop->c;
    if ((prop->flags & F_SPREAD) || (prop->b && prop->b->kind != N_STRING)) {
      explicit_shape = 0;
    } else {
      Node *member = NULL;
      if (descriptor) {
        for (Node *other = shape->items; other; other = other->next) {
          if (other->c && !strcmp(other->text, prop->text)) {
            member = other;
            break;
          }
        }
      }
      if (!member) {
        member = class_node(prop, N_PROPERTY, prop->text);
        member->c = descriptor;
        parse_append(&shape->items, &last, member);
      }
      if (!descriptor) {
        literal_field(member, prop->a);
      } else if (!strcmp(descriptor->text, "get")) {
        member->b = prop->a;
        if (!member->annotation) {
          member->flags |= F_READONLY;
        }
      } else {
        member->annotation = prop->a->items ? prop->a->items->annotation : NULL;
        member->flags &= ~F_READONLY;
      }
    }
    if (descriptor) {
      Node *self = class_node(prop, N_PARAM, NULL);
      self->a = class_node(prop, N_NAME, "this");
      self->annotation = receiver;
      self->next = prop->a->items;
      prop->a->items = self;
    }
    if (!descriptor && result == object) {
      end = &prop->next;
      continue;
    }
    *end = prop->next;
    prop->next = NULL;
    if (prop->flags & F_SPREAD) {
      Node *spread = class_node(prop, N_OBJECT, NULL);
      spread->items = prop;
      result->next = object_call(prop, "getOwnPropertyDescriptors", spread);
      result = object_call(prop, "defineProperties", result);
      continue;
    }
    Node *key = prop->b;
    if (!key) {
      key = class_node(prop, N_STRING, prop->text);
      key->text_length = strlen(prop->text);
    }
    if (!descriptor) {
      descriptor = class_node(prop, N_OBJECT, "value");
      descriptor_flag(descriptor, "writable");
    }
    Node *entry = class_node(prop, N_PROPERTY, descriptor->text);
    entry->a = prop->a;
    entry->next = descriptor->items;
    descriptor->items = entry;
    descriptor_flag(descriptor, "enumerable");
    descriptor_flag(descriptor, "configurable");
    result->next = key;
    key->next = descriptor;
    result = object_call(prop, "defineProperty", result);
    result->name_start = prop->name_start;
    result->flags |= F_LITERAL_DESCRIPTOR | (prop->flags & F_METHOD_NAME);
  }
  if (!explicit_shape) {
    return result;
  }
  Node *typed = class_node(object, N_CAST, "as");
  typed->annotation = shape;
  typed->a = result;
  return typed;
}

/* Leave computed specifiers and import options to JavaScript expression
 * parsing, where evaluating either argument may have side effects. */
static int literal_import(Parser *p) {
  Lexer look = p->lex;
  if (!token_take(&look, "import") || !token_take(&look, "(") ||
      look.token.kind != TOK_STRING) {
    return 0;
  }
  /* A data URL is a host module request, even when its entire specifier is
   * known at compile time. Keep import.meta and namespace caching with the
   * document loader just as for a computed URL. */
  if (!strncasecmp(look.token.text, "data:", 5)) {
    return 0;
  }
  /* An empty specifier names no module. JavaScript reports that through the
   * promise when the import runs. */
  if (!look.token.text_length && frontend_javascript_source(look.source)) {
    return 0;
  }
  const char *name = look.token.text;
  size_t start = look.token.start;
  lex_next(&look);
  if (!p->website && frontend_javascript_source(look.source) &&
      frontend_relative_script(name) &&
      (token_is(&look, ")") || token_is(&look, ","))) {
    /* Record the dependency before a generator can spill the specifier.
     * Leave both operands in the call for normal JavaScript evaluation. */
    Node *request = source_node(look.source, N_IMPORT, start);
    request->text = name;
    request->flags = F_ASYNC;
    request->next = p->synthetic_imports;
    p->synthetic_imports = request;
    return 0;
  }
  return token_is(&look, ")");
}

static int source_import(Lexer look) {
  return token_take(&look, "import") && token_take(&look, ".") &&
         token_take(&look, "source") && token_is(&look, "(");
}

/* import.source(specifier) asks for a module's source representation, which a
 * JavaScript module does not have. The specifier is evaluated and converted
 * to a string first, then the promise rejects. */
static Node *source_phase_import(Parser *p, Node *n) {
  Lexer *l = &p->lex;
  lex_next(l);
  lex_next(l);
  lex_next(l);
  token_expect(l, "(");
  if (token_is(l, "...")) {
    source_error(l->source, l->token.start, "TS1135: argument expression expected");
  }
  n->kind = N_CALL;
  n->items = parse_expression(p, 2);
  if (token_is(l, ",")) {
    lex_next(l);
  }
  token_expect(l, ")");
  Node *fn = n->a = class_node(n, N_FUNCTION, NULL);
  fn->flags = F_ARROW | F_ASYNC;
  fn->items = class_node(n, N_PARAM, NULL);
  fn->items->a = class_node(n, N_NAME, "[[Specifier]]");
  fn->a = class_node(n, N_BLOCK, NULL);
  Node *convert = fn->a->items = class_node(n, N_EXPR, NULL);
  convert->a = class_node(n, N_CALL, NULL);
  convert->a->a = class_node(n, N_GET, "concat");
  convert->a->a->a = class_node(n, N_STRING, "");
  convert->a->items = class_node(n, N_NAME, "[[Specifier]]");
  Node *fail = convert->next = class_node(n, N_THROW, NULL);
  fail->a = class_node(n, N_CALL, NULL);
  fail->a->a = class_node(n, N_NAME, "SyntaxError");
  Node *message = fail->a->items =
      class_node(n, N_STRING, "module has no source representation");
  message->text_length = strlen(message->text);
  return n;
}

static Node *element_index(Parser *p) {
  Lexer *l = &p->lex;
  if (token_is(l, "]")) {
    source_error(l->source, l->token.start,
                 "TS1011: An element access expression should take an argument.");
  }
  Node *index = parse_expression(p, 1);
  token_expect(l, "]");
  return index;
}

/* Calls, optional calls and constructors share the same list grammar. A
 * missing argument can be followed by another argument or by a statement
 * belonging to the enclosing block. Leave statement boundaries unconsumed. */
static void call_arguments(Parser *p, Node *call) {
  Lexer *l = &p->lex;
  Node *tail = NULL;
  while (!token_take(l, ")")) {
    if (l->token.kind == TOK_END || token_is(l, ";") || token_is(l, "}")) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ')' expected.");
      p->syntax_error = 1;
      return;
    }
    if (token_is(l, ",") || token_is(l, "return") || token_is(l, "throw") ||
        token_is(l, "break") || token_is(l, "continue")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1135: Argument expression expected.");
      p->syntax_error = 1;
      if (token_take(l, ",")) {
        continue;
      }
      return;
    }
    parse_append(&call->items, &tail, parse_expression(p, 2));
    if (token_is(l, ":") && !frontend_javascript_source(l->source)) {
      parse_expected(p, ",");
      lex_next(l);
      continue;
    }
    if (!token_is(l, ")") && l->token.kind != TOK_END && !token_is(l, ";") &&
        !token_is(l, "}")) {
      token_expect(l, ",");
    }
  }
}

static Node *primary(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_NAME);
  if (!frontend_javascript_source(l->source) &&
      (token_is(l, ";") || token_is(l, "finally") || token_is(l, "catch") ||
       l->token.kind == TOK_END ||
       (p->switch_depth && (token_is(l, "case") || token_is(l, "default"))))) {
    /* Preserve the delimiter for its enclosing production. A missing operand
     * must not hide syntax errors in the following declaration. */
    source_syntax_diagnostic(l->source, l->token.start, "TS1109: Expression expected.");
    p->syntax_error = 1;
    p->missing_expression = l->token.start + 1;
    n->kind = N_EMPTY;
    return n;
  }
  if (token_is(l, "/") || token_is(l, "/=")) {
    return regexp_literal(p);
  }
  /* A literal script or constructed function never inherits the enclosing
   * module goal. Recognize the meta-property only in expression position. */
  if (p->script_literal && token_is(l, "import")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_take(&look, ".") && token_is(&look, "meta")) {
      source_error(l->source, n->start, "TS1343: import.meta requires a module.");
    }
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
  if (token_is(l, "import") && !web_script(l->source) &&
      frontend_javascript_source(l->source) && source_import(*l)) {
    return source_phase_import(p, n);
  }
  if (token_is(l, "import") && !web_script(l->source) && literal_import(p)) {
    lex_next(l);
    token_expect(l, "(");
    Node *request = class_node(n, N_IMPORT, parse_name(p));
    token_expect(l, ")");
    request->flags = F_ASYNC;
    Node *binding = request->items = class_node(n, N_BIND, "*");
    binding->a = class_node(n, N_NAME, NULL);
    binding->b = class_node(n, N_OBJECT, NULL);
    request->next = p->synthetic_imports;
    p->synthetic_imports = request;
    /* Resolve and type the namespace through the ordinary module graph. The
       async closure evaluates the dependency when the expression executes. */
    n->kind = N_CALL;
    Node *fn = n->a = class_node(n, N_FUNCTION, NULL);
    fn->flags = F_ARROW | F_ASYNC;
    fn->a = binding->b;
    return n;
  }
  if (token_is(l, "@") && !frontend_javascript_source(l->source)) {
    ClassDecorator *list = class_decorators(p, NULL, NULL);
    if (!token_is(l, "class")) {
      source_syntax_diagnostic(l->source, l->previous_end,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
      if (token_is(l, "function")) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
        Lexer look = *l;
        lex_next(&look);
        if (token_is(&look, "(")) {
          source_syntax_diagnostic(l->source, look.token.start,
                                   "TS1003: Identifier expected.");
        }
        return function(p, 0, 0);
      }
      if (token_is(l, "=>")) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
        lex_next(l);
        return parse_expression(p, 2);
      }
      return list->at;
    }
    return decorated_class(p, list, 1, 0, 0);
  }
  if (token_is(l, "class") ||
      (token_is(l, "@") && frontend_javascript_source(l->source) &&
       !web_script(l->source))) {
    return parse_class(p, 0, 0);
  }
  if (token_is(l, "new")) {
    if (l->token.escaped) {
      source_error(l->source, l->token.start,
                   "TS1260: Keywords cannot contain escape characters.");
    }
    lex_next(l);
    if (token_take(l, ".")) {
      token_expect(l, "target");
      if (!p->constructor && p->home && frontend_javascript_source(l->source)) {
        n->kind = N_UNDEFINED;
        return n;
      }
      if (!p->constructor) {
        if (frontend_javascript_source(l->source)) {
          source_error(l->source, n->start,
                       "TS17013: new.target requires a constructor");
        }
        source_diagnostic(
            l->source, n->start,
            "TS17013: new.target requires a function or constructor body.");
        /* Keep the original error from cascading into computed names. */
        n->kind = N_CAST;
        n->text = "as";
        n->a = class_node(n, N_UNDEFINED, NULL);
        n->annotation = class_node(n, N_TYPE_NAME, "any");
        return n;
      }
      p->constructor->flags |= F_NEW_TARGET;
      n->text = "[[NewTarget]]";
      return n;
    }
    n->kind = N_CALL;
    n->flags |= F_CONSTRUCT;
    n->name_start = l->token.start;
    if (token_is(l, "<") && !frontend_javascript_source(l->source)) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
    }
    /* Parse literal targets as values. They still evaluate their arguments
     * before construction reports a TypeError. */
    if (l->token.kind != TOK_NAME || token_is(l, "new") || token_is(l, "function") ||
        token_is(l, "class") || token_is(l, "true") || token_is(l, "false") ||
        token_is(l, "null") || token_is(l, "undefined")) {
      if (++p->depth > 512) {
        source_error(l->source, l->token.start, "expression nesting too deep");
      }
      n->a = primary(p);
      p->depth--;
    } else {
      n->a = make(p, N_NAME);
      n->a->text = parse_name(p);
    }
    while (token_is(l, ".") || token_is(l, "[") || token_is(l, "`")) {
      if (token_take(l, "[")) {
        Node *member = source_node(l->source, N_INDEX, n->a->start);
        member->a = n->a;
        member->b = element_index(p);
        n->a = member;
        continue;
      }
      if (token_is(l, "`")) {
        n->a = template(p, n->a);
        continue;
      }
      lex_next(l);
      if (token_is(l, "#")) {
        size_t hash_at = l->token.start;
        token_take(l, "#");
        const char *name = private_identifier(p, hash_at);
        if (name) {
          n->a = private_use(p, name, n->a, 0, hash_at);
        }
        continue;
      }
      Node *member = source_node(l->source, N_GET, n->a->start);
      member->a = n->a;
      member->name_start = l->token.start;
      member->text = parse_name(p);
      n->a = member;
    }
    if (token_is(l, "<") && generic_ahead(*l, -1)) {
      lex_next(l);
      Node *tail = NULL;
      do {
        parse_append(&n->a->annotation, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
    }
    if (token_take(l, "(")) {
      call_arguments(p, n);
    }
    return n;
  }
  if (token_is(l, "async") && !l->token.escaped) {
    Lexer look = *l;
    lex_next(&look);
    if (!look.token.line_break_before && token_is(&look, "function")) {
      lex_next(l);
      return function(p, 0, 1);
    }
    int is_arrow = 0, single = 0;
    if (!look.token.line_break_before && look.token.kind == TOK_NAME) {
      Lexer after = look;
      lex_next(&after);
      is_arrow = !after.token.line_break_before && token_is(&after, "=>");
      single = 1;
    } else if (!look.token.line_break_before && token_is(&look, "(")) {
      is_arrow = arrow_ahead(look);
    } else if (token_is(&look, "<") && !look.token.line_break_before) {
      is_arrow = generic_ahead(look, 1);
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
    if (generic_ahead(*l, 1)) {
      return arrow(p, 0, 0);
    }
    size_t length = strlen(l->source->path);
    if (length >= 3 && !strcmp(l->source->path + length - 3, ".ts")) {
      lex_next(l);
      n->kind = N_CAST;
      n->flags |= F_ASSERTS;
      n->text = "as";
      n->annotation = parse_assertion_type(p);
      if (!token_take(l, ">")) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: '>' expected.");
        p->syntax_error = 1;
      }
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
      if (p->static_block && !frontend_javascript_source(l->source)) {
        Lexer look = *l;
        lex_next(&look);
        if (token_take(&look, "await") && token_is(&look, ")")) {
          source_syntax_diagnostic(l->source, look.token.start,
                                   "TS1109: Expression expected.");
          lex_next(&look);
          source_syntax_diagnostic(l->source, look.token.start,
                                   "TS1005: ';' expected.");
          p->syntax_error = 1;
        }
      }
      return arrow(p, 0, 0);
    }
    lex_next(l);
    size_t inner = l->token.start;
    n = parse_expression(p, 1);
    if (n->kind == N_BINARY && n->a->kind == N_FUNCTION && (n->a->flags & F_ARROW) &&
        n->a->a->kind == N_BLOCK && n->a->start == inner &&
        parse_precedence(n->text) > 2 && p->syntax_error && token_is(l, ")")) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
    }
    token_expect(l, ")");
    /* Explicit grouping exempts an operand from the ?? and ** checks. */
    if (n->kind == N_BINARY || n->kind == N_UNARY || n->kind == N_POSTFIX ||
        n->kind == N_AWAIT || n->kind == N_CAST) {
      n->flags |= F_ARROW;
    }
    return n;
  }
  if (token_take(l, "[")) {
    n->kind = N_ARRAY;
    Node *tail = NULL;
    while (!token_take(l, "]")) {
      if (token_is(l, ")") && !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1137: Expression or comma expected.");
        p->syntax_error = 1;
        break;
      }
      if (token_is(l, "}") || l->token.kind == TOK_END) {
        source_syntax_error(l->source, l->token.start,
                            "TS1137: Expression or comma expected.");
      }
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
      if (token_is(l, ";") && !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ']' expected.");
        p->syntax_error = 1;
        break;
      }
      if (!token_is(l, "]")) {
        token_expect(l, ",");
      }
    }
    return n;
  }
  if (token_take(l, "{")) {
    n->kind = N_OBJECT;
    Node *tail = NULL;
    Node *prototype = NULL, *duplicate = NULL, *home = class_node(n, N_NAME, NULL);
    home->flags |= F_METHOD_NAME;
    Node *literal_receiver = NULL;
    int accessors = 0, shorthand_default = 0;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END && !frontend_javascript_source(l->source)) {
        source_syntax_error(l->source, l->token.start, "TS1005: '}' expected.");
      }
      /* An unbracketed template cannot begin a property. Close the
       * malformed literal here so the expression parser scans the whole
       * template, including its substitutions, before resynchronizing. */
      if (token_is(l, "`") && !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1136: Property assignment expected.");
        p->syntax_error = 1;
        break;
      }
      if (token_is(l, "...")) {
        Node *prop = make(p, N_PROPERTY);
        lex_next(l);
        prop->text = "";
        prop->flags |= F_SPREAD;
        prop->name_start = l->token.start;
        prop->a = parse_expression(p, 2);
        parse_append(&n->items, &tail, prop);
        if (!token_is(l, "}")) {
          token_expect(l, ",");
        }
        continue;
      }
      int typed = !frontend_javascript_source(l->source);
      if (typed) {
        const char *modifier = l->token.text;
        size_t at = l->token.start;
        if (member_prefix(l, "public") || member_prefix(l, "private") ||
            member_prefix(l, "protected") || member_prefix(l, "readonly")) {
          source_diagnostic(l->source, at, "TS1042: '%s' modifier cannot be used here.",
                            modifier);
        }
      }
      Node *prop = make(p, N_PROPERTY);
      int async_method = member_prefix(l, "async");
      int generator = token_take(l, "*");
      const char *accessor = generator || async_method ? NULL
                             : member_prefix(l, "get") ? "get"
                             : member_prefix(l, "set") ? "set"
                                                       : NULL;
      size_t property_start = l->token.start;
      prop->name_start = property_start;
      int shorthand = l->token.kind == TOK_NAME && !parse_keyword(l);
      if (token_take(l, "[")) {
        prop->b = parse_expression(p, typed ? 1 : 2);
        prop->end = l->token.start;
        if (typed && token_is(l, ":")) {
          /* An object literal cannot contain an index signature. Leave the
           * colon to introduce the property value after the missing ']'. */
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: ']' expected.");
          p->syntax_error = 1;
        } else {
          token_expect(l, "]");
        }
        if (generator || token_is(l, ":")) {
          check_yield_result(p, prop->b);
        }
        prop->text = prop->b->kind == N_STRING ? prop->b->text : "";
      } else {
        Token key = l->token;
        prop->text = parse_property_name(p);
        /* Static names use NUL-terminated spelling. Route embedded NULs
         * through the length-aware string constant path instead. */
        if (key.kind == TOK_STRING && memchr(key.text, 0, key.text_length)) {
          prop->b = class_node(prop, N_STRING, key.text);
          prop->b->text_length = key.text_length;
        }
      }
      if (typed && token_is(l, "?")) {
        source_diagnostic(l->source, l->token.start,
                          "TS1162: An object member cannot be declared optional.");
        lex_next(l);
      }
      if ((generator || accessor || async_method) && !token_is(l, "(") &&
          !token_is(l, "<")) {
        if (typed && (token_is(l, ",") || token_is(l, "}"))) {
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: '(' expected.");
          p->syntax_error = 1;
          token_take(l, ",");
          continue;
        }
        source_syntax_error(l->source, l->token.start, "TS1005: '(' expected.");
      }
      if (token_take(l, ":")) {
        if (!prop->b && !strcmp(prop->text, "__proto__") &&
            frontend_javascript_source(l->source)) {
          if (prototype) {
            duplicate = prop;
          }
          prototype = prop;
        }
        if (typed && (token_is(l, "return") || token_is(l, "break") ||
                      token_is(l, "continue") || token_is(l, "throw"))) {
          /* The next keyword can start a property after the missing value. */
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1109: Expression expected.");
          p->syntax_error = 1;
          continue;
        }
        prop->a = parse_expression(p, 2);
        if (prop->a->kind == N_FUNCTION && !prop->a->text) {
          prop->a->name_start = prop->start;
        }
      } else if (token_is(l, "(") || token_is(l, "<")) {
        Node *method = make(p, N_FUNCTION);
        method->name_start = prop->start;
        if (async_method) {
          method->flags |= F_ASYNC;
        }
        Node *outer_home = p->home, *outer_constructor = p->constructor;
        p->home = home;
        int outer_this = p->this_type_context;
        p->this_type_context = THIS_TYPE_INVALID;
        p->constructor = NULL;
        method->type_parameters = parse_type_parameters(p);
        method->items = function_parameters(p, method, generator);
        if (token_take(l, ":")) {
          method->annotation = parse_type(p);
        }
        if (typed && !token_is(l, "{")) {
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: '{' expected.");
          p->syntax_error = 1;
          if (token_take(l, "?") && token_is(l, ":")) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1136: Property assignment expected.");
            lex_next(l);
            parse_expression(p, 2);
            if (token_is(l, "}")) {
              source_syntax_diagnostic(l->source, l->token.start,
                                       "TS1005: ',' expected.");
            }
          }
          method->a = make(p, N_BLOCK);
        } else {
          method->a = function_body(p, method, generator, 0);
        }
        p->home = outer_home;
        p->this_type_context = outer_this;
        p->constructor = outer_constructor;
        if (method->a->kind != N_BLOCK) {
          source_error(l->source, method->start, "expected a method body");
        }
        if (generator) {
          generator_body(method);
        }
        prop->flags |= F_METHOD_NAME;
        if (accessor) {
          int setter = !strcmp(accessor, "set");
          parse_check_accessor(method, property_start, setter);
          if (setter) {
            method->annotation = NULL;
          }
          if (!frontend_javascript_source(l->source) && !setter) {
            method->flags |= F_GETTER;
            method->name_start = property_start;
          }
          prop->c = class_node(prop, N_OBJECT, accessor);
          accessors = 1;
        }
        prop->a = method;
      } else {
        if (prop->b || (typed && !shorthand)) {
          if (typed && (token_is(l, ";") || token_is(l, ",") || token_is(l, "}") ||
                        l->token.kind == TOK_NAME)) {
            source_syntax_diagnostic(l->source, l->token.start,
                                     "TS1005: ':' expected.");
            p->syntax_error = 1;
            if (!token_take(l, ",")) {
              token_take(l, ";");
            }
            continue;
          }
          source_syntax_error(l->source, typed ? l->token.start : prop->start,
                              "TS1005: ':' expected.");
        }
        if (frontend_javascript_source(l->source) && p->strict) {
          static const char *const restricted[] = {"implements", "interface", "package",
                                                   "private",    "protected", "public",
                                                   "static",     NULL};
          for (size_t i = 0; restricted[i]; i++) {
            if (!strcmp(prop->text, restricted[i])) {
              source_error(
                  l->source, prop->start,
                  "TS1212: Identifier expected. '%s' is a reserved word in strict "
                  "mode.",
                  prop->text);
            }
          }
        }
        if (typed && p->static_block && !strcmp(prop->text, "await")) {
          parse_expected(p, ":");
        }
        if (frontend_javascript_source(l->source) &&
            (p->module || p->async_body || p->static_block) &&
            !strcmp(prop->text, "await")) {
          source_error(l->source, prop->start,
                       "TS1193: 'await' is not allowed as a shorthand property here.");
        }
        prop->a = source_node(l->source, N_NAME, prop->start);
        prop->a->text = prop->text;
        prop->a->flags |= F_SHORTHAND;
        if (token_take(l, "=")) {
          Node *assignment = class_node(prop, N_BINARY, "=");
          assignment->name_start = l->previous_end - 1;
          assignment->a = prop->a;
          assignment->b = parse_expression(p, 2);
          prop->a = assignment;
          shorthand_default = 1;
        }
      }
      literal_method_receiver(n, prop, home, &literal_receiver);
      parse_append(&n->items, &tail, prop);
      if (typed && (token_is(l, ".") || token_is(l, "{"))) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
        p->syntax_error = 1;
        if (token_is(l, "{")) {
          break;
        }
        lex_next(l);
        continue;
      }
      if (typed && (token_is(l, ";") || token_is(l, "]"))) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
        p->syntax_error = 1;
        lex_next(l);
        if (token_is(l, ":")) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1136: Property assignment expected.");
          lex_next(l);
        }
        continue;
      }
      if (!token_is(l, "}")) {
        if (typed && (l->token.kind == TOK_NAME || l->token.kind == TOK_STRING ||
                      l->token.kind == TOK_NUMBER || token_is(l, "["))) {
          source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
          p->syntax_error = 1;
          continue;
        }
        token_expect(l, ",");
      }
    }
    int check_keys =
        n->items && n->items->next && !frontend_javascript_source(l->source);
    if (shorthand_default || (check_keys && !accessors)) {
      CoverInitializer *entry = source_alloc(l->source->arena, sizeof *entry);
      entry->shorthand_default = shorthand_default;
      entry->object = n;
      entry->next = p->cover_initializers;
      p->cover_initializers = entry;
    }
    if (accessors && !frontend_javascript_source(l->source)) {
      /* Accessor lowering splits the literal into descriptor calls. */
      check_literal_keys(n);
      for (Node *prop = n->items; prop; prop = prop->next) {
        if (!prop->c) {
          continue;
        }
        for (Node *prior = n->items; prior != prop; prior = prior->next) {
          if (prior->c && !strcmp(prior->c->text, prop->c->text) &&
              !strcmp(prior->text, prop->text) &&
              literal_accessor_pair(prior->b, prop->b)) {
            source_diagnostic(l->source, prior->name_start,
                              "TS2300: Duplicate identifier '%s'.", prop->text);
            source_diagnostic(l->source, prop->name_start,
                              "TS2300: Duplicate identifier '%s'.", prop->text);
            source_diagnostic(l->source, prop->name_start,
                              "TS1118: An object literal cannot have multiple get/set "
                              "accessors with the same name.");
            break;
          }
        }
        if (strcmp(prop->c->text, "set")) {
          continue;
        }
        Node *getter = n->items;
        while (getter) {
          if (getter->c && !strcmp(getter->c->text, "get") &&
              !strcmp(getter->text, prop->text) &&
              literal_accessor_pair(getter->b, prop->b)) {
            break;
          }
          getter = getter->next;
        }
        /* An annotated setter contextually types an unannotated getter,
         * including any function expression it returns. Either accessor
         * can be declared first. */
        Node *parameter = prop->a->items;
        if (parameter && parameter->annotation) {
          if (getter && !getter->a->annotation) {
            getter->a->annotation = parameter->annotation;
          }
        } else if (!getter) {
          source_diagnostic(l->source, prop->name_start,
                            "TS7032: Setter '%s' implicitly has an 'any' type.",
                            prop->text);
        } else if (parameter) {
          parameter->annotation = getter_type(getter->a);
        }
      }
    }
    /* Assignment patterns read ordinary properties, including repeated
     * __proto__ entries. Only object initializers can set a prototype. */
    if (token_is(l, "=") || token_is(l, "of") || token_is(l, "in")) {
      prototype = NULL;
    } else if (duplicate) {
      source_error(l->source, duplicate->start, "duplicate __proto__ setter");
    }
    if (frontend_javascript_source(l->source)) {
      /* Convert each computed name before evaluating its value. This also
       * preserves the order across a yield or a descriptor definition. */
      for (Node *prop = n->items; prop; prop = prop->next) {
        if (prop->b && prop->b->kind != N_STRING && prop->b->kind != N_NUMBER) {
          Node *key = class_node(prop, N_UNARY, "[[ToPropertyKey]]");
          key->a = prop->b;
          prop->b = key;
        }
      }
    }
    if (literal_receiver) {
      literal_receiver_fields(literal_receiver, n, prototype);
    }
    Node *result = accessors || prototype ? literal_accessors(n, prototype) : n;
    if (home->text) {
      /* Each evaluation of the literal gets a fresh home binding. Copying
       * the method changes its receiver but leaves this binding intact. */
      result = scoped_expression(class_binding(home, result), home->text);
      result->a->flags |= F_ARROW;
    }
    return result;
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
  /* JavaScript resolves undefined as a possibly shadowed identifier. */
  if (!frontend_javascript_source(l->source) && token_take(l, "undefined")) {
    n->kind = N_UNDEFINED;
    return n;
  }
  if (token_is(l, "#")) {
    size_t hash_at = l->token.start;
    token_take(l, "#");
    const char *name = private_identifier(p, hash_at);
    if (!name) {
      return make(p, N_EMPTY);
    }
    token_expect(l, "in");
    Node *receiver = parse_expression(p, 11);
    /* Lowering a private membership test to a property access must not
     * make the result of the relational expression assignable. */
    if (!frontend_javascript_source(l->source) &&
        parse_assignment_operator(l->token.text)) {
      source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
      p->syntax_error = 1;
    }
    return private_use(p, name, receiver, 1, hash_at);
  }
  if (token_is(l, "this") && p->computed_name) {
    source_error(l->source, n->start,
                 "TS2465: 'this' cannot be referenced in a computed property name.");
  }
  if (token_is(l, "this") && p->enum_initializer) {
    source_diagnostic(l->source, n->start,
                      "TS2332: 'this' cannot be referenced in current location.");
  } else if (token_is(l, "this") && p->namespace_body) {
    source_diagnostic(l->source, n->start,
                      "TS2331: 'this' cannot be referenced in a namespace body.");
    n->flags |= F_NAMESPACE;
  }
  if (token_is(l, "super") && p->computed_name) {
    source_error(l->source, n->start,
                 "TS2466: 'super' cannot be referenced in a computed property name.");
  }
  if (token_is(l, "super") && p->home &&
      (frontend_javascript_source(l->source) || p->home->annotation ||
       (p->home->flags & F_METHOD_NAME))) {
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, ".") || token_is(&look, "[")) {
      if (!p->home->text) {
        char *binding = source_alloc(l->source->arena, 48);
        snprintf(binding, 48, "[[Home%zu]]", p->home->start);
        p->home->text = binding;
      }
      /* Keep the dynamic receiver in a and the lexical home object in c.
       * The prototype lookup must occur each time the expression runs. */
      *l = look;
      n->a = class_node(n, N_NAME, "this");
      if (p->constructor && p->derived) {
        /* GetThisBinding precedes evaluation of a computed super key. */
        Node *receiver = class_node(n, N_UNARY, "[[DerivedThis]]");
        receiver->a = n->a;
        n->a = receiver;
      }
      if (p->home->annotation) {
        /* Type lookup starts at the base constructor, while Reflect.get
         * and method calls still receive the actual derived constructor. */
        Node *receiver = class_node(n, N_CAST, "as");
        receiver->a = n->a;
        receiver->annotation = p->home->annotation;
        n->a = receiver;
      }
      n->c = class_node(n, N_NAME, p->home->text);
      if (token_take(l, ".")) {
        n->kind = N_GET;
        n->name_start = l->token.start;
        n->text = parse_name(p);
      } else {
        n->kind = N_INDEX;
        lex_next(l);
        n->b = parse_expression(p, 1);
        token_expect(l, "]");
      }
      return n;
    }
  }
  /* Web host classes use the adapter constructor path, which consumes and
   * validates the leading super() call without a JavaScript home object. */
  if (token_is(l, "super") && frontend_javascript_source(l->source) && !p->home) {
    Lexer look = *l;
    lex_next(&look);
    if (!web_script(l->source) || !p->derived || !p->constructor ||
        (p->constructor->flags & F_CONSTRUCT) || !token_is(&look, "(")) {
      source_error(
          l->source, n->start,
          "TS1189: 'super' can only be referenced in members of derived classes or "
          "object literal expressions.");
    }
  }
  if (token_is(l, "super")) {
    int typed = !frontend_javascript_source(l->source);
    Lexer look = *l;
    lex_next(&look);
    if (typed && (token_is(&look, ".") || token_is(&look, "[")) && !p->home) {
      /* Arrows inherit the enclosing method's home object. An ordinary
       * function nested in the same class has no such receiver. */
      source_diagnostic(l->source, n->start,
                        "TS2660: 'super' can only be referenced in members of derived "
                        "classes or object literal expressions.");
      n->flags |= F_INVALID_SUPER;
    } else if (typed &&
               (!p->constructor || (p->constructor->flags & F_ORDINARY_FUNCTION)) &&
               token_is(&look, "(")) {
      source_diagnostic(l->source, n->start,
                        "TS2337: Super calls are not permitted outside constructors or "
                        "in nested functions inside constructors.");
      n->flags |= F_INVALID_SUPER;
    } else if (p->class_depth && !p->derived) {
      source_diagnostic(l->source, n->start,
                        "TS2335: 'super' can only be referenced in a derived class.");
      n->flags |= F_INVALID_SUPER;
    }
  }
  if (token_is(l, "yield") && !p->generator && !web_script(l->source)) {
    Lexer next = *l;
    lex_next(&next);
    if (!frontend_javascript_source(l->source) && !next.token.line_break_before &&
        (next.token.kind == TOK_NAME || next.token.kind == TOK_NUMBER ||
         next.token.kind == TOK_STRING || next.token.kind == TOK_BIGINT)) {
      /* Consume the invalid yield expression so later statements and the
       * containing getter's return flow can still be checked. */
      source_diagnostic(
          l->source, n->start,
          "TS1163: A 'yield' expression is only allowed in a generator body.");
      *l = next;
      parse_expression(p, 2);
      n->kind = N_YIELD;
      return n;
    }
    if (frontend_javascript_source(l->source)) {
      source_error(l->source, n->start, "TS1212: 'yield' is reserved in strict mode.");
    }
    /* Bare yield is an identifier outside a generator. Check strict-mode
     * spelling and binding as for any other identifier below. */
  }
  if (l->token.kind == TOK_NAME && !token_is(l, "finally") && !token_is(l, "else") &&
      !token_is(l, "catch") && !token_is(l, "case") && !token_is(l, "return") &&
      !token_is(l, "throw") && !token_is(l, "break") && !token_is(l, "continue")) {
    parse_strict_identifier(p);
    /* Strict code cannot reference the ES5 future reserved words. */
    if (frontend_javascript_source(l->source) && p->strict) {
      static const char *const restricted[] = {"implements", "interface", "package",
                                               "private",    "protected", "public",
                                               "static",     NULL};
      for (size_t i = 0; restricted[i]; i++) {
        if (token_is(l, restricted[i])) {
          const char *raw =
              source_text(l->source->arena, l->source->text + l->token.start,
                          l->token.end - l->token.start);
          if (p->module) {
            source_error(
                l->source, n->start,
                "TS1214: Identifier expected. '%s' is a reserved word in strict "
                "mode. Modules are automatically in strict mode.",
                raw);
          }
          source_error(l->source, n->start,
                       "TS1212: Identifier expected. '%s' is a reserved word in "
                       "strict mode.",
                       raw);
        }
      }
    }
    Lexer look = *l;
    lex_next(&look);
    if (token_is(&look, "=>")) {
      return arrow(p, 1, 0);
    }
    n->text = parse_name(p);
    return n;
  }
  source_syntax_error(l->source, l->token.start, "TS1109: Expression expected.");
}

/* Reuse binding-pattern lowering for assignment to existing variables.
 * An initialized shorthand and a renamed default have the same target. */
static void private_target(Node *target, int update) {
  if (target->kind == N_GET && target->text && target->text[0] == '#' &&
      !frontend_javascript_source(target->source)) {
    target->flags |= update ? F_PRIVATE_UPDATE : F_PRIVATE_WRITE;
  }
}

static void assignment_pattern(Node *pattern) {
  Node *items = pattern->items, *tail = NULL;
  pattern->items = NULL;
  while (items) {
    Node *entry = items;
    items = entry->next;
    entry->next = NULL;
    Node *part =
        class_node(entry, N_BIND, pattern->kind == N_OBJECT ? entry->text : NULL);
    if (entry->flags & F_OMITTED) {
      part->kind = N_EMPTY;
    } else {
      if (entry->c) {
        source_error(entry->source, entry->start, "invalid assignment pattern member");
      }
      if (pattern->kind == N_OBJECT) {
        /* A computed key is evaluated when the pattern is assigned. */
        part->c = entry->b;
      }
      Node *target = pattern->kind == N_OBJECT ? entry->a : entry;
      if (entry->flags & F_SPREAD) {
        if (items) {
          source_diagnostic(entry->source, entry->start,
                            "TS2462: rest element must be last");
        }
        if (!items && !frontend_javascript_source(entry->source)) {
          Lexer after = {.source = entry->source, .at = entry->a->end};
          lex_next(&after);
          if (token_is(&after, ",")) {
            source_diagnostic(entry->source, after.token.start,
                              "TS1013: A rest parameter or binding pattern may not "
                              "have a trailing comma.");
          }
        }
        part->flags |= F_REST;
        target = entry->a;
        if (pattern->kind == N_OBJECT &&
            (target->kind == N_OBJECT || target->kind == N_ARRAY)) {
          source_diagnostic(entry->source, entry->name_start,
                            "TS2501: A rest element cannot contain a binding pattern.");
          if (entry->source->text[entry->name_start] == '(') {
            source_diagnostic(entry->source, entry->name_start,
                              "TS2701: The target of an object rest assignment must be "
                              "a variable or a property access.");
            part->kind = N_EMPTY;
          }
        }
      }
      if (target->kind == N_BINARY && !strcmp(target->text, "=")) {
        if (part->flags & F_REST) {
          const char *message = "TS1186: A rest element cannot have an initializer.";
          if (frontend_javascript_source(target->source)) {
            source_syntax_error(target->source, target->a->end, "%s", message);
          }
          source_diagnostic(target->source, target->a->end, "%s", message);
        }
        part->b = target->b;
        target = target->a;
      }
      private_target(target, 0);
      if (target->kind == N_OBJECT || target->kind == N_ARRAY) {
        /* A nested target with a default was converted at its inner '='. */
        if (!part->b) {
          assignment_pattern(target);
        }
      } else if (target->kind != N_NAME && target->kind != N_GET &&
                 target->kind != N_INDEX) {
        if (frontend_javascript_source(target->source)) {
          source_error(target->source, target->start,
                       "TS1181: Invalid left-hand side of an assignment expression.");
        } else {
          source_diagnostic(target->source, target->start,
                            "TS2364: expected a destructuring assignment target");
          part->kind = N_EMPTY;
        }
      }
      part->a = target;
    }
    parse_append(&pattern->items, &tail, part);
  }
}

/* Keep the class shape available to derived classes and the binder even
 * when the constructor lives inside its own lexical environment. */
Node *parse_class_factory(Node *value) {
  if (!value || (value->flags & F_CLASS)) {
    return value;
  }
  if (value->kind != N_CALL || value->a->kind != N_FUNCTION ||
      value->a->a->kind != N_BLOCK || !(value->a->a->flags & F_CLASS)) {
    return NULL;
  }
  Node *first = value->a->a->items;
  if (!(first->items->b->flags & F_CLASS)) {
    first = first->next;
  }
  return first->items->b;
}

/* Base TypeScript constructors allocate their receiver before evaluating
 * parameter defaults. Derived constructors initialize it at super() instead. */
Node *parse_class_receiver(Node *factory) {
  if (!(factory->flags & F_CLASS) || !factory->a || factory->a->kind != N_BLOCK ||
      frontend_javascript_source(factory->source)) {
    return NULL;
  }
  Node *first = factory->a->items;
  Node *binding = first && first->kind == N_VARIABLES ? first->items : NULL;
  if (!binding || binding->next || binding->a->kind != N_NAME ||
      strcmp(binding->a->text, "this") || !binding->b || binding->b->kind != N_CAST ||
      binding->b->a->kind != N_OBJECT) {
    return NULL;
  }
  return first;
}

/* Inferred class names change the display name, never the private binding. */
void parse_infer_class_name(Node *left, Node *rhs) {
  Node *factory = parse_class_factory(rhs);
  if (left->kind == N_NAME && factory && factory->text &&
      !strncmp(factory->text, "[[Class", 7)) {
    factory->text = left->text;
  }
}

int parse_assignment_operator(const char *op) {
  return !strcmp(op, "=") || !strcmp(op, "+=") || !strcmp(op, "-=") ||
         !strcmp(op, "*=") || !strcmp(op, "**=") || !strcmp(op, "/=") ||
         !strcmp(op, "%=") || !strcmp(op, "&=") || !strcmp(op, "|=") ||
         !strcmp(op, "^=") || !strcmp(op, "&&=") || !strcmp(op, "||=") ||
         !strcmp(op, "?"
                     "?=") ||
         !strcmp(op, "<<=") || !strcmp(op, ">>=") || !strcmp(op, ">>>=");
}

int parse_precedence(const char *op) {
  if (!strcmp(op, ",")) {
    return 1;
  }
  if (parse_assignment_operator(op)) {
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

/* A constructor can omit its argument list after a complete type list. */
static int generic_ahead(Lexer l, int mode) {
  int arrow = mode > 0;
  if (!token_take(&l, "<")) {
    return 0;
  }
  if (arrow) {
    Lexer first = l;
    int constant = token_take(&first, "const");
    if (first.token.kind != TOK_NAME) {
      return 0;
    }
    lex_next(&first);
    // In TSX a single unqualified parameter needs a trailing comma. Leave
    // the text after a plain opening tag to the JSX scanner.
    const char *extension = strrchr(l.source->path, '.');
    if (!constant && token_is(&first, ">") && extension && !strcmp(extension, ".tsx")) {
      return 0;
    }
    if (!token_is(&first, ">") && !token_is(&first, ",") &&
        !token_is(&first, "extends") && !token_is(&first, "=")) {
      return 0;
    }
  }
  int depth = 1, braces = 0, parens = 0, brackets = 0;
  while (l.token.kind != TOK_END) {
    if (token_is(&l, "{")) {
      braces++;
    } else if (token_is(&l, "}")) {
      if (!braces) {
        return 0;
      }
      braces--;
    }
    if (braces) {
      lex_next(&l);
      continue;
    }
    /* A comparison can look like the start of type arguments. Do not scan
     * beyond its enclosing expression into statements (and their regexps).
     * Balanced function and tuple types still belong to the candidate. */
    if (token_is(&l, "(")) {
      parens++;
    } else if (token_is(&l, ")")) {
      if (!parens) {
        return 0;
      }
      parens--;
    } else if (token_is(&l, "[")) {
      brackets++;
    } else if (token_is(&l, "]")) {
      if (!brackets) {
        return 0;
      }
      brackets--;
    }
    if (token_is(&l, ";") || (!arrow && token_is(&l, "="))) {
      return 0;
    }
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
        return arrow ? depth == 0 && arrow_ahead(l)
                     : mode < 0 || token_is(&l, "(") || token_is(&l, "`") ||
                           token_is(&l, ".");
      }
    }
    lex_next(&l);
  }
  return 0;
}

static void assignment_after_block(Parser *p, size_t at) {
  source_syntax_diagnostic(p->lex.source, at,
                           "TS2809: Declaration or statement expected. This '=' "
                           "follows a block of statements.");
  p->syntax_error = 1;
}

Node *parse_expression(Parser *p, int minimum) {
  Lexer *l = &p->lex;
  size_t expression_start = l->token.start;
  if (++p->depth > 512) {
    source_error(l->source, l->token.start, "expression nesting too deep");
  }
  Node *left;
  if (minimum == 2 && token_is(l, "...")) {
    left = make(p, N_EMPTY);
    lex_next(l);
    left->flags |= F_SPREAD;
    left->a = parse_expression(p, 2);
    goto done;
  }
  if (p->static_block && token_is(l, "yield") &&
      !frontend_javascript_source(l->source)) {
    source_diagnostic(
        l->source, l->token.start,
        "TS1163: A 'yield' expression is only allowed in a generator body.");
    left = make(p, N_UNARY);
    left->text = "void";
    lex_next(l);
    if (token_is(l, ";") || token_is(l, "}") || l->token.line_break_before) {
      left->kind = N_UNDEFINED;
    } else {
      token_take(l, "*");
      left->a = parse_expression(p, 2);
    }
    goto done;
  }
  if (p->generator && token_is(l, "yield")) {
    left = make(p, N_YIELD);
    lex_next(l);
    if (!l->token.line_break_before && !token_is(l, ";") && !token_is(l, "}") &&
        !token_is(l, ")") && !token_is(l, ",") && !token_is(l, "]") &&
        !token_is(l, ":") && l->token.kind != TOK_END) {
      if (token_take(l, "*")) {
        left->text = "*";
      }
      left->a = parse_expression(p, 2);
      check_yield_result(p, left->a);
    }
    if (p->yield_scope != YIELD_BODY) {
      const char *message =
          p->yield_scope == YIELD_PARAMETER
              ? "TS2523: 'yield' expressions cannot be used in a parameter initializer."
              : "TS1163: A 'yield' expression is only allowed in a generator body.";
      if (frontend_javascript_source(l->source)) {
        source_syntax_error(l->source, left->start, "%s", message);
      }
      source_diagnostic(l->source, left->start, "%s", message);
      check_yield_result(p, left);
      p->syntax_error = 1;
    }
    if (minimum == 1 && token_is(l, ",")) {
      Node *comma = make(p, N_BINARY);
      lex_next(l);
      comma->text = ",";
      comma->a = left;
      comma->b = parse_expression(p, 1);
      left = comma;
    }
    goto done;
  }
  int await_operator = token_is(l, "await") && (!p->function_depth || p->async_body ||
                                                !frontend_javascript_source(l->source));
  if (await_operator && (frontend_javascript_source(l->source) ||
                         (!p->static_block && !p->async_body && !p->module))) {
    Lexer next = *l;
    lex_next(&next);
    /* In script code await is also a valid identifier. An expression
     * terminator cannot start the operand of an await operation. */
    if (token_is(&next, ")") || token_is(&next, "]") || token_is(&next, ",") ||
        token_is(&next, ";") || token_is(&next, "}") || token_is(&next, "=") ||
        next.token.kind == TOK_END) {
      await_operator = 0;
    }
  }
  if (await_operator) {
    /* An awaited value is an operand of the binary operators that follow. */
    left = make(p, N_AWAIT);
    if (p->static_block && !frontend_javascript_source(l->source)) {
      source_diagnostic(
          l->source, left->start,
          "TS18037: 'await' expression cannot be used inside a class static block.");
      left->flags |= F_STATIC_BLOCK;
    }
    lex_next(l);
    if (p->static_block && !frontend_javascript_source(l->source) &&
        (token_is(l, "]") || token_is(l, ")") || token_is(l, "=>"))) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
      left->a = make(p, N_EMPTY);
      if (token_take(l, "=>")) {
        return parse_expression(p, 2);
      }
    } else {
      left->a = parse_expression(p, 15);
    }
  } else if (token_is(l, "!") || token_is(l, "-") || token_is(l, "+") ||
             token_is(l, "~") || token_is(l, "++") || token_is(l, "--") ||
             token_is(l, "typeof") || token_is(l, "void") || token_is(l, "delete")) {
    left = make(p, N_UNARY);
    left->text = l->token.text;
    lex_next(l);
    left->name_start = l->token.start;
    int update = !strcmp(left->text, "++") || !strcmp(left->text, "--");
    left->a = parse_expression(p, update ? 16 : 15);
    if (update) {
      Node *operand = left->a;
      if ((operand->kind == N_AWAIT || operand->kind == N_UNARY) &&
          !(operand->flags & F_ARROW)) {
        source_syntax_diagnostic(l->source, operand->start,
                                 "TS1109: Expression expected.");
        p->syntax_error = 1;
      }
      private_target(operand, 1);
      if (operand->kind == N_NAME &&
          (!strcmp(operand->text, "eval") || !strcmp(operand->text, "arguments"))) {
        if (frontend_javascript_source(l->source) && p->strict) {
          if (p->module) {
            source_error(l->source, operand->start,
                         "TS1215: Invalid use of '%s'. Modules are automatically in "
                         "strict mode.",
                         operand->text);
          }
          source_error(l->source, operand->start,
                       "TS1100: Invalid use of '%s' in strict mode.", operand->text);
        }
      } else if (frontend_javascript_source(l->source) &&
                 ((operand->kind != N_NAME && operand->kind != N_GET &&
                   operand->kind != N_INDEX) ||
                  ((operand->kind == N_GET || operand->kind == N_INDEX) &&
                   (operand->flags & F_OPTIONAL)))) {
        source_error(
            l->source, operand->start,
            "TS1181: Invalid left-hand side expression in prefix unary expression.");
      }
    }
  } else {
    left = primary(p);
  }
  for (;;) {
    /* A postfix update finishes the left-hand-side expression. A following
     * bracket or parenthesis can only continue it after explicit grouping. */
    if (left->kind == N_POSTFIX && !(left->flags & F_ARROW) &&
        (token_is(l, "[") || token_is(l, "(") || token_is(l, ".") ||
         token_is(l, "?.") || token_is(l, "`"))) {
      break;
    }
    /* A call binds inside an arrow body or an assignment's right operand.
     * Once those expressions are complete, only grouping makes them a
     * call receiver. This also lets ASI end a block arrow at a newline. */
    if (token_is(l, "(") &&
        ((left->kind == N_FUNCTION && (left->flags & F_ARROW) &&
          left->start == expression_start) ||
         (left->kind == N_BINARY && !(left->flags & F_ARROW) &&
          parse_precedence(left->text) > 0 && parse_precedence(left->text) <= 2) ||
         (left->kind == N_CONDITIONAL && left->name_start == expression_start))) {
      break;
    }
    if (token_is(l, "`")) {
      if (left->flags & F_OPTIONAL) {
        source_syntax_diagnostic(
            l->source, l->token.start,
            "TS1358: Tagged template expressions are not permitted in an "
            "optional chain.");
        p->syntax_error = 1;
      }
      left = template(p, left);
      continue;
    }
    /* A nullable member receiver is diagnosed at the entire expression,
     * including any parentheses discarded while parsing its primary. */
    size_t receiver_start =
        l->source->text[expression_start] == '(' ? expression_start : left->start;
    if (token_is(l, "?.")) {
      lex_next(l);
      if (token_is(l, "`")) {
        left->flags |= F_OPTIONAL;
        continue;
      }
      if (token_is(l, "#")) {
        size_t hash_at = l->token.start;
        token_take(l, "#");
        const char *name = private_identifier(p, hash_at);
        if (!name) {
          continue;
        }
        left = private_use(p, name, left, 0, hash_at);
        left->flags |= F_OPTIONAL;
        if (p->class_depth) {
          private_slot(p, name)->shared = 1;
        }
        continue;
      }
      if (token_is(l, "[")) {
        lex_next(l);
        Node *get = source_node(l->source, N_INDEX, receiver_start);
        get->flags |= F_OPTIONAL;
        get->a = left;
        get->b = element_index(p);
        left = get;
        continue;
      }
      if (token_take(l, "(")) {
        Node *call = source_node(l->source, N_CALL, left->start);
        call->flags |= F_OPTIONAL;
        call->a = left;
        call_arguments(p, call);
        left = call;
        continue;
      }
      Node *get = source_node(l->source, N_GET, receiver_start);
      get->flags |= F_OPTIONAL;
      get->a = left;
      get->name_start = l->token.start;
      get->text = parse_name(p);
      left = get;
      continue;
    }
    if (token_take(l, ".")) {
      if (token_is(l, "#")) {
        size_t hash_at = l->token.start;
        token_take(l, "#");
        const char *name = private_identifier(p, hash_at);
        if (!name) {
          continue;
        }
        left = private_use(p, name, left, 0, hash_at);
        continue;
      }
      Node *get = source_node(l->source, N_GET, receiver_start);
      get->a = left;
      get->name_start = l->token.start;
      get->text = parse_name(p);
      left = get;
      continue;
    }
    if (token_take(l, "[")) {
      Node *get = source_node(l->source, N_INDEX, receiver_start);
      get->a = left;
      get->b = element_index(p);
      left = get;
      continue;
    }
    if (token_is(l, "<") && generic_ahead(*l, 0)) {
      size_t type_start = l->token.start;
      if (left->kind == N_NAME && !strcmp(left->text, "super") &&
          !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS2754: 'super' may not use type arguments.");
        p->syntax_error = 1;
      }
      lex_next(l);
      Node *types = NULL, *tail = NULL;
      do {
        parse_append(&types, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
      /* Functions and casts already own a result annotation. Keep explicit
       * call type arguments on a separate, value-preserving expression. */
      if (left->kind == N_FUNCTION || left->kind == N_CAST) {
        Node *callee = class_node(left, N_NON_NULL, NULL);
        callee->a = left;
        left = callee;
      }
      left->annotation = types;
      if (token_is(l, ".")) {
        source_syntax_diagnostic(l->source, type_start,
                                 "TS1477: An instantiation expression cannot be "
                                 "followed by a property access.");
        p->syntax_error = 1;
        continue;
      }
      if (token_is(l, "`")) {
        continue;
      }
    }
    if (token_take(l, "(")) {
      Node *call = source_node(l->source, N_CALL, left->start);
      call->a = left;
      call_arguments(p, call);
      left = call;
      continue;
    }
    if (!l->token.line_break_before && (token_is(l, "++") || token_is(l, "--"))) {
      if (!frontend_javascript_source(l->source) &&
          (minimum == 16 || (left->kind == N_POSTFIX && !(left->flags & F_ARROW)) ||
           (left->kind == N_UNARY &&
            (!strcmp(left->text, "++") || !strcmp(left->text, "--"))))) {
        break;
      }
      if (frontend_javascript_source(l->source)) {
        Node *target = left;
        if (target->kind == N_NAME && p->strict &&
            (!strcmp(target->text, "eval") || !strcmp(target->text, "arguments"))) {
          if (p->module) {
            source_error(l->source, target->start,
                         "TS1215: Invalid use of '%s'. Modules are automatically in "
                         "strict mode.",
                         target->text);
          }
          source_error(l->source, target->start,
                       "TS1100: Invalid use of '%s' in strict mode.", target->text);
        } else if ((target->kind != N_NAME && target->kind != N_GET &&
                    target->kind != N_INDEX) ||
                   ((target->kind == N_GET || target->kind == N_INDEX) &&
                    (target->flags & F_OPTIONAL))) {
          source_error(
              l->source, target->start,
              "TS1181: Invalid left-hand side expression in postfix unary expression.");
        }
      }
      private_target(left, 1);
      Node *post = source_node(l->source, N_POSTFIX, left->start);
      post->name_start = expression_start;
      post->text = l->token.text;
      post->a = left;
      lex_next(l);
      left = post;
      continue;
    }
    if (!l->token.line_break_before && token_take(l, "!")) {
      Node *nonnull = source_node(l->source, N_NON_NULL, left->start);
      nonnull->a = left;
      left = nonnull;
      continue;
    }
    if (!l->token.line_break_before &&
        (token_is(l, "as") || token_is(l, "satisfies"))) {
      Node *cast = source_node(l->source, N_CAST, expression_start);
      cast->flags |= F_ASSERTS;
      cast->text = l->token.text;
      cast->name_start = l->token.start;
      lex_next(l);
      cast->a = left;
      cast->annotation = parse_assertion_type(p);
      left = cast;
      continue;
    }
    int level = l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
                        l->token.kind == TOK_BIGINT
                    ? 0
                    : parse_precedence(l->token.text);
    if (!level || level < minimum ||
        (p->depth == p->for_head_depth && token_is(l, "in"))) {
      break;
    }
    /* An unparenthesized block arrow ends the assignment expression.
     * Only a comma can continue directly with another expression. */
    if (level > 2 && left->kind == N_FUNCTION && (left->flags & F_ARROW) &&
        left->a->kind == N_BLOCK && left->start == expression_start &&
        !frontend_javascript_source(l->source)) {
      source_syntax_diagnostic(l->source, l->token.start,
                               minimum == 1 ? "TS1005: ')' expected."
                                            : "TS1005: ';' expected.");
      p->syntax_error = 1;
    }
    const char *op = l->token.text;
    size_t start = l->token.start;
    lex_next(l);
    if (level == 14 && (left->kind == N_UNARY || left->kind == N_AWAIT) &&
        !(left->kind == N_UNARY &&
          (!strcmp(left->text, "++") || !strcmp(left->text, "--"))) &&
        !(left->flags & F_ARROW)) {
      const char *message =
          "TS17006: A unary expression with the '%s' operator is not allowed on "
          "the left-hand side of an exponentiation expression.";
      const char *unary = left->kind == N_AWAIT ? "await" : left->text;
      if (frontend_javascript_source(l->source)) {
        source_error(l->source, left->start, message, unary);
      }
      source_syntax_diagnostic(l->source, left->start, message, unary);
      p->syntax_error = 1;
    } else if (level == 14 && left->kind == N_CAST && !(left->flags & F_ARROW) &&
               l->source->text[left->start] == '<') {
      source_syntax_diagnostic(l->source, left->start,
                               "TS17007: A type assertion on the left-hand side of an "
                               "exponentiation expression must be parenthesized.");
      p->syntax_error = 1;
    }
    if (!strcmp(op, "?")) {
      Node *conditional = source_node(l->source, N_CONDITIONAL, start);
      conditional->name_start = expression_start;
      conditional->a = left;
      conditional->b = parse_expression(p, 2);
      token_expect(l, ":");
      conditional->c = parse_expression(p, 2);
      left = conditional;
      continue;
    }
    if (level == 2) {
      Node *target = left;
      while (target->kind == N_CAST || target->kind == N_NON_NULL) {
        target = target->a;
      }
      private_target(target, strcmp(op, "="));
      if (frontend_javascript_source(l->source)) {
        if (target->kind == N_NAME && p->strict &&
            (!strcmp(target->text, "eval") || !strcmp(target->text, "arguments"))) {
          if (p->module) {
            source_error(l->source, target->start,
                         "TS1215: Invalid use of '%s'. Modules are automatically in "
                         "strict mode.",
                         target->text);
          }
          source_error(l->source, target->start,
                       "TS1100: Invalid use of '%s' in strict mode.", target->text);
        }
        if ((target->kind == N_GET || target->kind == N_INDEX) &&
            (target->flags & F_OPTIONAL)) {
          source_error(l->source, target->start,
                       "TS1181: The left-hand side of an assignment may not be an "
                       "optional chain.");
        }
        if (target->kind != N_NAME && target->kind != N_GET &&
            target->kind != N_INDEX &&
            (strcmp(op, "=") ||
             (target->kind != N_ARRAY && target->kind != N_OBJECT))) {
          source_error(l->source, left->start,
                       "TS1181: Invalid left-hand side of an assignment expression.");
        }
      } else if (left->kind == N_BINARY && !(left->flags & F_ARROW)) {
        source_syntax_diagnostic(l->source, start, "TS1005: ';' expected.");
        p->syntax_error = 1;
      } else if (left->kind == N_NAME && !strcmp(left->text, "super")) {
        source_syntax_diagnostic(
            l->source, start,
            "TS1034: 'super' must be followed by an argument list or member access.");
        p->syntax_error = 1;
      } else if (left->kind == N_FUNCTION && (left->flags & F_ARROW) &&
                 left->a->kind == N_BLOCK && left->start == expression_start &&
                 !strcmp(op, "=")) {
        assignment_after_block(p, start);
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
      } else if (target->kind == N_UNDEFINED) {
        source_diagnostic(
            l->source, target->start,
            "TS2539: Cannot assign to 'undefined' because it is not a variable.");
      } else if (target->kind != N_NAME && target->kind != N_GET &&
                 target->kind != N_INDEX &&
                 (strcmp(op, "=") ||
                  (target->kind != N_ARRAY && target->kind != N_OBJECT))) {
        source_diagnostic(
            l->source, expression_start,
            "TS2364: The left-hand side of an assignment must be a variable "
            "or a property access.");
      }
    }
    if (!strcmp(op, "=") && (left->kind == N_ARRAY || left->kind == N_OBJECT)) {
      assignment_pattern(left);
    }
    Node *binary = source_node(l->source, N_BINARY, start);
    binary->text = op;
    if (!strcmp(op, "=")) {
      /* An assignment can later become a destructuring default. */
      left->end = start;
    }
    if (!frontend_javascript_source(l->source) || !strcmp(op, "instanceof")) {
      /* Keep both operand positions, including parentheses and templates. */
      binary->start = expression_start;
      binary->name_start = l->token.start;
    }
    binary->a = left;
    /* Assignment and comma operands inherit the for head's NoIn grammar.
     * Parenthesized subexpressions may still contain an ordinary in operator. */
    unsigned head = p->for_head_depth;
    if (p->depth == head && level <= 2) {
      p->for_head_depth++;
    }
    if (!frontend_javascript_source(l->source) && token_is(l, ":")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
      lex_next(l);
    }
    binary->b = parse_expression(p, level + (level == 2 || level == 14 ? 0 : 1));
    p->for_head_depth = head;
    if (!strcmp(op, "??") || !strcmp(op, "||") || !strcmp(op, "&&")) {
      for (int side = 0; side < 2; side++) {
        Node *operand = side ? binary->b : binary->a;
        if (operand->kind != N_BINARY || (operand->flags & F_ARROW)) {
          continue;
        }
        int mixing = !strcmp(op, "??")
                         ? !strcmp(operand->text, "&&") || !strcmp(operand->text, "||")
                         : !strcmp(operand->text, "??");
        if (mixing) {
          if (frontend_javascript_source(l->source)) {
            source_error(l->source, start,
                         "TS1184: Nullish coalescing and logical operators cannot be "
                         "mixed without parentheses.");
          }
          source_syntax_diagnostic(l->source, operand->start,
                                   "TS5076: Nullish coalescing and logical operators "
                                   "cannot be mixed without parentheses.");
          p->syntax_error = 1;
        }
      }
    }
    if (level == 2 && (!strcmp(op, "=") || !strcmp(op, "&&=") || !strcmp(op, "||=") ||
                       !strcmp(op, "?"
                                   "?="))) {
      parse_infer_class_name(left, binary->b);
    }
    left = binary;
  }
done:
  p->depth--;
  if (!p->depth && !p->statement_depth) {
    /* Standalone parameter lists parsed by the Function constructor. */
    check_initializers(p, NULL);
  }
  left->end = l->token.start;
  return left;
}

/* Report a missing delimiter without consuming the first token of the
 * next production. The caller chooses where to resume. */
void parse_expected(Parser *p, const char *token) {
  source_syntax_diagnostic(p->lex.source, p->lex.token.start, "TS1005: '%s' expected.",
                           token);
  p->syntax_error = 1;
}

void parse_semicolon(Parser *p) {
  Lexer *l = &p->lex;
  if (token_take(l, ";") || token_is(l, "}") || l->token.kind == TOK_END) {
    return;
  }
  if (l->token.line_break_before) {
    return;
  }
  if (frontend_javascript_source(l->source) ||
      !(l->token.kind == TOK_NAME || l->token.kind == TOK_NUMBER || token_is(l, "{") ||
        token_is(l, "(") || l->token.kind == TOK_STRING || token_is(l, "~") ||
        token_is(l, "!") || token_is(l, "+") || token_is(l, "-") || token_is(l, "++") ||
        token_is(l, "--"))) {
    source_syntax_error(l->source, l->token.start, "TS1005: ';' expected.");
  }
  if (p->missing_expression != l->token.start + 1) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
  }
  p->syntax_error = 1;
}

/* `using` remains an ordinary identifier when followed by a line break,
 * or when it is the assignment target in `for (using of iterable)`. */
static int using_declaration(Parser *p, int loop) {
  Lexer look = p->lex;
  if (!frontend_javascript_source(look.source) || web_script(look.source)) {
    return 0;
  }
  int async = token_take(&look, "await");
  if (async && (look.token.line_break_before || p->static_block ||
                !(p->async_body || (p->module && !p->function_depth)))) {
    return 0;
  }
  if (!token_is(&look, "using")) {
    return 0;
  }
  lex_next(&look);
  if (look.token.line_break_before || look.token.kind != TOK_NAME) {
    return 0;
  }
  int of = token_is(&look, "of");
  lex_next(&look);
  return token_is(&look, "=") || (loop && (async || !of) && token_is(&look, "of"));
}

static Node *disposal_stack(Node *at, int async) {
  Node *create = class_node(at, N_CALL, NULL);
  create->flags = F_CONSTRUCT;
  create->a = class_node(at, N_NAME,
                         async ? "[[AsyncDisposableStack]]" : "[[DisposableStack]]");
  return create;
}

/* Share one LIFO disposal stack for all registrations in a lexical block.
 * On failure, drain the pending exception first so cleanup failures combine
 * with it in the same SuppressedError chain as earlier disposers. */
static Node *using_scope(Node *block) {
  int async = 0;
  for (Node *step = block->items; step; step = step->next) {
    if (step->kind == N_VARIABLES && (step->flags & F_ASYNC) && step->text &&
        !strcmp(step->text, "using")) {
      async = 1;
      break;
    }
  }
  char *stack = NULL;
  for (Node *step = block->items; step; step = step->next) {
    if (step->kind != N_VARIABLES || !step->text || strcmp(step->text, "using")) {
      continue;
    }
    if (!stack) {
      stack = source_alloc(block->source->arena, 48);
      snprintf(stack, 48, "[[Disposables%zu]]", step->start);
    }
    step->text = NULL;
    for (Node *b = step->items; b; b = b->next) {
      b->b = class_call(b, stack, "use", b->b);
      if (async && !(step->flags & F_ASYNC)) {
        /* In a mixed block a plain using must still select Symbol.dispose.
         * Give each sync registration its own position in the LIFO order. */
        b->b->a->a = class_call(b, stack, "use", disposal_stack(b, 0));
      }
    }
  }
  if (!stack) {
    return block;
  }
  Node *create = disposal_stack(block, async);
  Node *scope = class_node(block, N_BLOCK, NULL);
  scope->items = class_binding(class_node(block, N_NAME, stack), create);
  Node *guard = scope->items->next = class_node(block, N_TRY, NULL);
  guard->a = block;
  guard->b = class_node(block, N_NAME, "[[DisposalError]]");
  guard->c = class_node(block, N_BLOCK, NULL);
  Node *defer = guard->c->items = class_node(block, N_EXPR, NULL);
  Node *rethrow = class_node(block, N_FUNCTION, NULL);
  rethrow->flags = F_ARROW;
  rethrow->a = class_node(block, N_BLOCK, NULL);
  rethrow->a->items = class_node(block, N_THROW, NULL);
  rethrow->a->items->a = class_node(block, N_NAME, guard->b->text);
  defer->a = class_call(block, stack, "defer", rethrow);
  guard->d = class_node(block, N_BLOCK, NULL);
  guard->d->items = class_node(block, N_EXPR, NULL);
  Node *dispose = class_call(block, stack, async ? "disposeAsync" : "dispose", NULL);
  if (async) {
    Node *await = class_node(block, N_AWAIT, NULL);
    await->a = dispose;
    dispose = await;
  }
  guard->d->items->a = dispose;
  return scope;
}

/* Dynamic functions parse their parameter list and body as separate inputs.
 * No generated wrapper text can change tokenization at their boundaries. */
Node *parse_function_literal(Source *s, Node *parameters, unsigned flags) {
  Node *fn = source_node(s, N_FUNCTION, 0);
  fn->items = parameters;
  fn->flags = flags & (F_ASYNC | F_CONSTRUCT);
  fn->a = source_node(s, N_BLOCK, 0);
  Parser p = {.lex = {.source = s},
              .script_literal = 1,
              .generator = flags & F_GENERATOR ? fn : NULL,
              .async_body = !!(flags & F_ASYNC),
              .function_depth = 1};
  lex_next(&p.lex);
  Node *tail = NULL;
  while (p.lex.token.kind != TOK_END) {
    Node *item = parse_statement(&p);
    if (item->kind == N_IMPORT || item->kind == N_EXPORT || (item->flags & F_EXPORT)) {
      source_error(s, item->start, "TS1128: Invalid statement in function body.");
    }
    parse_append(&fn->a->items, &tail, item);
  }
  check_strict_parameters(fn, fn->a);
  fn->a = using_scope(fn->a);
  if (flags & F_GENERATOR) {
    generator_body(fn);
  }
  return fn;
}

/* A stray delimiter following an initializer separates declarations during
 * recovery. Keep scanning so errors in the next binding remain visible. */
static int binding_separator(Parser *p, int terminator) {
  Lexer *l = &p->lex;
  size_t comma = l->token.start;
  if (token_take(l, ",")) {
    if (terminator && !frontend_javascript_source(l->source) &&
        (l->token.kind == TOK_END || token_is(l, ";") || token_is(l, "}") ||
         (l->token.line_break_before && parse_keyword(l)))) {
      source_diagnostic(l->source, comma, "TS1009: Trailing comma not allowed.");
      return 0;
    }
    return 1;
  }
  if (!terminator || frontend_javascript_source(l->source) ||
      (!token_is(l, ":") && !token_is(l, "]"))) {
    return 0;
  }
  source_syntax_diagnostic(l->source, l->token.start, "TS1005: ',' expected.");
  p->syntax_error = 1;
  lex_next(l);
  return 1;
}

static Node *variables(Parser *p, int terminator) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_VARIABLES);
  if (token_take(l, "await")) {
    n->flags |= F_ASYNC;
  }
  if (p->ambient) {
    n->flags |= F_AMBIENT;
  }
  if (l->token.escaped) {
    source_syntax_diagnostic(l->source, l->token.start,
                             "TS1260: Keywords cannot contain escape characters.");
  }
  if (token_is(l, "var")) {
    n->flags |= F_VAR;
  }
  if (token_is(l, "const") || token_is(l, "using")) {
    n->flags |= F_CONST;
  }
  if (token_is(l, "using")) {
    n->text = "using";
  }
  size_t keyword_end = l->token.end;
  lex_next(l);
  /* Lexical declarations are BlockItems, not single-statement bodies. */
  if (terminator && p->single_statement && !(n->flags & F_VAR)) {
    if (p->single_statement == 4) {
      source_error(l->source, n->start, "TS1344: A label is not allowed here.");
    }
    source_error(l->source, n->start,
                 "TS1156: '%s' declarations can only be declared inside a block.",
                 n->text && !strcmp(n->text, "using") ? "using"
                 : (n->flags & F_CONST)               ? "const"
                                                      : "let");
  }
  if (!frontend_javascript_source(l->source) && !n->text) {
    int empty = token_is(l, ";") || l->token.kind == TOK_END;
    if (!terminator && token_is(l, "in")) {
      empty = 1;
    } else if (!terminator && token_is(l, "of")) {
      /* `of` is also a binding name in `for (var of of values)`. */
      Lexer after = *l;
      lex_next(&after);
      if (token_is(&after, "of")) {
        lex_next(&after);
        empty = token_is(&after, ")");
      } else {
        empty = !token_is(&after, "in") && !token_is(&after, "=") &&
                !token_is(&after, ":") && !token_is(&after, ",") &&
                !token_is(&after, ";");
      }
    }
    if (empty) {
      source_diagnostic(l->source, keyword_end,
                        "TS1123: Variable declaration list cannot be empty.");
      if (terminator) {
        parse_semicolon(p);
      }
      return n;
    }
  }
  Node *tail = NULL;
  do {
    if (!frontend_javascript_source(l->source) &&
        (l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
         token_is(l, "/"))) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1134: Variable declaration expected.");
      p->syntax_error = 1;
      lex_next(l);
      continue;
    }
    if (!frontend_javascript_source(l->source) && parse_keyword(l)) {
      source_syntax_diagnostic(
          l->source, l->token.start,
          "TS1389: '%s' is not allowed as a variable declaration name.", l->token.text);
      p->syntax_error = 1;
      int class_declaration = token_is(l, "class");
      lex_next(l);
      if (class_declaration && !token_is(l, "{")) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: '{' expected.");
      }
      continue;
    }
    Node *b = make(p, N_BIND);
    b->flags = n->flags;
    if ((n->flags & F_ASYNC) && token_is(l, "await")) {
      source_error(l->source, b->start,
                   "TS1359: 'await' cannot bind an async resource.");
    }
    if (token_is(l, "#")) {
      size_t hash_at = l->token.start;
      token_take(l, "#");
      const char *key = private_identifier(p, hash_at);
      source_diagnostic(
          l->source, hash_at,
          "TS18029: Private identifiers are not allowed in variable declarations.");
      b->a = make(p, N_NAME);
      b->a->name_start = hash_at;
      b->a->text = key ? key : "?";
    } else {
      b->a = parse_pattern(p);
    }
    if (!(n->flags & F_VAR) && b->a->kind == N_NAME && !strcmp(b->a->text, "let") &&
        !frontend_javascript_source(l->source)) {
      source_diagnostic(
          l->source, b->a->start,
          "TS2480: 'let' cannot be used as a name in 'let' or 'const' declarations.");
    }
    if (b->a->kind == N_NAME && token_take(l, "!")) {
      b->flags |= F_DEFINITE;
      if (!token_is(l, ":")) {
        source_error(
            b->source, b->start,
            "TS1264: A definite assignment assertion requires a type annotation.");
      }
    }
    if (token_take(l, ":")) {
      b->annotation = parse_binding_type(p, 0);
      if (!(b->flags & F_CONST) && b->annotation->kind == N_TYPE_NAME &&
          !strcmp(b->annotation->text, "unique symbol")) {
        source_diagnostic(
            b->source, b->start,
            "TS1332: A variable whose type is a 'unique symbol' type must be 'const'.");
      }
    }
    if (token_take(l, "=")) {
      if (!frontend_javascript_source(l->source) &&
          (token_is(l, "var") || token_is(l, "const"))) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1109: Expression expected.");
        p->syntax_error = 1;
        p->missing_expression = l->token.start + 1;
        b->b = make(p, N_EMPTY);
      } else {
        unsigned enclosing = p->for_head_depth;
        if (!terminator) {
          p->for_head_depth = p->depth + 1;
        }
        b->b = parse_expression(p, 2);
        p->for_head_depth = enclosing;
      }
      parse_infer_class_name(b->a, b->b);
      if (!b->annotation && b->b->kind == N_YIELD &&
          !frontend_javascript_source(l->source)) {
        check_yield_result(p, b->b);
        if (b->a->kind == N_NAME && initializer_reads(b->b->a, b->a->text, 0)) {
          source_diagnostic(
              l->source, b->a->start,
              "TS7022: '%s' is referenced in its own initializer and needs a type.",
              b->a->text);
        }
      }
      if (b->a->kind == N_NAME && b->b->kind == N_FUNCTION && !b->b->text &&
          !(b->b->flags & F_CLASS)) {
        b->b->name_start = b->a->start;
      }
      if (b->flags & F_DEFINITE) {
        source_error(b->source, b->start,
                     "TS1263: An initialized variable cannot have a definite "
                     "assignment assertion.");
      }
      if (p->ambient && (!(n->flags & F_CONST) || b->annotation)) {
        source_diagnostic(b->source, b->b->start,
                          "TS1039: Initializers are not allowed in ambient contexts.");
      }
    }
    if (n->text &&
        (b->a->kind != N_NAME || (!b->b && (terminator || !token_is(l, "of"))))) {
      if (frontend_javascript_source(l->source)) {
        source_error(b->source, b->start,
                     "TS1155: using requires an initialized identifier.");
      }
      source_diagnostic(b->source, b->start,
                        "TS1155: using requires an initialized identifier.");
    }
    if (p->ambient && !b->annotation && !b->b && b->a->kind == N_NAME) {
      source_diagnostic(b->source, b->a->start,
                        "TS7005: Variable '%s' implicitly has an 'any' type.",
                        b->a->text);
    }
    if (!p->ambient && !b->b && b->a->kind != N_NAME &&
        (terminator || (!token_is(l, "of") && !token_is(l, "in")))) {
      source_diagnostic(b->source, b->start,
                        "TS1182: a destructuring declaration must have an initializer");
    }
    if (frontend_javascript_source(l->source) && (n->flags & F_CONST) && !b->b &&
        (terminator || (!token_is(l, "of") && !token_is(l, "in")))) {
      source_error(b->source, b->start,
                   "TS1155: 'const' declarations must be initialized.");
    }
    b->end = l->token.start;
    parse_append(&n->items, &tail, b);
  } while (binding_separator(p, terminator));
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

/* After an incomplete condition an identifier can begin the following
 * expression statement. Recover up to a stray close parenthesis so the
 * following block and any later statements are still parsed. */
static Node *parse_condition(Parser *p, Node *branch) {
  Lexer *l = &p->lex;
  token_expect(l, "(");
  branch->name_start = l->token.start;
  Node *test = parse_expression(p, 1);
  if (l->token.kind != TOK_NAME || frontend_javascript_source(l->source)) {
    token_expect(l, ")");
    return test;
  }
  source_syntax_diagnostic(l->source, l->token.start, "TS1005: ')' expected.");
  p->syntax_error = 1;
  Node *statement = parse_expression(p, 1);
  if (statement->kind == N_NAME && l->token.kind == TOK_NAME &&
      !l->token.line_break_before) {
    source_syntax_diagnostic(l->source, l->token.start,
                             "TS1434: Unexpected keyword or identifier.");
    parse_expression(p, 1);
    if (token_is(l, ")")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1128: Declaration or statement expected.");
    }
  } else if (token_is(l, ")")) {
    source_syntax_diagnostic(l->source, l->token.start, "TS1005: ';' expected.");
  }
  token_take(l, ")");
  return test;
}

/* Only classes and callable declarations support const type parameters. */
static Node *type_declaration_parameters(Parser *p) {
  Node *params = parse_type_parameters(p);
  for (Node *param = params; param; param = param->next) {
    if (param->flags & F_CONST) {
      source_diagnostic(param->source, param->start,
                        "TS1277: 'const' modifier can only appear on a type parameter "
                        "of a function, method or class.");
    }
  }
  return params;
}

static Node *parse_statement_body(Parser *p);

static int function_signature(Node *n) {
  return n && ((n->kind == N_EMPTY && (n->flags & F_FUNCTION_SIGNATURE)) ||
               (n->kind == N_VARIABLES && (n->flags & F_TEMPLATE) && n->items &&
                n->items->annotation && n->items->annotation->kind == N_TYPE_FUNCTION));
}

static const char *function_signature_name(Node *n) {
  return n->kind == N_VARIABLES ? n->items->a->text : n->text;
}

/* Overload groups are scoped to a statement list, including function bodies
 * and namespace blocks. Keep their types separate from the implementation. */
static void finish_function_signatures(Node *items) {
  for (Node *first = items; first; first = first->next) {
    if (!function_signature(first)) {
      continue;
    }
    Node *last = first;
    const char *name = function_signature_name(first);
    int ordinary = first->kind != N_VARIABLES;
    while (function_signature(last->next) &&
           !strcmp(name, function_signature_name(last->next))) {
      last = last->next;
      ordinary |= last->kind != N_VARIABLES;
    }
    Node *implementation = last->next;
    int body =
        implementation && implementation->kind == N_FUNCTION && implementation->text;
    if (!ordinary && !(body && !strcmp(name, implementation->text))) {
      first = last;
      continue;
    }
    for (Node *sig = first;; sig = sig->next) {
      if (sig->kind == N_VARIABLES) {
        sig->annotation = sig->items->annotation;
        sig->kind = N_EMPTY;
        sig->text = name;
        sig->start = sig->annotation->name_start;
        sig->items = NULL;
        sig->flags |= F_FUNCTION_SIGNATURE;
      }
      if (sig == last) {
        break;
      }
    }
    if (body && !strcmp(name, implementation->text)) {
      Node **tail = &implementation->c;
      for (Node *sig = first;; sig = sig->next) {
        if ((sig->flags & F_EXPORT) != (implementation->flags & F_EXPORT)) {
          source_diagnostic(sig->source, sig->start,
                            "TS2383: Overload signatures must all be exported or "
                            "non-exported.");
        }
        if (sig->flags & F_AMBIENT) {
          source_diagnostic(sig->source, sig->start,
                            "TS2384: Overload signatures must all be ambient or "
                            "non-ambient.");
        }
        Node *copy = source_alloc(sig->source->arena, sizeof *copy);
        *copy = *sig;
        copy->next = NULL;
        *tail = copy;
        tail = &copy->next;
        if (sig == last) {
          break;
        }
      }
    } else {
      source_diagnostic(
          body ? implementation->source : last->source,
          body ? implementation->name_start : last->start,
          body ? "TS2389: Function implementation name must be '%s'."
               : "TS2391: Function implementation is missing or not immediately "
                 "following the declaration.",
          first->text);
      /* An invalid declaration still introduces the declared callable type.
       * This prevents unrelated uses from becoming unknown-name errors. */
      Node *name = source_node(first->source, N_NAME, first->start);
      name->text = first->text;
      first->a = ambient_binding(name, first->annotation)->items;
      Node *annotation = first->annotation;
      for (Node *sig = first; sig != last;) {
        sig = sig->next;
        annotation->next = sig->annotation;
        annotation = sig->annotation;
      }
    }
    first = last;
  }
}

/* Only declarations and blocks in a statement list end here. Function
 * expressions have a body too, but continue in the expression parser. */
static Node *statement_list_item(Parser *p) {
  Node *item = parse_statement(p);
  if ((item->kind == N_BLOCK || item->kind == N_FUNCTION) &&
      !frontend_javascript_source(p->lex.source) && token_is(&p->lex, "=")) {
    assignment_after_block(p, p->lex.token.start);
    lex_next(&p->lex);
  }
  return item;
}

Node *parse_statement(Parser *p) {
  /* Track where the statement appears: import and export declarations are
   * module items, and if, loop and labelled bodies restrict declarations. */
  int outer_nested = p->nested_statement, outer_single = p->single_statement,
      outer_pending = p->pending_single;
  p->nested_statement = p->statement_depth > 0;
  p->single_statement = p->pending_single;
  p->pending_single = 0;
  p->statement_depth++;
  CoverInitializer *outer = p->cover_initializers;
  size_t start = p->lex.token.start;
  Node *result = parse_statement_body(p);
  if (p->syntax_error && p->lex.token.start == start && p->lex.token.kind != TOK_END) {
    lex_next(&p->lex);
  }
  check_initializers(p, outer);
  p->statement_depth--;
  p->nested_statement = outer_nested;
  p->single_statement = outer_single;
  p->pending_single = outer_pending;
  return result;
}

static Node *parse_statement_body(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = make(p, N_EMPTY);
  if (token_take(l, ";")) {
    if (p->ambient) {
      source_diagnostic(l->source, n->start,
                        "TS1036: Statements are not allowed in ambient contexts.");
    }
    return n;
  }
  if (token_take(l, "{")) {
    n->kind = N_BLOCK;
    Node *outer_classes = p->local_classes;
    Node *tail = NULL;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_syntax_error(l->source, l->token.start, "TS1005: '}' expected.");
      }
      /* A member modifier inside a class method commonly follows a missing
       * closing brace. Resume the class member list at that same token. */
      if (p->class_depth && p->function_depth &&
          !frontend_javascript_source(l->source) &&
          (token_is(l, "public") || token_is(l, "protected") ||
           token_is(l, "private"))) {
        Lexer look = *l;
        lex_next(&look);
        if (!look.token.line_break_before && look.token.kind == TOK_NAME) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1128: Declaration or statement expected.");
          p->syntax_error = 1;
          break;
        }
      }
      parse_append(&n->items, &tail, statement_list_item(p));
    }
    finish_function_signatures(n->items);
    p->local_classes = outer_classes;
    return using_scope(n);
  }
  if (token_is(l, "declare")) {
    Lexer look = *l;
    lex_next(&look);
    if (!look.token.line_break_before && token_is(&look, "global")) {
      Lexer body = look;
      lex_next(&body);
      if (token_is(&body, "{")) {
        *l = body;
        int ambient = p->ambient;
        p->ambient = 1;
        Node *block = parse_statement(p);
        p->ambient = ambient;
        Node *augmentation = source_node(l->source, N_BLOCK, look.token.start);
        augmentation->a = block;
        augmentation->next = p->global_augmentations;
        p->global_augmentations = augmentation;
        return block;
      }
    }
    if (!look.token.line_break_before &&
        (token_is(&look, "var") || token_is(&look, "let") || token_is(&look, "const") ||
         token_is(&look, "function") || token_is(&look, "class") ||
         token_is(&look, "abstract") || token_is(&look, "enum") ||
         token_is(&look, "namespace") || token_is(&look, "module") ||
         token_is(&look, "interface") || token_is(&look, "type"))) {
      if (p->nested_statement && !p->namespace_body) {
        source_diagnostic(l->source, n->start, "TS1184: Modifiers cannot appear here.");
      }
      if (p->ambient) {
        source_diagnostic(l->source, n->start,
                          "TS1038: A 'declare' modifier cannot be used in an already "
                          "ambient context.");
      }
      *l = look;
      int ambient = p->ambient;
      p->ambient = 1;
      n = parse_statement_body(p);
      p->ambient = ambient;
      n->flags |= F_AMBIENT;
      return n;
    }
  }
  if (token_take(l, "debugger")) {
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "with")) {
    if (frontend_javascript_source(l->source)) {
      source_syntax_error(l->source, n->start,
                          "TS1101: with statements are not allowed in strict mode");
    }
    source_diagnostic(l->source, n->start,
                      "TS1101: with statements are not allowed in strict mode");
    source_diagnostic(l->source, n->start,
                      "TS2410: The 'with' statement is not supported. All symbols in a "
                      "'with' block will have type 'any'.");
    token_expect(l, "(");
    n->kind = N_EXPR;
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    /* The object expression is checked outside the dynamic scope. TypeScript
     * skips semantic checks on the unsupported statement body. */
    int saved = p->in_with;
    p->in_with = 1;
    parse_statement(p);
    p->in_with = saved;
    return n;
  }
  if (token_take(l, "export")) {
    if (p->namespace_body && token_take(l, "=")) {
      source_diagnostic(l->source, n->start,
                        "TS1063: An export assignment cannot be used in a namespace.");
      parse_expression(p, 2);
      parse_semicolon(p);
      return n;
    }
    while (token_is(l, "export")) {
      source_diagnostic(l->source, l->token.start,
                        "TS1030: 'export' modifier already seen.");
      lex_next(l);
    }
    if (p->nested_statement && !p->ambient && !p->namespace_body) {
      if (token_is(l, "default")) {
        source_error(
            l->source, n->start,
            "TS1258: A default export must be at the top level of a file or module "
            "declaration.");
      }
      if (token_is(l, "var") || token_is(l, "let") || token_is(l, "const") ||
          token_is(l, "function") || token_is(l, "class") || token_is(l, "interface") ||
          token_is(l, "type") || token_is(l, "enum") || token_is(l, "namespace") ||
          token_is(l, "module") || token_is(l, "declare") || token_is(l, "abstract") ||
          token_is(l, "async")) {
        source_diagnostic(l->source, n->start, "TS1184: Modifiers cannot appear here.");
      } else {
        source_error(
            l->source, n->start,
            "TS1474: An export declaration can only be used at the top level of a "
            "module.");
      }
    }
    Lexer enum_look = *l;
    int constant = token_take(&enum_look, "const");
    if (token_take(&enum_look, "enum")) {
      *l = enum_look;
      return parse_enum(p, 1, constant);
    }
    if (token_is(l, "as")) {
      source_error(l->source, n->start,
                   "TS1315: global module exports require a declaration file");
    }
    if (token_take(l, "default")) {
      if (p->namespace_body) {
        source_diagnostic(
            l->source, n->start,
            "TS1319: A default export can only be used in an ECMAScript-style module.");
        if (token_is(l, "function")) {
          return function(p, OPTIONAL_DECLARATION_NAME, 0);
        }
        parse_expression(p, 2);
        parse_semicolon(p);
        return n;
      }
      if (token_is(l, "function")) {
        n = function(p, OPTIONAL_DECLARATION_NAME, 0);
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
    if (p->namespace_body && token_is(l, "declare") &&
        token_is(&export_look, "module")) {
      lex_next(&export_look);
      if (export_look.token.kind == TOK_STRING) {
        source_diagnostic(
            l->source, n->start,
            "TS2668: Export modifier cannot be applied to ambient modules.");
      }
    }
    n = parse_statement_body(p);
    class_declaration_binding(n)->flags |= F_EXPORT;
    if (!p->ambient && n->kind == N_VARIABLES &&
        !frontend_javascript_source(l->source)) {
      for (Node *b = n->items; b; b = b->next) {
        if (!b->annotation && !b->b && b->a->kind == N_NAME) {
          source_diagnostic(b->source, b->a->start,
                            "TS7005: Variable '%s' implicitly has an 'any' type.",
                            b->a->text);
        }
      }
    }
    return n;
  }
  if (token_is(l, "@") && frontend_javascript_source(l->source) &&
      !web_script(l->source)) {
    return parse_class(p, 1, 0);
  }
  if (token_is(l, "@")) {
    Lexer look = *l;
    lex_next(&look);
    if (parse_keyword(&look) && !token_is(&look, "this") && !token_is(&look, "super")) {
      *l = look;
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
      return n;
    }
    ClassDecorator *list = class_decorators(p, NULL, NULL);
    if (token_is(l, "using")) {
      source_diagnostic(l->source, n->start, "TS1206: Decorators are not valid here.");
      return variables(p, 1);
    }
    int flags = token_take(l, "export") ? F_EXPORT : 0;
    if (flags && token_take(l, "default")) {
      flags |= F_DEFAULT;
    }
    int abstract = token_take(l, "abstract");
    if (!token_is(l, "class")) {
      if (token_is(l, "function") || token_is(l, "interface") || token_is(l, "type") ||
          token_is(l, "namespace") || token_is(l, "module") || token_is(l, "enum") ||
          token_is(l, "const") || token_is(l, "let") || token_is(l, "var")) {
        source_error(l->source, n->start, "TS1206: Decorators are not valid here.");
      }
      source_syntax_error(l->source, l->previous_end,
                          "TS1146: expected a declaration after decorator");
    }
    return decorated_class(p, list, 0, flags, abstract);
  }
  if (token_is(l, "abstract")) {
    Lexer look = *l;
    lex_next(&look);
    if (!look.token.line_break_before && token_is(&look, "class")) {
      *l = look;
      return parse_class(p, 1, 1);
    }
    if (!look.token.line_break_before && token_is(&look, "interface")) {
      source_diagnostic(l->source, l->token.start,
                        "TS1242: 'abstract' modifier cannot appear here.");
      *l = look;
      return parse_statement_body(p);
    }
  }
  if (token_is(l, "class")) {
    return parse_class(p, 1, 0);
  }
  if (token_is(l, "import")) {
    Lexer look = *l;
    lex_next(&look);
    if (!token_is(&look, "(") && !token_is(&look, ".")) {
      /* An import equals assignment may appear inside a namespace body. */
      int assignment = 0;
      if (look.token.kind == TOK_NAME) {
        Lexer after = look;
        lex_next(&after);
        assignment = token_is(&after, "=");
      }
      if (p->nested_statement && !assignment && !p->ambient && !p->namespace_body) {
        source_error(
            l->source, n->start,
            "TS1473: An import declaration can only be used at the top level of a "
            "module.");
      }
      return import(p);
    }
  }
  if (token_is(l, "async") && !l->token.escaped) {
    Lexer look = *l;
    lex_next(&look);
    if (!look.token.line_break_before && token_is(&look, "function")) {
      lex_next(l);
      return function(p, 1, 1);
    }
  }
  if (token_is(l, "function")) {
    return function(p, 1, 0);
  }
  if (token_is(l, "const")) {
    Lexer look = *l;
    lex_next(&look);
    if (token_take(&look, "enum")) {
      *l = look;
      return parse_enum(p, 0, 1);
    }
  }
  int lexical = token_is(l, "let");
  if (lexical && !frontend_javascript_source(l->source)) {
    Lexer after = *l;
    lex_next(&after);
    lexical =
        after.token.kind == TOK_NAME || token_is(&after, "[") || token_is(&after, "{");
  }
  if (token_is(l, "const") || lexical || token_is(l, "var") ||
      using_declaration(p, 0)) {
    return variables(p, 1);
  }
  /* Only a leading identifier can introduce a label or a type alias. Looking
   * ahead in any other token position could lex into a later template. */
  Lexer type_look = *l;
  int leading_name = l->token.kind == TOK_NAME;
  if (leading_name) {
    lex_next(&type_look);
  }
  if (leading_name && token_is(&type_look, "{") && !type_look.token.line_break_before &&
      !frontend_javascript_source(l->source)) {
    /* A declaration keyword joined to the declared identifier is a single
     * token. Leave the following block in statement grammar. */
    static const char *const keywords[] = {"interface", "namespace", "module",
                                           "class",     "enum",      NULL};
    for (int i = 0; keywords[i]; i++) {
      size_t length = strlen(keywords[i]);
      if (!strncmp(l->token.text, keywords[i], length) &&
          isupper((unsigned char)l->token.text[length])) {
        source_syntax_diagnostic(
            l->source, l->token.start,
            "TS1435: Unknown keyword or identifier. Did you mean '%s %s'?", keywords[i],
            l->token.text + length);
        p->syntax_error = 1;
        *l = type_look;
        return n;
      }
    }
  }
  if (leading_name && token_is(&type_look, ":")) {
    if (p->static_block && token_is(l, "await") &&
        !frontend_javascript_source(l->source)) {
      source_syntax_diagnostic(l->source, type_look.token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
    }
    const char *label = parse_name(p);
    token_expect(l, ":");
    n->text = label;
    n->number = p->jump_depth;
    for (Node *outer = p->labels; outer && outer->number == n->number;
         outer = outer->next) {
      if (!strcmp(outer->text, label)) {
        source_error(n->source, n->start, "TS1114: Duplicate label '%s'.", label);
      }
    }
    n->next = p->labels;
    p->labels = n;
    /* A continue may only jump to a label of an iteration statement. Look
     * past stacked labels to the statement itself. */
    const char *iteration_label = label;
    Lexer label_look = *l;
    for (;;) {
      if (label_look.token.kind == TOK_NAME) {
        Lexer after = label_look;
        lex_next(&after);
        if (token_is(&after, ":")) {
          iteration_label = label_look.token.text;
          lex_next(&label_look);
          lex_next(&label_look);
          continue;
        }
      }
      break;
    }
    if (token_is(&label_look, "for") || token_is(&label_look, "while") ||
        token_is(&label_look, "do")) {
      /* The innermost label names the shared iteration target. */
      n->a = class_node(n, N_NAME, iteration_label);
    }
    /* A label inside a single-statement body keeps that restriction for its
     * target; a label in statement-list position marks its own chain. */
    p->pending_single = p->single_statement && p->single_statement != 4 ? 3 : 4;
    if (!frontend_javascript_source(l->source)) {
      Lexer after = *l;
      lex_next(&after);
      int namespace_decl = (token_is(l, "namespace") || token_is(l, "module")) &&
                           after.token.kind == TOK_NAME;
      int named = after.token.kind == TOK_NAME && !after.token.line_break_before;
      if (token_is(l, "function") || token_is(l, "class") || token_is(l, "enum") ||
          token_is(l, "var") || token_is(l, "const") || namespace_decl ||
          (named && (token_is(l, "type") || token_is(l, "interface") ||
                     (token_is(l, "async") && token_is(&after, "function")))) ||
          (token_is(l, "let") &&
           (named || token_is(&after, "{") || token_is(&after, "[")))) {
        source_diagnostic(l->source, n->start, "TS1344: A label is not allowed here.");
        if (namespace_decl) {
          source_diagnostic(l->source, l->token.start,
                            "TS1235: A namespace declaration is only allowed at the "
                            "top level of a namespace or module.");
        }
        /* Keep parsing the declaration as a whole after rejecting its label. */
        p->pending_single = 0;
      }
    }
    Node *target = parse_statement(p);
    p->labels = n->next;
    if (target->kind == N_FOR || target->kind == N_WHILE || target->kind == N_DO ||
        target->kind == N_FOR_OF || target->kind == N_FOR_IN ||
        target->kind == N_SWITCH) {
      if (!target->text) {
        target->text = label;
        return target;
      }
      if (n->a || !strcmp(target->text, label)) {
        return target;
      }
    }
    /* A labelled statement supplies a named break target, without capturing
     * an unlabelled break from an enclosing loop. */
    n->kind = N_BLOCK;
    n->items = target;
    n->next = NULL;
    return n;
  }
  if (leading_name && token_is(l, "type") && !type_look.token.line_break_before &&
      type_look.token.kind == TOK_NAME) {
    lex_next(l);
    n->kind = N_TYPE;
    if (predefined_type_name(l)) {
      if (parse_keyword(l)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS2457: Type alias name cannot be '%s'.",
                                 l->token.text);
        p->syntax_error = 1;
      } else {
        source_diagnostic(l->source, l->token.start,
                          "TS2457: Type alias name cannot be '%s'.", l->token.text);
      }
    }
    n->name_start = l->token.start;
    n->text = parse_name(p);
    if (parse_keyword(&type_look) && token_is(l, "=")) {
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1109: Expression expected.");
      p->syntax_error = 1;
    }
    n->type_parameters = type_declaration_parameters(p);
    token_expect(l, "=");
    int intrinsic = token_is(l, "intrinsic");
    if (intrinsic) {
      Lexer look = *l;
      lex_next(&look);
      intrinsic = !token_is(&look, ".");
    }
    if (intrinsic) {
      n->annotation = make(p, N_TYPE_INTRINSIC);
      lex_next(l);
      size_t count = 0;
      for (Node *parameter = n->type_parameters; parameter;
           parameter = parameter->next) {
        count++;
      }
      int valid = count == 0 ? !strcmp(n->text, "BuiltinIteratorReturn")
                             : count == 1 && (!strcmp(n->text, "Uppercase") ||
                                              !strcmp(n->text, "Lowercase") ||
                                              !strcmp(n->text, "Capitalize") ||
                                              !strcmp(n->text, "Uncapitalize") ||
                                              !strcmp(n->text, "NoInfer"));
      if (!valid) {
        source_diagnostic(n->source, n->annotation->start,
                          "TS2795: The 'intrinsic' keyword can only be used to "
                          "declare compiler provided intrinsic types.");
      }
    } else {
      n->annotation = parse_type(p);
    }
    if (n->annotation->kind == N_TYPE_NAME &&
        !strcmp(n->annotation->text, "unique symbol")) {
      source_diagnostic(n->source, n->annotation->start,
                        "TS1335: 'unique symbol' types are not allowed here.");
    }
    parse_semicolon(p);
    return n;
  }
  if (leading_name && !type_look.token.line_break_before &&
      (token_is(&type_look, "interface") || token_is(&type_look, "namespace") ||
       token_is(&type_look, "module") || token_is(&type_look, "class") ||
       token_is(&type_look, "function") || token_is(&type_look, "var") ||
       token_is(&type_look, "let") || token_is(&type_look, "const") ||
       token_is(&type_look, "enum") || token_is(&type_look, "type")) &&
      (token_is(l, "public") || token_is(l, "private") || token_is(l, "protected") ||
       token_is(l, "static"))) {
    source_diagnostic(l->source, l->token.start,
                      "TS1044: '%s' modifier cannot appear on a declaration here.",
                      l->token.text);
    *l = type_look;
    return parse_statement_body(p);
  }
  if (!frontend_javascript_source(l->source) && !type_look.token.line_break_before &&
      type_look.token.kind == TOK_NAME &&
      (token_is(l, "public") || token_is(l, "private") || token_is(l, "protected"))) {
    source_syntax_diagnostic(l->source, l->token.start,
                             "TS1128: Declaration or statement expected.");
    p->syntax_error = 1;
    *l = type_look;
    return n;
  }
  if (!type_look.token.line_break_before && token_take(l, "interface")) {
    if (predefined_type_name(l)) {
      if (parse_keyword(l)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS2427: Interface name cannot be '%s'.",
                                 l->token.text);
      } else {
        source_diagnostic(l->source, l->token.start,
                          "TS2427: Interface name cannot be '%s'.", l->token.text);
      }
    }
    n->kind = N_INTERFACE;
    n->name_start = l->token.start;
    n->text = parse_name(p);
    n->type_parameters = type_declaration_parameters(p);
    int heritage = heritage_clause(l, "extends");
    int invalid_heritage = 0;
    if (token_is(l, "implements")) {
      source_diagnostic(
          l->source, l->token.start,
          "TS1176: Interface declaration cannot have 'implements' clause.");
      lex_next(l);
      heritage = 1;
      invalid_heritage = 1;
    }
    if (heritage) {
      n->a = parse_heritage_type(p);
      if (token_is(l, "?.")) {
        source_error(l->source, n->a->start,
                     "TS2499: An interface can only extend an identifier or qualified "
                     "name with optional type arguments.");
      }
      while (heritage_comma(l)) {
        Node *both = make(p, N_TYPE_INTERSECTION);
        both->a = n->a;
        both->b = parse_heritage_type(p);
        n->a = both;
      }
      while (token_is(l, "extends")) {
        source_diagnostic(l->source, l->token.start,
                          "TS1172: 'extends' clause already seen.");
        lex_next(l);
        do {
          parse_heritage_type(p);
        } while (token_take(l, ","));
      }
    }
    if (invalid_heritage) {
      n->a = NULL;
    }
    int outer_this = p->this_type_context;
    p->this_type_context = THIS_TYPE_INTERFACE;
    n->annotation = parse_type(p);
    p->this_type_context = outer_this;
    for (Node *member = n->annotation->items; member; member = member->next) {
      computed_key_types(member->d, n->type_parameters, 0);
    }
    return n;
  }
  if (token_take(l, "return")) {
    n->kind = N_RETURN;
    /* Web scripts are wrapped in a host entry function and their runtime
     * document modules replay statements inside function contexts. */
    if (p->static_block && !frontend_javascript_source(l->source)) {
      source_diagnostic(
          l->source, n->start,
          "TS18041: A 'return' statement cannot be used inside a class static block.");
      n->kind = N_EXPR;
    } else if (!p->function_depth && !p->in_with && !web_script(l->source)) {
      const char *message =
          "TS1108: A 'return' statement can only be used within a function body.";
      if (frontend_javascript_source(l->source)) {
        source_syntax_error(l->source, n->start, "%s", message);
      }
      source_diagnostic(l->source, n->start, "%s", message);
    }
    if (!l->token.line_break_before && !token_is(l, ";") && !token_is(l, "}") &&
        l->token.kind != TOK_END) {
      n->a = parse_expression(p, 1);
      check_yield_result(p, n->a);
    }
    if (n->kind == N_EXPR && !n->a) {
      n->kind = N_EMPTY;
    }
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "throw")) {
    n->kind = N_THROW;
    if (l->token.line_break_before) {
      source_error(l->source, n->start, "TS1142: Line break not permitted here.");
    }
    n->a = parse_expression(p, 1);
    parse_semicolon(p);
    return n;
  }
  /* A detached handler still owns its following block. Recover an empty
   * try body so the next statement is parsed in the enclosing scope. */
  int detached_handler = !frontend_javascript_source(l->source) &&
                         (token_is(l, "catch") || token_is(l, "finally"));
  if (detached_handler || token_take(l, "try")) {
    n->kind = N_TRY;
    if (l->token.kind == TOK_END && !frontend_javascript_source(l->source)) {
      source_syntax_error(l->source, l->token.start, "TS1005: '{' expected.");
    }
    if (detached_handler) {
      source_syntax_diagnostic(l->source, n->start, "TS1005: 'try' expected.");
      p->syntax_error = 1;
      n->a = make(p, N_BLOCK);
    } else {
      n->a = parse_statement(p);
    }
    if (n->a->kind != N_BLOCK) {
      source_error(l->source, n->start, "try requires a block body");
    }
    if (token_take(l, "catch")) {
      if (token_take(l, "(")) {
        if (token_is(l, ")") && !frontend_javascript_source(l->source)) {
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1003: Identifier expected.");
          p->syntax_error = 1;
        } else if (token_is(l, "#")) {
          size_t hash_at = l->token.start;
          token_take(l, "#");
          const char *key = private_identifier(p, hash_at);
          source_diagnostic(
              l->source, hash_at,
              "TS18029: Private identifiers are not allowed in variable declarations.");
          n->b = make(p, N_NAME);
          n->b->name_start = hash_at;
          n->b->text = key ? key : "?";
        } else {
          n->b = parse_pattern(p);
        }
        if (!frontend_javascript_source(l->source) && token_take(l, ":")) {
          Node *type = parse_type(p);
          if (!type->text ||
              (strcmp(type->text, "any") && strcmp(type->text, "unknown"))) {
            source_diagnostic(l->source, type->start,
                              "TS1196: Catch clause variable type annotation must be "
                              "'any' or 'unknown' if specified.");
          }
          n->b->annotation = type;
        }
        token_expect(l, ")");
      }
      n->c = parse_statement(p);
      if (n->c->kind != N_BLOCK) {
        source_error(l->source, n->start, "catch requires a block body");
      }
    }
    if (token_take(l, "finally")) {
      if (!frontend_javascript_source(l->source) && !token_is(l, "{")) {
        source_syntax_diagnostic(l->source, l->token.start, "TS1005: '{' expected.");
        p->syntax_error = 1;
        return n;
      }
      n->d = parse_statement(p);
      if (n->d->kind != N_BLOCK) {
        source_error(l->source, n->start, "finally requires a block body");
      }
    }
    if (!n->c && !n->d) {
      if (frontend_javascript_source(l->source)) {
        source_error(l->source, n->start, "try requires a catch or finally clause");
      }
      source_syntax_diagnostic(l->source, l->token.start,
                               "TS1472: 'catch' or 'finally' expected.");
      p->syntax_error = 1;
    }
    return n;
  }
  if (token_take(l, "if")) {
    n->kind = N_IF;
    n->a = parse_condition(p, n);
    p->pending_single = 1;
    n->b = parse_statement(p);
    if (token_take(l, "else")) {
      p->pending_single = 1;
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
    p->switch_depth++;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated switch");
      }
      if (token_is(l, "case") || token_is(l, "default")) {
        Node *label = make(p, N_CASE);
        if (token_take(l, "case")) {
          label->name_start = l->token.start;
          label->a = parse_expression(p, 1);
          label->end = l->token.start;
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
          source_syntax_diagnostic(l->source, l->token.start,
                                   "TS1130: 'case' or 'default' expected.");
          p->syntax_error = 1;
          break;
        }
        parse_append(&n->b->items, &tail, parse_statement(p));
      }
    }
    p->switch_depth--;
    return n;
  }
  if (token_take(l, "do")) {
    n->kind = N_DO;
    p->loop_depth++;
    p->pending_single = 2;
    n->b = parse_statement(p);
    p->loop_depth--;
    token_expect(l, "while");
    token_expect(l, "(");
    n->name_start = l->token.start;
    n->a = parse_expression(p, 1);
    token_expect(l, ")");
    token_take(l, ";");
    return n;
  }
  if (token_take(l, "while")) {
    n->kind = N_WHILE;
    n->a = parse_condition(p, n);
    p->loop_depth++;
    p->pending_single = 2;
    n->b = parse_statement(p);
    p->loop_depth--;
    return n;
  }
  if (token_take(l, "for")) {
    n->kind = N_FOR;
    size_t await_start = l->token.start;
    if (token_take(l, "await")) {
      if (p->static_block && !frontend_javascript_source(l->source)) {
        source_diagnostic(
            l->source, await_start,
            "TS18038: 'for await' loops cannot be used inside a class static block.");
        n->flags |= F_STATIC_BLOCK;
      } else if (p->function_depth && !p->async_body) {
        source_error(l->source, n->start,
                     "TS1103: for await requires an async context");
      }
      n->flags |= F_ASYNC;
    }
    token_expect(l, "(");
    int async_target = token_is(l, "async");
    if (!token_is(l, ";")) {
      if (token_is(l, "let") || token_is(l, "const") || token_is(l, "var") ||
          using_declaration(p, 1)) {
        n->a = variables(p, 0);
      } else {
        unsigned enclosing = p->for_head_depth;
        p->for_head_depth = p->depth + 1;
        n->a = parse_expression(p, 1);
        p->for_head_depth = enclosing;
      }
    }
    int invalid_in_pattern =
        n->a && (n->a->kind == N_ARRAY || n->a->kind == N_OBJECT) &&
        token_is(l, "in") && !frontend_javascript_source(l->source);
    if (invalid_in_pattern) {
      source_diagnostic(l->source, n->a->start,
                        "TS2491: for-in does not allow a destructuring pattern.");
    }
    if ((n->flags & F_ASYNC) && !token_is(l, "of")) {
      source_error(l->source, n->start, "for await requires an of clause");
    }
    if (token_is(l, "of") || token_is(l, "in")) {
      n->kind = token_is(l, "of") ? N_FOR_OF : N_FOR_IN;
      if (async_target && n->kind == N_FOR_OF && !(n->flags & F_ASYNC) && n->a &&
          n->a->kind == N_NAME && !strcmp(n->a->text, "async")) {
        const char *message =
            "TS1106: The left-hand side of a 'for...of' statement may not be 'async'.";
        if (frontend_javascript_source(l->source)) {
          source_syntax_error(l->source, n->a->start, "%s", message);
        }
        source_diagnostic(l->source, n->a->start, "%s", message);
      }
      /* The head reference is rewritten below; reject import.meta first. */
      if (n->kind == N_FOR_OF && frontend_javascript_source(l->source) && n->a &&
          n->a->kind == N_GET && n->a->text && !strcmp(n->a->text, "meta") && n->a->a &&
          n->a->a->kind == N_NAME && n->a->a->text &&
          !strcmp(n->a->a->text, "import")) {
        source_error(
            l->source, n->a->start,
            "TS1185: 'import.meta' cannot be the target of a 'for...of' loop.");
      }
      Node *assignment = NULL;
      /* An invalid target still has its own type and name diagnostics. Keep
       * it in the unused increment slot instead of synthesizing a write. */
      if (n->a && !frontend_javascript_source(l->source) &&
          (n->a->kind == N_POSTFIX || n->a->kind == N_UNARY ||
           (n->a->kind == N_NAME && !strcmp(n->a->text, "this")) ||
           n->a->kind == N_CALL || n->a->kind == N_BINARY || n->a->kind == N_NUMBER ||
           n->a->kind == N_STRING || n->a->kind == N_BOOL || n->a->kind == N_NULL)) {
        n->c = n->a;
        n->a = class_node(n->c, N_VARIABLES, NULL);
      }
      if (n->a &&
          (n->a->kind == N_NAME || n->a->kind == N_GET || n->a->kind == N_INDEX ||
           n->a->kind == N_ARRAY || n->a->kind == N_OBJECT)) {
        if (n->a->kind == N_ARRAY || n->a->kind == N_OBJECT) {
          assignment_pattern(n->a);
        }
        /* The reference (including a computed receiver) is evaluated anew on
         * each iteration, after obtaining the next value. */
        char *key = source_alloc(l->source->arena, 48);
        snprintf(key, 48, "[[Iteration%zu]]", n->start);
        assignment = class_node(n->a, N_EXPR, NULL);
        assignment->a = class_node(n->a, N_BINARY, "=");
        assignment->a->a = n->a;
        assignment->a->flags |= n->kind == N_FOR_IN ? F_FOR_IN_WRITE : F_FOR_OF_WRITE;
        assignment->a->b = class_node(n->a, N_NAME, key);
        n->a = class_binding(class_node(n->a, N_NAME, key), NULL);
      }
      if (!n->a || n->a->kind != N_VARIABLES) {
        source_error(l->source, n->start,
                     "TS2403: iteration requires a single uninitialized binding");
      }
      Node *binding = n->a->items;
      if (binding && binding->next) {
        source_diagnostic(binding->next->source, binding->next->start,
                          n->kind == N_FOR_OF
                              ? "TS1188: Only a single variable declaration is allowed "
                                "in a 'for...of' statement."
                              : "TS1091: Only a single variable declaration is allowed "
                                "in a 'for...in' statement.");
      } else if (binding && binding->b) {
        source_diagnostic(binding->source, binding->start,
                          n->kind == N_FOR_OF
                              ? "TS1190: The variable declaration of a 'for...of' "
                                "statement cannot have an initializer."
                              : "TS1189: The variable declaration of a 'for...in' "
                                "statement cannot have an initializer.");
      } else if (binding && binding->annotation) {
        source_diagnostic(binding->source, binding->start,
                          n->kind == N_FOR_OF
                              ? "TS2483: The left-hand side of a 'for...of' statement "
                                "cannot use a type annotation."
                              : "TS2404: The left-hand side of a 'for...in' statement "
                                "cannot use a type annotation.");
      }
      lex_next(l);
      /* The iterable is an AssignmentExpression: commas end the head. */
      n->b = parse_expression(p, n->kind == N_FOR_OF ? 2 : 1);
      token_expect(l, ")");
      p->loop_depth++;
      p->pending_single = 5;
      n->d = parse_statement(p);
      p->loop_depth--;
      if (n->a->text && !strcmp(n->a->text, "using")) {
        /* Keep the lexical name in the head so it shadows outer bindings
         * while evaluating the iterable. Register its value in the per-step
         * disposal scope, including on break and continue. */
        Node *name = n->a->items->a;
        assignment = class_binding(class_node(n, N_NAME, "[[UsingValue]]"),
                                   class_node(name, N_NAME, name->text));
        assignment->text = n->a->text;
        assignment->flags |= n->a->flags & F_ASYNC;
        n->a->text = NULL;
      }
      /* A rejected assignment pattern has no per-iteration assignment to
       * type check. The source expression and body still need checking. */
      if (assignment && !invalid_in_pattern) {
        assignment->next = n->d;
        n->d = class_node(assignment, N_BLOCK, NULL);
        n->d->items = assignment;
        n->d = using_scope(n->d);
      }
      return n;
    }
    token_expect(l, ";");
    if (!token_is(l, ";")) {
      n->name_start = l->token.start;
      n->b = parse_expression(p, 1);
    }
    token_expect(l, ";");
    if (!token_is(l, ")")) {
      n->c = parse_expression(p, 1);
    }
    token_expect(l, ")");
    p->loop_depth++;
    p->pending_single = 5;
    n->d = parse_statement(p);
    p->loop_depth--;
    if (n->a && n->a->kind == N_VARIABLES && n->a->text &&
        !strcmp(n->a->text, "using")) {
      Node *scope = class_node(n, N_BLOCK, NULL);
      scope->items = n->a;
      n->a = NULL;
      scope->items->next = n;
      return using_scope(scope);
    }
    return n;
  }
  if (token_is(l, "break") || token_is(l, "continue")) {
    n->kind = token_is(l, "break") ? N_BREAK : N_CONTINUE;
    lex_next(l);
    const char *error = NULL;
    int crossing = 0;
    if (l->token.kind == TOK_NAME && !l->token.line_break_before) {
      if (p->static_block && token_is(l, "await") &&
          !frontend_javascript_source(l->source)) {
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1003: Identifier expected.");
        p->syntax_error = 1;
        return n;
      }
      n->text = parse_name(p);
      Node *label = p->labels;
      while (label && strcmp(label->text, n->text)) {
        label = label->next;
      }
      if (label && label->number != p->jump_depth) {
        crossing = 1;
      } else if (!label || (n->kind == N_CONTINUE && !label->a)) {
        error = n->kind == N_CONTINUE
                    ? "TS1115: A 'continue' statement can only jump to a label of an "
                      "enclosing iteration statement."
                    : "TS1116: A 'break' statement can only jump to a label of an "
                      "enclosing statement.";
      } else if (label->a) {
        n->text = label->a->text;
      }
    } else if (!p->loop_depth && (n->kind == N_CONTINUE || !p->switch_depth)) {
      crossing = p->jump_depth && !frontend_javascript_source(l->source);
      error =
          n->kind == N_CONTINUE
              ? "TS1104: A 'continue' statement can only be used within an enclosing "
                "iteration statement."
              : "TS1105: A 'break' statement can only be used within an enclosing "
                "iteration or switch statement.";
    }
    if (crossing) {
      error = "TS1107: Jump target cannot cross function boundary.";
    }
    if (error) {
      if (frontend_javascript_source(l->source)) {
        source_error(l->source, n->start, error);
      }
      source_diagnostic(l->source, n->start, "%s", error);
      /* The invalid jump has no target. Keep checking subsequent statements
       * without making them unreachable or attempting to lower the jump. */
      n->kind = N_EMPTY;
    }
    parse_semicolon(p);
    return n;
  }
  if (token_take(l, "enum")) {
    return parse_enum(p, 0, 0);
  }
  if (p->ambient && token_is(&type_look, "`") && token_take(l, "module")) {
    source_syntax_diagnostic(l->source, l->token.start,
                             "TS1443: Module declaration names may only use single or "
                             "double quoted strings.");
    p->syntax_error = 1;
    template(p, NULL);
    if (token_take(l, ";")) {
      return n;
    }
    return parse_statement(p);
  }
  if (!type_look.token.line_break_before && type_look.token.kind == TOK_STRING &&
      token_take(l, "module")) {
    if (!p->ambient) {
      source_diagnostic(l->source, l->token.start,
                        "TS1035: Only ambient modules can use quoted names.");
    }
    int nested = p->namespace_body;
    if (nested) {
      source_diagnostic(
          l->source, l->token.start,
          "TS2435: Ambient modules cannot be nested in other modules or namespaces.");
    }
    const char *module = l->token.text;
    if (p->ambient && !nested &&
        (!strncmp(module, "./", 2) || !strncmp(module, "../", 3) ||
         !strcmp(module, ".") || !strcmp(module, ".."))) {
      source_diagnostic(
          l->source, l->token.start,
          "TS2436: Ambient module declaration cannot specify relative module name.");
    }
    const char *star = strchr(l->token.text, '*');
    if (star && strchr(star + 1, '*')) {
      source_diagnostic(l->source, l->token.start,
                        "TS5061: Pattern '%s' can have at most one '*' character.",
                        l->token.text);
    }
    parse_name(p);
    if (token_take(l, ";")) {
      return n;
    }
    token_expect(l, "{");
    n->kind = N_BLOCK;
    Node *tail = NULL;
    int other_exports = 0;
    size_t assignment_start = 0;
    while (!token_take(l, "}")) {
      Lexer look = *l;
      if (token_take(&look, "export") && token_take(&look, "=")) {
        assignment_start = l->token.start;
        *l = look;
        Node *assignment = make(p, N_EXPR);
        assignment->a = parse_expression(p, 2);
        parse_semicolon(p);
        parse_append(&n->items, &tail, assignment);
      } else {
        other_exports |= token_is(l, "export");
        parse_append(&n->items, &tail, parse_statement(p));
      }
    }
    if (assignment_start && other_exports) {
      source_diagnostic(l->source, assignment_start,
                        "TS2309: An export assignment cannot be used in a module with "
                        "other exported elements.");
    }
    if (nested) {
      n->kind = N_EMPTY;
      n->items = NULL;
    }
    return n;
  }
  if (type_look.token.kind == TOK_NAME && !type_look.token.line_break_before &&
      (token_take(l, "namespace") || token_take(l, "module"))) {
    return parse_namespace(p);
  }
  n->kind = N_EXPR;
  n->a = parse_expression(p, 1);
  if (!frontend_javascript_source(l->source) && !l->token.line_break_before) {
    if (token_is(l, ":") && n->a->kind == N_CALL) {
      parse_expected(p, ";");
      lex_next(l);
      if (l->token.kind == TOK_NAME) {
        Token result = l->token;
        parse_type(p);
        if (token_is(l, "{")) {
          source_syntax_diagnostic(l->source, result.start,
                                   "TS1434: Unexpected keyword or identifier.");
        }
      }
      token_take(l, ";");
      return n;
    }
    if (n->a->kind == N_NAME && l->token.kind == TOK_NAME && !parse_keyword(l)) {
      Lexer after = *l;
      lex_next(&after);
      if (!after.token.line_break_before && parse_keyword(&after)) {
        source_syntax_diagnostic(l->source, n->a->start,
                                 "TS1434: Unexpected keyword or identifier.");
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1128: Declaration or statement expected.");
        p->syntax_error = 1;
        *l = after;
        return n;
      }
    }
  }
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

Node *source_parse(Source *s, int website) {
  Parser p = {.lex = {.source = s}, .website = website};
  /* Module sources are strict-mode code. Plain scripts become strict only
   * through a directive prologue. */
  if (frontend_javascript_source(s) && !web_script(s)) {
    p.strict = 1;
    size_t length = strlen(s->path);
    p.module = length >= 4 && !strcmp(s->path + length - 4, ".mjs");
  } else if (frontend_javascript_source(s)) {
    Lexer look = p.lex;
    lex_next(&look);
    while (look.token.kind == TOK_STRING) {
      if (!strcmp(look.token.text, "use strict")) {
        p.strict = 1;
        break;
      }
      lex_next(&look);
      if (look.token.kind == TOK_STRING || token_take(&look, ";")) {
        continue;
      }
      break;
    }
  }
  lex_next(&p.lex);
  Node *root = source_node(s, N_BLOCK, 0), *tail = NULL;
  size_t length = strlen(s->path);
  p.module_body = root;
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
    if ((token_is(&p.lex, "}") || token_is(&p.lex, ")") || token_is(&p.lex, "]")) &&
        !frontend_javascript_source(s)) {
      source_syntax_diagnostic(s, p.lex.token.start,
                               "TS1128: Declaration or statement expected.");
      p.syntax_error = 1;
      lex_next(&p.lex);
      continue;
    }
    parse_append(&root->items, &tail, statement_list_item(&p));
  }
  /* Imports and exports anywhere at top level change the strict-mode
   * context even for declarations preceding the first module marker. */
  if (p.strict_identifiers || p.global_augmentations) {
    int module = 0;
    for (Node *item = root->items; item; item = item->next) {
      if (item->kind == N_IMPORT || item->kind == N_EXPORT ||
          (item->flags & F_EXPORT)) {
        module = 1;
      }
    }
    for (Node *id = p.strict_identifiers; id; id = id->next) {
      source_diagnostic(
          s, id->start,
          module
              ? "TS1214: Identifier expected. '%s' is a reserved word in strict mode. "
                "Modules are automatically in strict mode."
              : "TS1212: Identifier expected. '%s' is a reserved word in strict mode.",
          id->text);
    }
    for (Node *aug = p.global_augmentations; aug; aug = aug->next) {
      if (!module) {
        source_diagnostic(
            s, aug->start,
            "TS2669: Augmentations for the global scope can only be directly nested in "
            "external modules or ambient module declarations.");
      }
      for (Node *stmt = aug->a->items; stmt; stmt = stmt->next) {
        if (stmt->kind == N_EXPORT && !stmt->text) {
          stmt->flags |= F_AMBIENT;
        }
      }
    }
  }
  finish_function_signatures(root->items);
  if (p.syntax_error) {
    source_finish_diagnostics(s->arena);
  }
  parse_append(&root->items, &tail, p.synthetic_imports);
  // A browser cache key is not part of the name on disk. Document modules
  // have their own URL resolver and keep the complete specifier.
  if (frontend_javascript_source(s) && !web_script(s)) {
    Node *scope = using_scope(root);
    if (scope != root) {
      /* Keep imports and exports visible for module linking. Only execution
       * of the module statements belongs inside the disposal guard. */
      Node *stack = scope->items;
      root->d = stack->next;
      root->d->a = NULL;
      stack->next = root->items;
      root->items = stack;
    }
    for (Node *item = root->items; item; item = item->next) {
      if (item->kind == N_IMPORT && item->text && item->text[0] == '.') {
        const char *suffix = strpbrk(item->text, "?#");
        if (suffix) {
          item->text = source_text(s->arena, item->text, suffix - item->text);
        }
      }
    }
  }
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
    /* The host populates this private realm with module, worker or worklet
     * bindings at execution time. It is not the source module's globalThis. */
    binding->items->annotation = class_node(entry, N_TYPE_NAME, "any");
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
