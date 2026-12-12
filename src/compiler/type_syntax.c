#include "parser.h"
#include <string.h>

void parse_append(Node **head, Node **tail, Node *node) {
  if (!node) {
    return;
  }
  if (*tail) {
    (*tail)->next = node;
  } else {
    *head = node;
  }
  while (node->next) {
    node = node->next;
  }
  *tail = node;
}

const char *parse_name(Parser *p) {
  if (p->lex.token.kind != TOK_NAME && p->lex.token.kind != TOK_STRING &&
      p->lex.token.kind != TOK_NUMBER) {
    source_error(p->lex.source, p->lex.token.start, "expected a name");
  }
  const char *name = p->lex.token.text;
  lex_next(&p->lex);
  return name;
}

static Node *signature(Parser *p, int constructor, const char *separator) {
  Lexer *l = &p->lex;
  Node *fn = source_node(l->source, N_TYPE_FUNCTION, l->token.start);
  fn->flags = constructor ? F_CONSTRUCT : 0;
  fn->items = parse_parameters(p, 1);
  token_expect(l, separator);
  fn->a = parse_type(p);
  return fn;
}

Node *parse_type_parameters(Parser *p) {
  Lexer *l = &p->lex;
  if (!token_take(l, "<")) {
    return NULL;
  }
  Node *head = NULL, *tail = NULL;
  do {
    Node *param = source_node(l->source, N_TYPE_PARAMETER, l->token.start);
    param->text = parse_name(p);
    if (token_take(l, "extends")) {
      param->annotation = parse_type(p);
    }
    if (token_take(l, "=")) {
      param->a = parse_type(p);
    }
    parse_append(&head, &tail, param);
  } while (token_take(l, ",") && !token_is(l, ">"));
  token_expect(l, ">");
  return head;
}

static Node *template_type(Parser *p) {
  Lexer *l = &p->lex;
  Source *s = l->source;
  Node *n = source_node(s, N_TYPE_TEMPLATE, l->token.start), *tail = NULL;
  for (;;) {
    size_t start = l->at, at = start;
    while (at < s->length && s->text[at] != '`' &&
           !(s->text[at] == '$' && at + 1 < s->length && s->text[at + 1] == '{')) {
      if (s->text[at] == '\\' && at + 1 < s->length) {
        at++;
      }
      at++;
    }
    if (at == s->length) {
      source_error(s, start, "unterminated template literal type");
    }
    Node *span = source_node(s, N_STRING, start);
    span->text = source_unescape(s, start, at, &span->text_length);
    parse_append(&n->items, &tail, span);
    if (s->text[at] == '`') {
      l->at = at + 1;
      lex_next(l);
      return n;
    }
    l->at = at + 2;
    lex_next(l);
    span->a = parse_type(p);
    if (!token_is(l, "}")) {
      source_error(s, l->token.start,
                   "expected end of template literal type placeholder");
    }
  }
}

