/* document.createTreeWalker and createNodeIterator: a walk through a tree that shows
 * only the nodes that the program wants. */

enum {
  WALK_ROOT,
  WALK_SHOW,
  WALK_FILTER,
  WALK_NODE,   /* where the walk is */
  WALK_BEFORE, /* whether an iterator is before that node */
  WALK_BUSY,   /* while the filter runs */
  WALK_PARTS
};

enum { WALK_ACCEPT = 1, WALK_REJECT, WALK_SKIP };

/* A call of a walker or an iterator. */
typedef struct {
  ZxRuntime *r;
  ZxValue *state;
  Node *root;
  const char *type, *method;
} Walk;

/* The iterators that a program still has, which learn of nodes that leave. */
typedef struct IteratorLink IteratorLink;

struct IteratorLink {
  IteratorLink *next, *previous;
  ZxValue *state;
};

static _Thread_local IteratorLink *iterators;

static void free_iterator(void *data) {
  IteratorLink *link = data;
  if (!link) {
    return;
  }
  if (link->next) {
    link->next->previous = link->previous;
  }
  if (link->previous) {
    link->previous->next = link->next;
  } else {
    iterators = link->next;
  }
  free(link);
}

static int node_number(Node *node) {
  static const int types[] = {9, 10, 1, 3, 8, 7, 11};
  return node->cdata ? 4 : types[node->html.type];
}

/* Calls the filter of a program: FN holds the function, its receiver and the node. */
static ZxValue walk_ask(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue *part = fn.heap->items;
  return zx_call_this(r, part[0], part[1], &part[2], 1);
}

/* What the program says about a node: accept it, skip it, or reject all under it. */
static int filter_value(const Walk *walk, ZxValue value, int number) {
  ZxRuntime *r = walk->r;
  ZxValue *state = walk->state;
  if (zx_truth(state[WALK_BUSY])) {
    failed(r, "InvalidStateError", walk->type, walk->method,
           "Filter function can't be recursive");
  }
  if (!((uint32_t)state[WALK_SHOW].number >> (number - 1) & 1)) {
    return WALK_SKIP;
  }
  ZxValue filter = state[WALK_FILTER];
  if (filter.type == ZX_NULL) {
    return WALK_ACCEPT;
  }
  int plain = filter.type == ZX_FUNCTION;
  ZxValue fn = plain ? filter : field(r, filter, "acceptNode"), result;
  if (fn.type != ZX_FUNCTION) {
    failed(
        r, "TypeError", walk->type, walk->method,
        "Failed to execute 'acceptNode' on 'NodeFilter': The provided callback is not "
        "callable.");
  }
  ZxValue parts[] = {fn, plain ? zx_void() : filter, value};
  ZxRoots roots = {r->roots, parts, 3};
  r->roots = &roots;
  state[WALK_BUSY] = zx_boolean(1);
  int ok =
      zx_protected_call(r, zx_native_closure(r, walk_ask, parts, 3), NULL, 0, &result);
  state[WALK_BUSY] = zx_boolean(0);
  r->roots = roots.parent;
  if (!ok) {
    zx_throw(r, result);
  }
  return (int)fmod(collection_index(r, result), 65536);
}

static int walk_filter(const Walk *walk, Node *node) {
  return filter_value(walk, node->self, node_number(node));
}

static Node *walk_child(Node *node, int back) {
  return back ? node->last : first(node);
}

static Node *walk_side(Node *node, int back) {
  return back ? node->previous : next(node);
}

/* parentNode() */
static Node *walk_up(const Walk *walk, Node *node) {
  Node *root = walk->root;
  while (node && node != root) {
    node = parent(node);
    if (node && walk_filter(walk, node) == WALK_ACCEPT) {
      return node;
    }
  }
  return NULL;
}

/* firstChild() and lastChild(): what is skipped shows its own children. */
static Node *walk_down(const Walk *walk, Node *top, int back) {
  Node *node = walk_child(top, back);
  while (node) {
    int answer = walk_filter(walk, node);
    if (answer == WALK_ACCEPT) {
      return node;
    }
    if (answer == WALK_SKIP && walk_child(node, back)) {
      node = walk_child(node, back);
      continue;
    }
    while (node && !walk_side(node, back)) {
      node = parent(node);
      if (node == walk->root || node == top) {
        return NULL;
      }
    }
    node = node ? walk_side(node, back) : NULL;
  }
  return NULL;
}

