/* A definition holds a class that extends HTMLElement as CE_INIT, without properties,
 * or the initializer and static members of a class of a program with types. Definitions
 * and registries belong to their document or scoped root. Keep the initializer and
 * static data in traced captures so detached instances retain class identity without
 * depending on a process-wide table. */
#include "zx/heap.h"

enum { CE_INIT, CE_PROPERTIES, CE_BASE, CE_NAME, CE_REGISTRY, CE_OBSERVED };

enum { REG_DEFINITIONS, REG_ROOTS, REG_PROMISES };

enum { CE_MOVE_PRESERVE = 1, CE_MOVE_RECONNECT };

static const ZxClass registry_class = {"CustomElementRegistry", NULL, NULL};

static ZxValue *registry_data(ZxValue registry) {
  return registry.heap->items[0].heap->items;
}

static ZxValue custom_registry(Node *node) {
  for (Node *n = node; n; n = parent(n)) {
    if (n->registry.type == ZX_USERDATA) {
      return n->registry;
    }
  }
  return zx_null();
}

static int custom_is_connected(Node *node) {
  Node *root = tree_root(node);
  while (root->shadow_host.type == ZX_USERDATA) {
    root = tree_root(unwrap(root->shadow_host));
  }
  return root->html.type == HTML_DOCUMENT;
}

/* The class of a definition, as the program knows it. */
static ZxValue custom_class(ZxValue definition) {
  return definition.type == ZX_FUNCTION &&
                 definition.heap->items[CE_PROPERTIES].type == ZX_VOID
             ? definition.heap->items[CE_INIT]
             : definition;
}

static void custom_callback(ZxRuntime *r, Node *node, const char *name,
                            const ZxValue *args, size_t count) {
  ZxValue type = custom_class(node->definition);
  if (type.heap != node->definition.heap) {
    ZxValue method = field(r, field(r, type, "prototype"), name);
    if (method.type == ZX_FUNCTION) {
      zx_call_this(r, method, node->self, args, count);
    }
    return;
  }
  ZxValue callback = read_own(r, node->self.heap->items[2], zx_utf8(r, name));
  if (callback.type == ZX_FUNCTION) {
    zx_call(r, callback, args, count);
  }
}

static void custom_form_state(ZxRuntime *r, Node *node) {
  if (!node->form_associated || node->initializing) {
    return;
  }
  Node *owner = form_owner(node);
  if (owner != zx_userdata_data(node->associated_form, &node_class)) {
    node->associated_form = handle(owner);
    custom_callback(r, node, "formAssociatedCallback", &node->associated_form, 1);
  }
  if (disabled(node) != node->custom_disabled) {
    node->custom_disabled = !node->custom_disabled;
    ZxValue state = zx_boolean(node->custom_disabled);
    custom_callback(r, node, "formDisabledCallback", &state, 1);
  }
}

static void custom_attribute(ZxRuntime *r, Node *node, const char *key, ZxValue old) {
  ZxValue names = node->definition.heap->items[CE_OBSERVED];
  for (size_t i = 0; i < names.heap->length; i++) {
    ZxValue name = names.heap->items[i];
    char *text = zx_to_utf8(r, name);
    int match = !strcasecmp(text, key);
    free(text);
    if (match) {
      const char *value = attribute(node, key);
      ZxValue args[] = {name, old, value ? zx_utf8(r, value) : zx_null(), zx_null()};
      custom_callback(r, node, "attributeChangedCallback", args, 4);
      break;
    }
  }
  custom_form_state(r, node);
}

/* Makes NODE an element such as `<button is="…">` without that attribute. */
static void customize(Node *node, char *name) {
  free(node->is);
  node->html.is = node->is = name;
}

static const char *customized_name(Node *node) {
  return node->is ? node->is : attribute(node, "is");
}

