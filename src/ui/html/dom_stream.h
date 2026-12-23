/* The data: transport delivers a finite UTF-8 event stream. Parse bytes before
 * splitting records so escapes for CR, LF, colons and spaces work normally. */
static size_t decode_percent(char *text) {
  size_t n = 0;
  for (char *p = text; *p; p++) {
    if (*p == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
      char pair[] = {p[1], p[2], 0};
      text[n++] = (char)strtoul(pair, NULL, 16);
      p += 2;
    } else {
      text[n++] = *p;
    }
  }
  text[n] = 0;
  return n;
}

enum { SSE_CONNECTING, SSE_OPEN, SSE_CLOSED };

static ZxValue close_stream(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  put(r, fn.heap->items[0], "readyState", zx_number(SSE_CLOSED));
  return zx_void();
}

static ZxValue stream_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue source = fn.heap->items[0], name = fn.heap->items[1],
          event = fn.heap->items[2];
  if (field(r, source, "readyState").number == SSE_CLOSED) {
    return zx_void();
  }
  if (name.type == ZX_VOID) {
    put(r, source, "readyState", zx_number(SSE_OPEN));
    dispatch_event(r, source, event);
  } else if (name.type == ZX_NULL) {
    put(r, source, "readyState", zx_number(SSE_CLOSED));
    dispatch_event(r, source, event);
  } else {
    dispatch_event(r, source, event);
  }
  return zx_void();
}

static void queue_stream_event(ZxRuntime *r, ZxValue source, ZxValue name,
                               ZxValue event) {
  ZxValue captures[] = {source, name, event};
  queue_task(r, zx_native_closure(r, stream_event, captures, 3), zx_array(r, NULL, 0),
             0, 0, 0);
}

static void parse_stream(ZxRuntime *r, ZxValue source, const char *p, size_t length) {
  const char *end = p + length;
  if (length >= 3 && !memcmp(p, "\xef\xbb\xbf", 3)) {
    p += 3;
  }
  ZxValue empty = zx_utf8(r, ""), name = empty, id = empty, data = zx_void();
  while (p < end) {
    const char *line = p;
    while (p < end && *p != '\r' && *p != '\n') {
      p++;
    }
    const char *limit = p;
    if (p < end && *p == '\r') {
      p++;
    }
    if (p < end && *p == '\n') {
      p++;
    }
    if (line == limit) {
      if (data.type != ZX_VOID) {
        name = name.heap->length ? name : zx_utf8(r, "message");
        ZxValue event =
            make_event(r, event_class_named("MessageEvent"), name, zx_void(), 1);
        set_part(r, event, "data", data);
        set_part(r, event, "lastEventId", id);
        set_part(r, event, "origin", zx_utf8(r, "null"));
        queue_stream_event(r, source, name, event);
      }
      name = empty;
      data = zx_void();
      continue;
    }
    if (*line == ':') {
      continue;
    }
    const char *value = line;
    while (value < limit && *value != ':') {
      value++;
    }
    size_t size = value - line;
    if (value < limit) {
      value++;
    }
    if (value < limit && *value == ' ') {
      value++;
    }
    if (size == 4 && !memcmp(line, "data", 4)) {
      if (data.type != ZX_VOID) {
        data = zx_join_strings(r, data, zx_utf8(r, "\n"));
      } else {
        data = empty;
      }
      data = zx_join_strings(r, data, zx_utf8_bytes(r, value, limit - value));
    } else if (size == 5 && !memcmp(line, "event", 5)) {
      name = zx_utf8_bytes(r, value, limit - value);
    } else if (size == 2 && !memcmp(line, "id", 2) &&
               !memchr(value, 0, limit - value)) {
      id = zx_utf8_bytes(r, value, limit - value);
    }
  }
}

static ZxValue event_source(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "EventSource requires a URL");
  }
  ZxValue url = resolve_url(r, args[0], document_base(r, unwrap(fn.heap->items[0])));
  ZxValue source = target_object(r, "EventSource");
  put(r, source, "url", url);
  put(r, source, "withCredentials",
      zx_boolean(count > 1 && args[1].type == ZX_OBJECT &&
                 zx_truth(field(r, args[1], "withCredentials"))));
  put(r, source, "readyState", zx_number(SSE_CONNECTING));
  put(r, source, "close", zx_native_closure(r, close_stream, &source, 1));
  char *text = zx_to_utf8(r, url);
  const char *mime = "data:text/event-stream";
  size_t size = strlen(mime);
  char *body = strchr(text, ',');
  if (!strncasecmp(text, mime, size) && body &&
      (body == text + size || !strncasecmp(text + size, ";charset=utf-8,", 15))) {
    queue_stream_event(r, source, zx_void(), new_event(r, "Event", "open"));
    body++;
    body[strcspn(body, "#")] = 0;
    size_t bytes = decode_percent(body);
    parse_stream(r, source, body, bytes);
  } else if (strncmp(text, "data:", 5)) {
    free(text);
    zx_error("unsupported EventSource transport");
  }
  free(text);
  queue_stream_event(r, source, zx_null(), new_event(r, "Event", "error"));
  return source;
}
