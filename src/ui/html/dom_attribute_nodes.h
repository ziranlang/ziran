/* Attributes as a program sees them: by name, by namespace, and as objects of the
 * classes Attr and NamedNodeMap. */

/* What an Attr keeps. */
enum { ATTR_OWNER, ATTR_NAME, ATTR_VALUE, ATTR_SPACE, ATTR_PARTS };

static const HtmlAttribute *find_attribute(Node *node, const char *name) {
  int fold = folds_names(node);
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    if (fold ? html_ascii_equal(name, a->name) : !strcmp(name, a->name)) {
      return a;
    }
  }
  return NULL;
}

/* The namespace of an attribute NAME of NODE, and in *LOCAL its name without prefix. */
static const char *attribute_namespace(Node *node, const char *name,
                                       const char **local) {
  static const char *const known[][2] = {
      {"xlink", "http://www.w3.org/1999/xlink"},
      {"xml", "http://www.w3.org/XML/1998/namespace"},
      {"xmlns", "http://www.w3.org/2000/xmlns/"}};
  const char *colon = strchr(name, ':');
  *local = name;
  if (!strcmp(name, "xmlns")) {
    return known[2][1];
  }
  if (!colon) {
    return NULL;
  }
  size_t size = (size_t)(colon - name);
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    if (strlen(known[i][0]) == size && !strncmp(known[i][0], name, size)) {
      *local = colon + 1;
      return known[i][1];
    }
  }
  char prefix[64];
  if (!node || size >= sizeof prefix) {
    return NULL;
  }
  snprintf(prefix, sizeof prefix, "%.*s", (int)size, name);
  const char *space = find_namespace(node, prefix);
  *local = space ? colon + 1 : name;
  return space;
}

static ZxValue attr_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue attr_new(ZxRuntime *r, Node *owner, ZxValue name, ZxValue value,
                        ZxValue space) {
  ZxValue state[ATTR_PARTS] = {handle(owner), name, value, space};
  return zx_userdata(r, &list_classes[ATTRIBUTE], NULL,
                     zx_native_closure(r, attr_access, state, ATTR_PARTS));
}

/* The object of an attribute that NODE has. It stays the same while it has it. */
static ZxValue attr_of(ZxRuntime *r, Node *node, const char *name) {
  ZxValue key = zx_utf8(r, name);
  if (node->attributes.type == ZX_VOID) {
    node->attributes = zx_array(r, NULL, 0);
  }
  ZxHeap *known = node->attributes.heap;
  for (size_t i = 0; i < known->length; i++) {
    if (zx_same_value(list_state(known->items[i])[ATTR_NAME], key)) {
      return known->items[i];
    }
  }
  const char *local;
  ZxValue space = text_or_null(r, attribute_namespace(node, name, &local));
  ZxValue attr = attr_new(r, node, key, zx_void(), space);
  push(r, node->attributes, attr);
  return attr;
}

static ZxValue stored_namespace(ZxRuntime *r, Node *node, const char *key) {
  ZxValue name = zx_utf8(r, key);
  for (size_t i = 0; i < node->attributes.heap->length; i++) {
    ZxValue *attr = list_state(node->attributes.heap->items[i]);
    if (zx_same_value(attr[ATTR_NAME], name)) {
      return attr[ATTR_SPACE];
    }
  }
  return zx_null();
}

/* A qualified name does not determine its namespace. Bind the supplied URI
 * to the Attr so it survives detachment, adoption and ancestor changes. */
static const HtmlAttribute *find_attribute_in(ZxRuntime *r, Node *node,
                                              const char *space, const char *local) {
  ZxValue uri = text_or_null(r, space);
  for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
    const char *colon = space ? strchr(a->name, ':') : NULL;
    if (!strcmp(colon ? colon + 1 : a->name, local) &&
        zx_same_value(list_state(attr_of(r, node, a->name))[ATTR_SPACE], uri)) {
      return a;
    }
  }
  return NULL;
}

/* NODE has lost the attribute NAME: its object goes on alone with the last value. */
static void attr_removed(ZxRuntime *r, Node *node, const char *name, ZxValue old) {
  if (node->attributes.type == ZX_VOID) {
    return;
  }
  ZxValue key = attribute_key(r, node, name);
  ZxHeap *known = node->attributes.heap;
  for (size_t i = 0; i < known->length; i++) {
    ZxValue *state = list_state(known->items[i]);
    if (zx_same_value(state[ATTR_NAME], key)) {
      state[ATTR_OWNER] = zx_null();
      state[ATTR_VALUE] = old;
      remove_index(node->attributes, i);
      return;
    }
  }
}

