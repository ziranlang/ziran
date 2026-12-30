/* The request and its upload target have separate EventTarget registries. A
 * queued transfer owns its original request body. Reopening the request or
 * aborting it invalidates that task, including from inside event listeners. */
enum {
  XHR_STATE,
  XHR_STATUS,
  XHR_REASON,
  XHR_RESPONSE_URL,
  XHR_UPLOAD,
  XHR_TIMEOUT,
  XHR_CREDENTIALS,
  XHR_TYPE,
  XHR_RESPONSE,
  XHR_TEXT,
  XHR_XML,
  XHR_DOCUMENT,
  XHR_METHOD,
  XHR_URL,
  XHR_SYNC,
  XHR_HEADERS,
  XHR_TASK,
  XHR_RECEIVED,
  XHR_MIME,
  XHR_BYTES,
  XHR_RESULT,
  XHR_UPLOADING,
  XHR_HANDLER,
  XHR_CHANGE = XHR_HANDLER + 7,
  XHR_SLOTS,
  XHR_OPEN = XHR_SLOTS,
  XHR_SEND,
  XHR_ABORT,
  XHR_OVERRIDE,
  XHR_SET_HEADER,
  XHR_GET_HEADER,
  XHR_ALL_HEADERS
};

static const char *const xhr_events[] = {
    "loadstart", "progress", "abort",   "error",
    "load",      "timeout",  "loadend", "readystatechange"};

static ZxValue xhr_target(ZxRuntime *r, ZxValue prototype, int upload) {
  ZxValue registry = own_fields(r),
          state = zx_array(r, NULL, upload ? XHR_CHANGE : XHR_SLOTS);
  for (size_t i = 0; i < state.heap->length; i++) {
    state.heap->items[i] = zx_null();
  }
  ZxValue args[] = {registry, host_state(r).heap->items[HOST_XHR_KEY],
                    zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 4);
  return with_state(r, upload ? "XMLHttpRequestUpload" : "XMLHttpRequest", registry,
                    prototype);
}

static ZxValue *xhr_slots(ZxRuntime *r, ZxValue target, int allow_upload) {
  ZxValue args[] = {hidden_state(r, target), host_state(r).heap->items[HOST_XHR_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  if (state.type != ZX_ARRAY || (!allow_upload && state.heap->length != XHR_SLOTS)) {
    dom_exception(r, "TypeError", "Illegal XMLHttpRequest invocation");
  }
  return state.heap->items;
}

static void xhr_clear(ZxRuntime *r, ZxValue *s) {
  s[XHR_TASK] = s[XHR_BYTES] = s[XHR_RECEIVED] = s[XHR_RESULT] = zx_void();
  s[XHR_UPLOADING] = zx_boolean(0);
  s[XHR_STATUS] = zx_number(0);
  s[XHR_REASON] = s[XHR_RESPONSE_URL] = zx_utf8(r, "");
}

static ZxValue xhr_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "XMLHttpRequest requires new");
}

static ZxValue construct_xhr(ZxRuntime *r, ZxValue ctor) {
  ZxValue request = xhr_target(r, field(r, ctor, "prototype"), 0);
  ZxRoots roots = {r->roots, &request, 1};
  r->roots = &roots;
  ZxValue *s = xhr_slots(r, request, 0);
  xhr_clear(r, s);
  s[XHR_DOCUMENT] = ctor.heap->items[0];
  s[XHR_UPLOAD] = xhr_target(r, ctor.heap->items[1], 1);
  s[XHR_STATE] = s[XHR_TIMEOUT] = zx_number(0);
  s[XHR_CREDENTIALS] = s[XHR_SYNC] = zx_boolean(0);
  s[XHR_TYPE] = zx_utf8(r, "");
  r->roots = roots.parent;
  return request;
}

static void xhr_state(ZxRuntime *r, ZxValue request, ZxValue *s, int state) {
  s[XHR_STATE] = zx_number(state);
  dispatch_event(r, request, new_event(r, "Event", "readystatechange"));
}

