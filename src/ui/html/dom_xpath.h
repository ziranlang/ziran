/* XPath evaluation projects the live tree into libxml for one query. Retain
 * only original DOM handles in the result. Snapshots survive tree mutations,
 * while iterators check the version of the tree that produced them. */
#include <libxml/xpathInternals.h>

/* XPathResult.resultType values in Web IDL order. */
enum {
  XP_ANY,
  XP_NUMERIC,
  XP_TEXT,
  XP_LOGICAL,
  XP_ITERATOR,
  XP_ORDERED_ITERATOR,
  XP_SNAPSHOT,
  XP_ORDERED_SNAPSHOT,
  XP_ANY_NODE,
  XP_FIRST_NODE
};

static int xpath_iterator(unsigned type) {
  return type == XP_ITERATOR || type == XP_ORDERED_ITERATOR;
}

enum { XP_TYPE, XP_VALUE, XP_ROOT, XP_VERSION, XP_CURSOR, XP_SLOTS };

enum {
  XP_RESULT,
  XP_NUMBER,
  XP_STRING,
  XP_BOOLEAN,
  XP_SINGLE,
  XP_INVALID,
  XP_LENGTH,
  XP_ITERATE,
  XP_ITEM
};

static const char *const xpath_members[] = {
    "resultType",     "numberValue",     "stringValue",
    "booleanValue",   "singleNodeValue", "invalidIteratorState",
    "snapshotLength", "iterateNext",     "snapshotItem"};

static ZxValue xpath_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  ZxValue *call = args[1].heap->items;
  ZxValue keys[] = {call[0], host_state(r).heap->items[HOST_XPATH_KEY]};
  ZxValue data = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (data.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue *state = data.heap->items, value = state[XP_VALUE];
  int type = (int)state[XP_TYPE].number;
  if (op == XP_RESULT) {
    return state[XP_TYPE];
  }
  if (op == XP_INVALID || op == XP_ITERATE) {
    int iterator = xpath_iterator(type);
    int changed =
        iterator && unwrap(state[XP_ROOT])->xpath_version != state[XP_VERSION].number;
    if (op == XP_INVALID) {
      return zx_boolean(changed);
    }
    if (changed) {
      dom_exception(r, "InvalidStateError", "The tree changed after XPath evaluation");
    }
    if (iterator) {
      size_t index = (size_t)state[XP_CURSOR].number;
      if (index >= value.heap->length) {
        return zx_null();
      }
      state[XP_CURSOR] = zx_number(index + 1);
      return value.heap->items[index];
    }
  } else if ((op == XP_LENGTH || op == XP_ITEM) &&
             (type == XP_SNAPSHOT || type == XP_ORDERED_SNAPSHOT)) {
    if (op == XP_LENGTH) {
      return zx_number(value.heap->length);
    }
    need_arguments(r, "XPathResult", "snapshotItem", args[1].heap->length - 1, 1);
    size_t index = (size_t)collection_index(r, call[1]);
    return index < value.heap->length ? value.heap->items[index] : zx_null();
  } else if ((op == XP_NUMBER && type == XP_NUMERIC) ||
             (op == XP_STRING && type == XP_TEXT) ||
             (op == XP_BOOLEAN && type == XP_LOGICAL) ||
             (op == XP_SINGLE && (type == XP_ANY_NODE || type == XP_FIRST_NODE))) {
    return value;
  }
  dom_exception(r, "TypeError", "Incompatible XPath result type");
}

static ZxValue xpath_node(ZxRuntime *r, xmlNode *node) {
  if (node->type == XML_NAMESPACE_DECL) {
    return zx_void();
  }
  if (node->type == XML_ATTRIBUTE_NODE) {
    char *name = xml_qualified(node->ns ? node->ns->prefix : NULL, node->name);
    ZxValue attr = attr_of(r, node->parent->_private, name);
    free(name);
    return attr;
  }
  return node->_private ? handle(node->_private) : zx_void();
}

/* XPath syntax failures are DOM exceptions (legacy code 12). A language
 * SyntaxError has a different prototype and no DOM code. */
