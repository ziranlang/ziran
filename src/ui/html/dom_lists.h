/* The lists of a page: the children of a node, the elements with a tag or a class, what
 * a query found, and the words of an attribute. Except for what a query found, each one
 * reads the tree as it is now, also after an element has moved. */

enum {
  LIST_OWNER,
  LIST_KIND,
  LIST_NAME,  /* the tag, the classes or the name that the elements have */
  LIST_SPACE, /* their namespace, if one was asked for */
  LIST_ITEMS,
  LIST_VERSION, /* of the tree that LIST_ITEMS were found in */
  LIST_PARTS
};

/* In the order of their classes at the end of node_classes. */
enum {
  HTML_COLLECTION,
  NODE_LIST,
  RADIO_NODE_LIST,
  OPTIONS_COLLECTION,
  CONTROLS_COLLECTION,
  ALL_COLLECTION,
  TOKEN_LIST,
  STRING_LIST,
  RECT_LIST,
  RULE_LIST,
  SHEET_LIST,
  STRING_MAP,
  NAMED_NODE_MAP,
  ATTRIBUTE,
  TREE_WALKER,
  NODE_ITERATOR,
  ABSTRACT_RANGE,
  STATIC_RANGE,
  DOM_RANGE,
  DOM_SELECTION,
  CARET_POSITION,
  STYLE_DECLARATION,
  MEDIA_LIST,
  STYLE_SHEET,
  CSS_SHEET,
  CSS_RULE,
  GROUPING_RULE,
  CONDITION_RULE,
  STYLE_RULE,
  NESTED_RULE,
  FRAME_RULE,
  MEDIA_RULE,
  SUPPORTS_RULE,
  CONTAINER_RULE,
  LAYER_RULE,
  SCOPE_RULE,
  STARTING_RULE,
  LAYER_NAMES,
  IMPORT_RULE,
  NAMESPACE_RULE,
  FONT_FACE_RULE,
  PAGE_RULE,
  KEYFRAMES_RULE,
  PROPERTY_RULE,
  COUNTER_RULE,
  PALETTE_RULE,
  TRANSITION_RULE,
  POSITION_RULE,
  FEATURE_RULE,
  LIST_CLASSES
};

