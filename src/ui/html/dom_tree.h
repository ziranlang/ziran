/* The methods of nodes that a page finds on the prototypes of their classes: how nodes
 * go in and out of a tree, and where in it they are. */

static const char *node_type_name(Node *node) {
  return node->html.type == HTML_DOCUMENT            ? "Document"
         : node->html.type == HTML_DOCUMENT_FRAGMENT ? "DocumentFragment"
         : node->html.type == HTML_ELEMENT           ? "Element"
         : node->html.type == HTML_DOCTYPE           ? "DocumentType"
                                                     : "CharacterData";
}

/* Whether a class of NODE has this member, which the program then reads there. */
static int prototype_member(ZxRuntime *r, Node *node, ZxValue key) {
  ZxValue proto = node_prototype(r, active_document(r), node_class_of(node));
  return proto.type == ZX_OBJECT && zx_has(r, proto, key);
}

/* The elements with a tag, a class or a name. */
static ZxValue elements_by(ZxRuntime *r, Node *node, const char *name,
                           const ZxValue *args, size_t count) {
  int space = !strcmp(name, "getElementsByTagNameNS"),
      named = !strcmp(name, "getElementsByName");
  need_arguments(r, node_type_name(node), name, count, space ? 2 : 1);
  if (space) {
    int none = args[0].type == ZX_NULL || zx_same_value(args[0], zx_utf8(r, ""));
    return list_of(r, node, HTML_COLLECTION, TAGGED_IN_SPACE, zx_text(r, args[1]),
                   none ? zx_null() : zx_text(r, args[0]));
  }
  return list_of(r, node, named ? NODE_LIST : HTML_COLLECTION,
                 named                                   ? NAMED
                 : !strcmp(name, "getElementsByTagName") ? TAGGED
                                                         : CLASSED,
                 zx_text(r, args[0]), zx_void());
}

/* What a node in a tree is called in an error. */
static void node_label(ZxRuntime *r, Node *node, char label[64]) {
  char *text = zx_to_utf8(r, field(r, node->self, "nodeName"));
  snprintf(label, 64, "%.60s", text);
  free(text);
}

/* The argument with this number, counted from 1, as a node. */
static Node *node_argument(ZxRuntime *r, const ZxValue *args, int number,
                           const char *type, const char *method) {
  Node *node = zx_userdata_data(args[number - 1], &node_class);
  if (!node) {
    char why[64];
    snprintf(why, sizeof why, "parameter %d is not of type 'Node'.", number);
    failed(r, "TypeError", type, method, why);
  }
  return node;
}

/* A document holds one element and before it one doctype. CHILD comes before BEFORE,
 * and GONE is about to leave. */
static void check_document(ZxRuntime *r, Node *document, Node *child, Node *before,
                           Node *gone, const char *type, const char *method) {
  int elements = 0, doctypes = 0;
  for (Node *n = first(document); n; n = next(n)) {
    if (n != gone && n != child) {
      elements += n->html.type == HTML_ELEMENT;
      doctypes += n->html.type == HTML_DOCTYPE;
    }
  }
  int fragment = child->html.type == HTML_DOCUMENT_FRAGMENT;
  for (Node *n = fragment ? first(child) : child; n; n = fragment ? next(n) : NULL) {
    elements += n->html.type == HTML_ELEMENT;
    doctypes += n->html.type == HTML_DOCTYPE;
  }
  Node *early = child->html.type == HTML_DOCTYPE ? first(document) : before;
  for (Node *n = early; n && (early == before || n != before); n = next(n)) {
    if (n != gone && n != child &&
        n->html.type == (early == before ? HTML_DOCTYPE : HTML_ELEMENT)) {
      failed(r, "HierarchyRequestError", type, method,
             early == before ? "Can't insert an element before a doctype."
                             : "Can't insert a doctype after the root element.");
    }
  }
  if (elements > 1) {
    failed(r, "HierarchyRequestError", type, method,
           "Only one element on document allowed.");
  }
  if (doctypes > 1) {
    failed(r, "HierarchyRequestError", type, method,
           "Only one doctype on document allowed.");
  }
}

