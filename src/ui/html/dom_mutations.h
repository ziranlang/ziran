/* MutationObserver queues one record per change. One microtask then gives all observers
 * their records, so that they come before the promises of later code. */
enum { MUT_OBSERVER, MUT_TARGET, MUT_OPTIONS, MUT_QUEUE, MUT_PARTS };

/* What the function that answers for an observer keeps. */
enum { OBSERVER_CALLBACK, OBSERVER_DOCUMENT, OBSERVER_NUMBER, OBSERVER_PARTS };

/* A change of a tree, for the records of its observers. */
typedef struct {
  const char *type; /* childList, attributes or characterData */
  Node *target, *previous, *following;
  ZxValue added, removed; /* lists of nodes, or null */
  ZxValue name, space;    /* local name and namespace of the attribute */
  ZxValue old;
} Change;

static int mutation_option(ZxRuntime *r, ZxValue options, const char *name) {
  return options.type == ZX_OBJECT && zx_truth(field(r, options, name));
}

static int mutation_within(Node *node, Node *target) {
  for (Node *n = node; n; n = parent(n)) {
    if (n == target) {
      return 1;
    }
  }
  return 0;
}

/* The entries of all observers, which the page of the program keeps. */
static ZxValue mutation_entries(ZxRuntime *r) {
  Node *doc = r->builtins[ZX_BUILTIN_DOCUMENT].type == ZX_FUNCTION
                  ? zx_userdata_data(host_state(r).heap->items[0], &node_class)
                  : NULL;
  return doc ? doc->mutations : zx_void();
}

static ZxValue change_nodes(ZxRuntime *r, ZxValue nodes) {
  return found_list(r, nodes.type == ZX_ARRAY ? nodes : zx_array(r, NULL, 0));
}

static ZxValue class_fields(ZxRuntime *);
static ZxValue class_prototype(ZxRuntime *, ZxValue, const char *);

static ZxValue mutation_record(ZxRuntime *r, const Change *change) {
  ZxValue record = zx_object(r, NULL, NULL, 0);
  link_parent(r, record, class_prototype(r, class_fields(r), "MutationRecord"));
  put(r, record, "type", zx_utf8(r, change->type));
  put(r, record, "target", change->target->self);
  put(r, record, "addedNodes", change_nodes(r, change->added));
  put(r, record, "removedNodes", change_nodes(r, change->removed));
  put(r, record, "previousSibling", handle(change->previous));
  put(r, record, "nextSibling", handle(change->following));
  put(r, record, "attributeName", change->name);
  put(r, record, "attributeNamespace",
      change->space.type == ZX_STRING ? change->space : zx_null());
  put(r, record, "oldValue", zx_null());
  return record;
}

/* Calls the function of an observer. */
static ZxValue mutation_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)count;
  ZxValue callback = fn.heap->items[0].heap->items[0].heap->items[OBSERVER_CALLBACK];
  zx_call_this(r, callback, fn.heap->items[0], args, 2);
  return zx_void();
}

static ZxValue mutation_throw(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  zx_throw(r, fn.heap->items[0]);
}

/* The oldest observer after number AFTER that has records, or nothing. */
static ZxValue mutation_next(ZxValue entries, double after, ZxValue *queue) {
  ZxValue found = zx_void();
  double number = 0;
  for (size_t i = 0; i < entries.heap->length; i++) {
    ZxValue *part = entries.heap->items[i].heap->items;
    double own = part[MUT_OBSERVER].heap->items[0].heap->items[OBSERVER_NUMBER].number;
    if (part[MUT_QUEUE].heap->length && own > after &&
        (found.type == ZX_VOID || own < number)) {
      found = part[MUT_OBSERVER];
      *queue = part[MUT_QUEUE];
      number = own;
    }
  }
  return found;
}

