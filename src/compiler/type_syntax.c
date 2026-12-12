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

static Node *type_atom(Parser *p) {
  Lexer *l = &p->lex;
  Node *n = source_node(l->source, N_TYPE_NAME, l->token.start);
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
      if (token_take(l, "[")) {
        prop->text = "[]";
        parse_name(p);
        token_expect(l, ":");
        prop->a = parse_type(p);
        token_expect(l, "]");
      } else {
        prop->text = parse_name(p);
      }
      if (token_take(l, "?")) {
        prop->flags |= F_OPTIONAL;
      }
      token_expect(l, ":");
      prop->annotation = parse_type(p);
      parse_append(&n->items, &tail, prop);
      if (!token_take(l, ";") && !token_take(l, ",") && !token_is(l, "}")) {
        source_error(l->source, l->token.start, "expected object type separator");
      }
    }
  } else if (token_take(l, "[")) {
    n->kind = N_TYPE_TUPLE;
    Node *tail = NULL;
    if (!token_is(l, "]")) {
      do {
        parse_append(&n->items, &tail, parse_type(p));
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
    const char *module = parse_name(p);
    (void)module;
    token_expect(l, ")");
    token_expect(l, ".");
    n->text = parse_name(p);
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
    if (token_take(l, "<")) {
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
  Node *n = type_atom(p);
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
    un->b = type_atom(p);
    n = un;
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

Node *parse_parameters(Parser *p, int allow_rest) {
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

Node *compiler_parse_type(Source *s) {
  Parser p = {.lex = {.source = s}};
  lex_next(&p.lex);
  Node *n = parse_type(&p);
  if (p.lex.token.kind != TOK_END) {
    source_error(s, p.lex.token.start, "invalid public type");
  }
  return n;
}