static void custom_upgrade(ZxRuntime *r, Node *node, ZxValue registry) {
  if (registry.type != ZX_USERDATA || node->definition.type != ZX_VOID) {
    return;
  }
  int autonomous = strchr(node->html.name, '-') != NULL;
  const char *name = autonomous ? node->html.name : customized_name(node);
  if (!name) {
    return;
  }
  ZxValue ctor = field(r, registry_data(registry)[REG_DEFINITIONS], name);
  if (ctor.type != ZX_FUNCTION) {
    return;
  }
  ZxValue *def = ctor.heap->items;
  if (autonomous != (def[CE_BASE].type == ZX_NULL) ||
      (!autonomous && !zx_same_value(def[CE_BASE], zx_utf8(r, node->html.name)))) {
    return;
  }
  node->definition = ctor;
  node->registry = registry;
  ZxValue type = custom_class(ctor);
  int plain = type.heap != ctor.heap;
  node->form_associated = autonomous && zx_truth(field(r, type, "formAssociated"));
  /* Callbacks may replace the whole attribute arena. Snapshot before executing
   * user code, including the constructor. */
  ZxValue initial = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &initial, 1};
  r->roots = &roots;
  if (def[CE_OBSERVED].heap->length) {
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      ZxValue key = zx_utf8(r, a->name);
      for (size_t i = 0; i < def[CE_OBSERVED].heap->length; i++) {
        if (zx_same_value(key, def[CE_OBSERVED].heap->items[i])) {
          push(r, initial, key);
          push(r, initial, zx_utf8(r, a->value));
          break;
        }
      }
    }
  }
  ZxValue result;
  node->initializing = 1;
  int ok;
  if (plain) {
    ZxValue upgrades = host_state(r).heap->items[HOST_UPGRADES];
    ZxValue pair[] = {type, node->self},
            construct[] = {type, zx_array(r, NULL, 0), type};
    size_t depth = upgrades.heap->length;
    push(r, upgrades, zx_array(r, pair, 2));
    ok = zx_protected_call(r, zx_builtin(r, ZX_BUILTIN_CONSTRUCT), construct, 3,
                           &result);
    host_state(r).heap->items[HOST_UPGRADES].heap->length = depth;
  } else {
    ok = zx_protected_call(r, def[CE_INIT], &node->self, 1, &result);
  }
  node->initializing = 0;
  if (!ok) {
    node->definition = zx_null();
    node->form_associated = 0;
    r->roots = roots.parent;
    zx_throw(r, result);
  }
  for (size_t i = 0; i < initial.heap->length; i += 2) {
    ZxValue args[] = {initial.heap->items[i], zx_null(), initial.heap->items[i + 1],
                      zx_null()};
    custom_callback(r, node, "attributeChangedCallback", args, 4);
  }
  r->roots = roots.parent;
}

static void custom_candidates(ZxRuntime *r, Node *root, ZxValue nodes) {
  for (Node *n = root; n; n = following(root, n)) {
    if (n->html.type != HTML_ELEMENT || n->html.ns != HTML_NS_HTML) {
      continue;
    }
    if (strchr(n->html.name, '-') || customized_name(n) ||
        n->definition.type == ZX_FUNCTION) {
      push(r, nodes, n->self);
    }
    if (n->shadow.type == ZX_USERDATA) {
      custom_candidates(r, unwrap(n->shadow), nodes);
    }
  }
}

/* Snapshot references before invoking any reactions. The callback may move or
 * remove siblings and nested calls must see the updated connection state. */