static ZxValue mutation_deliver(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue live[5] = {doc->mutations, zx_void(), zx_void(), zx_void(),
                     doc->slot_changes},
          queue = zx_void(), result;
  doc->slot_changes = zx_void();
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  doc->mutation_pending = 0;
  double number = 0;
  while (live[0].type == ZX_ARRAY &&
         (live[1] = mutation_next(live[0], number, &queue)).type != ZX_VOID) {
    number = live[1].heap->items[0].heap->items[OBSERVER_NUMBER].number;
    live[2] = zx_array(r, queue.heap->items, queue.heap->length);
    queue.heap->length = 0;
    live[3] = zx_native_closure(r, mutation_call, &live[1], 1);
    ZxValue pair[] = {live[2], live[1]};
    if (!zx_protected_call(r, live[3], pair, 2, &result)) {
      /* The others get their records all the same. */
      zx_async_call(r, zx_native_closure(r, mutation_throw, &result, 1), NULL, 0);
    }
  }
  for (size_t i = 0; live[4].type == ZX_ARRAY && i < live[4].heap->length; i++) {
    fire_event(r, unwrap(live[4].heap->items[i]), "onslotchange", 1, 0);
  }
  r->roots = roots.parent;
  return zx_void();
}

static void mutation_schedule(ZxRuntime *r) {
  Node *doc = unwrap(host_state(r).heap->items[0]);
  if (!doc->mutation_pending) {
    doc->mutation_pending = 1;
    zx_async_call(r, zx_native_closure(r, mutation_deliver, &doc->self, 1), NULL, 0);
  }
}

#include "dom_slots.h"

/* Whether the entry PART of an observer is about this change. */
static int mutation_wanted(ZxRuntime *r, const ZxValue *part, const Change *change) {
  ZxValue options = part[MUT_OPTIONS];
  Node *watch = zx_userdata_data(part[MUT_TARGET], &node_class);
  if (!mutation_option(r, options, change->type) ||
      (watch != change->target && !(mutation_option(r, options, "subtree") &&
                                    mutation_within(change->target, watch)))) {
    return 0;
  }
  ZxValue filter = field(r, options, "attributeFilter");
  return change->name.type != ZX_STRING || filter.type != ZX_ARRAY ||
         (change->space.type != ZX_STRING && token_index(filter, change->name) >= 0);
}

/* Tells every observer once, also one that has several reasons to know. */
static void mutation_report(ZxRuntime *r, const Change *change) {
  ZxValue entries = mutation_entries(r);
  if (entries.type != ZX_ARRAY || !entries.heap->length) {
    return;
  }
  ZxValue told = zx_array(r, NULL, 0);
  for (size_t i = 0; i < entries.heap->length; i++) {
    ZxValue entry = entries.heap->items[i], *part = entry.heap->items;
    if (!mutation_wanted(r, part, change)) {
      continue;
    }
    ZxHeap *queue = part[MUT_QUEUE].heap;
    ZxValue record = queue->length ? queue->items[queue->length - 1] : zx_void();
    if (record.type == ZX_VOID || token_index(told, record) < 0) {
      record = mutation_record(r, change);
      push(r, told, record);
      push(r, part[MUT_QUEUE], record);
      mutation_schedule(r);
    }
    if (mutation_option(r, part[MUT_OPTIONS],
                        change->name.type == ZX_STRING ? "attributeOldValue"
                                                       : "characterDataOldValue")) {
      put(r, record, "oldValue", change->old);
    }
  }
}

static int mutation_watched(ZxRuntime *r) {
  ZxValue entries = mutation_entries(r);
  return entries.type == ZX_ARRAY && entries.heap->length;
}

/* What one operation of a program does to the children of a node. Its observers learn
 * of all of it together. No program code runs in between. */
static _Thread_local Change together;

static void changes_begin(ZxRuntime *r, Node *owner) {
  together = (Change){.type = "childList", .name = zx_null(), .old = zx_null()};
  if (mutation_watched(r)) {
    together.target = owner;
    together.added = zx_array(r, NULL, 0);
    together.removed = zx_array(r, NULL, 0);
  }
}

static void changes_end(ZxRuntime *r) {
  Change change = together;
  together.target = NULL;
  if (change.target && change.added.heap->length + change.removed.heap->length) {
    mutation_report(r, &change);
  }
}

static void track_membership(ZxRuntime *, Node *, Node *, int);

