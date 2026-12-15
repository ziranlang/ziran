#ifndef ZIRAN_PYTHON_SELECTORS_H
#define ZIRAN_PYTHON_SELECTORS_H

/* The generated module owns these private dispatchers. User code has separate
   $v_ bindings. Determine all possible selector strings before binding the
   helpers, including calls made by other generated helpers. Escapes, spread
   arguments and nonliteral calls (such as Tk dispatch) keep every branch. */
typedef struct {
  const char *function, *parameter;
  unsigned argument, count, budget;
  int arithmetic;
  const Node *names[64];
} PythonSelectors;

static int same_selector(const Node *a, const Node *b) {
  return a && a->text_length == b->text_length &&
         !memcmp(a->text, b->text, a->text_length);
}

static const Node *tested_selector(const PythonSelectors *set, const Node *test) {
  if (test->kind == N_BINARY && !strcmp(test->text, "===") && test->a->kind == N_NAME &&
      !strcmp(test->a->text, set->parameter) && test->b->kind == N_STRING) {
    return test->b;
  }
  return NULL;
}

static int selector_present(const PythonSelectors *set, const Node *name) {
  for (unsigned i = 0; i < set->count; i++) {
    if (same_selector(set->names[i], name)) {
      return 1;
    }
  }
  return 0;
}

/* The arithmetic dispatcher forwards the same op through its general and
   integer paths, including reversed repetition. Collect the union of their
   literal calls. A name is only a forwarded selector inside these helpers. */
static int dispatcher(const PythonSelectors *set, const char *name) {
  return name && (!strcmp(name, set->function) ||
                  (set->arithmetic &&
                   (!strcmp(name, "$binaryGeneral") || !strcmp(name, "$integer"))));
}

static int selector_calls(PythonSelectors *set, const Node *node, unsigned depth,
                          int forwarding, const Node *guard) {
  for (const Node *n = node; n; n = n->next) {
    if (depth > 256 || !set->budget ||
        (n->kind == N_NAME && (!n->text || dispatcher(set, n->text)))) {
      return 0;
    }
    set->budget--;
    if (n->kind == N_CALL && n->a && n->a->kind == N_NAME &&
        dispatcher(set, n->a->text)) {
      const Node *arg = n->items;
      if (arg && set->argument) {
        arg = arg->next;
      }
      if ((n->flags & (F_SPREAD | F_CONSTRUCT)) || !arg) {
        return 0;
      }
      if (arg->kind != N_STRING) {
        if (!forwarding || arg->kind != N_NAME || !arg->text ||
            strcmp(arg->text, set->parameter)) {
          return 0;
        }
      } else if (!same_selector(guard, arg) && !selector_present(set, arg)) {
        if (set->count == sizeof set->names / sizeof *set->names) {
          return 0;
        }
        set->names[set->count++] = arg;
      }
    } else {
      int body = n->kind == N_FUNCTION
                     ? set->arithmetic && depth == 1 && dispatcher(set, n->text)
                     : forwarding;
      if (!selector_calls(set, n->a, depth + 1, body, body ? guard : NULL)) {
        return 0;
      }
    }
    /* A recursive call under op === "*" cannot introduce multiplication
       into a module that never requests it. */
    const Node *tested =
        forwarding && n->kind == N_IF ? tested_selector(set, n->a) : NULL;
    if (!selector_calls(set, n->items, depth + 1, forwarding, guard) ||
        !selector_calls(set, n->b, depth + 1, forwarding, tested ? tested : guard) ||
        !selector_calls(set, n->c, depth + 1, forwarding, guard) ||
        !selector_calls(set, n->d, depth + 1, forwarding, guard)) {
      return 0;
    }
  }
  return 1;
}

/* Only fold conditions in boolean context. A known result (-1 for false,
   1 for true) is safe to discard. An unknown left operand must still run
   even when the right operand would determine the result. */
