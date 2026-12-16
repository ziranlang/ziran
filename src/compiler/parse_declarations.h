/* Internal namespaces and enums share a lexical scope. Only exported bindings
 * become properties; functions can still capture private declarations. */
static Node *namespace_property(Node *object, Node **tail, Node *name) {
  Node *prop = class_node(name, N_PROPERTY, name->text);
  prop->a = class_node(name, N_NAME, name->text);
  prop->a->flags |= F_NAMESPACE;
  parse_append(&object->items, tail, prop);
  return prop;
}

/* Export the bound identifiers, not their property names or array positions.
 * Ambient namespaces have no runtime destructuring step. Project the declared
 * input type along the same property path for each exported binding. */
static void namespace_pattern(Node *object, Node **tail, Node *pattern, Node *binding) {
  if (pattern->kind == N_NAME) {
    if (object->kind == N_TYPE_OBJECT) {
      Node *prop = class_node(pattern, N_PROPERTY, pattern->text);
      Node *projection = class_node(pattern, N_TYPE_BINDING, pattern->text);
      projection->a = binding->a;
      projection->annotation = binding->annotation;
      prop->annotation = projection;
      parse_append(&object->items, tail, prop);
    } else {
      namespace_property(object, tail, pattern);
    }
    return;
  }
  for (Node *part = pattern->items; part; part = part->next) {
    if (part->kind != N_EMPTY) {
      namespace_pattern(object, tail, part->a, binding);
    }
  }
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
  int outer = p->namespace_body;
  p->namespace_body = 1;
  Node *body;
  if (token_take(&p->lex, ".")) {
    body = class_node(name, N_BLOCK, NULL);
    body->items = parse_namespace(p);
    body->items->flags |= F_EXPORT;
  } else {
    body = parse_statement(p);
  }
  p->namespace_body = outer;
  if (body->kind != N_BLOCK) {
    source_error(name->source, name->start, "expected namespace body");
  }
  int instantiated = p->ambient;
  Node *object = class_node(name, p->ambient ? N_TYPE_OBJECT : N_OBJECT, NULL),
       *tail = NULL;
  Node *types = NULL, *type_tail = NULL;
  for (Node *member = body->items; member; member = member->next) {
    /* Private statements also execute. Interfaces and type aliases only
     * introduce names, even when they are exported. */
    if (member->kind != N_TYPE && member->kind != N_INTERFACE &&
        member->kind != N_EMPTY &&
        !(member->kind == N_BLOCK && (member->flags & F_NAMESPACE))) {
      instantiated = 1;
    }
    if (!p->ambient && !(member->flags & F_EXPORT)) {
      continue;
    }
    /* Exporting a nested namespace also exports the qualified type
     * declarations following it, with or without a runtime binding. */
    if ((member->kind == N_VARIABLES || member->kind == N_EMPTY) &&
        (member->flags & F_NAMESPACE)) {
      for (Node *nested = member->next;
           nested && (nested->flags & F_NAMESPACE) &&
           (nested->kind == N_TYPE || nested->kind == N_INTERFACE);
           nested = nested->next) {
        nested->flags |= F_EXPORT;
      }
    }
    if (member->kind == N_EMPTY) {
      continue;
    }
    if (member->kind == N_VARIABLES) {
      for (Node *b = member->items; b; b = b->next) {
        if (b->a->kind != N_NAME) {
          namespace_pattern(object, &tail, b->a, b);
          continue;
        }
        if (p->ambient) {
          Node *prop = class_node(b, N_PROPERTY, b->a->text);
          prop->annotation = b->annotation;
          /* Ambient classes contribute a constructor and a separate type
           * alias. The constructor result lives in the qualified type scope. */
          Node *instance = member->next;
          if (instance && instance->kind == N_TYPE && (instance->flags & F_TEMPLATE) &&
              instance->annotation && (instance->annotation->flags & F_CLASS) &&
              !strcmp(instance->text, b->a->text) && prop->annotation &&
              prop->annotation->a && (prop->annotation->a->flags & F_CONSTRUCT)) {
            size_t size = strlen(name->text) + strlen(instance->text) + 2;
            char *qualified = source_alloc(name->source->arena, size);
            snprintf(qualified, size, "%s.%s", name->text, instance->text);
            prop->annotation->a->a->text = qualified;
          }
          parse_append(&object->items, &tail, prop);
        } else {
          namespace_property(object, &tail, b->a);
          /* A source class has a value declaration here. Its local instance
           * type is synthesized later by the binder. Publish the same class
           * shape under the qualified type name, including its private brand. */
          Node *factory = parse_class_factory(b->b);
          if (factory && factory->annotation &&
              (factory->annotation->flags & F_CLASS)) {
            size_t size = strlen(name->text) + strlen(b->a->text) + 2;
            char *qualified = source_alloc(name->source->arena, size);
            snprintf(qualified, size, "%s.%s", name->text, b->a->text);
            Node *instance = class_node(b, N_TYPE, qualified);
            b->d = instance;
            instance->flags = F_NAMESPACE | F_TEMPLATE;
            instance->annotation = factory->annotation;
            instance->type_parameters = factory->type_parameters;
            instance->name_start = b->a->start;
            parse_append(&types, &type_tail, instance);
          }
        }
      }
    } else if (member->kind == N_FUNCTION && member->text) {
      namespace_property(object, &tail, member);
    } else if (member->kind == N_TYPE || member->kind == N_INTERFACE) {
      size_t size = strlen(name->text) + strlen(member->text) + 2;
      char *qualified = source_alloc(name->source->arena, size);
      snprintf(qualified, size, "%s.%s", name->text, member->text);
      Node *alias = class_node(member, member->kind, qualified);
      /* A namespace export is checked in both the local scope and the
       * reopened namespace. Neither the member list nor cached type references
       * (including recursive return types) can be shared across those scopes. */
      alias->flags = F_NAMESPACE | (member->flags & (F_ENUM | F_TEMPLATE));
      member->d = alias;
      alias->name_start = member->name_start;
      Arena *arena = name->source->arena;
      alias->annotation = member->flags & F_TEMPLATE
                              ? member->annotation
                              : frontend_copy_type_syntax(arena, member->annotation);
      alias->type_parameters =
          frontend_copy_type_syntax(arena, member->type_parameters);
      alias->a = frontend_copy_type_syntax(arena, member->a);
      parse_append(&types, &type_tail, alias);
    } else {
      source_error(member->source, member->start, "invalid namespace export");
    }
  }
  if (!p->ambient) {
    body->flags |= F_NAMESPACE;
    body->a = name;
  } else {
    object->flags |= F_NAMESPACE;
  }
  if (!instantiated) {
    /* Retain the local type scope and the qualified exports without
     * creating a runtime object or shadowing an existing value. */
    Node *empty = class_node(name, N_EMPTY, name->text);
    empty->flags = F_NAMESPACE;
    empty->next = types;
    (type_tail ? type_tail : empty)->next = body;
    return empty;
  }
  Node *binding = p->ambient ? ambient_binding(name, object)
                             : namespace_binding(name, body, object);
  if (!p->ambient) {
    binding->flags |= F_NAMESPACE;
  }
  binding->next = types;
  return binding;
}