static ZxValue attr_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue attr = args[0], *state = list_state(attr);
  Node *owner = zx_userdata_data(state[ATTR_OWNER], &node_class);
  char key[64];
  member_name(args[1], key);
  char *name = zx_to_utf8(r, state[ATTR_NAME]);
  ZxValue result = zx_void();
  if (token_in("value nodeValue textContent", key)) {
    if (count == 3 && owner) {
      write_attribute(r, owner, name, zx_text(r, args[2]), 0);
    } else if (count == 3) {
      state[ATTR_VALUE] = zx_text(r, args[2]);
    } else if (owner) {
      const HtmlAttribute *a = find_attribute(owner, name);
      result = zx_utf8(r, a ? a->value : "");
    } else {
      result = state[ATTR_VALUE];
    }
  } else if (count == 3) {
    write_own(r, &attr.heap->items[2], args[1], args[2]);
  } else if (token_in("name nodeName", key)) {
    result = state[ATTR_NAME];
  } else if (token_in("localName prefix namespaceURI", key)) {
    const char *colon = state[ATTR_SPACE].type == ZX_STRING ? strchr(name, ':') : NULL;
    const char *local = colon ? colon + 1 : name;
    result = !strcmp(key, "namespaceURI") ? state[ATTR_SPACE]
             : !strcmp(key, "localName")  ? zx_utf8(r, local)
             : local == name              ? zx_null()
                             : zx_utf8_bytes(r, name, (size_t)(local - name - 1));
  } else if (!strcmp(key, "ownerElement")) {
    result = handle(owner);
  } else if (!strcmp(key, "ownerDocument")) {
    result = host_state(r).heap->items[0];
  } else if (!strcmp(key, "childNodes")) {
    result = found_list(r, zx_array(r, NULL, 0));
  } else if (!strcmp(key, "isConnected")) {
    result = zx_boolean(0);
  } else if (!strcmp(key, "specified")) {
    result = zx_boolean(1);
  } else if (!strcmp(key, "nodeType")) {
    result = zx_number(2);
  } else if (token_in("parentNode parentElement firstChild lastChild nextSibling "
                      "previousSibling",
                      key)) {
    result = zx_null();
  }
  free(name);
  return result;
}

static ZxValue attributes_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue map = args[0], key = args[1];
  double index = key.type == ZX_NUMBER ? key.number : -1;
  char name[64] = "";
  if (key.type != ZX_NUMBER) {
    member_name(key, name);
    index = named_index(name);
  }
  if (count == 3) {
    list_write(r, map, index, key, name, args[2]);
    return zx_void();
  }
  if (index >= 0 || !strcmp(name, "length")) {
    double at = 0;
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      if (at++ == index) {
        return attr_of(r, node, a->name);
      }
    }
    return index >= 0 ? zx_void() : zx_number(at);
  }
  if (key.type != ZX_STRING || list_member(r, map, key)) {
    return zx_void();
  }
  const HtmlAttribute *a = find_attribute(node, name);
  return a ? attr_of(r, node, a->name) : zx_void();
}

static ZxValue attributes_of(ZxRuntime *r, Node *node) {
  if (node->attribute_map.type == ZX_VOID) {
    node->attribute_map =
        zx_userdata(r, &list_classes[NAMED_NODE_MAP], NULL,
                    zx_native_closure(r, attributes_access, &node->self, 1));
  }
  return node->attribute_map;
}

/* `Object.keys(node.attributes)` and the like. */
static int attributes_operation(ZxRuntime *r, int operation, const ZxValue *args,
                                size_t count, ZxValue *result) {
  Node *node = unwrap(list_state(args[0])[0]);
  if (operation == ZX_OPERATION_OWN_KEYS) {
    *result = zx_array(r, NULL, 0);
    double at = 0;
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      push(r, *result, zx_text(r, zx_number(at++)));
    }
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      push(r, *result, zx_utf8(r, a->name));
    }
    own_keys(r, args[0], *result);
    return 1;
  }
  if (operation != ZX_OPERATION_OWN_PROPERTY || count < 2 || zx_is_symbol(args[1])) {
    return 0;
  }
  char name[64];
  member_name(zx_text(r, args[1]), name);
  ZxValue pair[] = {args[0], zx_text(r, args[1])};
  ZxValue value = !strcmp(name, "length")
                      ? zx_void()
                      : attributes_access(r, args[0].heap->items[0], pair, 2);
  if (value.type == ZX_VOID) {
    return 0;
  }
  *result = property_of(r, value, 0, named_index(name) >= 0);
  return 1;
}

