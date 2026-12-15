#ifndef ZIRAN_PYTHON_SELECTORS_H
#define ZIRAN_PYTHON_SELECTORS_H

/* The generated module owns $method and $compare. User code has separate
   $v_ bindings. Determine all possible selector strings before binding the
   helpers, including calls made by other generated helpers. Escapes, spread
   arguments and nonliteral calls (such as Tk dispatch) keep every branch. */
typedef struct {
  const char *function, *parameter;
  unsigned argument, count, budget;
  const Node *names[64];
} PythonSelectors;

static int selector_present(const PythonSelectors *set, const Node *name) {
  for (unsigned i = 0; i < set->count; i++) {
    const Node *item = set->names[i];
    if (item->text_length == name->text_length &&
        !memcmp(item->text, name->text, name->text_length)) {
      return 1;
    }
  }
  return 0;
}

static int selector_calls(PythonSelectors *set, const Node *node, unsigned depth) {
  for (const Node *n = node; n; n = n->next) {
    if (depth > 256 || !set->budget ||
        (n->kind == N_NAME && (!n->text || !strcmp(n->text, set->function)))) {
      return 0;
    }
    set->budget--;
    if (n->kind == N_CALL && n->a && n->a->kind == N_NAME && n->a->text &&
        !strcmp(n->a->text, set->function)) {
      const Node *arg = n->items;
      if (arg && set->argument) {
        arg = arg->next;
      }
      if ((n->flags & (F_SPREAD | F_CONSTRUCT)) || !arg || arg->kind != N_STRING) {
        return 0;
      }
      if (!selector_present(set, arg)) {
        if (set->count == sizeof set->names / sizeof *set->names) {
          return 0;
        }
        set->names[set->count++] = arg;
      }
    } else if (!selector_calls(set, n->a, depth + 1)) {
      return 0;
    }
    if (!selector_calls(set, n->items, depth + 1) ||
        !selector_calls(set, n->b, depth + 1) ||
        !selector_calls(set, n->c, depth + 1) ||
        !selector_calls(set, n->d, depth + 1)) {
      return 0;
    }
  }
  return 1;
}

/* Only omit a test whose false result is known without evaluating anything
   observable. In particular the right side of && may contain a user call. */
static int excluded_selector(const PythonSelectors *set, const Node *test) {
  if (test->kind != N_BINARY) {
    return 0;
  }
  if (!strcmp(test->text, "&&")) {
    return excluded_selector(set, test->a);
  }
  if (!strcmp(test->text, "||")) {
    return excluded_selector(set, test->a) && excluded_selector(set, test->b);
  }
  return !strcmp(test->text, "===") && test->a->kind == N_NAME &&
         !strcmp(test->a->text, set->parameter) && test->b->kind == N_STRING &&
         !selector_present(set, test->b);
}

/* These private dispatchers never reassign the parameter. Stay in their
   statement blocks and leave nested functions and user methods untouched. */
static void prune_dispatch(const PythonSelectors *set, Node *block) {
  if (!block || block->kind != N_BLOCK) {
    return;
  }
  Node **link = &block->items;
  while (*link) {
    Node *n = *link;
    if (n->kind == N_IF) {
      if (!n->c && excluded_selector(set, n->a)) {
        *link = n->next;
        continue;
      }
      prune_dispatch(set, n->b);
    }
    link = &n->next;
  }
}

static void python_selectors(Node *root, const char *function, const char *parameter,
                             unsigned argument) {
  PythonSelectors set = {.function = function,
                         .parameter = parameter,
                         .argument = argument,
                         .budget = 65536};
  for (Node *n = root->items; n; n = n->next) {
    if (n->kind == N_FUNCTION && n->text && !strcmp(n->text, set.function)) {
      if (selector_calls(&set, root, 0) && set.count) {
        prune_dispatch(&set, n->a);
      }
      break;
    }
  }
}
#endif