/* Refuses to put CHILD into OWNER before BEFORE where the tree would make no sense. */
static void check_insertion(ZxRuntime *r, Node *owner, Node *child, Node *before,
                            Node *gone, const char *type, const char *method) {
  static const char *const error = "HierarchyRequestError";
  HtmlNodeType inside = owner->html.type, kind = child->html.type;
  if (inside != HTML_ELEMENT && inside != HTML_DOCUMENT &&
      inside != HTML_DOCUMENT_FRAGMENT) {
    failed(r, error, type, method, "This node type does not support this method.");
  }
  if (child->shadow_host.type == ZX_USERDATA) {
    failed(r, error, type, method, "The new child is a shadow root.");
  }
  for (Node *p = owner; p; p = parent_or_host(p)) {
    if (p == child) {
      failed(r, error, type, method, "The new child element contains the parent.");
    }
  }
  if (kind == HTML_DOCUMENT || (kind == HTML_DOCTYPE && inside != HTML_DOCUMENT) ||
      (kind == HTML_TEXT && inside == HTML_DOCUMENT)) {
    char what[64], where[64], why[256];
    node_label(r, child, what);
    node_label(r, owner, where);
    snprintf(why, sizeof why,
             "Nodes of type '%s' may not be inserted inside nodes of type '%s'.", what,
             where);
    failed(r, error, type, method, why);
  }
  if (inside == HTML_DOCUMENT) {
    check_document(r, owner, child, before, gone, type, method);
  }
}

/* Starts the scripts, frames and pictures of nodes that have come into a tree. */
static void nodes_arrived(ZxRuntime *r, Node *owner, ZxValue added) {
  ZxValue live[] = {owner->self, added, zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < added.heap->length; i++) {
    Node *node = unwrap(added.heap->items[i]);
    update_images(r, element_in(owner, "picture") ? owner : node);
    if (element_in(node, "source") && element_in(owner, "audio video") &&
        !attribute(owner, "src") && read_media(r, owner, "networkState").number == 0) {
      media_select(r, owner);
    }
    for (Node *n = node; n; n = following(node, n)) {
      if (element_in(n, "script link iframe style object embed")) {
        push(r, live[2], n->self);
      }
    }
  }
  for (size_t i = 0; i < live[2].heap->length; i++) {
    Node *n = unwrap(live[2].heap->items[i]);
    script_connected(r, n);
    if (element_in(n, "iframe")) {
      frame_load(r, n, 1);
    } else if (element_in(n, "object embed")) {
      picture_document(r, n);
    }
  }
  r->roots = roots.parent;
}

/* Tells what NODE contains that it has left its page. */
static void node_left(ZxRuntime *r, Node *node) {
  custom_tree(r, node, 0);
  for (Node *n = node; n; n = following(node, n)) {
    frame_removed(r, n);
  }
}

static void remove_node(ZxRuntime *r, Node *node) {
  detach(r, node);
  node_left(r, node);
}

/* Puts CHILD, or everything in a fragment, into OWNER before BEFORE or at its end. The
 * child GONE leaves OWNER for it; all children do if GONE is OWNER itself. */
static void insert_node(ZxRuntime *r, Node *owner, Node *child, Node *before,
                        Node *gone) {
  int fragment = child->html.type == HTML_DOCUMENT_FRAGMENT,
      moving = parent(child) && custom_is_connected(child);
  if (before == child) {
    before = next(child);
  }
  if (!fragment) {
    detach(r, child);
  }
  ZxValue live[] = {owner->self, child->self, zx_array(r, NULL, 0),
                    zx_array(r, NULL, 0)};
  for (Node *n = gone == owner ? first(owner) : gone; n;
       n = gone == owner ? next(n) : NULL) {
    push(r, live[3], n->self);
  }
  for (Node *n = fragment ? first(child) : child; n; n = fragment ? next(n) : NULL) {
    push(r, live[2], n->self);
  }
  if (before && !fragment) {
    Node *single = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    append(r, single, child);
    child = single;
  }
  changes_begin(r, owner);
  for (size_t i = 0; i < live[3].heap->length; i++) {
    detach(r, unwrap(live[3].heap->items[i]));
  }
  insert_fragment(r, owner, before, child);
  changes_end(r);
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  for (size_t i = 0; i < live[3].heap->length; i++) {
    node_left(r, unwrap(live[3].heap->items[i]));
  }
  for (size_t i = 0; i < live[2].heap->length; i++) {
    marquee_restart(unwrap(live[2].heap->items[i]));
    custom_tree(r, unwrap(live[2].heap->items[i]), moving ? CE_MOVE_RECONNECT : 0);
  }
  nodes_arrived(r, owner, live[2]);
  r->roots = roots.parent;
}