static void custom_tree(ZxRuntime *r, Node *root, int move) {
  ZxValue nodes = zx_array(r, NULL, 0);
  ZxValue live[] = {root->self, nodes};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  custom_candidates(r, root, nodes);
  for (size_t i = 0; i < nodes.heap->length; i++) {
    Node *node = unwrap(nodes.heap->items[i]);
    custom_upgrade(r, node, custom_registry(node));
    if (node->definition.type != ZX_FUNCTION || node->initializing) {
      continue;
    }
    custom_form_state(r, node);
    int connected = custom_is_connected(node);
    if (move && connected && node->custom_connected) {
      if (move == CE_MOVE_PRESERVE &&
          field(r, node->self, "connectedMoveCallback").type == ZX_FUNCTION) {
        custom_callback(r, node, "connectedMoveCallback", NULL, 0);
        continue;
      }
      node->custom_connected = 0;
      custom_callback(r, node, "disconnectedCallback", NULL, 0);
      connected = custom_is_connected(node);
    }
    if (connected != node->custom_connected) {
      node->custom_connected = connected;
      custom_callback(r, node, connected ? "connectedCallback" : "disconnectedCallback",
                      NULL, 0);
    }
  }
  r->roots = roots.parent;
}

static ZxValue custom_construct(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  ZxValue *def = fn.heap->items;
  if (def[CE_NAME].type != ZX_STRING) {
    dom_exception(r, "TypeError", "unregistered custom element");
  }
  Node *node =
      create_element(r, def[CE_BASE].type == ZX_NULL ? def[CE_NAME] : def[CE_BASE]);
  if (def[CE_BASE].type == ZX_STRING) {
    customize(node, zx_to_utf8(r, def[CE_NAME]));
  }
  node->registry = def[CE_REGISTRY];
  custom_tree(r, node, 0);
  return node->self;
}

static ZxValue element_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Illegal constructor");
}

/* What `super()` of a class that extends HTMLElement returns: the element that is being
 * upgraded, or a new one with the name that the class is defined for. */
static int element_construct(ZxRuntime *r, ZxValue target, ZxValue type,
                             ZxValue *result) {
  if (r->natives[target.heap->function].function != element_constructor) {
    return 0;
  }
  ZxValue upgrades = host_state(r).heap->items[HOST_UPGRADES];
  size_t last = upgrades.heap->length;
  if (last && upgrades.heap->items[last - 1].heap->items[0].heap == type.heap) {
    *result = upgrades.heap->items[last - 1].heap->items[1];
    /* A second element of the same class in its constructor is a new one. */
    upgrades.heap->items[last - 1].heap->items[0] = zx_void();
    return 1;
  }
  Node *doc = unwrap(host_state(r).heap->items[0]);
  ZxValue all = registry_data(doc->registry)[REG_DEFINITIONS];
  for (size_t i = 0; i < all.heap->length; i++) {
    ZxValue definition = all.heap->items[i];
    ZxValue *def = definition.heap->items;
    if (custom_class(definition).heap != type.heap) {
      continue;
    }
    Node *node = create_element(r, def[CE_BASE].type == ZX_NULL ? all.heap->keys[i]
                                                                : def[CE_BASE]);
    if (def[CE_BASE].type == ZX_STRING) {
      customize(node, zx_to_utf8(r, all.heap->keys[i]));
    }
    node->registry = def[CE_REGISTRY];
    node->definition = definition;
    node->form_associated =
        def[CE_BASE].type == ZX_NULL && zx_truth(field(r, type, "formAssociated"));
    *result = node->self;
    return 1;
  }
  ZxValue name = field(r, target, "name");
  char *text = zx_to_utf8(r, zx_text(r, name)), message[128];
  snprintf(message, sizeof message, "Failed to construct '%.60s': Illegal constructor",
           text);
  free(text);
  dom_exception(r, "TypeError", message);
}

static ZxValue custom_instance(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)r;
  Node *node = count ? zx_userdata_data(args[0], &node_class) : NULL;
  ZxValue base = fn.heap->items[0];
  if (!node || node->html.type != HTML_ELEMENT || node->html.ns != HTML_NS_HTML) {
    return zx_boolean(0);
  }
  if (base.type == ZX_FUNCTION) {
    return zx_boolean(node->definition.type == ZX_FUNCTION &&
                      node->definition.heap == base.heap);
  }
  return zx_boolean(base.type == ZX_NULL || element_in(node, "button"));
}

