/* A generator is an ordinary allocation function returning three closures.
 * Its program counter and locals live in the shared lexical frame. Each yield
 * returns one record and leaves the counter at a separate resume state, so a
 * sent value, return, or exception enters at the suspended expression. The
 * same control flow is used by the interpreter, native code and web runner. */
typedef struct {
  Node *at, *body, *locals, *dispatch, *tail;
  int states, async;
} Generator;

typedef struct {
  int handler, finish, exit, repeat;
} GeneratorFlow;

static Node *gen_node(Generator *g, int kind, const char *name) {
  Node *n = source_node(g->at->source, kind, g->at->start);
  n->text = name;
  return n;
}

static Node *gen_name(Generator *g, const char *name) {
  return gen_node(g, N_NAME, name);
}

static Node *gen_number(Generator *g, int value) {
  Node *n = gen_node(g, N_NUMBER, NULL);
  n->number = value;
  return n;
}

static Node *gen_block(Generator *g, Node *statements) {
  Node *n = gen_node(g, N_BLOCK, NULL);
  n->items = statements;
  return n;
}

static Node *gen_expr(Generator *g, Node *expr) {
  Node *n = gen_node(g, N_EXPR, NULL);
  n->a = expr;
  return n;
}

static Node *gen_assign(Generator *g, const char *name, Node *value) {
  Node *n = gen_node(g, N_BINARY, "=");
  n->a = gen_name(g, name);
  n->b = value;
  return gen_expr(g, n);
}

static Node *gen_test(Generator *g, int operation, Node *body) {
  Node *n = gen_node(g, N_IF, NULL);
  n->a = gen_node(g, N_BINARY, "===");
  n->a->a = gen_name(g, "#operation");
  n->a->b = gen_number(g, operation);
  n->b = gen_block(g, body);
  return n;
}

static void gen_local(Generator *g, const char *name, Node *value, Node *type) {
  Node *n = gen_node(g, N_VARIABLES, NULL);
  n->items = gen_node(g, N_BIND, NULL);
  n->items->a = gen_name(g, name);
  n->items->b = value;
  n->items->annotation = type ? type : gen_node(g, N_TYPE_NAME, "any");
  parse_append(&g->body->items, &g->locals, n);
}

static Node *gen_param(Generator *g, const char *name, const char *type) {
  Node *p = gen_node(g, N_PARAM, NULL);
  p->a = gen_name(g, name);
  p->annotation = gen_node(g, N_TYPE_NAME, type);
  return p;
}

static Node *gen_jump(Generator *g, int destination) {
  Node *set = gen_assign(g, "#pc", gen_number(g, destination));
  set->next = gen_node(g, N_CONTINUE, NULL);
  return set;
}

static Node *gen_record(Generator *g, Node *value, int next) {
  if (!value) {
    value = gen_node(g, N_UNDEFINED, NULL);
  }
  if (g->async) {
    Node *awaited = gen_node(g, N_AWAIT, NULL);
    awaited->a = value;
    value = awaited;
  }
  /* Evaluate first, so a throwing expression never leaves a resumable pc. */
  Node *save = gen_assign(g, "#result", value);
  Node *set = save->next = gen_assign(g, "#pc", gen_number(g, next));
  Node *ret = set->next = gen_node(g, N_RETURN, NULL);
  ret->a = gen_node(g, N_OBJECT, NULL);
  Node *item = ret->a->items = gen_node(g, N_PROPERTY, "value");
  item->a = gen_name(g, "#result");
  item->next = gen_node(g, N_PROPERTY, "done");
  item->next->a = gen_node(g, N_BOOL, NULL);
  item->next->a->number = next == 0;
  return save;
}

static Node *gen_leave(Generator *g, GeneratorFlow flow, Node *value) {
  if (!flow.finish) {
    return gen_record(g, value, 0);
  }
  Node *save = gen_assign(g, "#return", value ? value : gen_node(g, N_UNDEFINED, NULL));
  save->next = gen_jump(g, flow.finish);
  return save;
}

static Node *gen_throw(Generator *g, const char *name) {
  Node *n = gen_node(g, N_THROW, NULL);
  n->a = gen_name(g, name);
  return n;
}

