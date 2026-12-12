/* Internal namespaces and enums share a lexical scope. Only exported bindings
 * become properties; functions can still capture private declarations. */
static Node *namespace_property(Node *object, Node **tail, Node *name) {
  Node *prop = class_node(name, N_PROPERTY, name->text);
  prop->a = class_node(name, N_NAME, name->text);
  parse_append(&object->items, tail, prop);
  return prop;
}

static Node *namespace_binding(Node *name, Node *body, Node *object) {
  Node *call = class_node(name, N_CALL, NULL);
  call->a = class_node(name, N_FUNCTION, NULL);
  call->a->a = body;
  Node **end = &body->items;
  while (*end) {
    end = &(*end)->next;
  }
  *end = class_node(name, N_RETURN, NULL);
  (*end)->a = object;
  return class_binding(name, call);
}

static Node *parse_namespace(Parser *p) {
  Node *name = make(p, N_NAME);
  name->text = parse_name(p);
  Node *body = parse_statement(p);
  if (body->kind != N_BLOCK) {
    source_error(name->source, name->start, "expected namespace body");
  }
  Node *object = class_node(name, N_OBJECT, NULL), *tail = NULL;
  Node *types = NULL, *type_tail = NULL;
  for (Node *member = body->items; member; member = member->next) {
    if (!(member->flags & F_EXPORT)) {
      continue;
    }
    if (member->kind == N_VARIABLES) {
      for (Node *b = member->items; b; b = b->next) {
        if (b->a->kind != N_NAME) {
          source_error(b->source, b->start, "namespace exports require a name");
        }
        namespace_property(object, &tail, b->a);
      }
    } else if (member->kind == N_FUNCTION && member->text) {
      namespace_property(object, &tail, member);
    } else if (member->kind == N_TYPE || member->kind == N_INTERFACE) {
      size_t size = strlen(name->text) + strlen(member->text) + 2;
      char *qualified = source_alloc(name->source->arena, size);
      snprintf(qualified, size, "%s.%s", name->text, member->text);
      Node *alias = class_node(member, member->kind, qualified);
      alias->annotation = member->annotation;
      alias->type_parameters = member->type_parameters;
      alias->a = member->a;
      parse_append(&types, &type_tail, alias);
    } else {
      source_error(member->source, member->start, "invalid namespace export");
    }
  }
  Node *binding = namespace_binding(name, body, object);
  binding->next = types;
  return binding;
}

static Node *parse_enum(Parser *p) {
  Lexer *l = &p->lex;
  Node *name = make(p, N_NAME);
  name->text = parse_name(p);
  Node *object = make(p, N_OBJECT), *tail = NULL;
  Node *body = make(p, N_BLOCK), *last = NULL, *previous = NULL;
  int numeric = 1;
  token_expect(l, "{");
  while (!token_take(l, "}")) {
    Node *member = make(p, N_NAME);
    member->text = parse_name(p);
    Node *value;
    if (token_take(l, "=")) {
      value = parse_expression(p, 2);
      numeric = value->kind != N_STRING;
    } else if (!numeric) {
      source_error(l->source, member->start,
                   "TS1061: enum member must have initializer");
    } else if (previous) {
      value = class_node(member, N_BINARY, "+");
      value->a = class_node(previous, N_NAME, previous->text);
      value->b = class_node(member, N_NUMBER, NULL);
      value->b->number = 1;
    } else {
      value = class_node(member, N_NUMBER, NULL);
    }
    parse_append(&body->items, &last, class_binding(member, value));
    namespace_property(object, &tail, member);
    if (numeric) {
      Node *reverse = class_node(member, N_PROPERTY, "");
      reverse->b = class_node(member, N_NAME, member->text);
      reverse->a = class_node(member, N_STRING, member->text);
      reverse->a->text_length = strlen(member->text);
      parse_append(&object->items, &tail, reverse);
    }
    previous = member;
    if (!token_is(l, "}")) {
      token_expect(l, ",");
    }
  }
  return namespace_binding(name, body, object);
}

static void namespace_import(Parser *p, Node *request, Node **tail, int exported) {
  token_expect(&p->lex, "as");
  Node *binding = make(p, N_BIND);
  binding->text = "*";
  binding->a = make(p, N_NAME);
  binding->a->text = parse_name(p);
  binding->b = make(p, N_OBJECT);
  parse_append(&request->items, tail, binding);
  request->next = class_binding(binding->a, binding->b);
  request->next->flags |= exported ? F_EXPORT : 0;
}

static void import_path(Parser *p, Node *request) {
  Lexer *l = &p->lex;
  token_expect(l, "from");
  if (l->token.kind != TOK_STRING) {
    source_error(l->source, l->token.start, "expected module string");
  }
  request->text = parse_name(p);
  if (token_take(l, "with")) {
    token_expect(l, "{");
    size_t length = strlen(request->text);
    if (length < 5 || strcmp(request->text + length - 5, ".json") ||
        strcmp(parse_name(p), "type")) {
      source_error(l->source, request->start,
                   "expected a JSON module with a type attribute");
    }
    token_expect(l, ":");
    if (l->token.kind != TOK_STRING || strcmp(parse_name(p), "json")) {
      source_error(l->source, request->start, "expected import type 'json'");
    }
    token_take(l, ",");
    token_expect(l, "}");
  }
  parse_semicolon(p);
}

/* Give re-exported imports private local names so they never collide with or
 * become visible as a lexical binding in the forwarding module. */
static Node *value_reexports(Parser *p, Node *exports) {
  Node *request = class_node(exports, N_IMPORT, NULL), *tail = NULL;
  Node *last = request;
  import_path(p, request);
  for (Node *e = exports->items; e; e = e->next) {
    Node *binding = class_node(e, N_BIND, e->text);
    char *alias = source_alloc(e->source->arena, 48);
    snprintf(alias, 48, "[[Reexport%zu]]", e->start);
    /* ZX module exports point at a slot owned by the forwarding module. */
    char *slot = source_alloc(e->source->arena, 48);
    snprintf(slot, 48, "[[ExportSlot%zu]]", e->start);
    last = last->next =
        class_binding(class_node(e, N_NAME, slot), class_node(e, N_NAME, alias));
    e->text = slot;
    binding->a = class_node(e, N_NAME, alias);
    parse_append(&request->items, &tail, binding);
  }
  last->next = exports;
  return request;
}