static ZxValue custom_extend(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  if (!count || args[0].type != ZX_FUNCTION ||
      (count > 1 && args[1].type != ZX_OBJECT)) {
    dom_exception(r, "TypeError",
                  "expected an element initializer and optional static properties");
  }
  ZxValue props = count > 1 ? args[1] : zx_object(r, NULL, NULL, 0);
  ZxValue def[] = {args[0],   props,     fn.heap->items[0],
                   zx_void(), zx_void(), zx_array(r, NULL, 0)};
  ZxValue ctor = zx_native_closure(r, custom_construct, def, sizeof def / sizeof *def);
  ctor.heap->function_properties = ctor.heap->items + CE_PROPERTIES;
  put(r, props, "@@hasInstance", zx_native_closure(r, custom_instance, &ctor, 1));
  return ctor;
}

static int valid_custom_name(ZxRuntime *r, ZxValue value) {
  if (!value.heap->length || value.heap->text[0] < 'a' || value.heap->text[0] > 'z') {
    return 0;
  }
  int dash = 0;
  for (size_t i = 1; i < value.heap->length; i++) {
    unsigned c = value.heap->text[i];
    dash |= c == '-';
    if (c >= 0xd800 && c <= 0xdb7f && i + 1 < value.heap->length &&
        value.heap->text[i + 1] >= 0xdc00 && value.heap->text[i + 1] <= 0xdfff) {
      i++;
      continue;
    }
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
          c == '_' || c == 0xb7 || (c >= 0xc0 && c <= 0xd6) ||
          (c >= 0xd8 && c <= 0xf6) || (c >= 0xf8 && c <= 0x37d) ||
          (c >= 0x37f && c <= 0x1fff) || (c >= 0x200c && c <= 0x200d) ||
          (c >= 0x203f && c <= 0x2040) || (c >= 0x2070 && c <= 0x218f) ||
          (c >= 0x2c00 && c <= 0x2fef) || (c >= 0x3001 && c <= 0xd7ff) ||
          (c >= 0xf900 && c <= 0xfdcf) || (c >= 0xfdf0 && c <= 0xfffd))) {
      return 0;
    }
  }
  char *name = zx_to_utf8(r, value);
  int reserved =
      token_in("annotation-xml color-profile font-face font-face-src font-face-uri "
               "font-face-format font-face-name missing-glyph",
               name);
  free(name);
  return dash && !reserved;
}

