/* JavaScript decorators are evaluated with the surrounding class definition.
 * Save each value (and its receiver) in source order, then consume the list in
 * reverse order. TypeScript's checked decorator path stays separate. */
typedef struct ClassDecorator {
  Node *at;
  size_t start, expression;
  const char *function, *receiver;
  struct ClassDecorator *next;
} ClassDecorator;

static const char *class_temp(Node *at, const char *purpose) {
  char *name = source_alloc(at->source->arena, 64);
  snprintf(name, 64, "[[%s%zu]]", purpose, at->start);
  return name;
}

static Node *decorator_expression(Parser *p) {
  Lexer *l = &p->lex;
  if (token_take(l, "(")) {
    Node *expression = parse_expression(p, 1);
    token_expect(l, ")");
    return expression;
  }
  Node *value = make(p, N_NAME);
  if (l->token.kind != TOK_NAME) {
    source_error(l->source, value->start, "expected a decorator name");
  }
  value->text = parse_name(p);
  while (token_take(l, ".")) {
    if (token_is(l, "#")) {
      size_t hash_at = l->token.start;
      token_take(l, "#");
      const char *name = private_identifier(p, hash_at);
      if (name) {
        value = private_use(p, name, value, 0, hash_at);
      }
    } else {
      Node *get = make(p, N_GET);
      get->a = value;
      get->text = parse_name(p);
      value = get;
    }
  }
  if (token_take(l, "(")) {
    Node *call = class_node(value, N_CALL, NULL), *last = NULL;
    call->a = value;
    while (!token_take(l, ")")) {
      parse_append(&call->items, &last, parse_expression(p, 2));
      if (!token_is(l, ")")) {
        token_expect(l, ",");
      }
    }
    value = call;
  }
  return value;
}

static ClassDecorator *class_decorators(Parser *p, Node **steps, Node **tail) {
  ClassDecorator *list = NULL;
  while (token_is(&p->lex, "@")) {
    ClassDecorator *item = source_alloc(p->lex.source->arena, sizeof *item);
    item->start = p->lex.token.start;
    lex_next(&p->lex);
    item->expression = p->lex.token.start;
    Node *value = item->at = decorator_expression(p);
    item->next = list;
    list = item;
    if (!steps) {
      continue;
    }
    if (value->kind == N_GET || value->kind == N_INDEX) {
      item->receiver = class_temp(value, "DecoratorReceiver");
      Node *name = class_node(value, N_NAME, item->receiver);
      int super = value->a->kind == N_NAME && !strcmp(value->a->text, "super");
      parse_append(
          steps, tail,
          class_binding(name, super ? class_node(value, N_NAME, "this") : value->a));
      if (!super) {
        value->a = class_node(value, N_NAME, item->receiver);
      }
    }
    item->function = class_temp(value, "Decorator");
    Node *name = class_node(value, N_NAME, item->function);
    parse_append(steps, tail, class_binding(name, value));
  }
  return list;
}

static Node *class_string(Node *at, const char *value) {
  Node *string = class_node(at, N_STRING, value);
  string->text_length = strlen(value);
  return string;
}

static Node *decorator_context(Node *member, const char *kind, int is_static) {
  Node *context = class_node(member, N_OBJECT, NULL);
  Node *type = context->items = class_node(member, N_PROPERTY, "kind");
  type->a = class_string(member, kind);
  Node *name = type->next = class_node(member, N_PROPERTY, "name");
  if (!strcmp(kind, "class")) {
    name->a = !strncmp(member->text, "[[Class", 7)
                  ? class_node(member, N_UNDEFINED, NULL)
                  : class_string(member, member->text);
    return context;
  }
  name->a = member->d ? class_key(member) : class_string(member, member->text);
  Node *placement = name->next = class_node(member, N_PROPERTY, "static");
  placement->a = class_node(member, N_BOOL, NULL);
  placement->a->number = is_static;
  Node *privacy = placement->next = class_node(member, N_PROPERTY, "private");
  privacy->a = class_node(member, N_BOOL, NULL);
  privacy->a->number = member->text[0] == '#';
  return context;
}

/* Contextual types belong to the decorator expression in the enclosing
 * scope. Supply them before its function body is bound. */