/* Evaluate only constant numeric operands. In particular a name cannot be
 * treated as a global constant until the binder has resolved its symbol. */
int source_enum_number(Node *n, double *out) {
  if (n->kind == N_NUMBER) {
    *out = n->number;
    return 1;
  }
  if (n->kind == N_NAME && n->symbol &&
      n->symbol->builtin == FRONTEND_GLOBAL_CONSTANT &&
      (!strcmp(n->text, "NaN") || !strcmp(n->text, "Infinity"))) {
    *out = !strcmp(n->text, "NaN") ? NAN : INFINITY;
    return 1;
  }
  double a, b;
  if (n->kind == N_UNARY &&
      (!strcmp(n->text, "+") || !strcmp(n->text, "-") || !strcmp(n->text, "~")) &&
      source_enum_number(n->a, &a)) {
    *out = !strcmp(n->text, "~")   ? zx_unary(NULL, 3, zx_number(a)).number
           : !strcmp(n->text, "-") ? -a
                                   : a;
    return 1;
  }
  if (n->kind == N_BINARY) {
    int op = binary_id(n->text);
    /* Arithmetic and bitwise operations on numbers require no runtime state. */
    if (((op >= 0 && op <= 5) || (op >= 12 && op <= 17)) &&
        source_enum_number(n->a, &a) && source_enum_number(n->b, &b)) {
      *out = zx_binary(NULL, op, zx_number(a), zx_number(b)).number;
      return 1;
    }
  }
  return 0;
}