/* The arguments of append and its like as one node: each one that is none becomes a
 * text, and several go into a fragment. */
static Node *nodes_argument(ZxRuntime *r, const ZxValue *args, size_t count) {
  Node *fragment = count == 1 ? NULL : allocate_node(r, HTML_DOCUMENT_FRAGMENT);
  for (size_t i = 0; i < count; i++) {
    Node *node = zx_userdata_data(args[i], &node_class);
    if (!node) {
      node = text_node(r, zx_text(r, args[i]));
    }
    if (!fragment) {
      return node;
    }
    int connected = custom_is_connected(node);
    check_insertion(r, fragment, node, NULL, NULL, "Element", "append");
    append(r, fragment, node);
    if (connected) {
      custom_tree(r, node, 0);
    }
  }
  return fragment;
}

static int among(Node *node, const ZxValue *args, size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (zx_userdata_data(args[i], &node_class) == node) {
      return 1;
    }
  }
  return 0;
}

/* before, after and replaceWith: nodes next to NODE or in its place. */
static void insert_beside(ZxRuntime *r, Node *node, const char *method,
                          const ZxValue *args, size_t count) {
  Node *owner = parent(node), *near = node;
  if (!owner) {
    return;
  }
  const char *type = node_type_name(node);
  int before = !strcmp(method, "before"), replaces = !strcmp(method, "replaceWith");
  do {
    near = before ? near->previous : next(near);
  } while (near && among(near, args, count));
  Node *child = nodes_argument(r, args, count);
  if (before) {
    near = near ? next(near) : first(owner);
  }
  check_insertion(r, owner, child, near, replaces ? node : NULL, type, method);
  int leaves = replaces && parent(node) == owner && child != node;
  insert_node(r, owner, child, near, leaves ? node : NULL);
}

/* append, prepend and replaceChildren */
static void insert_inside(ZxRuntime *r, Node *owner, const char *method,
                          const ZxValue *args, size_t count) {
  const char *type = node_type_name(owner);
  int replaces = !strcmp(method, "replaceChildren");
  Node *child = nodes_argument(r, args, count);
  Node *before = !strcmp(method, "prepend") ? first(owner) : NULL;
  if (before == child) {
    before = next(child);
  }
  check_insertion(r, owner, child, before, NULL, type, method);
  insert_node(r, owner, child, before, replaces ? owner : NULL);
}

/* appendChild, insertBefore and replaceChild. Returns the node that these give. */
static ZxValue insert_child(ZxRuntime *r, Node *owner, const char *method,
                            const ZxValue *args, size_t count) {
  static const char *const type = "Node";
  int appends = !strcmp(method, "appendChild"),
      replaces = !strcmp(method, "replaceChild");
  need_arguments(r, type, method, count, appends ? 1 : 2);
  Node *child = node_argument(r, args, 1, type, method), *other = NULL;
  if (!appends && (replaces || (args[1].type != ZX_NULL && args[1].type != ZX_VOID))) {
    other = node_argument(r, args, 2, type, method);
  }
  if (other && parent(other) != owner) {
    failed(r, "NotFoundError", type, method,
           replaces ? "The node to be replaced is not a child of this node."
                    : "The node before which the new node is to be inserted is not a "
                      "child of this node.");
  }
  check_insertion(r, owner, child, replaces ? next(other) : other,
                  replaces ? other : NULL, type, method);
  if (replaces) {
    Node *after = next(other);
    if (after == child) {
      after = next(child);
    }
    insert_node(r, owner, child, after, other != child ? other : NULL);
    return args[1];
  }
  if (child != other) {
    insert_node(r, owner, child, other, NULL);
  }
  return args[0];
}