static void mutation_children(ZxRuntime *r, Node *parent, Node *child, int added,
                              Node *previous, Node *following) {
  tree_version++;
  tree_root(parent)->xpath_version++;
  slots_changed(r, parent, child, added);
  track_membership(r, parent, child, added);
  if (child->html.type == HTML_ELEMENT) {
    prune_form_names(parent, added ? NULL : child);
  }
  if (parent != together.target) {
    if (mutation_watched(r)) {
      ZxValue nodes = zx_array(r, &child->self, 1);
      mutation_report(r, &(Change){.type = "childList",
                                   .target = parent,
                                   .previous = previous,
                                   .following = following,
                                   .added = added ? nodes : zx_null(),
                                   .removed = added ? zx_null() : nodes,
                                   .name = zx_null(),
                                   .old = zx_null()});
    }
    return;
  }
  if (!(together.added.heap->length + together.removed.heap->length)) {
    together.previous = previous;
    together.following = following;
  } else if (!added && child == together.following) {
    together.following = following;
  }
  push(r, added ? together.added : together.removed, child->self);
}

static void mutation_attribute(ZxRuntime *r, Node *node, const char *name, ZxValue old,
                               ZxValue space) {
  tree_version++;
  tree_root(node)->xpath_version++;
  if (space.type != ZX_STRING) {
    if (element_in(node, "input") && !strcasecmp(name, "type") &&
        strcmp(input_type(node), "file")) {
      node->files = zx_void();
    }
    if (!strcmp(name, "commandfor") ||
        (folds_names(node) && !strcasecmp(name, "commandfor"))) {
      node->command_target = zx_void();
    }
    if (!strcmp(name, "popovertarget") ||
        (folds_names(node) && !strcasecmp(name, "popovertarget"))) {
      node->popover_target = zx_void();
    }
    // A content attribute mutation supersedes a prior nonce property write.
    if (!strcmp(name, "nonce") || (folds_names(node) && !strcasecmp(name, "nonce"))) {
      node->nonce = zx_void();
    }
    slot_attribute_changed(r, node, name);
  }
  if (!strcasecmp(name, "id") || !strcasecmp(name, "form")) {
    prune_form_names(node, NULL);
  }
  const char *colon = space.type == ZX_STRING ? strchr(name, ':') : NULL;
  mutation_report(r, &(Change){.type = "attributes",
                               .target = node,
                               .name = space.type == ZX_STRING
                                           ? zx_utf8(r, colon ? colon + 1 : name)
                                           : attribute_key(r, node, name),
                               .space = space,
                               .old = old});
}

/* Gives a text or comment new data. */
static void set_data(ZxRuntime *r, Node *node, ZxValue text) {
  ZxValue old = text_content(r, node);
  replace_content(r, node, text, 0);
  tree_root(node)->xpath_version++;
  mutation_report(
      r, &(Change){
             .type = "characterData", .target = node, .name = zx_null(), .old = old});
}

/* The options of `observe` as they are at the call. */
static ZxValue mutation_options(ZxRuntime *r, ZxValue given) {
  static const char *const names[] = {"childList",         "attributes",
                                      "characterData",     "subtree",
                                      "attributeOldValue", "characterDataOldValue"};
  ZxValue options = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    put(r, options, names[i], zx_boolean(mutation_option(r, given, names[i])));
  }
  ZxValue filter =
      given.type == ZX_OBJECT ? field(r, given, "attributeFilter") : zx_void();
  put(r, options, "attributeFilter",
      filter.type == ZX_ARRAY ? zx_array(r, filter.heap->items, filter.heap->length)
                              : zx_void());
  if (given.type == ZX_OBJECT && field(r, given, "attributes").type == ZX_VOID &&
      (filter.type == ZX_ARRAY || mutation_option(r, given, "attributeOldValue"))) {
    put(r, options, "attributes", zx_boolean(1));
  }
  if (given.type == ZX_OBJECT && field(r, given, "characterData").type == ZX_VOID &&
      mutation_option(r, given, "characterDataOldValue")) {
    put(r, options, "characterData", zx_boolean(1));
  }
  static const char *const parts[][3] = {
      {"attributes", "attributeOldValue", "may only set 'attributeOldValue' to true"},
      {"attributes", "attributeFilter", "may only set 'attributeFilter'"},
      {"characterData", "characterDataOldValue",
       "may only set 'characterDataOldValue' to true"}};
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
    if (!mutation_option(r, options, parts[i][0]) &&
        mutation_option(r, options, parts[i][1])) {
      char why[200];
      snprintf(why, sizeof why,
               "The options object %s when '%s' is true or not present.", parts[i][2],
               parts[i][0]);
      failed(r, "TypeError", "MutationObserver", "observe", why);
    }
  }
  if (!mutation_option(r, options, "childList") &&
      !mutation_option(r, options, "attributes") &&
      !mutation_option(r, options, "characterData")) {
    failed(r, "TypeError", "MutationObserver", "observe",
           "The options object must set at least one of 'attributes', 'characterData', "
           "or 'childList' to true.");
  }
  return options;
}