static int selector_condition(const PythonSelectors *set, Node **condition) {
  Node *test = *condition;
  if (test->kind != N_BINARY) {
    return 0;
  }
  const Node *name = tested_selector(set, test);
  if (name) {
    return !selector_present(set, name) ? -1 : set->count == 1;
  }
  int stop = !strcmp(test->text, "&&") ? -1 : !strcmp(test->text, "||") ? 1 : 0;
  if (!stop) {
    return 0;
  }
  int left = selector_condition(set, &test->a);
  if (left == stop) {
    return stop;
  }
  int right = selector_condition(set, &test->b);
  if (left) {
    *condition = test->b;
    return right;
  }
  if (right == -stop) {
    *condition = test->a;
  }
  return 0;
}

/* These private dispatchers never reassign the parameter. Retain lexical
   blocks when folding an if/else chain. Stop at nested functions. */
static void prune_dispatch(const PythonSelectors *set, Node **link) {
  while (*link) {
    Node *n = *link;
    if (n->kind == N_IF) {
      int result = selector_condition(set, &n->a);
      if (result) {
        Node *branch = result > 0 ? n->b : n->c;
        if (branch) {
          branch->next = n->next;
          *link = branch;
          continue;
        }
        n->kind = N_EMPTY;
        n->a = n->b = NULL;
      } else {
        prune_dispatch(set, &n->b);
        prune_dispatch(set, &n->c);
      }
    } else if (n->kind == N_BLOCK) {
      prune_dispatch(set, &n->items);
    }
    link = &n->next;
  }
}

static void python_selectors(Node *root, const char *function, const char *parameter,
                             unsigned argument) {
  PythonSelectors set = {.function = function,
                         .parameter = parameter,
                         .argument = argument,
                         .budget = 65536,
                         .arithmetic = !strcmp(function, "$binary")};
  for (Node *n = root->items; n; n = n->next) {
    if (n->kind == N_FUNCTION && dispatcher(&set, n->text)) {
      if (!set.count && (!selector_calls(&set, root, 0, 0, NULL) || !set.count)) {
        return;
      }
      prune_dispatch(&set, &n->a);
    }
  }
}

/* Selector folding can remove the last use of a whole family of private
   helpers. Keep every initializer and all user code as roots. References
   include first-class values and callbacks, not just direct calls. */
typedef struct {
  const Node *functions[128];
  unsigned count, live, budget;
} PythonHelpers;

static int private_helper(const Node *n, size_t prefix) {
  return n->start < prefix && n->kind == N_FUNCTION && n->text && n->text[0] == '$' &&
         !(n->flags & (F_EXPORT | F_DEFAULT | F_CLASS));
}

static int helper_references(PythonHelpers *set, const Node *n, unsigned depth) {
  if (depth > 256 || !set->budget) {
    return 0;
  }
  set->budget--;
  if (n->kind == N_NAME && n->text && n->text[0] == '$') {
    for (unsigned i = set->live; i < set->count; ++i) {
      const Node *fn = set->functions[i];
      if (!strcmp(n->text, fn->text)) {
        set->functions[i] = set->functions[set->live];
        set->functions[set->live++] = fn;
        break;
      }
    }
  }
  const Node *children[] = {n->a, n->b, n->c, n->d, n->items};
  for (unsigned i = 0; i < sizeof children / sizeof *children; ++i) {
    for (const Node *child = children[i]; child; child = child->next) {
      if (!helper_references(set, child, depth + 1)) {
        return 0;
      }
    }
  }
  return 1;
}

static void python_prune_helpers(Node *root, size_t prefix) {
  PythonHelpers set = {.budget = 65536};
  for (Node *n = root->items; n; n = n->next) {
    if (private_helper(n, prefix)) {
      if (set.count == sizeof set.functions / sizeof *set.functions) {
        return;
      }
      set.functions[set.count++] = n;
    }
  }
  for (Node *n = root->items; n; n = n->next) {
    if (!private_helper(n, prefix) && !helper_references(&set, n, 0)) {
      return;
    }
  }
  /* The live prefix doubles as a queue, including mutually recursive groups. */
  for (unsigned i = 0; i < set.live; ++i) {
    if (!helper_references(&set, set.functions[i], 0)) {
      return;
    }
  }
  Node **link = &root->items;
  while (*link) {
    unsigned i = set.live;
    while (i < set.count && set.functions[i] != *link) {
      ++i;
    }
    if (i < set.count) {
      *link = (*link)->next;
    } else {
      link = &(*link)->next;
    }
  }
}
#endif
