/* Lower a class to an allocation function. Methods close over the same receiver
 * as field initializers and the constructor. Install them before evaluating any
 * fields, even when a field refers to a method declared later in the source. */
static Node *class_node(Node *at, int kind, const char *text) {
  Node *n = source_node(at->source, kind, at->start);
  n->text = text;
  return n;
}

static Node *class_binding(Node *name, Node *value) {
  Node *vars = class_node(name, N_VARIABLES, NULL);
  vars->flags = F_CONST;
  vars->items = class_node(name, N_BIND, NULL);
  vars->items->a = name;
  vars->items->b = value;
  return vars;
}

static Node *class_initializer(Node *member, Node *value) {
  Node *statement = class_node(member, N_EXPR, NULL);
  Node *assign = statement->a = class_node(member, N_BINARY, "=");
  assign->a = class_node(member, N_GET, member->text);
  assign->a->a = class_node(member, N_NAME, "this");
  assign->b = value;
  return statement;
}

/* The host supplies the arguments of HTML lifecycle callbacks. Preserve
 * explicit annotations and contextually type only standard parameters. */
static void element_parameters(Node *member, Node *parameter) {
  for (int i = 0; parameter; i++, parameter = parameter->next) {
    if (parameter->annotation || parameter->b) {
      continue;
    }
    if (!strcmp(member->text, "attributeChangedCallback") && i < 4) {
      Node *type = class_node(parameter, N_TYPE_NAME, "string");
      if (i) {
        Node *nullable = class_node(parameter, N_TYPE_UNION, NULL);
        nullable->a = type;
        nullable->b = class_node(parameter, N_TYPE_NAME, "null");
        type = nullable;
      }
      parameter->annotation = type;
    } else if (!strcmp(member->text, "formDisabledCallback") && !i) {
      parameter->annotation = class_node(parameter, N_TYPE_NAME, "boolean");
    } else if ((!strcmp(member->text, "formAssociatedCallback") && !i) ||
               (!strcmp(member->text, "adoptedCallback") && i < 2) ||
               (!strcmp(member->text, "formStateRestoreCallback") && i < 2)) {
      parameter->annotation = class_node(parameter, N_TYPE_NAME, "any");
    }
  }
}

/* Methods close over their receiver, so this.#field can use the same
 * instance-local lexical storage. The # prefix cannot collide with a JS name. */
static const char *private_name(Parser *p) {
  const char *text = parse_name(p);
  size_t size = strlen(text) + 1;
  char *key = source_alloc(p->lex.source->arena, size + 1);
  key[0] = '#';
  memcpy(key + 1, text, size);
  return key;
}