static void free_range(void *);
static void free_iterator(void *);
static ZxValue call_all(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static const ZxClass list_classes[LIST_CLASSES] = {
    {"HTMLCollection", NULL, NULL},
    {"NodeList", NULL, NULL},
    {"RadioNodeList", NULL, NULL},
    {"HTMLOptionsCollection", NULL, NULL},
    {"HTMLFormControlsCollection", NULL, NULL},
    {"HTMLAllCollection", NULL, NULL, call_all},
    {"DOMTokenList", NULL, NULL},
    {"DOMStringList", NULL, NULL},
    {"DOMRectList", NULL, NULL},
    {"CSSRuleList", NULL, NULL},
    {"StyleSheetList", NULL, NULL},
    {"DOMStringMap", NULL, NULL},
    {"NamedNodeMap", NULL, NULL},
    {"Attr", NULL, NULL},
    {"TreeWalker", NULL, NULL},
    {"NodeIterator", free_iterator, NULL},
    {"AbstractRange", NULL, NULL},
    {"StaticRange", NULL, NULL},
    {"Range", free_range, NULL},
    {"Selection", NULL, NULL},
    {"CaretPosition", NULL, NULL},
    {"CSSStyleDeclaration", NULL, NULL},
    {"MediaList", NULL, NULL},
    {"StyleSheet", NULL, NULL},
    {"CSSStyleSheet", NULL, NULL},
    {"CSSRule", NULL, NULL},
    {"CSSGroupingRule", NULL, NULL},
    {"CSSConditionRule", NULL, NULL},
    {"CSSStyleRule", NULL, NULL},
    {"CSSNestedDeclarations", NULL, NULL},
    {"CSSKeyframeRule", NULL, NULL},
    {"CSSMediaRule", NULL, NULL},
    {"CSSSupportsRule", NULL, NULL},
    {"CSSContainerRule", NULL, NULL},
    {"CSSLayerBlockRule", NULL, NULL},
    {"CSSScopeRule", NULL, NULL},
    {"CSSStartingStyleRule", NULL, NULL},
    {"CSSLayerStatementRule", NULL, NULL},
    {"CSSImportRule", NULL, NULL},
    {"CSSNamespaceRule", NULL, NULL},
    {"CSSFontFaceRule", NULL, NULL},
    {"CSSPageRule", NULL, NULL},
    {"CSSKeyframesRule", NULL, NULL},
    {"CSSPropertyRule", NULL, NULL},
    {"CSSCounterStyleRule", NULL, NULL},
    {"CSSFontPaletteValuesRule", NULL, NULL},
    {"CSSViewTransitionRule", NULL, NULL},
    {"CSSPositionTryRule", NULL, NULL},
    {"CSSFontFeatureValuesRule", NULL, NULL}};

/* The number of an object's class among list_classes, or -1. */
static int list_class(ZxValue value) {
  if (value.type != ZX_USERDATA) {
    return -1;
  }
  const ZxClass *type = value.heap->userdata_class;
  return type >= list_classes && type < list_classes + LIST_CLASSES
             ? (int)(type - list_classes)
             : -1;
}

static void remove_index(ZxValue, size_t);

/* What the function that answers for a list keeps. */
static ZxValue *list_state(ZxValue list) {
  return list.heap->items[0].heap->items;
}

/* `NAME(…)` was called with fewer than WANTED arguments. */
static void need_arguments(ZxRuntime *r, const char *type, const char *name,
                           size_t count, size_t wanted) {
  if (count < wanted) {
    char message[256];
    snprintf(message, sizeof message,
             "Failed to execute '%s' on '%s': %zu argument%s required, but only %zu "
             "present.",
             name, type, wanted, wanted == 1 ? "" : "s", count);
    dom_exception(r, "TypeError", message);
  }
}

static _Noreturn void failed(ZxRuntime *r, const char *error, const char *type,
                             const char *name, const char *why) {
  char message[512];
  snprintf(message, sizeof message, "Failed to execute '%s' on '%s': %.300s", name,
           type, why);
  dom_exception(r, error, message);
}

static int has_tag(Node *node, const char *tag) {
  if (!strcmp(tag, "*")) {
    return 1;
  }
  return !(!node->xml && node->html.ns == HTML_NS_HTML ? strcasecmp
                                                       : strcmp)(node->html.name, tag);
}

static int has_classes(Node *node, const char *classes) {
  const char *own = attribute(node, "class"), *space = " \t\n\r\f";
  int some = 0;
  while (own) {
    classes += strspn(classes, space);
    size_t size = strcspn(classes, space);
    if (!size) {
      break;
    }
    const char *at = own + strspn(own, space);
    while (*at && (strcspn(at, space) != size || strncmp(at, classes, size))) {
      at += strcspn(at, space);
      at += strspn(at, space);
    }
    if (!*at) {
      return 0;
    }
    some = 1;
    classes += size;
  }
  return some;
}

/* The elements under a list's owner that have what the list asks for. */
static ZxValue list_search(ZxRuntime *r, const ZxValue *state) {
  Node *owner = unwrap(state[LIST_OWNER]);
  CollectionKind kind = (CollectionKind)state[LIST_KIND].number;
  char *name = zx_to_utf8(r, state[LIST_NAME]);
  char *space =
      state[LIST_SPACE].type == ZX_STRING ? zx_to_utf8(r, state[LIST_SPACE]) : NULL;
  ZxValue items = zx_array(r, NULL, 0);
  for (Node *n = first(owner); n; n = following(owner, n)) {
    if (n->html.type != HTML_ELEMENT) {
      continue;
    }
    const char *own = kind == NAMED ? attribute(n, "name") : dom_namespace(n);
    int fits =
        kind == CLASSED ? has_classes(n, name)
        : kind == NAMED ? own && !strcmp(own, name)
        : kind == TAGGED
            ? has_tag(n, name)
            : (!strcmp(name, "*") || !strcmp(n->html.name, name)) &&
                  (space ? !strcmp(space, "*") || (own && !strcmp(own, space)) : !own);
    if (fits) {
      push(r, items, n->self);
    }
  }
  free(name);
  free(space);
  return items;
}

static ZxValue tree_sheets(ZxRuntime *, Node *);

/* The items of a list as they are now, in an array that belongs to the list. */
static ZxValue list_items(ZxRuntime *r, ZxValue list) {
  ZxValue *state = list_state(list);
  CollectionKind kind = (CollectionKind)state[LIST_KIND].number;
  if (kind == FOUND) {
    return state[LIST_ITEMS];
  }
  Node *owner = unwrap(state[LIST_OWNER]);
  if (list_class(list) == SHEET_LIST) {
    return tree_sheets(r, owner);
  }
  if (kind == NAMED_CONTROLS || kind == NAMED_IN_ALL || kind == FORM_IMAGES) {
    char *name = zx_to_utf8(r, state[LIST_NAME]);
    ZxValue items = collect(r, owner,
                            kind == FORM_IMAGES             ? FORM_IMAGES
                            : kind == NAMED_IN_ALL          ? ALL_ELEMENTS
                            : element_in(owner, "fieldset") ? FIELDSET_ELEMENTS
                                                            : FORM_ELEMENTS,
                            name);
    free(name);
    return items;
  }
  if (kind <= LABELS) {
    return collect(r, owner, kind, NULL); /* More than the tree decides these. */
  }
  if (state[LIST_ITEMS].type == ZX_VOID || state[LIST_VERSION].number != tree_version) {
    state[LIST_ITEMS] =
        kind < TAGGED ? collect(r, owner, kind, NULL) : list_search(r, state);
    state[LIST_VERSION] = zx_number(tree_version);
  }
  return state[LIST_ITEMS];
}

static ZxValue list_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue list_new(ZxRuntime *r, int type, Node *owner, CollectionKind kind,
                        ZxValue name, ZxValue space, ZxValue items) {
  ZxValue state[LIST_PARTS] = {[LIST_OWNER] = owner ? owner->self : zx_null(),
                               [LIST_KIND] = zx_number(kind),
                               [LIST_NAME] = name,
                               [LIST_SPACE] = space,
                               [LIST_ITEMS] = items,
                               [LIST_VERSION] = zx_number(-1)};
  return zx_userdata(r, &list_classes[type], NULL,
                     zx_native_closure(r, list_access, state, LIST_PARTS));
}

/* The list of this kind that a node has given before, or a new one. */
static ZxValue list_of(ZxRuntime *r, Node *owner, int type, CollectionKind kind,
                       ZxValue name, ZxValue space) {
  if (owner->collections.type == ZX_VOID) {
    owner->collections = zx_array(r, NULL, 0);
  }
  ZxHeap *known = owner->collections.heap;
  for (size_t i = 0; i < known->length; i++) {
    const ZxValue *state = list_state(known->items[i]);
    if (state[LIST_KIND].number == kind && zx_same_value(state[LIST_NAME], name) &&
        zx_same_value(state[LIST_SPACE], space)) {
      return known->items[i];
    }
  }
  ZxValue list = list_new(r, type, owner, kind, name, space, zx_void());
  if (known->length < 32) { /* A page may ask for any number of names. */
    push(r, owner->collections, list);
  }
  return list;
}

static ZxValue collection(ZxRuntime *r, Node *owner, CollectionKind kind) {
  int select = kind == OPTIONS && element_in(owner, "select");
  return list_of(r, owner,
                 kind == CHILD_NODES || kind == LABELS ? NODE_LIST
                 : select                              ? OPTIONS_COLLECTION
                 : kind == FORM_ELEMENTS || kind == FIELDSET_ELEMENTS
                     ? CONTROLS_COLLECTION
                 : kind == ALL_ELEMENTS ? ALL_COLLECTION
                                        : HTML_COLLECTION,
                 kind, zx_void(), zx_void());
}

/* What querySelectorAll found: it stays as it is. */
static ZxValue found_list(ZxRuntime *r, ZxValue items) {
  return list_new(r, NODE_LIST, NULL, FOUND, zx_void(), zx_void(), items);
}

static ZxValue list_at(ZxRuntime *r, ZxValue list, double index) {
  ZxValue items = list_items(r, list);
  return index >= 0 && index < (double)items.heap->length
             ? items.heap->items[(size_t)index]
             : zx_void();
}

/* The element with this id or name. A form may have several of one name. */
static ZxValue list_named(ZxRuntime *r, ZxValue list, ZxValue name) {
  int type = list_class(list);
  const ZxValue *state = list_state(list);
  char *text = zx_to_utf8(r, name);
  ZxValue found = zx_void();
  size_t count = 0;
  int several = type == CONTROLS_COLLECTION || type == ALL_COLLECTION;
  ZxValue items = several ? collect(r, unwrap(state[LIST_OWNER]),
                                    (CollectionKind)state[LIST_KIND].number, text)
                          : list_items(r, list);
  for (size_t i = 0; *text && i < items.heap->length; i++) {
    Node *n = unwrap(items.heap->items[i]);
    const char *own = attribute(n, "name");
    if (several || has_id(n, text) ||
        (own && !strcmp(own, text) && !n->xml && n->html.ns == HTML_NS_HTML)) {
      found = count++ ? found : n->self;
    }
  }
  free(text);
  if (count < 2 || !several) {
    return found;
  }
  Node *owner = unwrap(state[LIST_OWNER]);
  return type == CONTROLS_COLLECTION
             ? list_of(r, owner, RADIO_NODE_LIST, NAMED_CONTROLS, name, zx_void())
             : list_of(r, owner, HTML_COLLECTION, NAMED_IN_ALL, name, zx_void());
}

/* The value of a group of radio buttons is that of the checked one. */
static ZxValue radio_value(ZxRuntime *r, ZxValue list, const ZxValue *value) {
  ZxValue items = list_items(r, list);
  for (size_t i = 0; i < items.heap->length; i++) {
    Node *n = unwrap(items.heap->items[i]);
    if (!element_in(n, "input") || strcmp(input_type(n), "radio")) {
      continue;
    }
    const char *text = attribute(n, "value");
    ZxValue own = zx_utf8(r, text ? text : "on");
    if (value ? zx_same_value(own, zx_text(r, *value)) : is_checked(n)) {
      if (value) {
        put(r, n->self, "checked", zx_boolean(1));
      }
      return own;
    }
  }
  return zx_utf8(r, "");
}

/* `options[INDEX] = option`, or null to take one away. */
static void set_option_at(ZxRuntime *r, Node *select, double index, ZxValue value) {
  if (value.type == ZX_NULL || value.type == ZX_VOID) {
    remove_option(r, select, zx_number(index));
    return;
  }
  double length = (double)collect(r, select, OPTIONS, NULL).heap->length;
  if (index > length) {
    set_select(r, select, "length", zx_number(index));
  }
  add_option(r, select, value, index < length ? zx_number(index) : zx_null());
  if (index < length) {
    remove_option(r, select, zx_number(index + 1));
  }
}

static ZxValue list_prototype(ZxRuntime *, ZxValue);

/* Whether the class of a list has this member, which then goes before a name. */
static int list_member(ZxRuntime *r, ZxValue list, ZxValue key) {
  ZxValue proto = list_prototype(r, list);
  return proto.type == ZX_OBJECT && zx_has(r, proto, key);
}

static void list_write(ZxRuntime *r, ZxValue list, double index, ZxValue key,
                       const char *name, ZxValue value) {
  int type = list_class(list);
  Node *owner = zx_userdata_data(list_state(list)[LIST_OWNER], &node_class);
  if (type == OPTIONS_COLLECTION && index >= 0) {
    set_option_at(r, owner, index, value);
  } else if (type == OPTIONS_COLLECTION && token_in("length selectedIndex", name)) {
    set_select(r, owner, name, value);
  } else if (type == RADIO_NODE_LIST && !strcmp(name, "value")) {
    radio_value(r, list, &value);
  } else if (index >= 0) {
    char message[160];
    snprintf(message, sizeof message,
             "Failed to set an indexed property [%.0f] on '%s': Index property setter "
             "is not supported.",
             index, list_classes[type].name);
    dom_exception(r, "TypeError", message);
  } else if (!strcmp(name, "length")) {
    char message[160];
    snprintf(message, sizeof message,
             "Cannot set property length of #<%s> which has only a getter",
             list_classes[type].name);
    dom_exception(r, "TypeError", message);
  } else {
    write_own(r, &list.heap->items[2], key, value);
  }
}

static ZxValue list_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  ZxValue list = args[0], key = args[1];
  int type = list_class(list);
  double index = key.type == ZX_NUMBER ? key.number : -1;
  char name[64] = "";
  if (key.type != ZX_NUMBER) {
    member_name(key, name);
    index = named_index(name);
  }
  if (count == 3) {
    list_write(r, list, index, key, name, args[2]);
    return zx_void();
  }
  if (index >= 0) {
    return list_at(r, list, index);
  }
  if (!strcmp(name, "length")) {
    return zx_number((double)list_items(r, list).heap->length);
  }
  if (type == RADIO_NODE_LIST && !strcmp(name, "value")) {
    return radio_value(r, list, NULL);
  }
  if (type == OPTIONS_COLLECTION && !strcmp(name, "selectedIndex")) {
    Node *owner = unwrap(list_state(list)[LIST_OWNER]);
    return zx_number(option_index(owner, first_selected(owner)));
  }
  if (type == NODE_LIST || type == RADIO_NODE_LIST ||
      (type >= STRING_LIST && type <= SHEET_LIST) || key.type != ZX_STRING ||
      list_member(r, list, key)) {
    return zx_void();
  }
  return list_named(r, list, key);
}