/* insertAdjacentElement and insertAdjacentText */
static ZxValue insert_adjacent(ZxRuntime *r, Node *node, const char *method,
                               const ZxValue *args, size_t count) {
  static const char *const type = "Element";
  int text = !strcmp(method, "insertAdjacentText");
  need_arguments(r, type, method, count, 2);
  Node *child =
      text ? text_node(r, zx_text(r, args[1])) : zx_userdata_data(args[1], &node_class);
  if (!child || (!text && child->html.type != HTML_ELEMENT)) {
    failed(r, "TypeError", type, method, "parameter 2 is not of type 'Element'.");
  }
  char where[64];
  member_name(zx_text(r, args[0]), where);
  int before = !strcasecmp(where, "beforebegin"),
      after = !strcasecmp(where, "afterend"), inside = !strcasecmp(where, "afterbegin");
  if (!before && !after && !inside && strcasecmp(where, "beforeend")) {
    wrong_position(r, method, where);
  }
  Node *owner = before || after ? parent(node) : node;
  if (!owner) {
    return zx_null();
  }
  Node *near = before ? node : after ? next(node) : inside ? first(node) : NULL;
  check_insertion(r, owner, child, near, NULL, type, method);
  insert_node(r, owner, child, near, NULL);
  return text ? zx_void() : args[1];
}

static int same_text(const char *a, const char *b) {
  return a && b ? !strcmp(a, b) : a == b;
}

static int equal_nodes(Node *a, Node *b) {
  if (!a || !b || a->html.type != b->html.type ||
      !same_text(a->html.name, b->html.name) || !same_text(a->prefix, b->prefix) ||
      !same_text(a->html.public_id, b->html.public_id) ||
      !same_text(a->html.system_id, b->html.system_id) ||
      a->html.data_length != b->html.data_length ||
      (a->html.data_length &&
       memcmp(a->html.data, b->html.data, a->html.data_length))) {
    return 0;
  }
  if (a->html.type == HTML_ELEMENT) {
    if (!same_text(dom_namespace(a), dom_namespace(b))) {
      return 0;
    }
    size_t count = 0;
    for (const HtmlAttribute *x = a->html.attributes; x; x = x->next) {
      const HtmlAttribute *y = b->html.attributes;
      while (y && strcmp(x->name, y->name)) {
        y = y->next;
      }
      if (!y || strcmp(x->value, y->value)) {
        return 0;
      }
      count++;
    }
    for (const HtmlAttribute *y = b->html.attributes; y; y = y->next) {
      count--;
    }
    if (count) {
      return 0;
    }
  }
  Node *x = first(a), *y = first(b);
  while (x && y && equal_nodes(x, y)) {
    x = next(x);
    y = next(y);
  }
  return !x && !y;
}

/* Where OTHER is, seen from NODE, in the bits of Node.DOCUMENT_POSITION_…. */
static int node_position(Node *node, Node *other) {
  enum { APART = 1, BEFORE = 2, AFTER = 4, AROUND = 8, INSIDE = 16, CHOSEN = 32 };

  if (node == other) {
    return 0;
  }
  Node *root = tree_root(node);
  if (root != tree_root(other)) {
    return APART | CHOSEN | ((uintptr_t)other < (uintptr_t)node ? BEFORE : AFTER);
  }
  for (Node *p = parent(node); p; p = parent(p)) {
    if (p == other) {
      return AROUND | BEFORE;
    }
  }
  for (Node *p = parent(other); p; p = parent(p)) {
    if (p == node) {
      return INSIDE | AFTER;
    }
  }
  for (Node *n = root; n; n = following(root, n)) {
    if (n == other) {
      return BEFORE;
    }
    if (n == node) {
      break;
    }
  }
  return AFTER;
}

/* Joins neighbouring texts and takes empty ones away. */
static void normalize(ZxRuntime *r, Node *root) {
  for (Node *n = first(root); n;) {
    Node *after = following(root, n);
    if (n->html.type == HTML_TEXT) {
      ZxValue text = text_content(r, n);
      int joined = 0;
      for (Node *side = next(n); side && side->html.type == HTML_TEXT; side = next(n)) {
        ranges_join(r, n, side, text.heap->length);
        text = zx_join_strings(r, text, text_content(r, side));
        detach(r, side);
        joined = 1;
      }
      after = following(root, n);
      if (!text.heap->length) {
        detach(r, n);
      } else if (joined) {
        replace_content(r, n, text, 0);
      }
    }
    n = after;
  }
}