/* Refuses a name that markup could not write. */
static char *attribute_name(ZxRuntime *r, ZxValue value, const char *type,
                            const char *method) {
  char *name = zx_to_utf8(r, zx_text(r, value));
  if (!*name || strpbrk(name, " \t\n\r\f/=>")) {
    char why[200];
    snprintf(why, sizeof why,
             strcmp(type, "Document")
                 ? "'%.100s' is not a valid attribute name."
                 : "The localName provided ('%.100s') contains an invalid character.",
             name);
    free(name);
    failed(r, "InvalidCharacterError", type, method, why);
  }
  return name;
}

static void store_attribute(ZxRuntime *r, Node *node, const char *name, ZxValue value,
                            int remove) {
  if (remove && !find_attribute(node, name)) {
    return;
  }
  write_attribute(r, node, name, value, remove);
  if (element_in(node, "iframe") && !strcasecmp(name, "srcdoc")) {
    frame_load(r, node, 1);
  }
}

/* setAttributeNS(space, name, value) */
static void set_attribute_in(ZxRuntime *r, Node *node, const ZxValue *args) {
  static const char *const type = "Element", *const method = "setAttributeNS";
  char *name = attribute_name(r, args[1], type, method);
  char *given = args[0].type == ZX_NULL ? NULL : zx_to_utf8(r, zx_text(r, args[0]));
  const char *space = given && *given ? given : NULL, *colon = strchr(name, ':');
  if (colon && !space) {
    char why[200];
    snprintf(why, sizeof why, "'%s' is an invalid namespace for attributes.",
             given ? given : "");
    free(given);
    free(name);
    failed(r, "NamespaceError", type, method, why);
  }
  ZxValue input = zx_text(r, args[2]);
  const HtmlAttribute *old =
      find_attribute_in(r, node, space, colon ? colon + 1 : name);
  ZxValue uri = text_or_null(r, space);
  if (!old && folds_names(node) && strpbrk(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZ")) {
    /* Only this way can the name have capital letters. */
    char *value = zx_to_utf8(r, input);
    update_attribute(node, name, value, 0);
    free(value);
    list_state(attr_of(r, node, name))[ATTR_SPACE] = uri;
    mutation_attribute(r, node, name, zx_null(), uri);
  } else {
    if (old) {
      char *existing = strdup(old->name);
      if (!existing) {
        zx_error("out of memory");
      }
      free(name);
      name = existing;
    }
    list_state(attr_of(r, node, name))[ATTR_SPACE] = uri;
    store_attribute(r, node, name, input, 0);
  }
  free(given);
  free(name);
}

/* setAttributeNode: puts an object in place of the attribute of its name. */
static ZxValue place_attr(ZxRuntime *r, Node *node, const char *type,
                          const char *method, ZxValue attr) {
  if (list_class(attr) != ATTRIBUTE) {
    failed(r, "TypeError", type, method, "parameter 1 is not of type 'Attr'.");
  }
  ZxValue *state = list_state(attr);
  Node *owner = zx_userdata_data(state[ATTR_OWNER], &node_class);
  if (owner == node) {
    return attr;
  }
  if (owner) {
    failed(r, "InUseAttributeError", type, method,
           "The node provided is an attribute node that is already an attribute of "
           "another Element; attribute nodes must be explicitly cloned.");
  }
  char *name = zx_to_utf8(r, state[ATTR_NAME]);
  ZxValue old = zx_null();
  if (find_attribute(node, name)) {
    old = attr_of(r, node, name);
    attr_removed(r, node, name, field(r, old, "value"));
  }
  state[ATTR_OWNER] = node->self;
  if (node->attributes.type == ZX_VOID) {
    node->attributes = zx_array(r, NULL, 0);
  }
  push(r, node->attributes, attr);
  store_attribute(r, node, name, state[ATTR_VALUE], 0);
  free(name);
  return old;
}

/* Takes away the attribute of an object, or with a name the attribute of that name. */
static ZxValue take_attr(ZxRuntime *r, Node *node, const char *type, const char *method,
                         const HtmlAttribute *a, const char *what) {
  if (!a) {
    char why[200];
    snprintf(why, sizeof why, "%s", what);
    failed(r, "NotFoundError", type, method, why);
  }
  ZxValue attr = attr_of(r, node, a->name);
  char *name = strdup(a->name);
  store_attribute(r, node, name, zx_void(), 1);
  free(name);
  return attr;
}

/* The methods of node.attributes */
static ZxValue attributes_method(ZxRuntime *r, ZxValue map, const char *name,
                                 const ZxValue *args, size_t count) {
  static const char *const type = "NamedNodeMap";
  Node *node = unwrap(list_state(map)[0]);
  size_t length = strlen(name);
  int spaced = length > 2 && !strcmp(name + length - 2, "NS");
  if (!strcmp(name, "values")) {
    return zx_list_iterator(r, map, 0, 1);
  }
  int sets = !strncmp(name, "set", 3);
  need_arguments(r, type, name, count, spaced && !sets ? 2 : 1);
  if (sets) {
    return place_attr(r, node, type, name, args[0]);
  }
  if (!strcmp(name, "item")) {
    ZxValue found = zx_get(r, map, zx_number(collection_index(r, args[0])));
    return found.type == ZX_VOID ? zx_null() : found;
  }
  char *key = zx_to_utf8(r, zx_text(r, args[spaced]));
  char *space =
      spaced && args[0].type != ZX_NULL ? zx_to_utf8(r, zx_text(r, args[0])) : NULL;
  const HtmlAttribute *a =
      spaced ? find_attribute_in(r, node, space && *space ? space : NULL, key)
             : find_attribute(node, key);
  char why[200];
  snprintf(why, sizeof why, "No item with name '%.100s' was found.", key);
  free(space);
  free(key);
  if (!strncmp(name, "remove", 6)) {
    return take_attr(r, node, type, name, a, why);
  }
  return a ? attr_of(r, node, a->name) : zx_null();
}

static ZxValue attr_copy(ZxRuntime *r, ZxValue attr) {
  return attr_new(r, NULL, list_state(attr)[ATTR_NAME], field(r, attr, "value"),
                  list_state(attr)[ATTR_SPACE]);
}

/* The methods that an Attr has from Node. */
static ZxValue attr_method(ZxRuntime *r, ZxValue attr, const char *name,
                           const ZxValue *args, size_t count) {
  if (!strcmp(name, "cloneNode")) {
    return attr_copy(r, attr);
  }
  if (!strcmp(name, "getRootNode")) {
    return attr;
  }
  if (!strcmp(name, "hasChildNodes")) {
    return zx_boolean(0);
  }
  if (!strcmp(name, "normalize")) {
    return zx_void();
  }
  if (!token_in("contains isEqualNode isSameNode", name)) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  need_arguments(r, "Node", name, count, 1);
  int same = args[0].type == ZX_USERDATA && args[0].heap == attr.heap;
  return zx_boolean(
      same ||
      (!strcmp(name, "isEqualNode") && list_class(args[0]) == ATTRIBUTE &&
       zx_same_value(list_state(args[0])[ATTR_NAME], list_state(attr)[ATTR_NAME]) &&
       zx_same_value(field(r, args[0], "value"), field(r, attr, "value"))));
}

/* document.createAttribute(name) and createAttributeNS(space, name) */
static ZxValue create_attr(ZxRuntime *r, Node *document, const char *method,
                           const ZxValue *args, size_t count) {
  int spaced = !strcmp(method, "createAttributeNS");
  need_arguments(r, "Document", method, count, spaced ? 2 : 1);
  char *name = attribute_name(r, args[spaced], "Document", method);
  ZxValue key = zx_utf8(r, name);
  ZxValue space = spaced && args[0].type != ZX_NULL ? zx_text(r, args[0]) : zx_null();
  if (space.type == ZX_STRING && !space.heap->length) {
    space = zx_null();
  }
  if (spaced && space.type == ZX_NULL && strchr(name, ':')) {
    free(name);
    failed(r, "NamespaceError", "Document", method,
           "A prefixed name requires a namespace.");
  }
  free(name);
  return attr_new(r, NULL, spaced || document->xml ? key : zx_text_case(r, key, 0),
                  zx_utf8(r, ""), space);
}

/* The methods of an element that are about its attributes. Returns 0 for others. */
static int call_attributes(ZxRuntime *r, Node *node, const char *name,
                           const ZxValue *args, size_t count, ZxValue *result) {
  static const char *const type = "Element";
  if (!strcmp(name, "hasAttributes")) {
    *result = zx_boolean(node->html.attributes != NULL);
    return 1;
  }
  if (!strcmp(name, "getAttributeNames")) {
    *result = zx_array(r, NULL, 0);
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      push(r, *result, zx_utf8(r, a->name));
    }
    return 1;
  }
  if (!token_in("getAttribute hasAttribute setAttribute removeAttribute "
                "toggleAttribute getAttributeNS hasAttributeNS setAttributeNS "
                "removeAttributeNS getAttributeNode getAttributeNodeNS "
                "setAttributeNode setAttributeNodeNS removeAttributeNode",
                name)) {
    return 0;
  }
  size_t length = strlen(name);
  int spaced = !strcmp(name + length - 2, "NS"), sets = !strncmp(name, "set", 3),
      nodes = strstr(name, "Node") != NULL, removes = !strncmp(name, "remove", 6);
  need_arguments(r, type, name, count,
                 nodes && (sets || removes) ? 1
                                            : (size_t)(1 + spaced + (sets && !nodes)));
  if (nodes && sets) {
    *result = place_attr(r, node, type, name, args[0]);
    return 1;
  }
  if (nodes && removes) {
    ZxValue *state = list_class(args[0]) == ATTRIBUTE ? list_state(args[0]) : NULL;
    if (!state) {
      failed(r, "TypeError", type, name, "parameter 1 is not of type 'Attr'.");
    }
    char *key = zx_to_utf8(r, state[ATTR_NAME]);
    int own = zx_userdata_data(state[ATTR_OWNER], &node_class) == node;
    *result = take_attr(r, node, type, name, own ? find_attribute(node, key) : NULL,
                        "The node provided is owned by another element.");
    free(key);
    return 1;
  }
  if (sets && spaced) {
    set_attribute_in(r, node, args);
    return 1;
  }
  if (sets || !strcmp(name, "toggleAttribute")) {
    char *key = attribute_name(r, args[0], type, name);
    int has = find_attribute(node, key) != NULL;
    int on = sets || (count > 1 && args[1].type != ZX_VOID ? zx_truth(args[1]) : !has);
    if (sets || on != has) {
      store_attribute(r, node, key,
                      sets ? zx_text(r, args[1])
                      : on ? zx_utf8(r, "")
                           : zx_void(),
                      !on);
    }
    free(key);
    *result = sets ? zx_void() : zx_boolean(on);
    return 1;
  }
  char *key = zx_to_utf8(r, zx_text(r, args[spaced]));
  char *space =
      spaced && args[0].type != ZX_NULL ? zx_to_utf8(r, zx_text(r, args[0])) : NULL;
  const HtmlAttribute *a =
      spaced ? find_attribute_in(r, node, space && *space ? space : NULL, key)
             : find_attribute(node, key);
  free(space);
  free(key);
  if (removes && a) {
    char *own = strdup(a->name);
    store_attribute(r, node, own, zx_void(), 1);
    free(own);
  } else if (!strncmp(name, "has", 3)) {
    *result = zx_boolean(a != NULL);
  } else if (nodes) {
    *result = a ? attr_of(r, node, a->name) : zx_null();
  } else if (!removes) {
    *result = a ? zx_utf8(r, a->value) : zx_null();
  }
  return 1;
}

/* The attribute behind `role` and the properties that begin with aria, or 0. */
static int aria_attribute(const char *name, char attr[64]) {
  static const char known[] =
      "Atomic AutoComplete BrailleLabel BrailleRoleDescription Busy Checked ColCount "
      "ColIndex ColIndexText ColSpan Current Description Disabled Expanded HasPopup "
      "Hidden Invalid KeyShortcuts Label Level Live Modal MultiLine MultiSelectable "
      "Orientation Placeholder PosInSet Pressed ReadOnly Relevant Required "
      "RoleDescription RowCount RowIndex RowIndexText RowSpan Selected SetSize Sort "
      "ValueMax ValueMin ValueNow ValueText";
  if (!strcmp(name, "role")) {
    strcpy(attr, name);
    return 1;
  }
  if (strncmp(name, "aria", 4) || !token_in(known, name + 4)) {
    return 0;
  }
  size_t out = (size_t)snprintf(attr, 64, "aria-");
  for (const char *c = name + 4; *c; c++) {
    attr[out++] = (char)html_ascii_lower((unsigned char)*c);
  }
  attr[out] = 0;
  return 1;
}