static void xhr_failure(ZxRuntime *r, ZxValue request, ZxValue *s, const char *event) {
  int uploading = zx_truth(s[XHR_UPLOADING]);
  xhr_clear(r, s);
  if (zx_truth(s[XHR_SYNC])) {
    s[XHR_STATE] = zx_number(4);
    throw_dom_exception(r, "NetworkError", "XMLHttpRequest failed");
  }
  xhr_state(r, request, s, 4);
  if (uploading) {
    reader_event(r, s[XHR_UPLOAD], event, 0, 0, 0);
    reader_event(r, s[XHR_UPLOAD], "loadend", 0, 0, 0);
  }
  reader_event(r, request, event, 0, 0, 0);
  reader_event(r, request, "loadend", 0, 0, 0);
}

static ZxValue xhr_finish(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue request = fn.heap->items[0], *s = xhr_slots(r, request, 0);
  if (!zx_same_value(s[XHR_TASK], fn)) {
    return zx_void();
  }
  BlobData *body = zx_userdata_data(fn.heap->items[1], &blob_class);
  int async = !zx_truth(s[XHR_SYNC]);
  double remaining = s[XHR_TIMEOUT].number;
  if (remaining > 0) {
    remaining -= monotonic_ms() - fn.heap->items[2].number;
    if (remaining <= 0) {
      xhr_failure(r, request, s, "timeout");
      return zx_void();
    }
  }
  double start = monotonic_ms();
  FetchResult reply = fetch_resource(r, unwrap(s[XHR_DOCUMENT]), s[XHR_URL],
                                     s[XHR_METHOD], s[XHR_HEADERS], body,
                                     (long)fmin(ceil(remaining), (double)LONG_MAX),
                                     zx_truth(s[XHR_CREDENTIALS]), fn.heap->items[3]);
  resource_timing(r, unwrap(s[XHR_DOCUMENT]), s[XHR_URL], "xmlhttprequest", start,
                  fetched_size(reply), reply.status);
  if (!reply.status) {
    xhr_failure(r, request, s, reply.timed_out ? "timeout" : "error");
    return zx_void();
  }
  ZxValue keep[] = {reply.body, reply.headers, reply.reason};
  ZxRoots roots = {r->roots, keep, 3};
  r->roots = &roots;
  if (async && body) {
    s[XHR_UPLOADING] = zx_boolean(0);
    reader_event(r, s[XHR_UPLOAD], "progress", 1, body->size, body->size);
    reader_event(r, s[XHR_UPLOAD], "load", 1, body->size, body->size);
    reader_event(r, s[XHR_UPLOAD], "loadend", 1, body->size, body->size);
    if (!zx_same_value(s[XHR_TASK], fn)) {
      goto finish;
    }
  }
  s[XHR_STATUS] = zx_number(reply.status);
  s[XHR_REASON] = reply.reason;
  ZxValue address = s[XHR_URL];
  if (url_part(r, address, "username").heap->length ||
      url_part(r, address, "password").heap->length) {
    address = url_userinfo(r, address, "password", zx_utf8(r, ""));
    address = url_userinfo(r, address, "username", zx_utf8(r, ""));
  }
  s[XHR_RESPONSE_URL] = address;
  s[XHR_RECEIVED] = header_list(reply.headers);
  if (async) {
    xhr_state(r, request, s, 2);
    if (!zx_same_value(s[XHR_TASK], fn)) {
      goto finish;
    }
  }
  s[XHR_BYTES] = reply.body;
  BlobData *data = zx_userdata_data(reply.body, &blob_class);
  size_t n = data->size;
  ZxValue length = header_lookup(r, s[XHR_RECEIVED], zx_utf8(r, "content-length"));
  int known = n != 0 &&
              (length.type == ZX_STRING ||
               zx_same_value(url_part(r, s[XHR_URL], "protocol"), zx_utf8(r, "data:")));
  if (async && n) {
    xhr_state(r, request, s, 3);
    if (!zx_same_value(s[XHR_TASK], fn)) {
      goto finish;
    }
    reader_event(r, request, "progress", known, n, known ? n : 0);
    if (!zx_same_value(s[XHR_TASK], fn)) {
      goto finish;
    }
  }
  s[XHR_TASK] = zx_void();
  xhr_state(r, request, s, 4);
  reader_event(r, request, "load", known, n, known ? n : 0);
  reader_event(r, request, "loadend", known, n, known ? n : 0);
finish:
  r->roots = roots.parent;
  return zx_void();
}