static ZxValue registry_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  ZxValue registry = fn.heap->items[0];
  ZxValue *data = registry_data(registry);
  ZxValue defs = data[REG_DEFINITIONS], roots = data[REG_ROOTS];
  char method[64];
  member_name(fn.heap->items[1], method);
  if (!count) {
    dom_exception(r, "TypeError", "registry method requires an argument");
  }
  if (token_in("initialize upgrade", method)) {
    Node *root = unwrap(args[0]);
    if (!strcmp(method, "initialize")) {
      root->registry = registry;
      push(r, roots, root->self);
    } else if (custom_registry(root).type == ZX_NULL) {
      root->registry = registry;
    }
    custom_tree(r, root, 0);
    return zx_void();
  }
  if (!strcmp(method, "getName")) {
    for (size_t i = 0; i < defs.heap->length; i++) {
      if (args[0].type == ZX_FUNCTION &&
          custom_class(defs.heap->items[i]).heap == args[0].heap) {
        return defs.heap->keys[i];
      }
    }
    return zx_null();
  }
  ZxValue name = zx_text(r, args[0]);
  ZxValue current = zx_get(r, defs, name);
  if (!strcmp(method, "get")) {
    return custom_class(current);
  }
  if (!valid_custom_name(r, name)) {
    dom_exception(r, "SyntaxError", "invalid custom element name");
  }
  ZxValue pending = zx_get(r, data[REG_PROMISES], name);
  if (!strcmp(method, "whenDefined")) {
    if (current.type == ZX_FUNCTION) {
      return zx_promise_resolve(r, zx_promise_new(r), custom_class(current));
    }
    if (pending.type == ZX_VOID) {
      pending = zx_promise_new(r);
      zx_set(r, data[REG_PROMISES], name, pending);
    }
    return pending;
  }
  ZxValue definition = count > 1 ? args[1] : zx_void();
  if (definition.type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "expected an HTML element constructor");
  }
  int used = 0;
  if (definition.heap->builtin != ZX_HEAP_NATIVE ||
      r->natives[definition.heap->function].function != custom_construct) {
    for (size_t i = 0; i < defs.heap->length; i++) {
      used |= custom_class(defs.heap->items[i]).heap == args[1].heap;
    }
    ZxValue data[] = {args[1],   zx_void(), zx_null(),
                      zx_void(), zx_void(), zx_array(r, NULL, 0)};
    ZxValue base = count > 2 && args[2].type == ZX_OBJECT ? field(r, args[2], "extends")
                                                          : zx_void();
    if (base.type != ZX_VOID) {
      data[CE_BASE] = zx_text(r, base);
    }
    definition =
        zx_native_closure(r, custom_construct, data, sizeof data / sizeof *data);
  }
  ZxValue *def = definition.heap->items;
  if (used || current.type != ZX_VOID || def[CE_NAME].type != ZX_VOID) {
    dom_exception(r, "NotSupportedError", "duplicate custom element definition");
  }
  ZxValue base =
      count > 2 && args[2].type == ZX_OBJECT ? field(r, args[2], "extends") : zx_void();
  if (base.type == ZX_VOID) {
    base = zx_null();
  }
  if (!zx_same_value(base, def[CE_BASE])) {
    dom_exception(r, "NotSupportedError", "customized element base does not match");
  }
  /* The getter is code of the program. */
  ZxRoots kept = {r->roots, &definition, 1};
  r->roots = &kept;
  ZxValue observed = field(r, args[1], "observedAttributes");
  if (observed.type == ZX_ARRAY) {
    for (size_t i = 0; i < observed.heap->length; i++) {
      push(r, def[CE_OBSERVED], zx_text(r, observed.heap->items[i]));
    }
  }
  def[CE_NAME] = name;
  def[CE_REGISTRY] = registry;
  zx_set(r, defs, name, definition);
  r->roots = kept.parent;
  for (size_t i = 0; i < roots.heap->length; i++) {
    custom_tree(r, unwrap(roots.heap->items[i]), 0);
  }
  if (pending.type != ZX_VOID) {
    zx_promise_resolve(r, pending, args[1]);
  }
  return zx_void();
}

static ZxValue registry_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  char key[64];
  member_name(args[1], key);
  if (count != 2 ||
      !token_in("define get getName upgrade initialize whenDefined", key)) {
    zx_error("unknown custom element registry operation");
  }
  return zx_native_closure(r, registry_method, args, 2);
}

static ZxValue new_registry(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  ZxValue data[] = {zx_object(r, NULL, NULL, 0), zx_array(r, NULL, 0),
                    zx_object(r, NULL, NULL, 0)};
  return zx_userdata(r, &registry_class, NULL,
                     zx_native_closure(r, registry_access, data, 3));
}

static void custom_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  doc->registry = new_registry(r, zx_void(), NULL, 0);
  push(r, registry_data(doc->registry)[REG_ROOTS], doc->self);
  put(r, fields, "customElements", doc->registry);
  put(r, fields, "CustomElementRegistry", zx_native_closure(r, new_registry, NULL, 0));
}

/* Keep insertion order separate from the live values. DOMString sets
 * convert keys, while interface sets compare object identities. */