/* Calls the program for every item, with THIS_VALUE if it gives one. */
static ZxValue list_each(ZxRuntime *r, ZxValue list, const ZxValue *args,
                         size_t count) {
  if (!count || args[0].type != ZX_FUNCTION) {
    char *text = zx_to_utf8(r, zx_text(r, count ? args[0] : zx_void())), message[160];
    int plain = count && (args[0].type == ZX_NUMBER || args[0].type == ZX_BOOLEAN);
    snprintf(message, sizeof message, "%s%s%.80s is not a function",
             plain ? zx_type_name(args[0]) : "", plain ? " " : "", text);
    free(text);
    dom_exception(r, "TypeError", message);
  }
  ZxValue live[] = {list, args[0], count > 1 ? args[1] : zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (double i = 0; i < field(r, list, "length").number; i++) {
    ZxValue given[] = {zx_get(r, list, zx_number(i)), zx_number(i), list};
    zx_call_this(r, live[1], live[2], given, 3);
  }
  r->roots = roots.parent;
  return zx_void();
}

/* What all lists can do. Returns 0 for any other method. */
static int list_walk(ZxRuntime *r, ZxValue list, const char *name, const ZxValue *args,
                     size_t count, ZxValue *result) {
  int keys = token_in("keys entries", name), items = token_in("values entries", name);
  if (keys || items) {
    *result = zx_list_iterator(r, list, keys, items);
    return 1;
  }
  if (strcmp(name, "forEach")) {
    return 0;
  }
  *result = list_each(r, list, args, count);
  return 1;
}

static ZxValue list_method(ZxRuntime *r, ZxValue list, const char *name,
                           const ZxValue *args, size_t count) {
  int type = list_class(list);
  ZxValue result = zx_void();
  if (list_walk(r, list, name, args, count, &result)) {
    return result;
  }
  if (type == ALL_COLLECTION && !count && !strcmp(name, "item")) {
    return zx_null();
  }
  need_arguments(r, list_classes[type].name, name, count, 1);
  if (type == OPTIONS_COLLECTION && !strcmp(name, "add")) {
    add_option(r, unwrap(list_state(list)[LIST_OWNER]), args[0],
               count > 1 ? args[1] : zx_null());
    return zx_void();
  }
  if (type == OPTIONS_COLLECTION && !strcmp(name, "remove")) {
    remove_option(r, unwrap(list_state(list)[LIST_OWNER]), args[0]);
    return zx_void();
  }
  if (!strcmp(name, "contains")) {
    ZxValue items = list_items(r, list), text = zx_text(r, args[0]);
    for (size_t i = 0; i < items.heap->length; i++) {
      if (zx_same_value(items.heap->items[i], text)) {
        return zx_boolean(1);
      }
    }
    return zx_boolean(0);
  }
  if (!strcmp(name, "namedItem")) {
    result = list_named(r, list, zx_text(r, args[0]));
  } else if (type == ALL_COLLECTION && args[0].type == ZX_STRING) {
    char text[64];
    member_name(args[0], text);
    double index = named_index(text);
    result = index < 0 ? list_named(r, list, args[0]) : list_at(r, list, index);
  } else {
    result = list_at(r, list, collection_index(r, args[0]));
  }
  return result.type == ZX_VOID ? zx_null() : result;
}

/* document.all(name) */
static ZxValue call_all(ZxRuntime *r, ZxValue list, const ZxValue *args, size_t count) {
  if (!count || args[0].type == ZX_VOID) {
    return zx_null();
  }
  ZxValue name = zx_text(r, args[0]);
  char text[64];
  member_name(name, text);
  double index = named_index(text);
  ZxValue found = index < 0 ? list_named(r, list, name) : list_at(r, list, index);
  return found.type == ZX_VOID ? zx_null() : found;
}

/* The attributes whose words are a list. */
static const struct {
  const char *property, *tags, *attribute, *supported;
} token_lists[] = {
    {"classList", NULL, "class", NULL},
    {"relList", "a area form", "rel", "noopener noreferrer opener"},
    {"relList", "link", "rel",
     "alternate apple-touch-icon apple-touch-icon-precomposed canonical "
     "compression-dictionary dns-prefetch icon manifest modulepreload next preconnect "
     "prefetch preload prerender stylesheet"},
    {"htmlFor", "output", "for", NULL},
    {"part", NULL, "part", NULL},
    {"sandbox", "iframe", "sandbox",
     "allow-downloads allow-forms allow-modals allow-orientation-lock "
     "allow-pointer-lock allow-popups allow-popups-to-escape-sandbox "
     "allow-presentation allow-same-origin allow-same-site-none-cookies allow-scripts "
     "allow-storage-access-by-user-activation allow-top-navigation "
     "allow-top-navigation-by-user-activation"},
    {"sizes", "link", "sizes", NULL},
    {"blocking", "link style script", "blocking", "render"}};

/* The place in token_lists of a property of NODE, or -1. */
static int token_list_named(Node *node, const char *name) {
  for (size_t i = 0; i < sizeof token_lists / sizeof *token_lists; i++) {
    if (!strcmp(name, token_lists[i].property) &&
        (!token_lists[i].tags || element_in(node, token_lists[i].tags) ||
         (svg_tag(node, "a") && !strcmp(name, "relList") &&
          token_in(token_lists[i].tags, "a")))) {
      return (int)i;
    }
  }
  return -1;
}

static const char *tokens_attribute(ZxValue list) {
  return token_lists[(int)list_state(list)[LIST_NAME].number].attribute;
}

static int token_index(ZxValue words, ZxValue word) {
  for (size_t i = 0; i < words.heap->length; i++) {
    if (zx_same_value(words.heap->items[i], word)) {
      return (int)i;
    }
  }
  return -1;
}

/* Every word of the attribute once. */
static ZxValue token_words(ZxRuntime *r, ZxValue list) {
  const char *text =
      attribute(unwrap(list_state(list)[LIST_OWNER]), tokens_attribute(list));
  const char *space = " \t\n\r\f";
  ZxValue words = zx_array(r, NULL, 0);
  while (text && *(text += strspn(text, space))) {
    size_t size = strcspn(text, space);
    ZxValue word = zx_utf8_bytes(r, text, size);
    if (token_index(words, word) < 0) {
      push(r, words, word);
    }
    text += size;
  }
  return words;
}

static void token_store(ZxRuntime *r, ZxValue list, ZxValue words) {
  Node *node = unwrap(list_state(list)[LIST_OWNER]);
  const char *name = tokens_attribute(list);
  if (!words.heap->length && !attribute(node, name)) {
    return;
  }
  ZxValue text = zx_utf8(r, ""), space = zx_utf8(r, " ");
  for (size_t i = 0; i < words.heap->length; i++) {
    text = zx_join_strings(r, i ? zx_join_strings(r, text, space) : text,
                           words.heap->items[i]);
  }
  write_attribute(r, node, name, text, 0);
}

static ZxValue token_word(ZxRuntime *r, const char *method, ZxValue value) {
  ZxValue word = zx_text(r, value);
  if (!word.heap->length) {
    failed(r, "SyntaxError", "DOMTokenList", method,
           "The token provided must not be empty.");
  }
  for (size_t i = 0; i < word.heap->length; i++) {
    if (word.heap->text[i] < 128 && html_space((unsigned char)word.heap->text[i])) {
      char *text = zx_to_utf8(r, word), why[300];
      snprintf(why, sizeof why,
               "The token provided ('%.200s') contains HTML space characters, which "
               "are not valid in tokens.",
               text);
      free(text);
      failed(r, "InvalidCharacterError", "DOMTokenList", method, why);
    }
  }
  return word;
}

static ZxValue token_method(ZxRuntime *r, ZxValue list, const char *name,
                            const ZxValue *args, size_t count) {
  static const char *const type = "DOMTokenList";
  ZxValue result = zx_void();
  if (list_walk(r, list, name, args, count, &result)) {
    return result;
  }
  if (!strcmp(name, "toString")) {
    return field(r, list, "value");
  }
  int adds = !strcmp(name, "add"), removes = !strcmp(name, "remove");
  need_arguments(r, type, name, count,
                 adds || removes            ? 0
                 : !strcmp(name, "replace") ? 2
                                            : 1);
  if (!strcmp(name, "supports")) {
    const char *known = token_lists[(int)list_state(list)[LIST_NAME].number].supported;
    if (!known) {
      failed(r, "TypeError", type, name, "DOMTokenList has no supported tokens.");
    }
    char *word = zx_to_utf8(r, zx_text(r, args[0]));
    for (char *p = word; *p; p++) {
      *p = (char)html_ascii_lower((unsigned char)*p);
    }
    int supported = *word && !strpbrk(word, " \t\n\r\f") && token_in(known, word);
    free(word);
    return zx_boolean(supported);
  }
  ZxValue words = token_words(r, list);
  if (!strcmp(name, "item")) {
    double index = collection_index(r, args[0]);
    return index < (double)words.heap->length ? words.heap->items[(size_t)index]
                                              : zx_null();
  }
  if (!strcmp(name, "contains")) {
    return zx_boolean(token_index(words, zx_text(r, args[0])) >= 0);
  }
  ZxValue given[2] = {zx_void(), zx_void()};
  if (adds || removes) {
    /* A wrong word among them changes nothing. */
    for (size_t i = 0; i < count; i++) {
      token_word(r, name, args[i]);
    }
    for (size_t i = 0; i < count; i++) {
      ZxValue word = zx_text(r, args[i]);
      int at = token_index(words, word);
      if (adds && at < 0) {
        push(r, words, word);
      } else if (removes && at >= 0) {
        remove_index(words, (size_t)at);
      }
    }
    token_store(r, list, words);
    return zx_void();
  }
  given[0] = token_word(r, name, args[0]);
  int at = token_index(words, given[0]);
  if (!strcmp(name, "replace")) {
    given[1] = token_word(r, name, args[1]);
    if (at < 0) {
      return zx_boolean(0);
    }
    int other = token_index(words, given[1]);
    words.heap->items[at] = given[1];
    if (other >= 0 && other != at) {
      remove_index(words, (size_t)(other > at ? other : at));
      words.heap->items[other > at ? at : other] = given[1];
    }
    token_store(r, list, words);
    return zx_boolean(1);
  }
  /* toggle, whose second argument decides if it is there */
  int forced = count > 1 && args[1].type != ZX_VOID;
  int on = forced ? zx_truth(args[1]) : at < 0;
  if (on == (at >= 0)) {
    return zx_boolean(on);
  }
  if (on) {
    push(r, words, given[0]);
  } else {
    remove_index(words, (size_t)at);
  }
  token_store(r, list, words);
  return zx_boolean(on);
}

static ZxValue token_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  ZxValue list = args[0], key = args[1];
  double index = key.type == ZX_NUMBER ? key.number : -1;
  char name[64] = "";
  if (key.type != ZX_NUMBER) {
    member_name(key, name);
    index = named_index(name);
  }
  int value = !strcmp(name, "value");
  if (count == 3 && value) {
    write_attribute(r, unwrap(list_state(list)[LIST_OWNER]), tokens_attribute(list),
                    zx_text(r, args[2]), 0);
  } else if (count == 3) {
    list_write(r, list, index, key, name, args[2]);
  } else if (value) {
    const char *text =
        attribute(unwrap(list_state(list)[LIST_OWNER]), tokens_attribute(list));
    return zx_utf8(r, text ? text : "");
  } else if (index >= 0 || !strcmp(name, "length")) {
    ZxValue words = token_words(r, list);
    return index < 0                            ? zx_number((double)words.heap->length)
           : index < (double)words.heap->length ? words.heap->items[(size_t)index]
                                                : zx_void();
  }
  return zx_void();
}