static ZxValue xhr_response(ZxRuntime *r, ZxValue *s, int op) {
  char type[64];
  member_name(s[XHR_TYPE], type);
  int text = !*type || !strcmp(type, "text");
  if ((op == XHR_TEXT && !text) ||
      (op == XHR_XML && *type && strcmp(type, "document"))) {
    throw_dom_exception(r, "InvalidStateError", "Wrong response type");
  }
  BlobData *blob = zx_userdata_data(s[XHR_BYTES], &blob_class);
  if (op != XHR_XML && text) {
    if (!blob) {
      return zx_utf8(r, "");
    }
    ZxValue mime =
        s[XHR_MIME].type == ZX_STRING ? s[XHR_MIME] : field(r, s[XHR_BYTES], "type");
    char *value = zx_to_utf8(r, mime);
    const char *label = charset_parameter(value);
    int encoding =
        label
            ? reader_encoding(r, zx_utf8_bytes(r, label, strcspn(label, " \t\r\n;\"'")))
            : READER_UTF8;
    free(value);
    return reader_text(r, blob, encoding);
  }
  if (!blob || s[XHR_STATE].number != 4) {
    return zx_null();
  }
  if (s[XHR_RESULT].type != ZX_VOID) {
    return s[XHR_RESULT];
  }
  ZxValue result = zx_null();
  if (!strcmp(type, "arraybuffer")) {
    result = blob_content(r, s[XHR_BYTES], BLOB_BUFFER);
  } else if (!strcmp(type, "blob")) {
    if (s[XHR_MIME].type == ZX_STRING) {
      BlobData *copy;
      result = new_blob(r, s[XHR_MIME], &copy);
      blob_part(r, copy, s[XHR_BYTES], 0);
    } else {
      result = s[XHR_BYTES];
    }
  } else if (!strcmp(type, "json")) {
    ZiranJsonHostResult json =
        ziran_json_host_read_binary64(r, reader_text(r, blob, READER_UTF8));
    if (!json.error) {
      result = json.value;
    }
  } else {
    ZxValue mime =
        s[XHR_MIME].type == ZX_STRING ? s[XHR_MIME] : field(r, s[XHR_BYTES], "type");
    char *value = zx_to_utf8(r, mime);
    value[strcspn(value, "; \t")] = 0;
    for (char *p = value; *p; p++) {
      *p = html_ascii_lower(*p);
    }
    if (xml_mime(value) ||
        (strlen(value) > 4 && !strcmp(value + strlen(value) - 4, "+xml"))) {
      xmlDoc *source = read_xml_bytes(blob->bytes, blob->size, value);
      if (source) {
        result = xml_document_from_source(r, source, value)->self;
      }
    } else if (*type && !strcmp(value, "text/html")) {
      result = parse_html_document(r, reader_text(r, blob, READER_UTF8))->self;
    }
    free(value);
  }
  return s[XHR_RESULT] = result;
}

static ZxValue xhr_bytestring(ZxRuntime *r, ZxValue input) {
  ZxValue value = zx_text(r, input);
  for (size_t i = 0; i < value.heap->length; ++i) {
    if (value.heap->text[i] > 255) {
      dom_exception(r, "TypeError", "Expected a ByteString");
    }
  }
  return value;
}