static const char *decorator_context_type(const char *kind) {
  if (!strcmp(kind, "class")) {
    return "ClassDecoratorContext";
  }
  if (!strcmp(kind, "getter")) {
    return "ClassGetterDecoratorContext";
  }
  if (!strcmp(kind, "setter")) {
    return "ClassSetterDecoratorContext";
  }
  if (!strcmp(kind, "field")) {
    return "ClassFieldDecoratorContext";
  }
  if (!strcmp(kind, "accessor")) {
    return "ClassAccessorDecoratorContext";
  }
  return "ClassMethodDecoratorContext";
}

static int decorator_parameters(ClassDecorator *d, Node *member, const char *kind,
                                Node *value) {
  if (d->at->kind != N_FUNCTION) {
    return 0;
  }
  int count = 0, required = 0, rest = 0;
  for (Node *param = d->at->items; param; param = param->next) {
    if (param->a->kind == N_NAME && !strcmp(param->a->text, "this")) {
      continue;
    }
    if (!param->annotation && !(param->flags & F_REST)) {
      if (count == 1) {
        param->annotation =
            class_node(param, N_TYPE_NAME, decorator_context_type(kind));
      } else if (!count && !strcmp(kind, "class")) {
        param->annotation = class_node(param, N_TYPE_QUERY, member->text);
      } else if (!count && !strcmp(kind, "field")) {
        param->annotation = class_node(param, N_TYPE_NAME, "undefined");
      } else if (!count && value) {
        param->annotation = class_node(param, N_TYPE_INITIALIZER, NULL);
        param->annotation->a = value;
      }
    }
    count++;
    if (param->flags & F_REST) {
      rest = 1;
    } else if (!(param->flags & F_OPTIONAL)) {
      required = count;
    }
  }
  if (!count || required > 2) {
    const char *code = !strcmp(kind, "class")   ? "TS1238"
                       : !strcmp(kind, "field") ? "TS1240"
                                                : "TS1241";
    source_diagnostic(
        member->source, !count ? d->expression : d->start,
        "%s: Unable to resolve signature of %s decorator when called as an expression.",
        code, kind);
    return -1;
  }
  return rest || count > 1 ? 2 : 1;
}

static Node *class_assign(Node *at, const char *target, Node *value) {
  Node *statement = class_node(at, N_EXPR, NULL);
  statement->a = class_node(at, N_BINARY, "=");
  statement->a->a = class_node(at, N_NAME, target);
  statement->a->b = value;
  return statement;
}

static Node *decorator_present(Node *at, const char *result) {
  Node *test = class_node(at, N_IF, NULL);
  test->a = class_node(at, N_BINARY, "!==");
  test->a->a = class_node(at, N_NAME, result);
  test->a->b = class_node(at, N_UNDEFINED, NULL);
  return test;
}

/* A field decorator returns an initializer, not the field value. Capture it at
 * class evaluation, but run it on each instance, in the original list order. */