/* The words of the attribute with this place in token_lists. */
static ZxValue token_list(ZxRuntime *r, Node *node, int number) {
  if (node->collections.type == ZX_VOID) {
    node->collections = zx_array(r, NULL, 0);
  }
  ZxValue name = zx_number(number);
  ZxHeap *known = node->collections.heap;
  for (size_t i = 0; i < known->length; i++) {
    const ZxValue *state = list_state(known->items[i]);
    if (state[LIST_KIND].number == WORDS && state[LIST_NAME].number == number) {
      return known->items[i];
    }
  }
  ZxValue state[LIST_PARTS] = {
      [LIST_OWNER] = node->self, [LIST_KIND] = zx_number(WORDS),
      [LIST_NAME] = name,        [LIST_SPACE] = zx_void(),
      [LIST_ITEMS] = zx_void(),  [LIST_VERSION] = zx_number(-1)};
  ZxValue list = zx_userdata(r, &list_classes[TOKEN_LIST], NULL,
                             zx_native_closure(r, token_access, state, LIST_PARTS));
  push(r, node->collections, list);
  return list;
}

static ZxValue property_of(ZxRuntime *r, ZxValue value, int writable, int enumerable) {
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "value", value);
  put(r, desc, "writable", zx_boolean(writable));
  put(r, desc, "enumerable", zx_boolean(enumerable));
  put(r, desc, "configurable", zx_boolean(1));
  return desc;
}