/* nextSibling() and previousSibling() */
static Node *walk_beside(const Walk *walk, Node *node, int back) {
  Node *root = walk->root;
  while (node && node != root) {
    Node *side = walk_side(node, back);
    while (side) {
      node = side;
      int answer = walk_filter(walk, node);
      if (answer == WALK_ACCEPT) {
        return node;
      }
      side = answer == WALK_REJECT ? NULL : walk_child(node, back);
      if (!side) {
        side = walk_side(node, back);
      }
    }
    node = parent(node);
    if (!node || node == root || walk_filter(walk, node) == WALK_ACCEPT) {
      return NULL;
    }
  }
  return NULL;
}

/* nextNode() */
static Node *walk_on(const Walk *walk, Node *node) {
  Node *root = walk->root;
  int answer = WALK_ACCEPT;
  while (node) {
    while (answer != WALK_REJECT && first(node)) {
      node = first(node);
      answer = walk_filter(walk, node);
      if (answer == WALK_ACCEPT) {
        return node;
      }
    }
    while (node && node != root && !next(node)) {
      node = parent(node);
    }
    if (!node || node == root) {
      return NULL;
    }
    node = next(node);
    answer = walk_filter(walk, node);
    if (answer == WALK_ACCEPT) {
      return node;
    }
  }
  return NULL;
}

/* previousNode() */
static Node *walk_back(const Walk *walk, Node *node) {
  Node *root = walk->root;
  while (node && node != root) {
    Node *side = node->previous;
    while (side) {
      node = side;
      int answer = walk_filter(walk, node);
      while (answer != WALK_REJECT && node->last) {
        node = node->last;
        answer = walk_filter(walk, node);
      }
      if (answer == WALK_ACCEPT) {
        return node;
      }
      side = node->previous;
    }
    node = node == root ? NULL : parent(node);
    if (node && walk_filter(walk, node) == WALK_ACCEPT) {
      return node;
    }
  }
  return NULL;
}

static Node *last_inside(Node *node) {
  while (node->last) {
    node = node->last;
  }
  return node;
}

/* nextNode() and previousNode() of an iterator, which also stands between nodes. */
static Node *iterate(const Walk *walk, int back) {
  ZxValue *state = walk->state;
  Node *root = walk->root;
  Node *node = unwrap(state[WALK_NODE]);
  int before = zx_truth(state[WALK_BEFORE]);
  for (;;) {
    if (before != back) {
      before = back;
    } else if (!back) {
      node = following(root, node);
    } else if (node == root) {
      node = NULL;
    } else {
      node = node->previous ? last_inside(node->previous) : parent(node);
    }
    if (!node) {
      return NULL;
    }
    if (walk_filter(walk, node) == WALK_ACCEPT) {
      state[WALK_BEFORE] = zx_boolean(before);
      return node;
    }
  }
}

static ZxValue walk_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  static const char *const names[] = {"root", "whatToShow", "filter"};
  ZxValue walk = args[0], *state = list_state(walk);
  int iterates = list_class(walk) == NODE_ITERATOR;
  char name[64];
  member_name(args[1], name);
  if (count == 3) {
    if (iterates || strcmp(name, "currentNode")) {
      write_own(r, &walk.heap->items[2], args[1], args[2]);
    } else if (zx_userdata_data(args[2], &node_class)) {
      state[WALK_NODE] = args[2];
    } else {
      dom_exception(r, "TypeError",
                    "Failed to set the 'currentNode' property on 'TreeWalker': Failed "
                    "to convert value to 'Node'.");
    }
    return zx_void();
  }
  for (int i = 0; i < 3; i++) {
    if (!strcmp(name, names[i])) {
      return state[i];
    }
  }
  if (!strcmp(name, iterates ? "referenceNode" : "currentNode")) {
    return state[WALK_NODE];
  }
  return iterates && !strcmp(name, "pointerBeforeReferenceNode") ? state[WALK_BEFORE]
                                                                 : zx_void();
}