static Node *type_atom(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = source_node(l->source, N_TYPE_NAME, l->token.start);
  if (token_is(l, "`")) {
    return template_type(p);
  }
  if (token_take(l, "infer")) {
    n->kind = N_TYPE_INFER;
    n->text = parse_name(p);
    return n;
  }
  if (token_take(l, "typeof")) {
    n->kind = N_TYPE_QUERY;
    n->text = parse_name(p);
    while (token_take(l, ".")) {
      Node *member = source_node(l->source, N_TYPE_QUERY, l->token.start);
      member->text = parse_name(p);
      member->a = n;
      n = member;
    }
    return n;
  }
  if (token_take(l, "new")) {
    return signature(p, 1, "=>");
  }
  if (token_take(l, "keyof")) {
    n->kind = N_TYPE_KEYOF;
    n->a = type_atom(p);
    return n;
  }
  if (token_take(l, "readonly")) {
    Node *value = type_atom(p);
    if (value->kind != N_TYPE_ARRAY && value->kind != N_TYPE_TUPLE) {
      source_error(l->source, value->start,
                   "TS1354: readonly requires an array or tuple");
    }
    value->flags |= F_READONLY;
    return value;
  }
  if (token_take(l, "{")) {
    n->kind = N_TYPE_OBJECT;
    Node *tail = NULL;
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated object type");
      }
      token_take(l, "readonly");
      Node *prop = source_node(l->source, N_PROPERTY, l->token.start);
      Lexer look = *l;
      lex_next(&look);
      int construct = token_is(l, "new") && token_is(&look, "(");
      if (construct || token_is(l, "(")) {
        if (construct) {
          lex_next(l);
        }
        if (n->a) {
          source_error(l->source, prop->start,
                       "multiple call signatures are unsupported");
        }
        n->a = signature(p, construct, ":");
        if (!token_take(l, ";") && !token_take(l, ",") && !token_is(l, "}")) {
          source_error(l->source, l->token.start, "expected signature separator");
        }
        continue;
      }
      if (token_take(l, "[")) {
        prop->text = "[]";
        const char *key = parse_name(p);
        if (token_take(l, "in")) {
          prop->text = key;
          prop->flags |= F_MAPPED;
        } else {
          token_expect(l, ":");
        }
        prop->a = parse_type(p);
        token_expect(l, "]");
      } else {
        prop->text = parse_name(p);
      }
      if (token_take(l, "?")) {
        prop->flags |= F_OPTIONAL;
      }
      if (token_is(l, "(")) {
        prop->annotation = signature(p, 0, ":");
      } else {
        token_expect(l, ":");
        prop->annotation = parse_type(p);
      }
      parse_append(&n->items, &tail, prop);
      if (!token_take(l, ";") && !token_take(l, ",") && !token_is(l, "}")) {
        source_error(l->source, l->token.start, "expected object type separator");
      }
    }
  } else if (token_take(l, "[")) {
    n->kind = N_TYPE_TUPLE;
    Node *tail = NULL;
    if (!token_is(l, "]")) {
      int optional = 0, rest = 0;
      do {
        int spread = token_take(l, "...");
        Lexer look = *l;
        int named = look.token.kind == TOK_NAME;
        lex_next(&look);
        int question = token_take(&look, "?");
        named = named && token_is(&look, ":");
        if (named) {
          *l = look;
          lex_next(l);
        }
        Node *item = parse_type(p);
        int maybe = named ? question : token_take(l, "?");
        if ((maybe && spread) || (rest && (maybe || spread)) ||
            (optional && !maybe && !spread)) {
          source_error(l->source, item->start,
                       "invalid optional or rest tuple element");
        }
        if (spread || maybe) {
          Node *wrapper = source_node(l->source, N_TYPE_TUPLE_ITEM, item->start);
          wrapper->flags = spread ? F_REST : F_OPTIONAL;
          wrapper->a = item;
          item = wrapper;
        }
        optional |= maybe;
        rest |= spread;
        parse_append(&n->items, &tail, item);
      } while (token_take(l, ",") && !token_is(l, "]"));
    }
    token_expect(l, "]");
  } else if (token_is(l, "(")) {
    Lexer look = *l;
    lex_next(&look);
    int function = token_is(&look, ")") || token_is(&look, "...");
    if (look.token.kind == TOK_NAME) {
      lex_next(&look);
      function = token_is(&look, ":") || token_is(&look, "?");
    }
    if (function) {
      n->kind = N_TYPE_FUNCTION;
      n->items = parse_parameters(p, 1);
      token_expect(l, "=>");
      n->a = parse_type(p);
    } else {
      token_expect(l, "(");
      n = parse_type(p);
      token_expect(l, ")");
    }
  } else if (l->token.kind == TOK_STRING || l->token.kind == TOK_NUMBER ||
             token_is(l, "true") || token_is(l, "false")) {
    n->kind = N_TYPE_LITERAL;
    n->text = l->token.text;
    n->number = l->token.number;
    n->flags = l->token.kind;
    lex_next(l);
  } else if (token_is(l, "import")) {
    lex_next(l);
    token_expect(l, "(");
    if (l->token.kind != TOK_STRING) {
      source_error(l->source, l->token.start, "expected a type import path");
    }
    const char *module = parse_name(p);
    token_expect(l, ")");
    token_expect(l, ".");
    const char *name = parse_name(p);
    if (!strcmp(module, "ziran")) {
      /* Published ZX signatures are parsed without a module import list. */
      n->text = name;
      n->flags |= F_TYPE_ONLY;
    } else {
      Node *request = source_node(l->source, N_IMPORT, n->start);
      request->text = module;
      request->flags = F_TYPE_ONLY;
      Node *binding = request->items = source_node(l->source, N_BIND, n->start);
      binding->text = name;
      binding->a = source_node(l->source, N_NAME, n->start);
      char *alias = source_alloc(l->source->arena, 48);
      snprintf(alias, 48, "[[TypeImport%zu]]", n->start);
      binding->a->text = n->text = alias;
      request->next = p->type_imports;
      p->type_imports = request;
    }
  } else {
    n->text = parse_name(p);
    while (token_take(l, ".")) {
      if (l->token.kind != TOK_NAME) {
        source_error(l->source, l->token.start, "expected a qualified type name");
      }
      const char *right = parse_name(p);
      size_t length = strlen(n->text) + strlen(right) + 2;
      char *name = source_alloc(l->source->arena, length);
      snprintf(name, length, "%s.%s", n->text, right);
      n->text = name;
    }
    if (!strcmp(n->text, "JSX.Element")) {
      n->text = "Element";
    }
  }
  if (n->kind == N_TYPE_NAME && token_take(l, "<")) {
    Node *tail = NULL;
    do {
      parse_append(&n->items, &tail, parse_type(p));
    } while (token_take(l, ","));
    /* A nested generic close can share a shift token. */
    if (l->token.text[0] == '>' && l->token.text[1]) {
      l->token.text++;
      l->token.start++;
    } else {
      token_expect(l, ">");
    }
  }
  while (token_take(l, "[")) {
    Node *index = source_node(l->source, N_TYPE_ARRAY, n->start);
    index->a = n;
    if (!token_take(l, "]")) {
      index->kind = N_TYPE_INDEX;
      index->b = parse_type(p);
      token_expect(l, "]");
    }
    n = index;
  }
  return n;
}

