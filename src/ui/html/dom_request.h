/* The bytes of a body are immutable. A copy gets its own headers, dependent signal
 * and consumption flag. Construction transfers a body, while clone tees it. */
static const ZxClass request_class = {"Request", NULL, NULL};

enum { REQUEST_PROPERTIES, REQUEST_BODY, REQUEST_DOCUMENT };

static int is_request(ZxValue value) {
  return value.type == ZX_USERDATA && value.heap->userdata_class == &request_class;
}

static ZxValue request_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  return count == 2 ? zx_get(r, fn.heap->items[REQUEST_PROPERTIES], args[1])
                    : zx_void();
}

static ZxValue request_method(ZxRuntime *r, ZxValue method) {
  /* Methods are case sensitive except the six normalized by Fetch. Validate
   * the entire HTTP token before converting it to a C string. */
  ZxValue lower = header_key(r, method);
  char *name = zx_to_utf8(r, lower);
  if (token_in("connect trace track", name)) {
    free(name);
    dom_exception(r, "TypeError", "forbidden request method");
  }
  if (token_in("delete get head options post put", name)) {
    for (char *p = name; *p; ++p) {
      *p = (char)toupper((unsigned char)*p);
    }
    method = zx_utf8(r, name);
  }
  free(name);
  return method;
}

static ZxValue request_signal(ZxRuntime *r, ZxValue source) {
  ZxValue prototype = class_prototype(r, class_fields(r), "AbortSignal");
  if (source.type == ZX_VOID || source.type == ZX_NULL) {
    return abort_signal(r, prototype);
  }
  ZxValue any = zx_native_closure(r, signal_any, &prototype, 1);
  ZxValue list = zx_array(r, &source, 1);
  return zx_call(r, any, &list, 1);
}

static ZxValue request_referrer(ZxRuntime *r, Node *doc, ZxValue value) {
  if (!value.heap->length || zx_same_value(value, zx_utf8(r, "about:client"))) {
    return value;
  }
  ZxValue address = resolve_url(r, value, document_base(r, doc));
  if (zx_same_value(url_part(r, address, "origin"), field(r, doc->window, "origin"))) {
    return address;
  }
  return zx_utf8(r, "about:client");
}

static void request_settings(ZxRuntime *r, Node *doc, ZxValue fields, ZxValue prior,
                             ZxValue init) {
  static const struct {
    const char *name, *initial, *choices;
  } members[] = {
      {"cache", "default",
       "default no-store reload no-cache force-cache only-if-cached"},
      {"credentials", "same-origin", "omit same-origin include"},
      {"integrity", "", NULL},
      {"keepalive", NULL, NULL},
      {"method", "GET", NULL},
      {"mode", "cors", "cors no-cors same-origin"},
      {"priority", "auto", "auto high low"},
      {"redirect", "follow", "follow error manual"},
      {"referrer", "about:client", NULL},
      {"referrerPolicy", "",
       "no-referrer no-referrer-when-downgrade same-origin origin strict-origin "
       "origin-when-cross-origin strict-origin-when-cross-origin unsafe-url"}};

  for (size_t i = 0; i < sizeof members / sizeof *members; ++i) {
    const char *name = members[i].name;
    ZxValue value = field(r, init, name);
    if (value.type == ZX_VOID) {
      value = prior.type == ZX_OBJECT ? field(r, prior, name)
              : members[i].initial    ? zx_utf8(r, members[i].initial)
                                      : zx_boolean(0);
    } else if (!members[i].initial) {
      value = zx_boolean(zx_truth(value));
    } else {
      value = zx_text(r, value);
      if (members[i].choices &&
          (value.heap->length || strcmp(name, "referrerPolicy"))) {
        char *text = zx_to_utf8(r, value);
        int valid =
            strlen(text) == value.heap->length && token_in(members[i].choices, text);
        free(text);
        if (!valid) {
          dom_exception(r, "TypeError", "invalid request option");
        }
      }
      if (!strcmp(name, "method")) {
        value = request_method(r, value);
      } else if (!strcmp(name, "referrer")) {
        value = request_referrer(r, doc, value);
      }
    }
    /* Priority is an input hint, with no public Request getter. */
    if (strcmp(name, "priority")) {
      put(r, fields, name, value);
    }
  }
  ZxValue mode = field(r, fields, "mode"), method = field(r, fields, "method");
  if (zx_same_value(field(r, fields, "cache"), zx_utf8(r, "only-if-cached")) &&
      !zx_same_value(mode, zx_utf8(r, "same-origin"))) {
    dom_exception(r, "TypeError", "only-if-cached requires same-origin mode");
  }
  if (zx_same_value(mode, zx_utf8(r, "no-cors")) &&
      !zx_same_value(method, zx_utf8(r, "GET")) &&
      !zx_same_value(method, zx_utf8(r, "HEAD")) &&
      !zx_same_value(method, zx_utf8(r, "POST"))) {
    dom_exception(r, "TypeError", "invalid no-cors request method");
  }
}