static ZxValue ordered_set_method(ZxRuntime *r, ZxValue *data, ZxValue self,
                                  const char *op, const ZxValue *args, size_t count,
                                  int identity) {
  ZxValue states = data[0], order = data[1];
  if (!strcmp(op, "clear")) {
    states.heap->length = order.heap->length = 0;
    return zx_void();
  }
  if (!strcmp(op, "forEach")) {
    if (!count || args[0].type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "forEach needs a function");
    }
    /* Deletion compacts both lists. Insertion numbers let each nested walk
     * resume after its last visit, even across clear and re-insertion. */
    ZxValue kept[] = {self, args[0], count > 1 ? args[1] : zx_void()};
    ZxRoots roots = {r->roots, kept, 3};
    r->roots = &roots;
    size_t i = 0;
    while (i < states.heap->length) {
      double id = order.heap->items[i].number;
      ZxValue value = states.heap->items[i++];
      ZxValue given[] = {value, value, self};
      zx_call_this(r, kept[1], kept[2], given, 3);
      while (i && (i > order.heap->length || order.heap->items[i - 1].number > id)) {
        i--;
      }
    }
    r->roots = roots.parent;
    return zx_void();
  }
  if (!count) {
    dom_exception(r, "TypeError", "Missing set entry");
  }
  ZxValue key = identity ? args[0] : zx_text(r, args[0]);
  size_t index = 0;
  while (index < states.heap->length &&
         !zx_same_value(states.heap->items[index], key)) {
    index++;
  }
  int found = index < states.heap->length;
  if (!strcmp(op, "add")) {
    if (!found) {
      push(r, order, zx_number(++data[2].number));
      push(r, states, key);
    }
    return identity ? self : zx_void();
  }
  if (!strcmp(op, "delete")) {
    remove_index(states, index);
    remove_index(order, index);
  }
  return zx_boolean(found);
}

static ZxValue string_set_method(ZxRuntime *r, ZxValue *data, ZxValue self,
                                 const char *op, const ZxValue *args, size_t count) {
  return ordered_set_method(r, data, self, op, args, count, 0);
}

static ZxValue state_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  char op[64];
  member_name(fn.heap->items[1], op);
  return string_set_method(r, fn.heap->items[0].heap->items, fn.heap->items[2], op,
                           args, count);
}

static ZxValue state_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  char key[64];
  member_name(args[1], key);
  ZxValue states = fn.heap->items[0];
  if (count == 2 && !strcmp(key, "size")) {
    return zx_number((double)states.heap->length);
  }
  if (count != 2 || !token_in("add delete has clear forEach", key)) {
    zx_error("unsupported custom state operation");
  }
  ZxValue captures[] = {fn, args[1], args[0]};
  return zx_native_closure(r, state_method, captures, 3);
}

static const char *const validity_names[] = {
    "valueMissing",   "typeMismatch",  "patternMismatch", "tooLong",  "tooShort",
    "rangeUnderflow", "rangeOverflow", "stepMismatch",    "badInput", "customError",
    "valid"};

static ZxValue live_validity(ZxRuntime *r, Node *node) {
  if (node->validity_state.type == ZX_VOID) {
    ZxValue proto = class_prototype(r, class_fields(r), "ValidityState");
    ZxValue slots[] = {zx_void(), host_state(r).heap->items[HOST_VALIDITY_KEY],
                       zx_utf8(r, "ValidityState"), node->self, proto};
    node->validity_state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 5);
  }
  return node->validity_state;
}

static ZxValue validity_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue slots[] = {args[1].heap->items[0],
                     host_state(r).heap->items[HOST_VALIDITY_KEY]};
  ZxValue owner = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), slots, 2);
  if (owner.type != ZX_USERDATA) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return validity_flag(r, unwrap(owner), validity_names[(int)args[0].number]);
}

static void init_validity(ZxRuntime *r, ZxValue fields) {
  ZxValue proto = class_prototype(r, fields, "ValidityState");
  for (size_t i = 0; i < sizeof validity_names / sizeof *validity_names; i++) {
    webidl_getter(r, proto, validity_names[i], validity_getter, (int)i);
  }
}

