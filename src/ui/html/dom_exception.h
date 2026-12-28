/* The legacy constants are numbered consecutively. Three retired names
 * retain their constants but have no name-to-code mapping in Web IDL. */
static const struct {
  const char *constant, *name;
} dom_codes[] = {{"INDEX_SIZE_ERR", "IndexSizeError"},
                 {"DOMSTRING_SIZE_ERR", NULL},
                 {"HIERARCHY_REQUEST_ERR", "HierarchyRequestError"},
                 {"WRONG_DOCUMENT_ERR", "WrongDocumentError"},
                 {"INVALID_CHARACTER_ERR", "InvalidCharacterError"},
                 {"NO_DATA_ALLOWED_ERR", NULL},
                 {"NO_MODIFICATION_ALLOWED_ERR", "NoModificationAllowedError"},
                 {"NOT_FOUND_ERR", "NotFoundError"},
                 {"NOT_SUPPORTED_ERR", "NotSupportedError"},
                 {"INUSE_ATTRIBUTE_ERR", "InUseAttributeError"},
                 {"INVALID_STATE_ERR", "InvalidStateError"},
                 {"SYNTAX_ERR", "SyntaxError"},
                 {"INVALID_MODIFICATION_ERR", "InvalidModificationError"},
                 {"NAMESPACE_ERR", "NamespaceError"},
                 {"INVALID_ACCESS_ERR", "InvalidAccessError"},
                 {"VALIDATION_ERR", NULL},
                 {"TYPE_MISMATCH_ERR", "TypeMismatchError"},
                 {"SECURITY_ERR", "SecurityError"},
                 {"NETWORK_ERR", "NetworkError"},
                 {"ABORT_ERR", "AbortError"},
                 {"URL_MISMATCH_ERR", "URLMismatchError"},
                 {"QUOTA_EXCEEDED_ERR", "QuotaExceededError"},
                 {"TIMEOUT_ERR", "TimeoutError"},
                 {"INVALID_NODE_TYPE_ERR", "InvalidNodeTypeError"},
                 {"DATA_CLONE_ERR", "DataCloneError"}};

static ZxValue exception_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue keys[] = {args[1].heap->items[0],
                    host_state(r).heap->items[HOST_EXCEPTION_KEY]};
  ZxValue data = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (data.type != ZX_ARRAY || (size_t)args[0].number >= data.heap->length) {
    dom_exception(r, "TypeError", "Illegal DOMException invocation");
  }
  return data.heap->items[(int)args[0].number];
}

static ZxValue exception_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "DOMException requires new");
}

/* Host-created exceptions keep the original prototype if a script replaces
 * the global binding. A document need not exist yet, for example in a parser. */
static ZxValue exception_class(ZxRuntime *r) {
  ZxValue *slot = &host_state(r).heap->items[HOST_EXCEPTION_CTOR];
  if (slot->type == ZX_FUNCTION) {
    return *slot;
  }
  ZxValue ctor = *slot = zx_native_closure(r, exception_constructor, NULL, 0);
  give_prototype(r, ctor, zx_utf8(r, "DOMException"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(0), 0, 0));
  ZxValue proto = field(r, ctor, "prototype");
  link_parent(r, proto, field(r, zx_builtin(r, ZX_BUILTIN_ERROR), "prototype"));
  const char *members[] = {"message", "name", "code"};
  for (int i = 0; i < 3; i++) {
    webidl_getter(r, proto, members[i], exception_member, i);
  }
  for (size_t i = 0; i < sizeof dom_codes / sizeof *dom_codes; i++) {
    ZxValue desc = property_of(r, zx_number(i + 1), 0, 1),
            key = zx_utf8(r, dom_codes[i].constant);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, proto, key, desc);
    define_with(r, ctor, key, desc);
  }
  return ctor;
}

/* Web IDL exceptions have an Error brand, but the DOM prototype supplies
 * message and name and Chromium does not give the instance an own stack. */
static ZxValue exception_instance(ZxRuntime *r, ZxValue ctor, const char *name,
                                  ZxValue *data, size_t length) {
  ZxValue error = zx_call(r, zx_builtin(r, ZX_BUILTIN_ERROR), NULL, 0);
  ZxRoots roots = {r->roots, &error, 1};
  r->roots = &roots;
  zx_object_delete(r, error, zx_utf8(r, "stack"));
  link_parent(r, error, field(r, ctor, "prototype"));
  ZxValue init[] = {error, host_state(r).heap->items[HOST_EXCEPTION_KEY],
                    zx_utf8(r, name), zx_array(r, data, length)};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 4);
  r->roots = roots.parent;
  return error;
}

static ZxValue exception_text(ZxRuntime *r, ZxValue arg) {
  if (zx_is_symbol(arg)) {
    dom_exception(r, "TypeError", "Cannot convert a Symbol to a string");
  }
  return zx_text(r, arg);
}

static ZxValue make_exception(ZxRuntime *r, ZxValue message, ZxValue name) {
  ZxValue data[] = {message, name, zx_number(0)};
  ZxRoots roots = {r->roots, data, 3};
  r->roots = &roots;
  for (size_t i = 0; i < sizeof dom_codes / sizeof *dom_codes; i++) {
    const char *label = dom_codes[i].name;
    if (label && zx_same_value(name, zx_utf8(r, label))) {
      data[2] = zx_number(i + 1);
      break;
    }
  }
  ZxValue result =
      exception_instance(r, exception_class(r), "DOMException", data, EXCEPTION_SLOTS);
  r->roots = roots.parent;
  return result;
}

static ZxValue construct_exception(ZxRuntime *r, ZxValue args) {
  ZxValue fields[] = {zx_utf8(r, ""), zx_utf8(r, "Error")};
  ZxRoots roots = {r->roots, fields, 2};
  r->roots = &roots;
  for (size_t i = 0; i < 2 && i < args.heap->length; i++) {
    ZxValue arg = args.heap->items[i];
    if (arg.type != ZX_VOID) {
      fields[i] = exception_text(r, arg);
    }
  }
  ZxValue result = make_exception(r, fields[0], fields[1]);
  r->roots = roots.parent;
  return result;
}
