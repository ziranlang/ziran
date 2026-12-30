/* A slot's requested nodes survive detachment. Its distributed nodes depend
 * on the current host and are snapshotted only when the assignment changes. */
static int slottable(Node *node) {
  return node && (node->html.type == HTML_ELEMENT || node->html.type == HTML_TEXT);
}

static void signal_slot(ZxRuntime *r, Node *slot) {
  Node *doc = unwrap(host_state(r).heap->items[0]);
  if (doc->slot_changes.type != ZX_ARRAY) {
    doc->slot_changes = zx_array(r, NULL, 0);
  }
  if (token_index(doc->slot_changes, slot->self) < 0) {
    push(r, doc->slot_changes, slot->self);
    mutation_schedule(r);
  }
}

static const char *slot_name(Node *node, const char *attribute_name) {
  const char *name =
      node->html.type == HTML_ELEMENT ? attribute(node, attribute_name) : NULL;
  return name ? name : "";
}

static Node *named_slot(Node *root, const char *name) {
  for (Node *p = first(root); p; p = following(root, p)) {
    if (element_in(p, "slot") && !strcmp(name, slot_name(p, "name"))) {
      return p;
    }
  }
  return NULL;
}

static Node *assigned_slot(Node *node) {
  Node *host = parent(node);
  if (!host || host->shadow.type != ZX_USERDATA || !slottable(node)) {
    return NULL;
  }
  Node *root = unwrap(host->shadow);
  if (root->manual_slots) {
    Node *slot = zx_userdata_data(node->manual_slot, &node_class);
    return slot && tree_root(slot) == root ? slot : NULL;
  }
  return named_slot(root, slot_name(node, "slot"));
}

/* The element around NODE on the page: what it is in, its slot, or the host of its
 * tree. */
static Node *shown_parent(Node *node) {
  Node *slot = node->html.type == HTML_ELEMENT ? assigned_slot(node) : NULL,
       *at = parent(node);
  return slot                                        ? slot
         : at && at->shadow_host.type == ZX_USERDATA ? unwrap(at->shadow_host)
                                                     : at;
}

/* The document or loose tree that shows NODE, also from within a shadow tree. */
static Node *shown_root(Node *node) {
  Node *root = tree_root(node);
  while (root->shadow_host.type == ZX_USERDATA) {
    root = tree_root(unwrap(root->shadow_host));
  }
  return root;
}

static size_t slot_count(ZxValue list) {
  return list.type == ZX_ARRAY ? list.heap->length : 0;
}

static void distribute_slot(ZxRuntime *r, Node *slot, Node *root) {
  ZxValue list = zx_array(r, NULL, 0), old = slot->assigned_nodes;
  Node *host = zx_userdata_data(root->shadow_host, &node_class);
  if (host && root->manual_slots) {
    ZxValue manual = slot->manual_nodes;
    for (size_t i = 0; i < slot_count(manual); i++) {
      Node *child = unwrap(manual.heap->items[i]);
      if (parent(child) == host) {
        push(r, list, child->self);
      }
    }
  } else if (host && named_slot(root, slot_name(slot, "name")) == slot) {
    const char *name = slot_name(slot, "name");
    for (Node *child = first(host); child; child = next(child)) {
      if (slottable(child) && !strcmp(name, slot_name(child, "slot"))) {
        push(r, list, child->self);
      }
    }
  }
  size_t n = slot_count(old);
  if (n == list.heap->length) {
    size_t i = 0;
    while (i < n && zx_same_value(list.heap->items[i], old.heap->items[i])) {
      i++;
    }
    if (i == n) {
      return;
    }
  }
  slot->assigned_nodes = list;
  signal_slot(r, slot);
}

static void distribute_tree(ZxRuntime *r, Node *root) {
  for (Node *p = root; p; p = following(root, p)) {
    if (element_in(p, "slot")) {
      distribute_slot(r, p, root);
    }
  }
}