static Node *intersection(Parser *p) {
  Node *left = type_atom(p);
  while (token_take(&p->lex, "&")) {
    Node *both = source_node(p->lex.source, N_TYPE_INTERSECTION, left->start);
    both->a = left;
    both->b = type_atom(p);
    left = both;
  }
  return left;
}

Node *parse_type(Parser *p) {
  Lexer *l = &p->lex;
  if (token_is(l, "asserts")) {
    Lexer look = *l;
    lex_next(&look);
    if (look.token.kind == TOK_NAME) {
      Node *n = source_node(l->source, N_TYPE_PREDICATE, l->token.start);
      *l = look;
      n->text = parse_name(p);
      n->flags = F_ASSERTS;
      if (token_take(l, "is")) {
        n->a = parse_type(p);
      }
      return n;
    }
  }
  // TypeScript permits a leading separator for readable multiline unions.
  token_take(l, "|");
  Node *n = intersection(p);
  if (token_take(l, "is")) {
    if (n->kind != N_TYPE_NAME || n->items) {
      source_error(l->source, n->start, "expected a predicate parameter name");
    }
    n->kind = N_TYPE_PREDICATE;
    n->a = parse_type(p);
    return n;
  }
  while (token_take(l, "|")) {
    Node *un = source_node(l->source, N_TYPE_UNION, n->start);
    un->a = n;
    un->b = intersection(p);
    n = un;
  }
  if (token_take(l, "extends")) {
    Node *test = source_node(l->source, N_TYPE_CONDITIONAL, n->start);
    test->a = n;
    test->b = parse_type(p);
    token_expect(l, "?");
    test->c = parse_type(p);
    token_expect(l, ":");
    test->d = parse_type(p);
    return test;
  }
  return n;
}