static ZxValue request_clone(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue build_request(ZxRuntime *r, ZxValue document, ZxValue input,
                             ZxValue init, int clone) {
  if (init.type == ZX_NULL || init.type == ZX_VOID) {
    init = own_fields(r);
  } else if (!webidl_object(init)) {
    dom_exception(r, "TypeError", "invalid RequestInit");
  }
  ZxValue window = field(r, init, "window");
  if (window.type != ZX_VOID && window.type != ZX_NULL) {
    dom_exception(r, "TypeError", "the window of a request can only be null");
  }
  Node *doc = unwrap(document);
  ZxValue *old = is_request(input) ? input.heap->items[0].heap->items : NULL;
  ZxValue prior = old ? old[REQUEST_PROPERTIES] : zx_void();
  ZxValue fields = own_fields(r);
  ZxValue live[] = {fields, init, zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  ZxValue address =
      old ? field(r, prior, "url") : resolve_url(r, input, document_base(r, doc));
  put(r, fields, "url", address);
  if (url_part(r, address, "username").heap->length ||
      url_part(r, address, "password").heap->length) {
    dom_exception(r, "TypeError", "request URL contains credentials");
  }
  put(r, fields, "destination", zx_utf8(r, ""));
  ZxValue body = live[2] = field(r, init, "body");
  int supplied = body.type != ZX_VOID && body.type != ZX_NULL;
  int transfer =
      old && !supplied && zx_truth(old[REQUEST_BODY].heap->items[BODY_PRESENT]);
  int has_body = supplied || transfer;
  request_settings(r, doc, fields, prior, init);
  ZxValue method = field(r, fields, "method");
  if (has_body && (zx_same_value(method, zx_utf8(r, "GET")) ||
                   zx_same_value(method, zx_utf8(r, "HEAD")))) {
    dom_exception(r, "TypeError", "GET and HEAD cannot have a body");
  }
  ZxValue source = field(r, init, "headers");
  if (source.type == ZX_VOID && old) {
    source = field(r, prior, "headers");
  }
  ZxValue headers = new_headers(r, source, 0);
  put(r, fields, "headers", headers);
  link_parent(r, headers, class_prototype(r, class_fields(r), "Headers"));
  ZxValue signal = field(r, init, "signal");
  if (signal.type == ZX_VOID && old) {
    signal = field(r, prior, "signal");
  }
  put(r, fields, "signal", request_signal(r, signal));
  ZxValue state = live[3] =
      transfer ? copy_body(r, old[REQUEST_BODY]) : fetch_body(r, body, headers);
  if (supplied && state.heap->items[BODY_STREAM].type != ZX_VOID &&
      !zx_same_value(field(r, init, "duplex"), zx_utf8(r, "half"))) {
    dom_exception(r, "TypeError", "a stream body needs the duplex member half");
  }
  guard_request_headers(r, headers,
                        zx_same_value(field(r, fields, "mode"), zx_utf8(r, "no-cors")));
  body_members(r, fields, state);
  ZxValue slots[] = {fields, state, document};
  ZxValue request = live[4] = zx_userdata(
      r, &request_class, NULL, zx_native_closure(r, request_access, slots, 3));
  link_parent(r, request, class_prototype(r, class_fields(r), "Request"));
  put(r, fields, "clone", zx_native_closure(r, request_clone, &request, 1));
  if (transfer && !clone) {
    old[REQUEST_BODY].heap->items[BODY_USED] = zx_boolean(1);
  }
  r->roots = roots.parent;
  return request;
}

static ZxValue request_clone(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue source = fn.heap->items[0];
  return build_request(r, source.heap->items[0].heap->items[REQUEST_DOCUMENT], source,
                       zx_void(), 1);
}

static ZxValue request_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "Request requires an input");
  }
  return build_request(r, fn.heap->items[0], args[0], count > 1 ? args[1] : zx_void(),
                       0);
}