static void xhr_open(ZxRuntime *r, ZxValue request, ZxValue *s, const ZxValue *args,
                     size_t count) {
  if (count < 2) {
    dom_exception(r, "TypeError", "Expected a method and URL");
  }
  ZxValue method = xhr_bytestring(r, args[0]);
  ZxValue keep[] = {method, zx_void()};
  ZxRoots roots = {r->roots, keep, 2};
  r->roots = &roots;
  ZxValue address = zx_text(r, args[1]);
  if (!http_token(method)) {
    throw_dom_exception(r, "SyntaxError", "Invalid HTTP method");
  }
  char *name = zx_to_utf8(r, method);
  int forbidden = !strcasecmp(name, "trace") || !strcasecmp(name, "track") ||
                  !strcasecmp(name, "connect");
  free(name);
  if (forbidden) {
    throw_dom_exception(r, "SecurityError", "Forbidden HTTP method");
  }
  keep[0] = request_method(r, method);
  ZxValue url = keep[1] =
      try_url(r, address, document_base(r, unwrap(s[XHR_DOCUMENT])));
  if (url.type == ZX_NULL) {
    throw_dom_exception(r, "SyntaxError", "Invalid request URL");
  }
  int sync = count >= 3 && !zx_truth(args[2]);
  if (sync && (s[XHR_TIMEOUT].number || s[XHR_TYPE].heap->length)) {
    throw_dom_exception(
        r, "InvalidAccessError",
        "Synchronous Window requests cannot use timeout or responseType");
  }
  for (size_t i = 3; i < count && i < 5; ++i) {
    if (args[i].type != ZX_NULL && args[i].type != ZX_VOID) {
      ZxValue changed =
          url_userinfo(r, url, i == 3 ? "username" : "password", zx_text(r, args[i]));
      if (changed.type == ZX_STRING) {
        url = keep[1] = changed;
      }
    }
  }
  size_t n = 0;
  while (n < url.heap->length && url.heap->text[n] != '#') {
    n++;
  }
  xhr_clear(r, s);
  s[XHR_METHOD] = keep[0];
  s[XHR_URL] = zx_string(r, url.heap->text, n);
  r->roots = roots.parent;
  s[XHR_SYNC] = zx_boolean(sync);
  s[XHR_HEADERS] = new_headers(r, zx_void(), 0);
  if (s[XHR_STATE].number != 1) {
    xhr_state(r, request, s, 1);
  }
}

static void xhr_send(ZxRuntime *r, ZxValue request, ZxValue *s, ZxValue input) {
  int has_body = input.type != ZX_NULL && input.type != ZX_VOID &&
                 !zx_same_value(s[XHR_METHOD], zx_utf8(r, "GET")) &&
                 !zx_same_value(s[XHR_METHOD], zx_utf8(r, "HEAD"));
  ZxValue body = has_body ? fetch_body(r, input, s[XHR_HEADERS]).heap->items[BODY_BLOB]
                          : zx_void();
  ZxValue acquired =
      acquire_blob_url(r, unwrap(s[XHR_DOCUMENT]), s[XHR_URL], s[XHR_METHOD]);
  ZxValue captures[] = {request, body, zx_number(monotonic_ms()), acquired};
  ZxValue task = zx_native_closure(r, xhr_finish, captures, 4);
  s[XHR_TASK] = task;
  if (zx_truth(s[XHR_SYNC])) {
    zx_call(r, task, NULL, 0);
    return;
  }
  s[XHR_UPLOADING] = zx_boolean(has_body);
  reader_event(r, request, "loadstart", 0, 0, 0);
  if (!zx_same_value(s[XHR_TASK], task)) {
    return;
  }
  if (has_body) {
    BlobData *data = zx_userdata_data(body, &blob_class);
    reader_event(r, s[XHR_UPLOAD], "loadstart", 1, 0, data->size);
  }
  if (zx_same_value(s[XHR_TASK], task)) {
    document_task(r, s[XHR_DOCUMENT], task, zx_array(r, NULL, 0), 0, 0, 0);
  }
}