static _Noreturn void xpath_error(ZxRuntime *r, const char *name, int code,
                                  const char *message) {
  ZxValue error = dom_named_error(r, name, zx_utf8(r, message));
  put(r, error, "code", zx_number(code));
  zx_throw(r, error);
}

/* Resolve namespace prefixes at createExpression time. Only QName tokens have a
 * single colon. Skip literals and axis separators, leaving validation to libxml. */
static ZxValue xpath_bindings(ZxRuntime *r, ZxValue source, ZxValue resolver) {
  ZxValue bindings = zx_array(r, NULL, 0);
  ZxValue live[] = {source, bindings, zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  const uint16_t *text = source.heap->text;
  size_t length = source.heap->length;
  for (size_t i = 0; i < length; i++) {
    if (text[i] == '\'' || text[i] == '"') {
      uint16_t quote = text[i];
      while (++i < length && text[i] != quote) {
      }
      continue;
    }
    if (text[i] != ':') {
      continue;
    }
    if (i + 1 < length && text[i + 1] == ':') {
      i++;
      continue;
    }
    size_t start = i;
    while (start > 0 && (text[start - 1] >= 128 || isalnum(text[start - 1]) ||
                         text[start - 1] == '_' || text[start - 1] == '.' ||
                         text[start - 1] == '-')) {
      start--;
    }
    if (start == i) {
      continue;
    }
    ZxValue prefix = zx_string(r, text + start, i - start), uri = zx_null();
    live[2] = prefix;
    if (resolver.type == ZX_FUNCTION) {
      uri = zx_call_this(r, resolver, zx_void(), &prefix, 1);
    } else if (webidl_object(resolver)) {
      ZxValue lookup = field(r, resolver, "lookupNamespaceURI");
      if (lookup.type == ZX_FUNCTION) {
        uri = zx_call_this(r, lookup, resolver, &prefix, 1);
      }
    }
    if (uri.type == ZX_VOID || uri.type == ZX_NULL) {
      xpath_error(r, "NamespaceError", 14, "Unresolved XPath namespace prefix");
    }
    uri = zx_text(r, uri);
    if (!uri.heap->length) {
      xpath_error(r, "NamespaceError", 14, "Empty XPath namespace URI");
    }
    push(r, bindings, prefix);
    push(r, bindings, uri);
  }
  r->roots = roots.parent;
  return bindings;
}

static void xpath_free(void *data) {
  xmlXPathFreeCompExpr(data);
}

static const ZxClass xpath_code_class = {"Compiled XPath", xpath_free, NULL};

static ZxValue xpath_compile(ZxRuntime *r, ZxValue source, ZxValue resolver) {
  source = zx_text(r, source);
  ZxValue bindings = xpath_bindings(r, source, resolver);
  char *expression = zx_to_utf8(r, source);
  xmlXPathCompExpr *code = xmlXPathCompile(BAD_CAST expression);
  free(expression);
  if (!code) {
    xpath_error(r, "SyntaxError", 12, "Invalid XPath");
  }
  return zx_userdata(r, &xpath_code_class, code, bindings);
}

static ZxValue xpath_object(ZxRuntime *r, const char *name, ZxValue state,
                            ZxValue proto) {
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_XPATH_KEY],
                    zx_utf8(r, name), state, proto};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
}

