/* MutationObserver queues one record per observed change. Delivery batches a
 * pending queue into one callback task, so takeRecords races cleanly against
 * the microtask checkpoint. */
enum { MUT_OBSERVER, MUT_TARGET, MUT_OPTIONS, MUT_QUEUE, MUT_PENDING, MUT_PARTS };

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

static ZxValue mutation_record(ZxRuntime *r, const char *type, ZxValue target,
                               ZxValue previous, ZxValue following, ZxValue added,
                               ZxValue removed, ZxValue name) {
  ZxValue record = zx_object(r, NULL, NULL, 0);
  put(r, record, "type", zx_utf8(r, type));
  put(r, record, "target", target);
  put(r, record, "previousSibling", previous);
  put(r, record, "nextSibling", following);
  put(r, record, "addedNodes", added.type == ZX_VOID ? zx_array(r, NULL, 0) : added);
  put(r, record, "removedNodes",
      removed.type == ZX_VOID ? zx_array(r, NULL, 0) : removed);
  put(r, record, "attributeName", name.type == ZX_VOID ? zx_null() : name);
  put(r, record, "attributeNamespace", zx_null());
  put(r, record, "oldValue", zx_null());
  return record;
}

static ZxValue mutation_deliver(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  ZxValue entry = fn.heap->items[0], queue = entry.heap->items[MUT_QUEUE];
  entry.heap->items[MUT_PENDING] = zx_boolean(0);
  if (!queue.heap->length) {
    return zx_void();
  }
  ZxValue batch = zx_array(r, queue.heap->items, queue.heap->length);
  queue.heap->length = 0;
  ZxValue pair[] = {batch, entry.heap->items[MUT_OBSERVER]};
  ZxValue callback = pair[1].heap->items[0].heap->items[0], result;
  if (!zx_protected_call(r, callback, pair, 2, &result)) {
    zx_throw(r, result);
  }
  return zx_void();
}

static void mutation_schedule(ZxRuntime *r, ZxValue entry, Node *doc) {
  if (zx_truth(entry.heap->items[MUT_PENDING])) {
    return;
  }
  entry.heap->items[MUT_PENDING] = zx_boolean(1);
  document_task(r, doc->self, zx_native_closure(r, mutation_deliver, &entry, 1),
                zx_array(r, NULL, 0), -1, 0, 0);
}

static void mutation_children(ZxRuntime *r, Node *parent, Node *child, int added,
                              Node *previous, Node *following) {
  tree_version++;
  Node *doc = tree_root(parent);
  if (doc->mutations.type != ZX_ARRAY) {
    return;
  }
  ZxValue nodes = zx_array(r, &child->self, 1);
  for (size_t i = 0; i < doc->mutations.heap->length; i++) {
    ZxValue entry = doc->mutations.heap->items[i], *part = entry.heap->items;
    Node *watch = zx_userdata_data(part[MUT_TARGET], &node_class);
    if (!mutation_option(r, part[MUT_OPTIONS], "childList") ||
        (watch != parent && !(mutation_option(r, part[MUT_OPTIONS], "subtree") &&
                              mutation_within(parent, watch)))) {
      continue;
    }
    ZxValue record = mutation_record(r, "childList", parent->self, handle(previous),
                                     handle(following), added ? nodes : zx_void(),
                                     added ? zx_void() : nodes, zx_void());
    push(r, part[MUT_QUEUE], record);
    mutation_schedule(r, entry, doc);
  }
}

static void mutation_attribute(ZxRuntime *r, Node *node, const char *name) {
  tree_version++;
  Node *doc = tree_root(node);
  if (doc->mutations.type != ZX_ARRAY) {
    return;
  }
  for (size_t i = 0; i < doc->mutations.heap->length; i++) {
    ZxValue entry = doc->mutations.heap->items[i], *part = entry.heap->items;
    Node *watch = zx_userdata_data(part[MUT_TARGET], &node_class);
    if (!mutation_option(r, part[MUT_OPTIONS], "attributes") ||
        (watch != node && !(mutation_option(r, part[MUT_OPTIONS], "subtree") &&
                            mutation_within(node, watch)))) {
      continue;
    }
    ZxValue record = mutation_record(r, "attributes", node->self, zx_null(), zx_null(),
                                     zx_void(), zx_void(), zx_utf8(r, name));
    push(r, part[MUT_QUEUE], record);
    mutation_schedule(r, entry, doc);
  }
}

static ZxValue mutation_observe(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  Node *doc = unwrap(fn.heap->items[1]);
  if (!count || args[0].type != ZX_USERDATA) {
    dom_exception(r, "TypeError", "observe requires a target");
  }
  ZxValue records = doc->mutations;
  if (records.type != ZX_ARRAY) {
    records = doc->mutations = zx_array(r, NULL, 0);
  }
  ZxValue options =
      count > 1 && args[1].type == ZX_OBJECT ? args[1] : zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < records.heap->length; i++) {
    ZxValue entry = records.heap->items[i];
    if (entry.heap->items[MUT_OBSERVER].heap == fn.heap->items[0].heap &&
        entry.heap->items[MUT_TARGET].heap == args[0].heap) {
      remove_index(records, i);
      break;
    }
  }
  ZxValue entry_items[] = {fn.heap->items[0], args[0], options, zx_array(r, NULL, 0),
                           zx_boolean(0)};
  push(r, records, zx_array(r, entry_items, MUT_PARTS));
  return zx_void();
}

static ZxValue mutation_take(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue batch = zx_array(r, NULL, 0);
  Node *doc = unwrap(fn.heap->items[1]);
  if (doc->mutations.type == ZX_ARRAY) {
    ZxValue records = doc->mutations;
    for (size_t i = 0; i < records.heap->length; i++) {
      ZxValue entry = records.heap->items[i], queue = entry.heap->items[MUT_QUEUE];
      for (size_t j = 0; j < queue.heap->length; j++) {
        push(r, batch, queue.heap->items[j]);
      }
      queue.heap->length = 0;
      entry.heap->items[MUT_PENDING] = zx_boolean(0);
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
      entry.heap->items[MUT_PENDING] = zx_boolean(0);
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
    dom_exception(r, "TypeError", "MutationObserver requires a callback");
  }
  ZxValue state = host_state(r).heap->items[0];
  if (state.type != ZX_USERDATA) {
    dom_exception(r, "TypeError", "MutationObserver requires a document");
  }
  ZxValue captures[] = {args[0], state};
  ZxValue accessor = zx_native_closure(r, mutation_access, captures, 2);
  return zx_userdata(r, &cls, NULL, accessor);
}