static Node *apply_decorators(ClassDecorator *list, Node *member, const char *kind,
                              int is_static, Node *value, Node **steps, Node **tail) {
  int field = !strcmp(kind, "field");
  const char *target = class_temp(list->at, "Decorated");
  Node *binding = class_binding(class_node(member, N_NAME, target), value);
  binding->flags = 0;
  if (!field) {
    parse_append(steps, tail, binding);
  }
  Node *initializers = NULL;
  for (ClassDecorator *d = list; d; d = d->next) {
    Node *at = d->at;
    Node *arg =
        field ? class_node(at, N_UNDEFINED, NULL) : class_node(at, N_NAME, target);
    if (!frontend_javascript_source(member->source)) {
      decorator_parameters(d, member, kind, value);
    }
    arg->next = decorator_context(member, kind, is_static);
    Node *call;
    if (d->receiver || !frontend_javascript_source(member->source)) {
      call = class_call(at, "Reflect", "apply", class_node(at, N_NAME, d->function));
      Node *receiver = call->items->next =
          class_node(at, d->receiver ? N_NAME : N_UNDEFINED, d->receiver);
      receiver->next = class_node(at, N_ARRAY, NULL);
      receiver->next->items = arg;
    } else {
      call = class_node(at, N_CALL, NULL);
      call->a = class_node(at, N_NAME, d->function);
      call->items = arg;
    }
    const char *result = class_temp(at, "Replacement");
    parse_append(steps, tail, class_binding(class_node(at, N_NAME, result), call));
    Node *present = decorator_present(at, result);
    Node *invalid = class_node(at, N_BINARY, "!==");
    invalid->a = class_node(at, N_UNARY, "typeof");
    invalid->a->a = class_node(at, N_NAME, result);
    invalid->b = class_string(at, "function");
    present->b = class_node(at, N_BLOCK, NULL);
    Node *guard = present->b->items = class_guard(at, invalid, "TypeError");
    parse_append(steps, tail, present);
    if (field) {
      Node *init = class_call(at, result, "call", class_node(at, N_NAME, "this"));
      init->items->next = class_node(at, N_NAME, target);
      Node *run = decorator_present(at, result);
      run->b = class_assign(at, target, init);
      run->next = initializers;
      initializers = run;
    } else {
      guard->next = class_assign(at, target, class_node(at, N_NAME, result));
    }
  }
  if (!field) {
    return class_node(member, N_NAME, target);
  }
  binding->next = initializers;
  Node *call = scoped_expression(binding, target);
  call->a->flags = F_ARROW;
  return call;
}

/* These definitions run with the class as `this`, even when the target
 * of Object.defineProperty is its prototype. */
static void class_definition_target(Node *definition, int is_static) {
  if (!is_static) {
    Node *receiver = definition->a->items;
    Node *prototype = definition->a->items = class_prototype(receiver);
    prototype->next = receiver->next;
  }
}

/* A public auto-accessor has a prototype descriptor and a separate private
 * storage slot for each receiver. Reuse the normal private brand checks. */
static Node *auto_accessor_definition(Parser *p, Node *member, int is_static,
                                      Node **fields, Node **last) {
  const char *storage = class_temp(member, "Backing");
  char *name = source_alloc(member->source->arena, strlen(storage) + 2);
  snprintf(name, strlen(storage) + 2, "#%s", storage);
  PrivateSlot *slot = private_slot(p, name);
  slot->shared = 1;
  slot->is_static = is_static;
  slot->member = class_node(member, N_PROPERTY, name);
  slot->member->b = member->b;
  slot->member->annotation = member->annotation;
  Node *annotation = member->annotation;
  if (!annotation && member->b) {
    annotation = class_node(member, N_TYPE_INDEX, NULL);
    annotation->a = class_node(member, N_TYPE_OBJECT, NULL);
    Node *value = annotation->a->items = class_node(member, N_PROPERTY, "value");
    value->b = member->b;
    annotation->b = class_node(member, N_TYPE_LITERAL, "value");
    annotation->b->flags = TOK_STRING;
  }
  if (!annotation) {
    annotation = class_node(member, N_TYPE_NAME, "any");
  }
  slot->binding = class_node(member, N_EMPTY, NULL);
  parse_append(fields, last, slot->binding);
  Node *definition = accessor_definition(member);
  Node *get = class_node(member, N_FUNCTION, NULL);
  get->annotation = annotation;
  get->a = class_node(member, N_BLOCK, NULL);
  get->a->items = class_node(member, N_RETURN, NULL);
  get->a->items->a =
      private_use(p, name, class_node(member, N_NAME, "this"), 0, member->start);
  class_accessor(member, "get", get);
  Node *set = class_node(member, N_FUNCTION, NULL);
  set->items = class_node(member, N_PARAM, NULL);
  set->items->a = class_node(member, N_NAME, "value");
  set->items->annotation = annotation;
  set->a = class_node(member, N_BLOCK, NULL);
  Node *write = set->a->items = class_node(member, N_EXPR, NULL);
  write->a = class_node(member, N_BINARY, "=");
  write->a->b = class_node(member, N_NAME, "value");
  write->a->a =
      private_use(p, name, class_node(member, N_NAME, "this"), 0, member->start);
  class_accessor(member, "set", set);
  class_method_receiver(get);
  class_method_receiver(set);
  return definition;
}