static ZxValue mutation_observe(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  static const char *const type = "MutationObserver";
  Node *doc = unwrap(fn.heap->items[1]);
  need_arguments(r, type, "observe", count, 1);
  if (!zx_userdata_data(args[0], &node_class)) {
    failed(r, "TypeError", type, "observe", "parameter 1 is not of type 'Node'.");
  }
  if (doc->mutations.type != ZX_ARRAY) {
    doc->mutations = zx_array(r, NULL, 0);
  }
  ZxValue entries = doc->mutations, queue = zx_void();
  ZxValue options = mutation_options(r, count > 1 ? args[1] : zx_void());
  for (size_t i = 0; i < entries.heap->length; i++) {
    ZxValue *part = entries.heap->items[i].heap->items;
    if (part[MUT_OBSERVER].heap != fn.heap->items[0].heap) {
      continue;
    }
    queue = part[MUT_QUEUE]; /* All targets of one observer share its records. */
    if (part[MUT_TARGET].heap == args[0].heap) {
      part[MUT_OPTIONS] = options;
      return zx_void();
    }
  }
  if (queue.type == ZX_VOID) {
    queue = zx_array(r, NULL, 0);
  }
  ZxValue parts[] = {fn.heap->items[0], args[0], options, queue};
  push(r, entries, zx_array(r, parts, MUT_PARTS));
  return zx_void();
}

static ZxValue mutation_take(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue batch = zx_array(r, NULL, 0), entries = mutation_entries(r);
  for (size_t i = 0; entries.type == ZX_ARRAY && i < entries.heap->length; i++) {
    ZxValue *part = entries.heap->items[i].heap->items, queue = part[MUT_QUEUE];
    if (part[MUT_OBSERVER].heap == fn.heap->items[0].heap) {
      for (size_t j = 0; j < queue.heap->length; j++) {
        push(r, batch, queue.heap->items[j]);
      }
      queue.heap->length = 0;
    }
  }
  return batch;
}

static ZxValue mutation_disconnect(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)r;
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[1]);
  if (doc->mutations.type != ZX_ARRAY) {
    return zx_void();
  }
  ZxValue records = doc->mutations;
  for (size_t i = records.heap->length; i > 0; i--) {
    ZxValue entry = records.heap->items[i - 1];
    if (entry.heap->items[MUT_OBSERVER].heap == fn.heap->items[0].heap) {
      entry.heap->items[MUT_QUEUE].heap->length = 0;
      remove_index(records, i - 1);
    }
  }
  return zx_void();
}

static ZxValue mutation_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  if (count == 3) {
    zx_error("MutationObserver members are read only");
  }
  ZxValue receiver[] = {args[0], fn.heap->items[1]};
  char name[64];
  member_name(args[1], name);
  if (!strcmp(name, "observe")) {
    return zx_native_closure(r, mutation_observe, receiver, 2);
  }
  if (!strcmp(name, "takeRecords")) {
    return zx_native_closure(r, mutation_take, receiver, 2);
  }
  if (!strcmp(name, "disconnect")) {
    return zx_native_closure(r, mutation_disconnect, receiver, 2);
  }
  return zx_void();
}

static ZxValue mutation_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  static const ZxClass cls = {"MutationObserver", NULL, NULL};
  if (!count || args[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError",
                  count
                      ? "Failed to construct 'MutationObserver': parameter 1 is not of "
                        "type 'Function'."
                      : "Failed to construct 'MutationObserver': 1 argument required, "
                        "but only 0 present.");
  }
  ZxValue state = host_state(r).heap->items[0];
  if (state.type != ZX_USERDATA) {
    dom_exception(r, "TypeError", "MutationObserver requires a document");
  }
  static _Thread_local double observers;
  ZxValue parts[OBSERVER_PARTS] = {args[0], state, zx_number(++observers)};
  ZxValue accessor = zx_native_closure(r, mutation_access, parts, OBSERVER_PARTS);
  return zx_userdata(r, &cls, NULL, accessor);
}
