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

/* Define a single descriptor for a getter/setter pair. The closures use the
 * same instance binding as ordinary methods and field initializers. */
static Node *accessor_definition(Node *member) {
  Node *expr = class_node(member, N_EXPR, NULL);
  Node *call = expr->a = class_node(member, N_CALL, NULL);
  call->a = class_node(member, N_GET, "defineProperty");
  call->a->a = class_node(member, N_NAME, "Object");
  call->items = class_node(member, N_NAME, "this");
  Node *key = call->items->next = class_node(member, N_STRING, member->text);
  key->text_length = strlen(key->text);
  member->c = key->next = class_node(member, N_OBJECT, NULL);
  Node *config = member->c->items = class_node(member, N_PROPERTY, "configurable");
  config->a = class_node(member, N_BOOL, NULL);
  config->a->number = 1;
  return expr;
}

static void class_accessor(Node *member, const char *kind, Node *method) {
  int setter = !strcmp(kind, "set");
  if (setter ? (!method->items || method->items->next || method->annotation)
             : !!method->items) {
    source_error(member->source, member->start, "invalid accessor signature");
  }
  for (Node *part = member->c->items; part; part = part->next) {
    if (!strcmp(part->text, kind)) {
      source_error(member->source, member->start, "duplicate accessor");
    }
  }
  Node *part = class_node(member, N_PROPERTY, kind);
  part->a = method;
  part->next = member->c->items;
  member->c->items = part;
  if (setter) {
    member->flags &= ~F_READONLY;
    member->annotation = method->items->annotation;
  } else {
    member->b = method;
    if (!member->annotation) {
      member->flags |= F_READONLY;
    }
  }
}

static void target_parameter(Node *factory, Node *name) {
  Node **end = &factory->items;
  while (*end) {
    end = &(*end)->next;
  }
  Node *target = *end = class_node(factory, N_PARAM, NULL);
  target->flags = F_OPTIONAL;
  target->a = class_node(factory, N_NAME, "[[NewTarget]]");
  target->annotation = class_node(factory, N_TYPE_NAME, "Function");
  target->b = class_node(name, N_NAME, name->text);
}