/* The element whose namespaces hold for NODE. */
static Node *namespace_scope(Node *node) {
  if (node->html.type == HTML_DOCUMENT) {
    Node *n = first(node);
    while (n && n->html.type != HTML_ELEMENT) {
      n = next(n);
    }
    return n;
  }
  return node->html.type == HTML_ELEMENT ? node
         : node->html.type == HTML_DOCTYPE || !parent(node) ||
                 parent(node)->html.type != HTML_ELEMENT
             ? NULL
             : parent(node);
}

/* The namespace that PREFIX, or without one a plain name, has at NODE. */
static const char *find_namespace(Node *node, const char *prefix) {
  if (prefix && !strcmp(prefix, "xml")) {
    return "http://www.w3.org/XML/1998/namespace";
  }
  if (prefix && !strcmp(prefix, "xmlns")) {
    return "http://www.w3.org/2000/xmlns/";
  }
  for (Node *n = namespace_scope(node); n && n->html.type == HTML_ELEMENT;
       n = parent(n)) {
    if (dom_namespace(n) && same_text(n->prefix, prefix)) {
      return dom_namespace(n);
    }
    for (const HtmlAttribute *a = n->html.attributes; a; a = a->next) {
      if (!strncmp(a->name, "xmlns", 5) &&
          (prefix ? a->name[5] == ':' && !strcmp(a->name + 6, prefix) : !a->name[5])) {
        return *a->value ? a->value : NULL;
      }
    }
  }
  return NULL;
}

/* The prefix that stands for the namespace SPACE at NODE. */
static const char *find_prefix(Node *node, const char *space) {
  for (Node *n = namespace_scope(node); n && n->html.type == HTML_ELEMENT;
       n = parent(n)) {
    if (n->prefix && same_text(dom_namespace(n), space)) {
      return n->prefix;
    }
    for (const HtmlAttribute *a = n->html.attributes; a; a = a->next) {
      if (!strncmp(a->name, "xmlns:", 6) && !strcmp(a->value, space)) {
        return a->name + 6;
      }
    }
  }
  return NULL;
}

static ZxValue text_or_null(ZxRuntime *r, const char *text) {
  return text ? zx_utf8(r, text) : zx_null();
}

/* lookupNamespaceURI, lookupPrefix and isDefaultNamespace */
static ZxValue ask_namespace(ZxRuntime *r, Node *node, const char *method,
                             const ZxValue *args, size_t count) {
  need_arguments(r, "Node", method, count, 1);
  int none = args[0].type == ZX_NULL || args[0].type == ZX_VOID;
  char *text = none ? NULL : zx_to_utf8(r, zx_text(r, args[0]));
  const char *key = text && *text ? text : NULL;
  ZxValue result = !strcmp(method, "lookupPrefix")
                       ? text_or_null(r, key ? find_prefix(node, key) : NULL)
                   : !strcmp(method, "lookupNamespaceURI")
                       ? text_or_null(r, find_namespace(node, key))
                       : zx_boolean(same_text(find_namespace(node, NULL), key));
  free(text);
  return result;
}

/* Questions about where a node is and what it has. Returns 0 for any other method. */
static int ask_node(ZxRuntime *r, Node *node, const char *name, const ZxValue *args,
                    size_t count, ZxValue *result) {
  if (!strcmp(name, "hasChildNodes")) {
    *result = zx_boolean(first(node) != NULL);
  } else if (!strcmp(name, "getRootNode")) {
    int composed =
        count && args[0].type == ZX_OBJECT && zx_truth(field(r, args[0], "composed"));
    Node *root = tree_root(node);
    while (composed && root->shadow_host.type == ZX_USERDATA) {
      root = tree_root(unwrap(root->shadow_host));
    }
    *result = root->self;
  } else if (token_in("contains isSameNode isEqualNode compareDocumentPosition",
                      name)) {
    need_arguments(r, "Node", name, count, 1);
    int position = !strcmp(name, "compareDocumentPosition");
    Node *other = !position && (args[0].type == ZX_NULL || args[0].type == ZX_VOID)
                      ? NULL
                      : node_argument(r, args, 1, "Node", name);
    if (position) {
      *result = zx_number(node_position(node, other));
    } else if (!strcmp(name, "isEqualNode")) {
      *result = zx_boolean(equal_nodes(node, other));
    } else {
      while (!strcmp(name, "contains") && other && other != node) {
        other = parent(other);
      }
      *result = zx_boolean(other == node);
    }
  } else if (token_in("lookupNamespaceURI lookupPrefix isDefaultNamespace", name)) {
    *result = ask_namespace(r, node, name, args, count);
  } else {
    return 0;
  }
  return 1;
}

