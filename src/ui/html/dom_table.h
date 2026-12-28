/* Tables use the same live collections and tree mutations as ordinary nodes. */
static Node *table_child(Node *table, const char *tag) {
  for (Node *child = first(table); child; child = next(child)) {
    if (element_in(child, tag)) {
      return child;
    }
  }
  return NULL;
}

static const char *table_part(const char *name) {
  return !strcmp(name, "caption") ? "caption"
         : !strcmp(name, "tHead") ? "thead"
                                  : "tfoot";
}

/* Captions precede even text. Headers follow captions and column groups. A
 * new body follows the last body, or goes at the end if there are none. */
static void table_insert_part(ZxRuntime *r, Node *table, Node *part) {
  Node *before = NULL;
  if (element_in(part, "caption")) {
    before = first(table);
  } else if (element_in(part, "thead")) {
    for (before = first(table); before; before = next(before)) {
      if (before->html.type == HTML_ELEMENT &&
          !element_in(before, "caption colgroup")) {
        break;
      }
    }
  } else if (element_in(part, "tbody")) {
    for (Node *n = first(table); n; n = next(n)) {
      if (element_in(n, "tbody")) {
        before = next(n);
      }
    }
  }
  insert_node(r, table, part, before, NULL);
}

static void set_table_part(ZxRuntime *r, Node *table, const char *name, ZxValue value) {
  const char *tag = table_part(name);
  Node *part = zx_userdata_data(value, &node_class);
  if (value.type != ZX_NULL && value.type != ZX_VOID) {
    if (!element_in(part, !strcmp(name, "caption") ? "caption" : "thead tbody tfoot")) {
      dom_exception(r, "TypeError", "invalid table element");
    }
    if (!element_in(part, tag)) {
      dom_exception(r, "HierarchyRequestError", "wrong table section");
    }
    check_insertion(r, table, part, NULL, NULL, "HTMLTableElement", name);
  }
  Node *old = table_child(table, tag);
  if (old) {
    remove_node(r, old);
  }
  if (part) {
    table_insert_part(r, table, part);
  }
}

static ZxValue table_position(ZxRuntime *r, Node *node, const char *name) {
  Node *owner = parent(node);
  int cell = !strcmp(name, "cellIndex");
  if (!cell && !strcmp(name, "rowIndex") && element_in(owner, "thead tbody tfoot")) {
    owner = parent(owner);
  }
  if (!element_in(owner, cell                        ? "tr"
                         : !strcmp(name, "rowIndex") ? "table"
                                                     : "table thead tbody tfoot")) {
    return zx_number(-1);
  }
  ZxValue items = list_items(r, collection(r, owner, cell ? CELLS : ROWS));
  for (size_t i = 0; i < items.heap->length; i++) {
    if (unwrap(items.heap->items[i]) == node) {
      return zx_number((double)i);
    }
  }
  return zx_number(-1);
}

static ZxValue table_edit(ZxRuntime *r, Node *owner, const char *name,
                          const ZxValue *args, size_t count) {
  int cell = element_in(owner, "tr"), insert = name[0] == 'i';
  if (!insert) {
    need_arguments(r, class_name_of(owner), name, count, 1);
  }
  double index =
      insert && (!count || args[0].type == ZX_VOID) ? -1 : signed_long(r, args[0]);
  ZxValue items = list_items(r, collection(r, owner, cell ? CELLS : ROWS));
  size_t length = items.heap->length;
  if (index < -1 || index > (double)length || (!insert && index == (double)length)) {
    failed(r, "IndexSizeError", class_name_of(owner), name,
           "Index outside the collection.");
  }
  if (!insert) {
    if (length) {
      remove_node(r, unwrap(items.heap->items[index < 0 ? length - 1 : (size_t)index]));
    }
    return zx_void();
  }
  Node *before = index >= 0 && index < (double)length
                     ? unwrap(items.heap->items[(size_t)index])
                     : NULL;
  if (element_in(owner, "table")) {
    /* Insert into the section containing the indexed row. Appending follows
     * the final row even when the footer precedes the body in tree order. */
    if (length) {
      owner = parent(before ? before : unwrap(items.heap->items[length - 1]));
    } else {
      ZxValue bodies = list_items(r, collection(r, owner, TABLE_BODIES));
      if (bodies.heap->length) {
        owner = unwrap(bodies.heap->items[bodies.heap->length - 1]);
      } else {
        Node *body = create_element(r, zx_utf8(r, "tbody"));
        insert_node(r, owner, body, NULL, NULL);
        owner = body;
      }
    }
  }
  Node *child = create_element(r, zx_utf8(r, cell ? "td" : "tr"));
  insert_node(r, owner, child, before, NULL);
  return child->self;
}

static ZxValue table_section(ZxRuntime *r, Node *table, const char *name) {
  const char *suffix = name + 6; /* create or delete */
  const char *tag = !strcmp(suffix, "Caption") ? "caption"
                    : !strcmp(suffix, "THead") ? "thead"
                    : !strcmp(suffix, "TFoot") ? "tfoot"
                                               : "tbody";
  Node *part = !strcmp(tag, "tbody") ? NULL : table_child(table, tag);
  if (name[0] == 'd') {
    if (part) {
      remove_node(r, part);
    }
    return zx_void();
  }
  if (!part) {
    part = create_element(r, zx_utf8(r, tag));
    table_insert_part(r, table, part);
  }
  return part->self;
}