static void gen_case(Generator *g, int state, Node *steps, int handler) {
  Node *label = gen_node(g, N_CASE, NULL);
  label->a = gen_number(g, state);
  Node *route = label->next = gen_assign(g, "#handler", gen_number(g, handler));
  route->next = steps;
  parse_append(&g->dispatch->items, &g->tail, label);
}

static int gen_state(Generator *g, Node *steps, int handler) {
  int state = ++g->states;
  gen_case(g, state, steps, handler);
  return state;
}

/* The first next() argument is ignored. Subsequent requests arrive at the
 * yield point, inside the same catch/finally region as the original yield. */
static int gen_resume(Generator *g, int next, GeneratorFlow flow) {
  Node *fail = gen_test(g, 2, gen_throw(g, "#sent"));
  Node *close = fail->next = gen_test(g, 1, gen_leave(g, flow, gen_name(g, "#sent")));
  close->next = gen_jump(g, next);
  return gen_state(g, fail, flow.handler);
}

static int gen_statement(Generator *, Node *, int, GeneratorFlow);

static int gen_sequence(Generator *g, Node *list, int next, GeneratorFlow flow) {
  /* Compile the list backwards so every successor is known before its use. */
  Node *reverse = NULL;
  while (list) {
    Node *item = list;
    list = list->next;
    item->next = reverse;
    reverse = item;
  }
  while (reverse) {
    Node *item = reverse;
    reverse = item->next;
    item->next = NULL;
    next = gen_statement(g, item, next, flow);
  }
  return next;
}