/* An enum member in a type denotes the member's value. Preserve literals
 * even when the namespace exports its type outside the initializer scope. */
static Node *enum_member_type(Node *name, Node *member, Node *value) {
  size_t length = strlen(name->text) + strlen(member->text) + 2;
  char *qualified = source_alloc(name->source->arena, length);
  snprintf(qualified, length, "%s.%s", name->text, member->text);
  Node *alias = class_node(member, N_TYPE, qualified);
  if (value->kind == N_STRING || value->kind == N_NUMBER) {
    Node *literal = alias->annotation = class_node(member, N_TYPE_LITERAL, value->text);
    literal->flags = value->kind == N_STRING ? TOK_STRING : TOK_NUMBER;
    /* Marked member syntax lets value inference widen a member literal
     * to the whole enum like the reference compiler does. */
    literal->type_parameters = literal;
    if (value->kind == N_NUMBER) {
      char *text = source_alloc(name->source->arena, 48);
      snprintf(text, 48, "%.17g", value->number);
      literal->text = text;
      literal->number = value->number;
    }
  } else {
    /* A computed member must be numeric. The initializer is checked at
     * its binding, even when its alias is exported to another scope. */
    alias->annotation = class_node(member, N_TYPE_NAME, "number");
  }
  return alias;
}

/* References are resolved later. Reject operations that cannot be part of
 * a constant enum expression even if all their operands are constants. */
static int ambient_enum_expression(Node *value) {
  switch (value->kind) {
  case N_NUMBER:
  case N_STRING:
  case N_NAME:
    return 1;
  case N_INDEX:
  case N_GET:
    while (value->kind == N_GET ||
           (value->kind == N_INDEX && value->b->kind == N_STRING)) {
      value = value->a;
    }
    return value->kind == N_NAME;
  case N_UNARY:
    return (!strcmp(value->text, "+") || !strcmp(value->text, "-") ||
            !strcmp(value->text, "~")) &&
           ambient_enum_expression(value->a);
  case N_BINARY: {
    int op = binary_id(value->text);
    return ((op >= 0 && op <= 5) || (op >= 12 && op <= 17)) &&
           ambient_enum_expression(value->a) && ambient_enum_expression(value->b);
  }
  default:
    return 0;
  }
}