static ZxValue internals_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!node->form_associated) {
    dom_exception(r, "NotSupportedError", "element is not form-associated");
  }
  if (!strcmp(op, "setFormValue")) {
    if (!count) {
      dom_exception(r, "TypeError", "setFormValue needs a value");
    }
    if (args[0].type == ZX_USERDATA) {
      dom_exception(r, "NotSupportedError",
                    "only string or null form values are supported");
    }
    node->form_value = args[0].type == ZX_NULL ? zx_null() : zx_text(r, args[0]);
    return zx_void();
  }
  if (count && args[0].type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "invalid validity flags");
  }
  int valid = 1;
  ZxValue validity_state = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i + 1 < sizeof validity_names / sizeof *validity_names; i++) {
    int flag = count && zx_truth(field(r, args[0], validity_names[i]));
    valid &= !flag;
    put(r, validity_state, validity_names[i], zx_boolean(flag));
  }
  put(r, validity_state, "valid", zx_boolean(valid));
  ZxValue message = valid || count < 2 ? zx_utf8(r, "") : zx_text(r, args[1]);
  if (!valid && !message.heap->length) {
    dom_exception(r, "TypeError", "invalid controls require a message");
  }
  node->custom_error = message;
  node->custom_validity = validity_state;
  return zx_void();
}

static ZxValue internals_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue fields = fn.heap->items[1];
  char name[64];
  member_name(args[1], name);
  if (!strcmp(name, "role") || !strncmp(name, "aria", 4)) {
    if (count == 3) {
      zx_set(r, fields, args[1],
             args[2].type == ZX_NULL ? zx_null() : zx_text(r, args[2]));
    }
    ZxValue result = zx_get(r, fields, args[1]);
    return result.type == ZX_VOID ? zx_null() : result;
  }
  if (count != 2) {
    dom_exception(r, "TypeError", "readonly ElementInternals property");
  }
  if (!strcmp(name, "shadowRoot")) {
    return node->shadow.type == ZX_USERDATA ? node->shadow : zx_null();
  }
  if (!strcmp(name, "states")) {
    return field(r, fields, "states");
  }
  if (token_in("setValidity setFormValue", name)) {
    ZxValue captures[] = {node->self, args[1]};
    return zx_native_closure(r, internals_method, captures, 2);
  }
  if (!node->form_associated) {
    dom_exception(r, "NotSupportedError", "element is not form-associated");
  }
  if (!strcmp(name, "form")) {
    return handle(form_owner(node));
  }
  return read_control(r, node, name);
}