/* Adds the keys of the fields that a program gave an object of the host. */
static void own_keys(ZxRuntime *r, ZxValue object, ZxValue keys) {
  ZxValue fields = object.heap->items[2];
  if (fields.type == ZX_OBJECT) {
    ZxValue own = zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_KEYS), &fields, 1);
    for (size_t i = 0; i < own.heap->length; i++) {
      push(r, keys, own.heap->items[i]);
    }
  }
}

/* The names that a program sees as keys of a list, after the positions. */
static void list_names(ZxRuntime *r, ZxValue list, ZxValue keys) {
  int type = list_class(list);
  if (type == NODE_LIST || type == RADIO_NODE_LIST || type >= TOKEN_LIST) {
    return;
  }
  ZxValue items = list_items(r, list);
  for (size_t i = 0; i < items.heap->length; i++) {
    Node *n = unwrap(items.heap->items[i]);
    const char *names[] = {attribute(n, "id"), n->xml || n->html.ns != HTML_NS_HTML
                                                   ? NULL
                                                   : attribute(n, "name")};
    for (size_t j = 0; j < 2; j++) {
      ZxValue name = names[j] && *names[j] ? zx_utf8(r, names[j]) : zx_void();
      if (name.type == ZX_STRING && token_index(keys, name) < 0) {
        push(r, keys, name);
      }
    }
  }
}