static int gen_statement(Generator *g, Node *n, int next, GeneratorFlow flow) {
  if (!n) {
    return next;
  }
  switch (n->kind) {
  case N_BLOCK:
    return gen_sequence(g, n->items, next, flow);
  case N_VARIABLES: {
    Node *head = NULL, *tail = NULL;
    for (Node *b = n->items; b; b = b->next) {
      if (b->a->kind != N_NAME) {
        source_error(n->source, n->start, "generator local requires a name");
      }
      gen_local(g, b->a->text, NULL, b->annotation);
      g->locals->flags |= n->flags & F_VAR;
      if (b->b) {
        parse_append(&head, &tail, gen_assign(g, b->a->text, b->b));
      }
    }
    return gen_sequence(g, head, next, flow);
  }
  case N_FUNCTION:
    parse_append(&g->body->items, &g->locals, n);
    return next;
  case N_IF: {
    if (n->a->kind == N_YIELD) {
      Node *suspend = gen_expr(g, n->a);
      n->a = gen_name(g, "#sent");
      next = gen_statement(g, n, next, flow);
      return gen_statement(g, suspend, next, flow);
    }
    int yes = gen_statement(g, n->b, next, flow);
    int no = gen_statement(g, n->c, next, flow);
    n->b = gen_block(g, gen_jump(g, yes));
    n->c = gen_block(g, gen_jump(g, no));
    return gen_state(g, n, flow.handler);
  }
  case N_DO:
  case N_WHILE:
  case N_FOR: {
    int loop = ++g->states;
    GeneratorFlow inner = flow;
    inner.exit = next;
    inner.repeat = n->kind == N_FOR && n->c
                       ? gen_statement(g, gen_expr(g, n->c), loop, flow)
                       : loop;
    int body = gen_statement(g, n->kind == N_FOR ? n->d : n->b, inner.repeat, inner);
    Node *branch = gen_node(g, N_IF, NULL);
    branch->a = n->kind == N_FOR ? n->b : n->a;
    if (!branch->a) {
      branch->a = gen_number(g, 1);
    }
    branch->b = gen_block(g, gen_jump(g, body));
    branch->c = gen_block(g, gen_jump(g, next));
    gen_case(g, loop, branch, flow.handler);
    if (n->kind == N_FOR && n->a) {
      return gen_statement(g, n->a->kind == N_VARIABLES ? n->a : gen_expr(g, n->a),
                           loop, flow);
    }
    return n->kind == N_DO ? body : loop;
  }
  case N_BREAK:
  case N_CONTINUE: {
    int target = n->kind == N_BREAK ? flow.exit : flow.repeat;
    if (!target || n->text) {
      source_error(n->source, n->start, "invalid generator loop target");
    }
    return target;
  }
  case N_TRY: {
    GeneratorFlow body = flow;
    if (n->d) {
      /* Remember why we entered finally. A yield inside the finalizer may
       * suspend again before the pending completion is delivered. */
      int leave =
          gen_state(g, gen_leave(g, flow, gen_name(g, "#return")), flow.handler);
      int rethrow = gen_state(g, gen_throw(g, "#exception"), flow.handler);
      char *route = source_alloc(n->source->arena, 48);
      snprintf(route, 48, "#finally%d", leave);
      gen_local(g, route, NULL, gen_node(g, N_TYPE_NAME, "number"));
      Node *jump = gen_assign(g, "#pc", gen_name(g, route));
      jump->next = gen_node(g, N_CONTINUE, NULL);
      int finish = gen_statement(g, n->d, gen_state(g, jump, flow.handler), flow);
      int *entries[] = {&next, &body.finish, &body.handler};
      int targets[] = {next, leave, rethrow};
      for (int i = 0; i < 3; i++) {
        Node *set = gen_assign(g, route, gen_number(g, targets[i]));
        set->next = gen_jump(g, finish);
        *entries[i] = gen_state(g, set, flow.handler);
      }
    }
    if (n->c) {
      int handler = gen_statement(g, n->c, next, body);
      if (n->b) {
        if (n->b->kind != N_NAME) {
          source_error(n->source, n->start, "generator catch requires a name");
        }
        gen_local(g, n->b->text, NULL, NULL);
        Node *save = gen_assign(g, n->b->text, gen_name(g, "#exception"));
        save->next = gen_jump(g, handler);
        handler = gen_state(g, save, body.handler);
      }
      body.handler = handler;
    }
    return gen_statement(g, n->a, next, body);
  }
  case N_EXPR:
  case N_RETURN: {
    /* A comma or conditional in statement position can suspend in either
     * operand. Keep each continuation in the current exception region. */
    if (n->kind == N_EXPR && n->a->kind == N_BINARY && !strcmp(n->a->text, ",")) {
      next = gen_statement(g, gen_expr(g, n->a->b), next, flow);
      return gen_statement(g, gen_expr(g, n->a->a), next, flow);
    }
    if (n->kind == N_EXPR && n->a->kind == N_CONDITIONAL) {
      Node *branch = gen_node(g, N_IF, NULL);
      branch->a = n->a->a;
      branch->b = gen_expr(g, n->a->b);
      branch->c = gen_expr(g, n->a->c);
      return gen_statement(g, branch, next, flow);
    }
    Node **slot = &n->a;
    if (n->kind == N_EXPR && n->a->kind == N_BINARY && !strcmp(n->a->text, "=")) {
      slot = &n->a->b;
    }
    /* Preserve the rest of a literal across suspension of its first
     * element, including any side effects in subsequent elements. */
    if (*slot && (*slot)->kind == N_ARRAY && (*slot)->items &&
        (*slot)->items->kind == N_YIELD) {
      Node *yield = (*slot)->items;
      (*slot)->items = gen_name(g, "#sent");
      (*slot)->items->next = yield->next;
      yield->next = NULL;
      next = gen_statement(g, n, next, flow);
      return gen_statement(g, gen_expr(g, yield), next, flow);
    }
    if (*slot && (*slot)->kind == N_YIELD) {
      Node *value = (*slot)->a;
      if (n->kind == N_RETURN || slot != &n->a) {
        *slot = gen_name(g, "#sent");
        next = gen_statement(g, n, next, flow);
      }
      int resume = gen_resume(g, next, flow);
      return gen_state(g, gen_record(g, value, resume), flow.handler);
    }
    if (n->kind == N_RETURN) {
      return gen_state(g, gen_leave(g, flow, n->a), flow.handler);
    }
    break;
  }
  default:
    break;
  }
  n->next = gen_jump(g, next);
  return gen_state(g, n, flow.handler);
}