static ZxValue walk_method(ZxRuntime *r, ZxValue value, const char *name,
                           const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = list_state(value);
  int type = list_class(value),
      back = !strncmp(name, "prev", 4) || !strncmp(name, "last", 4);
  Walk call = {r, state, zx_userdata_data(state[WALK_ROOT], &node_class),
               list_classes[type].name, name};
  /* Attr is a leaf with its own userdata representation. */
  if (!call.root) {
    if (type == NODE_ITERATOR && strcmp(name, "detach") &&
        zx_truth(state[WALK_BEFORE]) != back &&
        filter_value(&call, state[WALK_ROOT], 2) == WALK_ACCEPT) {
      state[WALK_BEFORE] = zx_boolean(back);
      return state[WALK_ROOT];
    }
    return !strcmp(name, "detach") ? zx_void() : zx_null();
  }
  const Walk *walk = &call;
  Node *node = unwrap(state[WALK_NODE]);
  if (!strcmp(name, "detach")) {
    return zx_void();
  }
  node = type == NODE_ITERATOR         ? iterate(walk, back)
         : !strcmp(name, "parentNode") ? walk_up(walk, node)
         : strstr(name, "Child")       ? walk_down(walk, node, back)
         : strstr(name, "Sibling")     ? walk_beside(walk, node, back)
         : back                        ? walk_back(walk, node)
                                       : walk_on(walk, node);
  if (!node) {
    return zx_null();
  }
  state[WALK_NODE] = node->self;
  return node->self;
}

/* document.createTreeWalker(root, whatToShow, filter) and createNodeIterator */
static ZxValue create_walk(ZxRuntime *r, const char *method, const ZxValue *args,
                           size_t count) {
  static const char *const type = "Document";
  int iterates = !strcmp(method, "createNodeIterator");
  need_arguments(r, type, method, count, 1);
  int attr = list_class(args[0]) == ATTRIBUTE;
  if (!attr) {
    node_argument(r, args, 1, type, method);
  }
  ZxValue filter = count > 2 && args[2].type != ZX_VOID ? args[2] : zx_null();
  if (filter.type != ZX_NULL && filter.type != ZX_FUNCTION &&
      filter.type != ZX_OBJECT) {
    failed(r, "TypeError", type, method, "parameter 3 is not of type 'Object'.");
  }
  double show = count > 1 && args[1].type != ZX_VOID ? collection_index(r, args[1])
                                                     : 4294967295.0;
  ZxValue state[WALK_PARTS] = {args[0], zx_number(show), filter,
                               args[0], zx_boolean(1),   zx_boolean(0)};
  ZxValue fn = zx_native_closure(r, walk_access, state, WALK_PARTS);
  IteratorLink *link = NULL;
  if (iterates && !attr) {
    link = calloc(1, sizeof *link);
    if (!link) {
      zx_error("out of memory");
    }
    *link = (IteratorLink){.next = iterators, .state = fn.heap->items};
    if (iterators) {
      iterators->previous = link;
    }
    iterators = link;
  }
  return zx_userdata(r, &list_classes[iterates ? NODE_ITERATOR : TREE_WALKER], link,
                     fn);
}

/* NODE is about to leave its tree: an iterator inside it moves out. */
static void iterators_leave(Node *node) {
  for (IteratorLink *link = iterators; link; link = link->next) {
    ZxValue *state = link->state;
    Node *root = unwrap(state[WALK_ROOT]);
    if (mutation_within(root, node) ||
        !mutation_within(unwrap(state[WALK_NODE]), node)) {
      continue;
    }
    if (zx_truth(state[WALK_BEFORE])) {
      Node *after = after_subtree(root, node);
      if (after) {
        state[WALK_NODE] = after->self;
        continue;
      }
      state[WALK_BEFORE] = zx_boolean(0);
    }
    state[WALK_NODE] =
        (node->previous ? last_inside(node->previous) : parent(node))->self;
  }
}

/* The global NodeFilter with its numbers. */
static ZxValue node_filter(ZxRuntime *r) {
  static const char *const names[] = {"SHOW_ELEMENT",
                                      "SHOW_ATTRIBUTE",
                                      "SHOW_TEXT",
                                      "SHOW_CDATA_SECTION",
                                      "SHOW_ENTITY_REFERENCE",
                                      "SHOW_ENTITY",
                                      "SHOW_PROCESSING_INSTRUCTION",
                                      "SHOW_COMMENT",
                                      "SHOW_DOCUMENT",
                                      "SHOW_DOCUMENT_TYPE",
                                      "SHOW_DOCUMENT_FRAGMENT",
                                      "SHOW_NOTATION"};
  static const char *const answers[] = {"FILTER_ACCEPT", "FILTER_REJECT",
                                        "FILTER_SKIP"};
  ZxValue filter = zx_native_closure(r, illegal_constructor, NULL, 0);
  define_hidden(r, filter, "name", zx_utf8(r, "NodeFilter"), 0);
  for (size_t i = 0; i < 3; i++) {
    put(r, filter, answers[i], zx_number((double)i + 1));
  }
  put(r, filter, "SHOW_ALL", zx_number(4294967295.0));
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    put(r, filter, names[i], zx_number((double)(1u << i)));
  }
  return filter;
}