static Node *parse_class(Parser *p, int declaration) {
  Lexer *l = &p->lex;
  Node *factory = make(p, N_FUNCTION);
  token_expect(l, "class");
  Node *name = NULL;
  if (declaration || (l->token.kind == TOK_NAME && !token_is(l, "extends"))) {
    name = make(p, N_NAME);
    name->text = parse_name(p);
  }
  factory->type_parameters = parse_type_parameters(p);
  Node *base = NULL, *parent = NULL, *base_arguments = NULL;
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
  if (base && base->kind == N_NAME) {
    for (Node *local = p->local_classes; local; local = local->next) {
      if (!strcmp(local->text, base->text)) {
        parent = local->a;
        break;
      }
    }
    if (token_take(l, "<")) {
      Node *tail = NULL;
      do {
        parse_append(&base->annotation, &tail, parse_type(p));
      } while (token_take(l, ","));
      token_expect(l, ">");
    }
  }
  int element = base && (!strcmp(base->text, "HTMLElement") ||
                         !strcmp(base->text, "HTMLButtonElement"));
  Node *shape = make(p, N_TYPE_OBJECT), *properties = NULL;
  shape->flags |= F_CLASS;
  if (parent) {
    shape->c = class_node(base, N_TYPE_NAME, base->text);
    shape->c->items = base->annotation;
  }
  Node *static_body = make(p, N_BLOCK), *static_tail = NULL;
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
    if (token_take(l, "static")) {
      if (token_is(l, "{")) {
        if (!name || (base && !parent)) {
          source_error(l->source, l->token.start,
                       "expected a named source class for a static block");
        }
        parse_append(&static_body->items, &static_tail, parse_statement(p));
        continue;
      }
      token_take(l, "readonly");
      Node *property = make(p, N_PROPERTY);
      property->text = parse_name(p);
      if (token_take(l, ":")) {
        property->annotation = parse_type(p);
      }
      token_expect(l, "=");
      property->a = parse_expression(p, 2);
      parse_append(&statics->items, &last_static, property);
      if (!base || parent) {
        parse_append(&static_body->items, &static_tail,
                     class_initializer(property, property->a));
      }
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
    const char *accessor = NULL;
    Lexer look = *l;
    lex_next(&look);
    if ((token_is(l, "get") || token_is(l, "set")) && look.token.kind == TOK_NAME) {
      accessor = parse_name(p);
    }
    member->text = parse_name(p);
    int paired = 0;
    for (Node *item = shape->items; item; item = item->next) {
      if (!strcmp(item->text, member->text)) {
        if (accessor && item->c) {
          member = item;
          paired = 1;
          break;
        }
        source_error(l->source, member->start, "duplicate class member %s",
                     member->text);
      }
    }
    if (token_is(l, "(")) {
      if (readonly) {
        source_error(l->source, member->start, "methods cannot be readonly");
      }
      Node *method = class_node(member, N_FUNCTION, NULL);
      int is_constructor = !accessor && !strcmp(member->text, "constructor");
      method->items =
          is_constructor ? parse_constructor_parameters(p) : parse_parameters(p, 0);
      if (element) {
        element_parameters(member, method->items);
      }
      if (token_take(l, ":")) {
        method->annotation = parse_type(p);
      }
      if (!token_is(l, "{")) {
        source_error(l->source, member->start, "expected method body");
      }
      Node *outer = p->constructor;
      p->constructor = is_constructor ? factory : NULL;
      method->a = parse_statement(p);
      p->constructor = outer;
      if (accessor) {
        if (!paired) {
          parse_append(&methods, &last_method, accessor_definition(member));
          parse_append(&shape->items, &properties, member);
        }
        class_accessor(member, accessor, method);
        continue;
      }
      if (is_constructor) {
        if (constructor || method->annotation) {
          source_error(l->source, member->start, "invalid or unsupported constructor");
        }
        if (base) {
          /* A source base receives the super arguments. Host adapters own
           * construction and require a leading, argument-free super(). */
          Node *first = method->a->items;
          Node *call = first && first->kind == N_EXPR ? first->a : NULL;
          if (!call || call->kind != N_CALL ||
              (!parent && (method->items || call->items)) || call->a->kind != N_NAME ||
              strcmp(call->a->text, "super")) {
            source_error(l->source, member->start,
                         "expected a derived constructor beginning with a compatible "
                         "super() call");
          }
          base_arguments = call->items;
          method->a->items = first->next;
        }
        constructor = method->a;
        factory->items = method->items;
        for (Node *param = method->items; param; param = param->next) {
          if (!(param->flags & F_PARAMETER_PROPERTY)) {
            continue;
          }
          if (param->a->kind != N_NAME) {
            source_error(l->source, param->start, "expected parameter property name");
          }
          Node *field = class_node(param, N_PROPERTY, param->a->text);
          field->flags = param->flags & (F_READONLY | F_OPTIONAL);
          field->annotation = param->annotation;
          field->b = class_node(param, N_NAME, field->text);
          parse_append(&shape->items, &properties, field);
          parse_append(&fields, &last_field, class_initializer(field, field->b));
        }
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
  int adapter = base && !parent;
  if (parent && !constructor) {
    Node *param_tail = NULL, *arg_tail = NULL;
    size_t index = 0;
    for (Node *param = parent->items; param; param = param->next, index++) {
      if (param->a->kind == N_NAME && !strcmp(param->a->text, "[[NewTarget]]")) {
        break;
      }
      /* A default derived constructor forwards the original argument, even
       * when the base constructor itself uses a destructuring pattern. */
      char *argument = source_alloc(l->source->arena, 48);
      snprintf(argument, 48, "[[BaseArgument%zu]]", index);
      Node *copy = class_node(param, N_PARAM, NULL);
      copy->a = class_node(param, N_NAME, argument);
      copy->annotation = class_node(base, N_TYPE_INHERITED_PARAMETER, NULL);
      copy->annotation->a = base;
      copy->annotation->number = (double)index;
      copy->flags = param->flags & F_OPTIONAL;
      parse_append(&factory->items, &param_tail, copy);
      parse_append(&base_arguments, &arg_tail, class_node(param, N_NAME, argument));
    }
  }
  if (parent && (parent->flags & F_NEW_TARGET)) {
    factory->flags |= F_NEW_TARGET;
    Node **end = &base_arguments;
    for (Node *param = parent->items; param && param->next; param = param->next) {
      if (!*end) {
        *end = class_node(base, N_UNDEFINED, NULL);
      }
      end = &(*end)->next;
    }
    if (*end) {
      source_error(l->source, base->start, "TS2554: too many base arguments");
    }
    *end = class_node(base, N_NAME, "[[NewTarget]]");
  }
  if (factory->flags & F_NEW_TARGET) {
    if (!name || adapter) {
      source_error(l->source, factory->start,
                   "new.target requires a named source class");
    }
    target_parameter(factory, name);
  }
  if (declaration && !adapter) {
    Node *local = class_node(name, N_NAME, name->text);
    local->a = factory;
    local->next = p->local_classes;
    p->local_classes = local;
  }
  if (adapter) {
    /* extend(initializer) passes the host instance as a positional argument.
     * A TypeScript `this` parameter would be erased from the argument list. */
    factory->items = class_node(base, N_PARAM, NULL);
    factory->items->a = class_node(base, N_NAME, "[[HostInstance]]");
    factory->items->annotation = class_node(base, N_TYPE_NAME, "any");
    parse_append(&body->items, &tail,
                 class_binding(class_node(base, N_NAME, "this"),
                               class_node(base, N_NAME, "[[HostInstance]]")));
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
      receiver->a->items = base_arguments;
    } else {
      receiver->a = class_node(factory, N_OBJECT, NULL);
    }
    parse_append(&body->items, &tail,
                 class_binding(class_node(factory, N_NAME, "this"), receiver));
  }
  if (parent && methods) {
    /* Save the base methods before installing overrides on this instance. */
    Node *snapshot = class_node(base, N_OBJECT, NULL);
    Node *spread = snapshot->items = class_node(base, N_PROPERTY, NULL);
    spread->flags |= F_SPREAD;
    spread->a = class_node(base, N_NAME, "this");
    Node *cast = class_node(base, N_CAST, "as");
    cast->annotation = shape->c;
    cast->a = snapshot;
    parse_append(&body->items, &tail,
                 class_binding(class_node(base, N_NAME, "super"), cast));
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
  if (!name) {
    if (static_body->items) {
      source_error(factory->source, factory->start,
                   "static initializers require a class declaration");
    }
    return value;
  }
  Node *binding = class_binding(name, value);
  if (static_body->items) {
    if (!declaration) {
      source_error(name->source, name->start,
                   "static initializers require a class declaration");
    }
    factory->b = statics;
    Node *receiver = class_binding(class_node(name, N_NAME, "this"),
                                   class_node(name, N_NAME, name->text));
    receiver->next = static_body->items;
    static_body->items = receiver;
    binding->next = static_body;
  }
  return declaration ? binding : scoped_expression(binding, name->text);
}

/* Apply a class decorator once, keeping the original constructor when the
 * decorator returns void. The checker validates replacements before lowering. */
static Node *decorate_class(Node *binding, Node *decorator) {
  Node *name = binding->items->a;
  Node *call = class_node(decorator, N_CALL, NULL);
  call->flags = F_DECORATOR;
  call->a = decorator;
  call->items = class_node(name, N_NAME, name->text);
  char *temp = source_alloc(name->source->arena, 48);
  snprintf(temp, 48, "[[Decoration%zu]]", name->start);
  Node *result = class_binding(class_node(name, N_NAME, temp), call);
  Node *test = result->next = class_node(name, N_IF, NULL);
  test->a = class_node(name, N_BINARY, "!==");
  test->a->a = class_node(name, N_NAME, temp);
  test->a->b = class_node(name, N_UNDEFINED, NULL);
  test->b = class_node(name, N_EXPR, NULL);
  Node *assign = test->b->a = class_node(name, N_BINARY, "=");
  assign->a = class_node(name, N_NAME, name->text);
  assign->b = class_node(name, N_CAST, "as");
  assign->b->annotation = class_node(name, N_TYPE_QUERY, name->text);
  assign->b->a = class_node(name, N_NAME, temp);
  binding->flags &= ~F_CONST;
  test->next = binding->next;
  binding->next = result;
  return binding;
}