static Node *parse_class(Parser *p, int declaration) {
  Lexer *l = &p->lex;
  Node *factory = make(p, N_FUNCTION);
  token_expect(l, "class");
  Node *name = NULL;
  if (declaration || (l->token.kind == TOK_NAME && !token_is(l, "extends"))) {
    name = make(p, N_NAME);
    name->text = parse_name(p);
    if (!declaration) {
      source_error(l->source, name->start, "named class expressions are unsupported");
    }
  }
  Node *base = NULL;
  if (token_take(l, "extends")) {
    base = make(p, N_NAME);
    base->text = parse_name(p);
    while (token_take(l, ".")) {
      Node *member = make(p, N_GET);
      member->a = base;
      member->text = parse_name(p);
      base = member;
    }
  }
  int element = base && (!strcmp(base->text, "HTMLElement") ||
                         !strcmp(base->text, "HTMLButtonElement"));
  Node *shape = make(p, N_TYPE_OBJECT), *properties = NULL;
  shape->flags |= F_CLASS;
  Node *methods = NULL, *last_method = NULL, *fields = NULL, *last_field = NULL;
  Node *constructor = NULL;
  int private_fields = 0;
  Node *statics = make(p, N_OBJECT), *last_static = NULL;
  token_expect(l, "{");
  while (!token_take(l, "}")) {
    if (token_take(l, ";")) {
      continue;
    }
    token_take(l, "public");
    if (base && token_take(l, "static")) {
      token_take(l, "readonly");
      Node *property = make(p, N_PROPERTY);
      property->text = parse_name(p);
      if (token_take(l, ":")) {
        property->annotation = parse_type(p);
      }
      token_expect(l, "=");
      property->a = parse_expression(p, 2);
      parse_append(&statics->items, &last_static, property);
      parse_semicolon(p);
      continue;
    }
    int readonly = token_take(l, "readonly");
    Node *member = make(p, N_PROPERTY);
    if (token_take(l, "#")) {
      private_fields = 1;
      Node *identifier = class_node(member, N_NAME, private_name(p));
      Node *annotation = token_take(l, ":") ? parse_type(p) : NULL;
      Node *initial = token_take(l, "=") ? parse_expression(p, 2)
                                         : class_node(member, N_UNDEFINED, NULL);
      Node *binding = class_binding(identifier, initial);
      binding->flags = readonly ? F_CONST : 0;
      binding->items->annotation = annotation;
      if (!annotation && initial->kind == N_UNDEFINED) {
        binding->items->annotation = class_node(member, N_TYPE_NAME, "any");
      }
      parse_append(&fields, &last_field, binding);
      parse_semicolon(p);
      continue;
    }
    member->text = parse_name(p);
    for (Node *item = shape->items; item; item = item->next) {
      if (!strcmp(item->text, member->text)) {
        source_error(l->source, member->start, "duplicate class member %s",
                     member->text);
      }
    }
    if (token_is(l, "(")) {
      if (readonly) {
        source_error(l->source, member->start, "methods cannot be readonly");
      }
      Node *method = class_node(member, N_FUNCTION, NULL);
      method->items = parse_parameters(p, 0);
      if (element) {
        element_parameters(member, method->items);
      }
      if (token_take(l, ":")) {
        method->annotation = parse_type(p);
      }
      if (!token_is(l, "{")) {
        source_error(l->source, member->start, "expected method body");
      }
      method->a = parse_statement(p);
      if (!strcmp(member->text, "constructor")) {
        if (constructor || method->annotation) {
          source_error(l->source, member->start, "invalid or unsupported constructor");
        }
        if (base) {
          /* The base's extend adapter constructs the receiver before calling
           * this initializer. Only a leading, argument-free super() has that
           * ordering and calling convention. */
          Node *first = method->a->items;
          Node *call = first && first->kind == N_EXPR ? first->a : NULL;
          if (method->items || !call || call->kind != N_CALL || call->items ||
              call->a->kind != N_NAME || strcmp(call->a->text, "super")) {
            source_error(
                l->source, member->start,
                "expected a no-argument derived constructor beginning with super()");
          }
          method->a->items = first->next;
        }
        constructor = method->a;
        factory->items = method->items;
        continue;
      }
      member->b = method;
      parse_append(&methods, &last_method, class_initializer(member, method));
    } else {
      if (readonly) {
        member->flags |= F_READONLY;
      }
      if (token_take(l, ":")) {
        member->annotation = parse_type(p);
      }
      if (token_take(l, "=")) {
        member->b = parse_expression(p, 2);
        parse_append(&fields, &last_field, class_initializer(member, member->b));
      } else if (!member->annotation) {
        source_error(l->source, member->start,
                     "class field needs a type or initializer");
      }
      parse_semicolon(p);
    }
    parse_append(&shape->items, &properties, member);
  }
  Node *body = factory->a = class_node(factory, N_BLOCK, NULL), *tail = NULL;
  Node *value = factory;
  /* A source class already has an allocation function. Imported component
   * bases and HTML elements supply their own extend adapter instead. */
  int adapter = base != NULL;
  if (base && base->kind == N_NAME) {
    for (Node *local = p->local_classes; local; local = local->next) {
      if (!strcmp(local->text, base->text)) {
        adapter = 0;
        break;
      }
    }
  }
  if (declaration && !adapter) {
    Node *local = class_node(name, N_NAME, name->text);
    local->next = p->local_classes;
    p->local_classes = local;
  }
  if (adapter) {
    /* A ZX module can own instance construction and lifetime by exporting
     * an extend(initializer) adapter. It supplies the receiver exactly once. */
    factory->items = class_node(base, N_PARAM, NULL);
    factory->items->a = class_node(base, N_NAME, "this");
    factory->items->annotation = class_node(base, N_TYPE_NAME, "any");
    value = class_node(base, N_CALL, NULL);
    value->a = class_node(base, N_GET, "extend");
    value->a->a = base;
    value->items = factory;
    if (element) {
      value->flags |= F_CLASS;
      value->annotation = class_node(base, N_TYPE_NAME, "any");
    }
    /* Static initializers run once when the adapter creates the class. */
    if (statics->items) {
      factory->next = statics;
    }
  } else {
    factory->flags |= F_CLASS;
    factory->annotation = shape;
    Node *receiver = class_node(factory, N_CAST, "as");
    receiver->annotation = shape;
    if (base) {
      /* A base constructor can explicitly return another receiver. Initialize
       * private state against that result, including host-owned objects. */
      receiver->a = class_node(base, N_CALL, NULL);
      receiver->a->flags = F_CONSTRUCT;
      receiver->a->a = base;
    } else {
      receiver->a = class_node(factory, N_OBJECT, NULL);
    }
    parse_append(&body->items, &tail,
                 class_binding(class_node(factory, N_NAME, "this"), receiver));
  }
  if (private_fields && base) {
    Node *check = class_node(factory, N_EXPR, NULL);
    check->flags = F_PRIVATE_RECEIVER;
    check->a = class_node(factory, N_NAME, "this");
    parse_append(&body->items, &tail, check);
  }
  if (methods) {
    parse_append(&body->items, &tail, methods);
  }
  if (fields) {
    parse_append(&body->items, &tail, fields);
  }
  if (constructor) {
    parse_append(&body->items, &tail, constructor);
  }
  if (!adapter) {
    Node *result = class_node(factory, N_RETURN, NULL);
    result->a = class_node(factory, N_NAME, "this");
    parse_append(&body->items, &tail, result);
  }
  return declaration ? class_binding(name, value) : value;
}
