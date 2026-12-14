/* A blank local can be initialized by a Java loop condition, a break path,
 * or an expression arm. The shared checker doesn't propagate those writes.
 * Follow just the paths still missing a write. Once every such path ends,
 * no later read in this block can see an uninitialized value. */
typedef struct {
  const char *name;
  int read, breaks, continues, returns;
} BlankLocal;

typedef struct {
  int yes, no;
} Branches;

static int unassigned(BlankLocal *, Node *);

static Branches condition_paths(BlankLocal *local, Node *n) {
  if (!n || n->kind == N_BOOL) {
    return (Branches){!n || n->number, n && !n->number};
  }
  if (n->kind == N_UNARY && !strcmp(n->text, "!")) {
    Branches p = condition_paths(local, n->a);
    return (Branches){p.no, p.yes};
  }
  if (n->kind == N_BINARY && !strcmp(n->text, "&&")) {
    Branches a = condition_paths(local, n->a);
    if (!a.yes) {
      return a;
    }
    Branches b = condition_paths(local, n->b);
    return (Branches){b.yes, a.no || b.no};
  }
  if (n->kind == N_BINARY && !strcmp(n->text, "||")) {
    Branches a = condition_paths(local, n->a);
    if (!a.no) {
      return a;
    }
    Branches b = condition_paths(local, n->b);
    return (Branches){a.yes || b.yes, b.no};
  }
  int path = unassigned(local, n);
  return (Branches){path, path};
}

static int unassigned_list(BlankLocal *local, Node *first) {
  for (Node *n = first; n; n = n->next) {
    if (!unassigned(local, n)) {
      return 0;
    }
  }
  return 1;
}

static int unassigned(BlankLocal *local, Node *n) {
  if (!n || local->read) {
    return 1;
  }
  switch (n->kind) {
  case N_NAME:
    if (!strcmp(local->name, n->text)) {
      local->read = 1;
    }
    return 1;
  case N_BINARY:
    if (!strcmp(n->text, "=") && n->a->kind == N_NAME &&
        !strcmp(n->a->text, local->name)) {
      unassigned(local, n->b);
      return 0;
    }
    if (!strcmp(n->text, "&&") || !strcmp(n->text, "||")) {
      Branches p = condition_paths(local, n);
      return p.yes || p.no;
    }
    return unassigned(local, n->a) && unassigned(local, n->b);
  case N_IF:
  case N_CONDITIONAL: {
    Branches p = condition_paths(local, n->a);
    int yes = p.yes && unassigned(local, n->b);
    int no = p.no && unassigned(local, n->c);
    return yes || no;
  }
  case N_BREAK:
    local->breaks = 1;
    return 0;
  case N_CONTINUE:
    local->continues = 1;
    return 0;
  case N_RETURN:
    local->returns |= unassigned(local, n->a);
    return 0;
  case N_THROW:
    unassigned(local, n->a);
    return 0;
  case N_DO:
  case N_FOR:
  case N_WHILE: {
    if (n->kind == N_FOR && !unassigned(local, n->a)) {
      return 0;
    }
    Node *test = n->kind == N_FOR ? n->b : n->a;
    int old_breaks = local->breaks, old_continues = local->continues;
    local->breaks = local->continues = 0;
    Branches p = n->kind == N_DO ? (Branches){1, 0} : condition_paths(local, test);
    if (p.yes) {
      int next = unassigned(local, n->kind == N_FOR ? n->d : n->b);
      if (next || local->continues) {
        if (n->kind == N_DO) {
          p = condition_paths(local, test);
        }
        if (n->kind == N_FOR) {
          unassigned(local, n->c);
        }
      }
    }
    int leaves = p.no || local->breaks;
    local->breaks = old_breaks;
    local->continues = old_continues;
    return leaves;
  }
  case N_SWITCH: {
    if (!unassigned(local, n->a)) {
      return 0;
    }
    int old = local->breaks, path = 0, exhaustive = 0;
    local->breaks = 0;
    for (Node *item = n->b->items; item; item = item->next) {
      if (item->kind == N_CASE) {
        exhaustive |= !item->a;
        path = 1;
      } else if (path) {
        path = unassigned(local, item);
      }
    }
    path |= !exhaustive || local->breaks;
    local->breaks = old;
    return path;
  }
  case N_CALL:
    if (n->a->kind == N_FUNCTION && !n->items) {
      /* A Java switch expression becomes an immediately called closure. */
      BlankLocal arm = {.name = local->name};
      int path = unassigned(&arm, n->a->a);
      local->read |= arm.read;
      return path || arm.returns;
    }
    return unassigned(local, n->a) && unassigned_list(local, n->items);
  case N_BLOCK:
  case N_VARIABLES:
  case N_ARRAY:
    return unassigned_list(local, n->items);
  case N_BIND:
    return unassigned(local, n->b);
  case N_UNARY:
  case N_POSTFIX:
  case N_CAST:
  case N_GET:
  case N_EXPR:
    return unassigned(local, n->a);
  case N_INDEX:
    return unassigned(local, n->a) && unassigned(local, n->b);
  case N_NUMBER:
  case N_STRING:
  case N_BOOL:
  case N_NULL:
  case N_EMPTY:
    return 1;
  default:
    /* Leave unsupported control flow to the shared checker. */
    local->read = 1;
    return 1;
  }
}

static void java_assignments(Node *n) {
  if (!n) {
    return;
  }
  if (n->kind == N_BLOCK) {
    for (Node *decl = n->items; decl; decl = decl->next) {
      if (decl->kind != N_VARIABLES) {
        continue;
      }
      for (Node *b = decl->items; b; b = b->next) {
        if (b->kind != N_BIND || b->b || !b->annotation || b->a->kind != N_NAME) {
          continue;
        }
        BlankLocal local = {.name = b->a->text};
        if (unassigned_list(&local, b->next)) {
          unassigned_list(&local, decl->next);
        }
        if (!local.read) {
          b->flags |= F_DEFINITE;
        }
      }
    }
  }
  java_assignments(n->a);
  java_assignments(n->b);
  java_assignments(n->c);
  java_assignments(n->d);
  for (Node *item = n->items; item; item = item->next) {
    java_assignments(item);
  }
}