static ZxValue xhr_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number, key = abs(op);
  ZxValue *call = args[1].heap->items, request = call[0];
  size_t argc = args[1].heap->length - 1;
  ZxValue value = argc ? call[1] : zx_void();
  ZxValue *s = xhr_slots(r, request, key >= XHR_HANDLER && key < XHR_CHANGE);
  if (op < 0 && key >= XHR_HANDLER) {
    ZxValue handler = handler_value(value);
    s[key] = handler;
    place_handler(r, hidden_state(r, request),
                  zx_utf8(r, xhr_events[key - XHR_HANDLER]), handler.type != ZX_NULL,
                  0);
    return zx_void();
  }
  if (op == XHR_RESPONSE || op == XHR_TEXT || op == XHR_XML) {
    return xhr_response(r, s, op);
  }
  if (op >= 0 && op < XHR_SLOTS) {
    return s[op];
  }
  int state = (int)s[XHR_STATE].number, sending = s[XHR_TASK].type == ZX_FUNCTION;
  if (op == -XHR_TIMEOUT) {
    double n = webidl_number(r, value).number;
    if (zx_truth(s[XHR_SYNC])) {
      throw_dom_exception(r, "InvalidAccessError", "Synchronous Window timeout");
    }
    n = isfinite(n) ? fmod(trunc(n), 0x1p32) : 0;
    s[XHR_TIMEOUT] = zx_number(n < 0 ? n + 0x1p32 : n + 0.0);
  } else if (op == -XHR_CREDENTIALS) {
    if (state > 1 || sending) {
      throw_dom_exception(r, "InvalidStateError", "Request already sent");
    }
    s[XHR_CREDENTIALS] = zx_boolean(zx_truth(value));
  } else if (op == -XHR_TYPE || op == XHR_OVERRIDE) {
    if (!argc) {
      dom_exception(r, "TypeError", "Missing MIME type");
    }
    value = zx_text(r, value);
    if (op == -XHR_TYPE) {
      char name[64];
      member_name(value, name);
      if (*name && !token_in("arraybuffer blob document json text", name)) {
        return zx_void();
      }
    }
    if (s[XHR_STATE].number >= 3) {
      throw_dom_exception(r, "InvalidStateError", "Response body already received");
    }
    if (op == -XHR_TYPE && zx_truth(s[XHR_SYNC])) {
      throw_dom_exception(r, "InvalidAccessError", "Synchronous Window response type");
    }
    s[op == -XHR_TYPE ? XHR_TYPE : XHR_MIME] = value;
  } else if (op == XHR_OPEN) {
    xhr_open(r, request, s, call + 1, argc);
  } else if (op == XHR_ABORT) {
    if (sending) {
      xhr_failure(r, request, s, "abort");
    }
    if (s[XHR_STATE].number == 4) {
      xhr_clear(r, s);
      s[XHR_STATE] = zx_number(0);
    }
  } else if (op == XHR_GET_HEADER) {
    if (!argc) {
      dom_exception(r, "TypeError", "Missing header name");
    }
    ZxValue name = xhr_bytestring(r, value);
    if (s[XHR_STATE].number < 2 || s[XHR_RECEIVED].type != ZX_ARRAY ||
        !http_token(name)) {
      return zx_null();
    }
    return header_lookup(r, s[XHR_RECEIVED], header_key(r, name));
  } else if (op == XHR_ALL_HEADERS) {
    ZxValue text = zx_utf8(r, ""), headers = s[XHR_RECEIVED];
    if (headers.type == ZX_ARRAY) {
      for (size_t i = 0; i < headers.heap->length; ++i) {
        ZxValue *pair = headers.heap->items[i].heap->items;
        text = zx_join_strings(r, text, pair[0]);
        text = zx_join_strings(r, text, zx_utf8(r, ": "));
        text = zx_join_strings(r, text, pair[1]);
        text = zx_join_strings(r, text, zx_utf8(r, "\r\n"));
      }
    }
    return text;
  } else if (op == XHR_SEND) {
    if (state != 1 || sending) {
      throw_dom_exception(r, "InvalidStateError", "Expected an open request");
    }
    xhr_send(r, request, s, value);
  } else if (op == XHR_SET_HEADER) {
    if (argc < 2) {
      dom_exception(r, "TypeError", "Expected header name and value");
    }
    ZxValue name = xhr_bytestring(r, value);
    ZxRoots roots = {r->roots, &name, 1};
    r->roots = &roots;
    ZxValue text = xhr_bytestring(r, call[2]);
    r->roots = roots.parent;
    if (s[XHR_STATE].number != 1 || s[XHR_TASK].type == ZX_FUNCTION) {
      throw_dom_exception(r, "InvalidStateError", "Expected an open request");
    }
    if (!http_token(name)) {
      throw_dom_exception(r, "SyntaxError", "Invalid HTTP header name");
    }
    name = header_key(r, name);
    text = checked_header_value(r, text, 1);
    if (request_header_allowed(r, HEADERS_REQUEST, name, text)) {
      header_append(r, header_list(s[XHR_HEADERS]), name, text);
    }
  }
  return zx_void();
}