/* What `Object.keys(list)` and `list.hasOwnProperty(key)` see. Returns 0 where the list
 * has nothing to add to its class and its own fields. */
static int list_operation(ZxRuntime *r, int operation, const ZxValue *args,
                          size_t count, ZxValue *result) {
  ZxValue list = args[0];
  if (operation == ZX_OPERATION_OWN_KEYS) {
    *result = zx_array(r, NULL, 0);
    double length = field(r, list, "length").number;
    for (double i = 0; i < length; i++) {
      push(r, *result, zx_text(r, zx_number(i)));
    }
    list_names(r, list, *result);
    own_keys(r, list, *result);
    return 1;
  }
  if (operation != ZX_OPERATION_OWN_PROPERTY || count < 2 || zx_is_symbol(args[1])) {
    return 0;
  }
  char name[64];
  member_name(zx_text(r, args[1]), name);
  int index = named_index(name) >= 0;
  if (!index && (list_class(list) >= TOKEN_LIST || !strcmp(name, "length"))) {
    return 0;
  }
  ZxValue pair[] = {list, zx_text(r, args[1])};
  ZxValue value = zx_call(r, list.heap->items[0], pair, 2);
  if (value.type == ZX_VOID) {
    return 0;
  }
  *result = property_of(r, value, 0,
                        index || (list_class(list) != HTML_COLLECTION &&
                                  list_class(list) != ALL_COLLECTION));
  return 1;
}