static ZxValue edit_text(ZxRuntime *, Node *, const char *, const ZxValue *, size_t);
static int call_document(ZxRuntime *, Node *, const char *, const ZxValue *, size_t,
                         ZxValue *);
static int call_attributes(ZxRuntime *, Node *, const char *, const ZxValue *, size_t,
                           ZxValue *);

#include "dom_table.h"
#include "dom_shadow_markup.h"

/* Calls the method NAME of NODE. Returns 0 for a method that read_node answers for. */
static int call_node(ZxRuntime *r, Node *node, const char *name, const ZxValue *args,
                     size_t count, ZxValue *result) {
  if (call_place(r, node, name, args, count, result)) {
    return 1;
  }
  if (element_in(node, "slot") &&
      token_in("assign assignedElements assignedNodes", name)) {
    *result = slot_method(r, node, name, args, count);
  } else if (!strcmp(name, "getHTML")) {
    *result = get_html(r, node, count ? args[0] : zx_void());
  } else if (!strncmp(name, "getElementsBy", 13)) {
    *result = elements_by(r, node, name, args, count);
  } else if (token_in("insertRow deleteRow insertCell deleteCell", name)) {
    *result = table_edit(r, node, name, args, count);
  } else if (element_in(node, "table") &&
             token_in("createCaption createTHead createTFoot createTBody deleteCaption "
                      "deleteTHead deleteTFoot",
                      name)) {
    *result = table_section(r, node, name);
  } else if (element_in(node, "select") && token_in("add item namedItem", name)) {
    *result = list_method(r, collection(r, node, OPTIONS), name, args, count);
  } else if (token_in("append prepend replaceChildren", name)) {
    insert_inside(r, node, name, args, count);
  } else if (token_in("before after replaceWith", name)) {
    insert_beside(r, node, name, args, count);
  } else if (token_in("appendChild insertBefore replaceChild", name)) {
    *result = insert_child(r, node, name, args, count);
  } else if (token_in("insertAdjacentElement insertAdjacentText", name)) {
    *result = insert_adjacent(r, node, name, args, count);
  } else if (!strcmp(name, "removeChild")) {
    need_arguments(r, "Node", name, count, 1);
    Node *child = node_argument(r, args, 1, "Node", name);
    if (parent(child) != node) {
      failed(r, "NotFoundError", "Node", name,
             "The node to be removed is not a child of this node.");
    }
    remove_node(r, child);
    *result = args[0];
  } else if (!strcmp(name, "remove")) {
    if (count && element_in(node, "select")) {
      remove_option(r, node, args[0]);
    } else {
      remove_node(r, node);
    }
  } else if (has_data(node) &&
             token_in("appendData deleteData insertData replaceData splitText "
                      "substringData",
                      name)) {
    *result = edit_text(r, node, name, args, count);
  } else if (node->html.type == HTML_ELEMENT &&
             call_attributes(r, node, name, args, count, result)) {
    return 1;
  } else if (node->html.type == HTML_DOCUMENT &&
             call_document(r, node, name, args, count, result)) {
    return 1;
  } else if (!strcmp(name, "normalize")) {
    normalize(r, node);
  } else if (!strcmp(name, "getElementById")) {
    need_arguments(r, node_type_name(node), name, count, 1);
    char *id = zx_to_utf8(r, zx_text(r, args[0]));
    *result = find_element(node, id, 1);
    free(id);
  } else {
    return ask_node(r, node, name, args, count, result);
  }
  return 1;
}