static void xhr_accessor(ZxRuntime *r, ZxValue proto, const char *name, int slot) {
  char get[48], set[48];
  snprintf(get, sizeof get, "get %s", name);
  snprintf(set, sizeof set, "set %s", name);
  ZxValue desc = own_fields(r);
  put(r, desc, "get", receiver_function(r, xhr_member, zx_number(slot), get, 0));
  put(r, desc, "set", receiver_function(r, xhr_member, zx_number(-slot), set, 1));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, name), desc);
}

static void xhr_globals(ZxRuntime *r, ZxValue fields, Node *doc) {
  ZxValue target = zx_native_closure(r, illegal_constructor, NULL, 0);
  ZxValue upload = zx_native_closure(r, illegal_constructor, NULL, 0);
  put(r, fields, "XMLHttpRequestEventTarget", target);
  put(r, fields, "XMLHttpRequestUpload", upload);
  give_prototype(r, target, zx_utf8(r, "XMLHttpRequestEventTarget"));
  give_prototype(r, upload, zx_utf8(r, "XMLHttpRequestUpload"));
  ZxValue captures[] = {doc->self, field(r, upload, "prototype")};
  ZxValue ctor = zx_native_closure(r, xhr_constructor, captures, 2);
  put(r, fields, "XMLHttpRequest", ctor);
  give_prototype(r, ctor, zx_utf8(r, "XMLHttpRequest"));
  ZxValue proto = field(r, ctor, "prototype"), common = field(r, target, "prototype");
  const char *states[] = {"UNSENT", "OPENED", "HEADERS_RECEIVED", "LOADING", "DONE"};
  for (int i = 0; i < 5; i++) {
    ZxValue desc = property_of(r, zx_number(i), 0, 1);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, proto, zx_utf8(r, states[i]), desc);
    define_with(r, ctor, zx_utf8(r, states[i]), desc);
  }
  const char *props[] = {"readyState",      "status",       "statusText",
                         "responseURL",     "upload",       "timeout",
                         "withCredentials", "responseType", "response",
                         "responseText",    "responseXML"};
  for (int i = 0; i <= XHR_XML; i++) {
    if (i >= XHR_TIMEOUT && i <= XHR_TYPE) {
      xhr_accessor(r, proto, props[i], i);
    } else {
      webidl_getter(r, proto, props[i], xhr_member, i);
    }
  }
  const char *methods[] = {"open",
                           "send",
                           "abort",
                           "overrideMimeType",
                           "setRequestHeader",
                           "getResponseHeader",
                           "getAllResponseHeaders"};
  const int arity[] = {2, 0, 0, 1, 2, 1, 0};
  for (int i = 0; i <= XHR_ALL_HEADERS - XHR_OPEN; ++i) {
    put(r, proto, methods[i],
        receiver_function(r, xhr_member, zx_number(XHR_OPEN + i), methods[i],
                          arity[i]));
  }
  for (int i = XHR_HANDLER; i <= XHR_CHANGE; ++i) {
    char name[32];
    snprintf(name, sizeof name, "on%s", xhr_events[i - XHR_HANDLER]);
    xhr_accessor(r, i == XHR_CHANGE ? proto : common, name, i);
  }
}