Node *parse_pattern(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = source_node(l->source, N_NAME, l->token.start);
  if (token_take(l, "[")) {
    n->kind = N_ARRAY;
    Node *tail = NULL;
    while (!token_take(l, "]")) {
      if (l->token.kind == TOK_END) {
        source_error(l->source, n->start, "unterminated binding");
      }
      if (token_take(l, ",")) {
        parse_append(&n->items, &tail, source_node(l->source, N_EMPTY, l->token.start));
        continue;
      }
      if (token_is(l, "...")) {
        source_error(l->source, l->token.start, "rest bindings are unsupported");
      }
      Node *b = source_node(l->source, N_BIND, l->token.start);
      b->a = parse_pattern(p);
      if (token_take(l, "=")) {
        b->b = parse_expression(p, 2);
      }
      parse_append(&n->items, &tail, b);
      if (!token_is(l, "]")) {
        token_expect(l, ",");
      }
    }
  } else if (token_take(l, "{")) {
    n->kind = N_OBJECT;
    Node *tail = NULL;
    while (!token_take(l, "}")) {
      if (token_is(l, "...")) {
        source_error(l->source, l->token.start, "rest bindings are unsupported");
      }
      Node *b = source_node(l->source, N_BIND, l->token.start);
      b->text = parse_name(p);
      if (token_take(l, ":")) {
        b->a = parse_pattern(p);
      } else {
        b->a = source_node(l->source, N_NAME, b->start);
        b->a->text = b->text;
      }
      if (token_take(l, "=")) {
        b->b = parse_expression(p, 2);
      }
      parse_append(&n->items, &tail, b);
      if (!token_is(l, "}")) {
        token_expect(l, ",");
      }
    }
  } else {
    if (l->token.kind != TOK_NAME) {
      source_error(l->source, l->token.start, "expected binding name");
    }
    n->text = parse_name(p);
  }
  return n;
}

static Node *parameters(Parser *p, int allow_rest, int constructor) {
  Lexer *l = &p->lex;
  token_expect(l, "(");
  Node *head = NULL, *tail = NULL;
  int rest = 0;
  while (!token_take(l, ")")) {
    if (token_is(l, "...")) {
      if (!allow_rest) {
        source_error(l->source, l->token.start, "rest parameters are unsupported");
      }
      lex_next(l);
      rest = 1;
    }
    Node *n = source_node(l->source, N_PARAM, l->token.start);
    if (rest) {
      n->flags |= F_REST;
    }
    if (constructor) {
      if (token_take(l, "public") || token_take(l, "private") ||
          token_take(l, "protected")) {
        n->flags |= F_PARAMETER_PROPERTY;
      }
      if (token_take(l, "readonly")) {
        n->flags |= F_PARAMETER_PROPERTY | F_READONLY;
      }
    }
    n->a = parse_pattern(p);
    if (token_take(l, "?")) {
      n->flags |= F_OPTIONAL;
    }
    if (token_take(l, ":")) {
      n->annotation = parse_type(p);
    }
    if (token_take(l, "=")) {
      n->b = parse_expression(p, 2);
      n->flags |= F_OPTIONAL;
    }
    parse_append(&head, &tail, n);
    if (!token_is(l, ")")) {
      token_expect(l, ",");
      if (rest && !token_is(l, ")")) {
        source_error(l->source, l->token.start, "a rest parameter must be last");
      }
    }
  }
  return head;
}

Node *parse_parameters(Parser *p, int allow_rest) {
  return parameters(p, allow_rest, 0);
}

Node *parse_constructor_parameters(Parser *p) {
  return parameters(p, 0, 1);
}

Node *compiler_parse_type(Source *s) {
  Parser p = {.lex = {.source = s}};
  lex_next(&p.lex);
  Node *n = parse_type(&p);
  if (p.lex.token.kind != TOK_END) {
    source_error(s, p.lex.token.start, "invalid public type");
  }
  return n;
}