static Node *parse_enum(Parser *p, int exported, int constant) {
  Lexer *l = &p->lex;
  Node *name = make(p, N_NAME);
  if (parse_keyword(l)) {
    source_syntax_error(l->source, name->start,
                        "TS1359: Identifier expected. '%s' is a reserved word.",
                        l->token.text);
  }
  name->text = parse_name(p);
  Node *object = make(p, N_OBJECT), *tail = NULL;
  Node *shape = make(p, N_TYPE_OBJECT), *last_property = NULL;
  Node *body = make(p, N_BLOCK), *last = NULL;
  shape->flags |= F_ENUM;
  int reverse_index = 0;
  Node *alias = class_node(name, N_TYPE, name->text), *last_type = alias;
  alias->flags |= F_ENUM;
  for (;;) {
    Node *previous = NULL, *previous_value = NULL;
    int numeric = 1;
    token_expect(l, "{");
    while (!token_take(l, "}")) {
      if (l->token.kind == TOK_END) {
        size_t at = l->token.start;
        while (at > l->previous_end &&
               isspace((unsigned char)l->source->text[at - 1])) {
          at--;
        }
        source_syntax_error(l->source, at, "TS1005: '}' expected.");
      }
      if (token_is(l, "@")) {
        /* Decorators terminate the enum member list. Recover at the next
         * statement, preserving the diagnostic on the unmatched brace. */
        source_syntax_diagnostic(l->source, l->token.start,
                                 "TS1132: Enum member expected.");
        while (token_take(l, "@")) {
          decorator_expression(p);
        }
        source_syntax_diagnostic(l->source, l->previous_end,
                                 "TS1146: Declaration expected.");
        p->syntax_error = 1;
        break;
      }
      Node *member = make(p, N_NAME);
      if (token_is(l, ",")) {
        source_error(l->source, member->start, "TS1132: Enum member expected.");
      }
      int numeric_name = l->token.kind == TOK_NUMBER;
      if (numeric_name) {
        source_diagnostic(l->source, member->start,
                          "TS2452: An enum member cannot have a numeric name.");
      }
      if (token_is(l, "#")) {
        size_t hash_at = l->token.start;
        token_take(l, "#");
        const char *key = private_identifier(p, hash_at);
        source_diagnostic(
            l->source, hash_at,
            "TS18024: An enum member cannot be named with a private identifier.");
        member->name_start = hash_at;
        member->text = key ? key : "?";
      } else if (token_take(l, "[")) {
        Node *key = element_index(p);
        if (key->kind == N_STRING) {
          member->text = key->text;
        } else {
          /* Keep the initializer in scope even when the name is invalid. */
          numeric_name = key->kind == N_NUMBER;
          source_diagnostic(
              l->source, member->start,
              numeric_name
                  ? "TS2452: An enum member cannot have a numeric name."
                  : "TS1164: Computed property names are not allowed in enums.");
          member->text = source_text(l->source->arena, l->source->text + member->start,
                                     l->token.start - member->start);
        }
      } else {
        member->text = parse_name(p);
      }
      Node *value;
      if (token_take(l, "=")) {
        int outer = p->enum_initializer;
        p->enum_initializer = 1;
        value = parse_expression(p, 2);
        p->enum_initializer = outer;
        numeric = value->kind != N_STRING;
        if (p->ambient && !constant && !ambient_enum_expression(value)) {
          source_diagnostic(value->source, value->start,
                            "TS1066: In ambient enum declarations member initializer "
                            "must be constant expression.");
        }
      } else if (!numeric && !p->ambient) {
        source_error(l->source, member->start,
                     "TS1061: enum member must have initializer");
      } else if (previous_value && previous_value->kind == N_NUMBER) {
        value = class_node(member, N_NUMBER, NULL);
        value->number = previous_value->number + 1;
      } else if (previous) {
        value = class_node(member, N_BINARY, "+");
        value->a = class_node(previous, N_NAME, previous->text);
        value->b = class_node(member, N_NUMBER, NULL);
        value->b->number = 1;
      } else {
        if (alias->name_start) {
          source_diagnostic(
              l->source, member->start,
              "TS2432: Only one declaration of a merged enum can omit the "
              "first initializer.");
        }
        alias->name_start = member->start;
        value = class_node(member, N_NUMBER, NULL);
      }
      Node *constant_value = value;
      double number;
      if (value->kind != N_NUMBER && source_enum_number(value, &number) &&
          isfinite(number)) {
        constant_value = class_node(value, N_NUMBER, NULL);
        constant_value->number = number;
      }
      Node *type = enum_member_type(name, member, constant_value);
      last_type->next = type;
      last_type = type;
      if (alias->annotation) {
        Node *both = class_node(name, N_TYPE_UNION, NULL);
        both->a = alias->annotation;
        both->b = type->annotation;
        alias->annotation = both;
      } else {
        alias->annotation = type->annotation;
      }
      Node *prop = class_node(member, N_PROPERTY, member->text);
      prop->flags = F_READONLY;
      prop->annotation =
          type->annotation->kind == N_TYPE_LITERAL
              ? type->annotation
              : class_node(member, N_TYPE_NAME, numeric ? "number" : "string");
      /* Invalid numeric names cannot also declare a forward property
       * conflicting with the enum's generated reverse index. */
      if (!numeric_name) {
        parse_append(&shape->items, &last_property, prop);
      }
      reverse_index |= numeric;
      if (!p->ambient) {
        Node *binding = class_binding(member, value);
        if (value->kind == N_NUMBER || value->kind == N_STRING) {
          binding->items->annotation = type->annotation;
        } else {
          binding->items->flags |= F_ENUM_INITIALIZER;
          if (constant) {
            binding->items->flags |= F_CONST_ENUM_INITIALIZER;
          }
        }
        parse_append(&body->items, &last, binding);
        namespace_property(object, &tail, member);
        if (numeric) {
          Node *reverse = class_node(member, N_PROPERTY, "");
          reverse->b = class_node(member, N_NAME, member->text);
          reverse->a = class_node(member, N_STRING, member->text);
          reverse->a->text_length = strlen(member->text);
          parse_append(&object->items, &tail, reverse);
        }
      }
      previous = member;
      previous_value = constant_value;
      if (!token_is(l, "}") && !token_take(l, ",")) {
        /* Resume at the next potential member or separator. */
        do {
          source_syntax_diagnostic(
              l->source, l->token.start,
              "TS1357: An enum member name must be followed by a ',', '=', or '}'.");
          p->syntax_error = 1;
          if (l->token.kind == TOK_END || token_is(l, "[")) {
            break;
          }
          if (token_take(l, ";")) {
            break;
          }
          if (l->token.kind != TOK_NAME && l->token.kind != TOK_STRING) {
            lex_next(l);
          }
          if (l->token.kind == TOK_NUMBER) {
            lex_next(l);
            if (token_take(l, "=")) {
              parse_expression(p, 2);
            }
          }
        } while (!token_is(l, "}") && !token_take(l, ",") &&
                 l->token.kind != TOK_NAME && l->token.kind != TOK_STRING);
      }
    }
    /* Adjacent declarations share both the initializer scope and object.
     * Never move an initializer across an intervening statement. */
    Lexer look = *l;
    if (p->ambient || token_take(&look, "export") != exported ||
        token_take(&look, "const") != constant || !token_take(&look, "enum") ||
        !token_take(&look, name->text)) {
      break;
    }
    *l = look;
  }
  if (!alias->annotation) {
    alias->annotation = class_node(name, N_TYPE_NAME, "number");
  }
  if (reverse_index || !shape->items) {
    Node *index = class_node(name, N_PROPERTY, "[]");
    index->flags = F_READONLY;
    index->a = class_node(name, N_TYPE_NAME, "number");
    index->annotation = class_node(name, N_TYPE_NAME, "string");
    parse_append(&shape->items, &last_property, index);
  }
  Node *variable;
  if (p->ambient) {
    variable = ambient_binding(name, shape);
  } else {
    Node *result = class_node(name, N_CAST, "as");
    result->annotation = shape;
    result->a = object;
    variable = namespace_binding(name, body, result);
  }
  variable->next = alias;
  for (Node *decl = variable; decl; decl = decl->next) {
    decl->flags |= (p->ambient ? F_AMBIENT : 0) | (exported ? F_EXPORT : 0);
  }
  /* A single branch or loop body still needs both declarations in the
   * same lexical scope. A bare statement cannot carry a sibling list. */
  if (p->single_statement) {
    Node *block = class_node(name, N_BLOCK, NULL);
    block->items = variable;
    return block;
  }
  return variable;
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
    if (strcmp(parse_name(p), "type")) {
      source_error(l->source, request->start, "expected an import type attribute");
    }
    token_expect(l, ":");
    if (l->token.kind != TOK_STRING) {
      source_error(l->source, request->start, "expected a string import type");
    }
    const char *type = parse_name(p);
    size_t length = strlen(request->text);
    if (!strcmp(type, "text") && request->kind == N_IMPORT) {
      request->flags |= F_IMPORT_TEXT;
    } else if (strcmp(type, "json") || length < 5 ||
               strcmp(request->text + length - 5, ".json")) {
      source_error(l->source, request->start, "unsupported import type '%s' for %s",
                   type, request->text);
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
    binding->a = class_node(e, N_NAME, alias);
    parse_append(&request->items, &tail, binding);
    if (p->website) {
      // The document linker forwards the import's live slot. Reading the
      // binding here would snapshot its value during module evaluation.
      e->text = alias;
      continue;
    }
    /* Standalone ZX exports point at a slot owned by the forwarding module. */
    char *slot = source_alloc(e->source->arena, 48);
    snprintf(slot, 48, "[[ExportSlot%zu]]", e->start);
    last = last->next =
        class_binding(class_node(e, N_NAME, slot), class_node(e, N_NAME, alias));
    e->text = slot;
  }
  last->next = exports;
  return request;
}