static ZxValue xpath_run(ZxRuntime *r, ZxValue program, Node *context, unsigned type) {
  if (type > XP_FIRST_NODE) {
    dom_exception(r, "NotSupportedError", "Unknown XPath result type");
  }
  Node *root = tree_root(context), *element = root;
  if (root->html.type == HTML_DOCUMENT) {
    element = first(root);
    while (element && element->html.type != HTML_ELEMENT) {
      element = next(element);
    }
  }
  if (!element || element->html.type != HTML_ELEMENT) {
    dom_exception(r, "NotSupportedError",
                  "XPath requires a tree with a document element");
  }
  xmlDoc *doc = xmlNewDoc(BAD_CAST "1.0");
  if (!doc) {
    zx_error("cannot allocate XPath document");
  }
  if (root->html.type == HTML_DOCUMENT) {
    doc->_private = root;
  }
  XmlProjection projection = {.context = context};
  project_xml(element, doc, NULL, &projection, 0);
  xmlNode *target =
      context->html.type == HTML_DOCUMENT ? (xmlNode *)doc : projection.target;
  if (!target) {
    xmlFreeDoc(doc);
    dom_exception(r, "NotSupportedError", "Unsupported XPath context");
  }
  xmlXPathContext *scope = xmlXPathNewContext(doc);
  if (!scope) {
    xmlFreeDoc(doc);
    zx_error("cannot allocate XPath context");
  }
  scope->node = target;
  ZxHeap *bindings = program.heap->items[0].heap;
  for (size_t i = 0; i < bindings->length; i += 2) {
    char *prefix = zx_to_utf8(r, bindings->items[i]);
    char *uri = zx_to_utf8(r, bindings->items[i + 1]);
    int failed = xmlXPathRegisterNs(scope, BAD_CAST prefix, BAD_CAST uri);
    free(prefix);
    free(uri);
    if (failed) {
      xmlXPathFreeContext(scope);
      xmlFreeDoc(doc);
      xpath_error(r, "NamespaceError", 14, "Invalid XPath namespace");
    }
  }
  xmlXPathObject *value =
      xmlXPathCompiledEval(zx_userdata_data(program, &xpath_code_class), scope);
  xmlXPathFreeContext(scope);
  if (!value) {
    xmlFreeDoc(doc);
    xpath_error(r, "SyntaxError", 12, "Invalid XPath");
  }
  if (type == XP_ANY) {
    type = value->type == XPATH_NUMBER    ? XP_NUMERIC
           : value->type == XPATH_STRING  ? XP_TEXT
           : value->type == XPATH_BOOLEAN ? XP_LOGICAL
                                          : XP_ITERATOR;
  }
  ZxValue result = zx_void();
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  if (type == XP_NUMERIC) {
    result = zx_number(xmlXPathCastToNumber(value));
  } else if (type == XP_TEXT) {
    xmlChar *text = xmlXPathCastToString(value);
    result = zx_utf8(r, (const char *)text);
    xmlFree(text);
  } else if (type == XP_LOGICAL) {
    result = zx_boolean(xmlXPathCastToBoolean(value));
  } else if (value->type == XPATH_NODESET) {
    xmlNodeSet *set = value->nodesetval;
    int length = set ? set->nodeNr : 0;
    if (length > 1 && (type == XP_ORDERED_ITERATOR || type == XP_ORDERED_SNAPSHOT ||
                       type == XP_FIRST_NODE)) {
      xmlXPathNodeSetSort(set);
    }
    if (type >= XP_ANY_NODE) {
      result = length ? xpath_node(r, set->nodeTab[0]) : zx_null();
    } else {
      result = zx_array(r, NULL, 0);
      for (int i = 0; i < length; i++) {
        ZxValue item = xpath_node(r, set->nodeTab[i]);
        if (item.type == ZX_VOID) {
          result = zx_void();
          break;
        }
        push(r, result, item);
      }
    }
  }
  xmlXPathFreeObject(value);
  xmlFreeDoc(doc);
  if (result.type == ZX_VOID) {
    r->roots = roots.parent;
    dom_exception(r, "TypeError", "XPath did not return a set of DOM nodes");
  }
  ZxValue data[XP_SLOTS] = {zx_number(type), result,
                            xpath_iterator(type) ? root->self : zx_void(),
                            zx_number(root->xpath_version), zx_number(0)};
  result = xpath_object(r, "XPathResult", zx_array(r, data, XP_SLOTS),
                        class_prototype(r, class_fields(r), "XPathResult"));
  r->roots = roots.parent;
  return result;
}

