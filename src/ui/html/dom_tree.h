/* The methods of nodes that a page finds on the prototypes of their classes. */

static const char *node_type_name(Node *node) {
  return node->html.type == HTML_DOCUMENT            ? "Document"
         : node->html.type == HTML_DOCUMENT_FRAGMENT ? "DocumentFragment"
         : node->html.type == HTML_ELEMENT           ? "Element"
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

/* Calls the method NAME of NODE. Returns 0 for a method that read_node answers for. */
static int call_node(ZxRuntime *r, Node *node, const char *name, const ZxValue *args,
                     size_t count, ZxValue *result) {
  if (!strncmp(name, "getElementsBy", 13)) {
    *result = elements_by(r, node, name, args, count);
    return 1;
  }
  if (element_in(node, "select") && token_in("add item namedItem", name)) {
    *result = list_method(r, collection(r, node, OPTIONS), name, args, count);
    return 1;
  }
  return 0;
}