static Node *gen_method(Generator *g, const char *name, int operation) {
  Node *property = gen_node(g, N_PROPERTY, name);
  Node *fn = property->a = gen_node(g, N_FUNCTION, NULL);
  fn->flags = F_ARROW;
  fn->items = gen_param(g, "#input", "any");
  fn->items->flags = F_OPTIONAL;
  Node *call = fn->a = gen_node(g, N_CALL, NULL);
  call->a = gen_name(g, "#resume");
  call->items = gen_number(g, operation);
  call->items->next = gen_name(g, "#input");
  return property;
}

static void generator_body(Node *fn) {
  Generator g = {.at = fn, .async = !!(fn->flags & F_ASYNC)};
  g.body = gen_block(&g, NULL);
  g.dispatch = gen_block(&g, NULL);
  GeneratorFlow root = {0};
  int end = gen_state(&g, gen_record(&g, NULL, 0), 0);
  int first = gen_statement(&g, fn->a, end, root);
  int begin = gen_resume(&g, first, root);
  /* A closed iterator ignores next's argument, echoes a returned value and
   * propagates an injected exception. It never restarts the body. */
  Node *closed = gen_test(&g, 2, gen_throw(&g, "#sent"));
  Node *done = closed->next = gen_test(&g, 1, gen_record(&g, gen_name(&g, "#sent"), 0));
  done->next = gen_record(&g, NULL, 0);
  gen_case(&g, 0, closed, 0);
  gen_local(&g, "#pc", gen_number(&g, begin), gen_node(&g, N_TYPE_NAME, "number"));
  gen_local(&g, "#exception", NULL, NULL);
  gen_local(&g, "#return", NULL, NULL);
  Node *step = gen_node(&g, N_FUNCTION, "#resume");
  step->flags = g.async ? F_ASYNC : 0;
  step->items = gen_param(&g, "#operation", "number");
  step->items->next = gen_param(&g, "#sent", "any");
  step->annotation = gen_node(&g, N_TYPE_NAME, g.async ? "Promise" : "any");
  if (g.async) {
    step->annotation->items = gen_node(&g, N_TYPE_NAME, "any");
  }
  /* A caught exception transfers to the handler active at the suspension
   * point. An uncaught exception closes the iterator permanently. */
  Node *dispatch = gen_node(&g, N_SWITCH, NULL);
  dispatch->a = gen_name(&g, "#pc");
  dispatch->b = g.dispatch;
  Node *attempt = gen_node(&g, N_TRY, NULL);
  attempt->a = gen_block(&g, dispatch);
  attempt->b = gen_name(&g, "#caught");
  Node *recover = gen_node(&g, N_IF, NULL);
  recover->a = gen_name(&g, "#handler");
  Node *save = gen_assign(&g, "#exception", gen_name(&g, "#caught"));
  save->next = gen_assign(&g, "#pc", gen_name(&g, "#handler"));
  recover->b = gen_block(&g, save);
  Node *close = gen_assign(&g, "#pc", gen_number(&g, 0));
  close->next = gen_throw(&g, "#caught");
  recover->c = gen_block(&g, close);
  attempt->c = gen_block(&g, recover);
  Node *loop = gen_node(&g, N_WHILE, NULL);
  loop->a = gen_node(&g, N_BOOL, NULL);
  loop->a->number = 1;
  loop->b = gen_block(&g, attempt);
  Generator frame = {.at = fn};
  frame.body = step->a = gen_block(&g, NULL);
  gen_local(&frame, "#handler", gen_number(&g, 0), gen_node(&g, N_TYPE_NAME, "number"));
  gen_local(&frame, "#result", NULL, NULL);
  parse_append(&frame.body->items, &frame.locals, loop);
  parse_append(&g.body->items, &g.locals, step);
  Node *ret = gen_node(&g, N_RETURN, NULL);
  ret->a = gen_node(&g, N_OBJECT, NULL);
  Node *next = ret->a->items = gen_method(&g, "next", 0);
  next->next = gen_method(&g, "return", 1);
  next->next->next = gen_method(&g, "throw", 2);
  parse_append(&g.body->items, &g.locals, ret);
  fn->flags &= ~F_ASYNC;
  fn->a = g.body;
  if (!fn->annotation) {
    fn->annotation =
        gen_node(&g, N_TYPE_NAME, g.async ? "AsyncGenerator" : "Generator");
    fn->annotation->items = gen_node(&g, N_TYPE_NAME, "any");
  }
}