static void slots_changed(ZxRuntime *r, Node *owner, Node *child, int added) {
  if (owner->shadow.type == ZX_USERDATA && slottable(child)) {
    distribute_tree(r, unwrap(owner->shadow));
  }
  Node *root = tree_root(owner);
  if (root->shadow_host.type == ZX_USERDATA) {
    if (element_in(owner, "slot") && !slot_count(owner->assigned_nodes)) {
      signal_slot(r, owner);
    }
    if (child->html.type == HTML_ELEMENT) {
      if (!added) {
        distribute_tree(r, child);
      }
      distribute_tree(r, root);
    }
  }
}

static void slot_attribute_changed(ZxRuntime *r, Node *node, const char *name) {
  Node *owner = parent(node);
  if (!strcmp(name, "slot") && owner && owner->shadow.type == ZX_USERDATA) {
    distribute_tree(r, unwrap(owner->shadow));
  } else if (!strcmp(name, "name") && element_in(node, "slot")) {
    Node *root = tree_root(node);
    if (root->shadow_host.type == ZX_USERDATA) {
      distribute_tree(r, root);
    }
  }
}

static void assign_nodes(ZxRuntime *r, Node *slot, const ZxValue *args, size_t count) {
  /* Validate the full sequence before changing any slot, including former owners. */
  for (size_t i = 0; i < count; i++) {
    if (!slottable(zx_userdata_data(args[i], &node_class))) {
      dom_exception(r, "TypeError", "Expected an element or text node");
    }
  }
  ZxValue previous = slot->manual_nodes;
  for (size_t i = 0; i < slot_count(previous); i++) {
    unwrap(previous.heap->items[i])->manual_slot = zx_void();
  }
  slot->manual_nodes = zx_array(r, NULL, 0);
  for (size_t i = 0; i < count; i++) {
    Node *child = unwrap(args[i]);
    Node *other = zx_userdata_data(child->manual_slot, &node_class);
    if (other == slot) {
      continue;
    }
    if (other) {
      ZxValue old = other->manual_nodes;
      int index = token_index(old, args[i]);
      if (index >= 0) {
        remove_index(old, (size_t)index);
      }
      distribute_slot(r, other, tree_root(other));
    }
    child->manual_slot = slot->self;
    push(r, slot->manual_nodes, args[i]);
  }
  distribute_slot(r, slot, tree_root(slot));
}

static void collect_assigned(ZxRuntime *r, Node *slot, ZxValue result, int elements,
                             int flatten, unsigned depth) {
  if (depth > 1024) {
    zx_error("DOM tree nesting limit exceeded");
  }
  ZxValue nodes = slot->assigned_nodes;
  size_t n = slot_count(nodes);
  Node *child = n ? unwrap(nodes.heap->items[0]) : flatten ? first(slot) : NULL;
  for (size_t i = 0; child; i++) {
    if (flatten && element_in(child, "slot") &&
        tree_root(child)->shadow_host.type == ZX_USERDATA) {
      collect_assigned(r, child, result, elements, 1, depth + 1);
    } else if (slottable(child) && (!elements || child->html.type == HTML_ELEMENT)) {
      push(r, result, child->self);
    }
    child = !n ? next(child) : i + 1 < n ? unwrap(nodes.heap->items[i + 1]) : NULL;
  }
}

static ZxValue slot_method(ZxRuntime *r, Node *slot, const char *name,
                           const ZxValue *args, size_t count) {
  if (!strcmp(name, "assign")) {
    assign_nodes(r, slot, args, count);
    return zx_void();
  }
  int flatten = count && args[0].type != ZX_VOID && args[0].type != ZX_NULL &&
                zx_truth(field(r, args[0], "flatten"));
  ZxValue result = zx_array(r, NULL, 0);
  if (tree_root(slot)->shadow_host.type == ZX_USERDATA) {
    collect_assigned(r, slot, result, !strcmp(name, "assignedElements"), flatten, 0);
  }
  return result;
}