static ZxValue custom_method(ZxRuntime *r, Node *node, const char *method,
                             const ZxValue *args, size_t count) {
  if (!strcmp(method, "createElement")) {
    if (!count) {
      dom_exception(r, "TypeError", "missing local name");
    }
    Node *child = element_named(r, args[0], !node->xml);
    child->xml = node->xml;
    child->detached_document = node->self;
    canvas_origin(child, node);
    child->registry = node->registry;
    if (count > 1 && args[1].type == ZX_OBJECT) {
      ZxValue is = field(r, args[1], "is");
      if (is.type == ZX_STRING) {
        customize(child, zx_to_utf8(r, is));
      }
      ZxValue registry = field(r, args[1], "customElementRegistry");
      if (registry.type == ZX_USERDATA &&
          registry.heap->userdata_class == &registry_class) {
        child->registry = registry;
      }
    }
    custom_tree(r, child, 0);
    return child->self;
  }
  if (!strcmp(method, "moveBefore")) {
    if (count != 2) {
      dom_exception(r, "TypeError", "moveBefore needs a node and reference");
    }
    Node *child = unwrap(args[0]);
    Node *before = args[1].type == ZX_NULL ? NULL : unwrap(args[1]);
    if (before && parent(before) != node) {
      dom_exception(r, "NotFoundError", "invalid move reference");
    }
    if (!parent(child) || custom_is_connected(node) != custom_is_connected(child)) {
      dom_exception(r, "HierarchyRequestError",
                    "move requires matching connection states");
    }
    for (Node *p = node; p; p = parent_or_host(p)) {
      if (p == child) {
        dom_exception(r, "HierarchyRequestError", "cyclic node move");
      }
    }
    if (child != before) {
      Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
      append(r, fragment, child);
      insert_fragment(r, node, before, fragment);
      custom_tree(r, child, CE_MOVE_PRESERVE);
    }
    return zx_void();
  }
  if (!strcmp(method, "attachShadow")) {
    if (node->html.type != HTML_ELEMENT || node->shadow.type != ZX_VOID || !count ||
        args[0].type != ZX_OBJECT) {
      dom_exception(r, "NotSupportedError", "cannot attach shadow root");
    }
    int clonable = zx_truth(field(r, args[0], "clonable"));
    ZxValue registry = field(r, args[0], "customElementRegistry");
    int delegates = zx_truth(field(r, args[0], "delegatesFocus"));
    ZxValue mode = zx_text(r, field(r, args[0], "mode"));
    int closed = zx_same_value(mode, zx_utf8(r, "closed"));
    if (!closed && !zx_same_value(mode, zx_utf8(r, "open"))) {
      dom_exception(r, "TypeError", "invalid shadow mode");
    }
    int serializable = zx_truth(field(r, args[0], "serializable"));
    ZxValue assignment = field(r, args[0], "slotAssignment");
    if (assignment.type != ZX_VOID) {
      assignment = zx_text(r, assignment);
    }
    int manual = zx_same_value(assignment, zx_utf8(r, "manual"));
    if (!manual && assignment.type != ZX_VOID &&
        !zx_same_value(assignment, zx_utf8(r, "named"))) {
      dom_exception(r, "TypeError", "invalid slot assignment");
    }
    if (node->shadow.type != ZX_VOID) {
      dom_exception(r, "NotSupportedError", "shadow root already attached");
    }
    Node *root = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
    root->shadow_host = node->self;
    node->shadow_closed = closed;
    node->shadow = root->self;
    root->shadow_clonable = clonable;
    root->delegates_focus = delegates;
    root->serializable = serializable;
    root->manual_slots = manual;
    if (registry.type == ZX_USERDATA &&
        registry.heap->userdata_class == &registry_class) {
      root->registry = registry;
      push(r, registry_data(registry)[REG_ROOTS], root->self);
    } else {
      root->registry = custom_registry(node);
    }
    return root->self;
  }
  if (node->definition.type != ZX_FUNCTION || node->internals.type != ZX_VOID ||
      node->definition.heap->items[CE_BASE].type != ZX_NULL) {
    dom_exception(r, "NotSupportedError", "cannot attach internals");
  }
  static const ZxClass internals_class = {"ElementInternals", NULL, NULL};
  static const ZxClass states_class = {"CustomStateSet", NULL, NULL};
  node->states = zx_array(r, NULL, 0);
  ZxValue fields = zx_object(r, NULL, NULL, 0);
  ZxValue state_data[] = {node->states, zx_array(r, NULL, 0), zx_number(0)};
  put(r, fields, "states",
      zx_userdata(r, &states_class, NULL,
                  zx_native_closure(r, state_access, state_data, 3)));
  ZxValue data[] = {node->self, fields};
  node->internals = zx_userdata(r, &internals_class, NULL,
                                zx_native_closure(r, internals_access, data, 2));
  ZxValue classes = class_fields(r);
  link_parent(r, field(r, fields, "states"),
              class_prototype(r, classes, "CustomStateSet"));
  link_parent(r, node->internals, class_prototype(r, classes, "ElementInternals"));
  return node->internals;
}