static void init_xpath_result(ZxRuntime *r, ZxValue fields) {
  static const char *const types[] = {"ANY_TYPE",
                                      "NUMBER_TYPE",
                                      "STRING_TYPE",
                                      "BOOLEAN_TYPE",
                                      "UNORDERED_NODE_ITERATOR_TYPE",
                                      "ORDERED_NODE_ITERATOR_TYPE",
                                      "UNORDERED_NODE_SNAPSHOT_TYPE",
                                      "ORDERED_NODE_SNAPSHOT_TYPE",
                                      "ANY_UNORDERED_NODE_TYPE",
                                      "FIRST_ORDERED_NODE_TYPE"};
  ZxValue ctor = field(r, fields, "XPathResult"), proto = field(r, ctor, "prototype");
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    ZxValue desc = property_of(r, zx_number(i), 0, 1), key = zx_utf8(r, types[i]);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, ctor, key, desc);
    define_with(r, proto, key, desc);
  }
  for (int i = 0; i < XP_ITERATE; i++) {
    webidl_getter(r, proto, xpath_members[i], xpath_member, i);
  }
  for (int i = XP_ITERATE; i <= XP_ITEM; i++) {
    put(r, proto, xpath_members[i],
        receiver_function(r, xpath_member, zx_number(i), xpath_members[i],
                          i == XP_ITEM));
  }
}

static ZxValue xpath_evaluator(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue construct_xpath_evaluator(ZxRuntime *r, ZxValue ctor) {
  return xpath_object(r, "XPathEvaluator", zx_boolean(1), field(r, ctor, "prototype"));
}

static ZxValue xpath_method(ZxRuntime *r, const char *name, const ZxValue *args,
                            size_t count) {
  if (!strcmp(name, "createNSResolver")) {
    if (!count || !zx_userdata_data(args[0], &node_class)) {
      dom_exception(r, "TypeError", "Expected a namespace resolver node");
    }
    return args[0];
  }
  int evaluate = !strcmp(name, "evaluate");
  need_arguments(r, "XPathEvaluator", name, count, evaluate ? 2 : 1);
  if (evaluate && !zx_userdata_data(args[1], &node_class)) {
    dom_exception(r, "TypeError", "Expected an XPath context node");
  }
  size_t slot = evaluate ? 2 : 1;
  ZxValue resolver = count > slot ? args[slot] : zx_void();
  if (resolver.type != ZX_VOID && resolver.type != ZX_NULL &&
      !webidl_object(resolver)) {
    dom_exception(r, "TypeError", "Expected a namespace resolver");
  }
  unsigned type =
      evaluate && count > 3 ? (uint16_t)collection_index(r, args[3]) : XP_ANY;
  ZxValue code = xpath_compile(r, args[0], resolver);
  ZxRoots roots = {r->roots, &code, 1};
  r->roots = &roots;
  ZxValue result =
      evaluate ? xpath_run(r, code, unwrap(args[1]), type)
               : xpath_object(r, "XPathExpression", code,
                              class_prototype(r, class_fields(r), "XPathExpression"));
  r->roots = roots.parent;
  return result;
}

static ZxValue xpath_operation(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  ZxValue keys[] = {call[0], host_state(r).heap->items[HOST_XPATH_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (args[0].type == ZX_STRING && state.type == ZX_BOOLEAN) {
    char method[64];
    member_name(args[0], method);
    return xpath_method(r, method, call + 1, n);
  }
  if (args[0].type != ZX_VOID || !zx_userdata_data(state, &xpath_code_class)) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (!n || !zx_userdata_data(call[1], &node_class)) {
    dom_exception(r, "TypeError", "Expected an XPath context node");
  }
  unsigned type = n > 1 ? (uint16_t)collection_index(r, call[2]) : XP_ANY;
  return xpath_run(r, state, unwrap(call[1]), type);
}

static void init_xpath_evaluator(ZxRuntime *r, ZxValue fields) {
  ZxValue proto = class_prototype(r, fields, "XPathEvaluator");
  static const char *const names[] = {"createExpression", "createNSResolver",
                                      "evaluate"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    put(r, proto, names[i],
        receiver_function(r, xpath_operation, zx_utf8(r, names[i]), names[i],
                          i == 2 ? 2 : 1));
  }
  proto = class_prototype(r, fields, "XPathExpression");
  put(r, proto, "evaluate",
      receiver_function(r, xpath_operation, zx_void(), "evaluate", 1));
}
