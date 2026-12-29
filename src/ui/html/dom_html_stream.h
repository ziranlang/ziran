/* Keep input as chunks until closing the writer so character references,
 * UTF-16 pairs and markup tokens can cross write boundaries. */
enum {
  STREAM_TARGET,
  STREAM_SAFE,
  STREAM_OPTIONS,
  STREAM_CHUNKS,
  STREAM_WRITER,
  STREAM_CLOSED,
  STREAM_PLACEMENT,
  STREAM_SLOTS
};

enum { STREAM_LOCK, STREAM_WRITE, STREAM_CLOSE, STREAM_ABORT, STREAM_RELEASE };

static ZxValue commit_html_stream(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = fn.heap->items[0].heap->items;
  ZxValue sep = zx_utf8(r, "");
  ZxValue markup = zx_array_join(r, state[STREAM_CHUNKS], sep);
  ZxValue input[] = {markup, state[STREAM_OPTIONS]};
  set_html(r, unwrap(state[STREAM_TARGET]), input, 2, zx_truth(state[STREAM_SAFE]),
           (enum HtmlPlacement)state[STREAM_PLACEMENT].number);
  return zx_void();
}

static ZxValue html_stream_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  ZxValue *state = fn.heap->items[0].heap->items;
  int op = (int)fn.heap->items[1].number;
  if (op == STREAM_LOCK) {
    if (state[STREAM_WRITER].type != ZX_VOID) {
      dom_exception(r, "TypeError", "stream already locked");
    }
    ZxValue writer = zx_object(r, NULL, NULL, 0);
    state[STREAM_WRITER] = writer;
    const char *methods[] = {"getWriter", "write", "close", "abort", "releaseLock"};
    for (int i = STREAM_WRITE; i <= STREAM_RELEASE; i++) {
      ZxValue captures[] = {fn.heap->items[0], zx_number(i), writer};
      put(r, writer, methods[i], zx_native_closure(r, html_stream_action, captures, 3));
    }
    return writer;
  }
  int current = state[STREAM_WRITER].type == ZX_OBJECT &&
                state[STREAM_WRITER].heap == fn.heap->items[2].heap;
  if (op == STREAM_RELEASE) {
    if (current) {
      state[STREAM_WRITER] = zx_void();
    }
    return zx_void();
  }
  ZxValue promise = zx_promise_new(r);
  if (!current || zx_truth(state[STREAM_CLOSED])) {
    return zx_promise_reject(
        r, promise,
        dom_error(r, "TypeError", current ? "stream is closed" : "writer released"));
  }
  if (op == STREAM_WRITE) {
    push(r, state[STREAM_CHUNKS], zx_text(r, count ? args[0] : zx_void()));
  } else {
    state[STREAM_CLOSED] = zx_boolean(1);
    ZxRoots roots = {r->roots, &promise, 1};
    r->roots = &roots;
    ZxValue result;
    int ok = op != STREAM_CLOSE ||
             zx_protected_call(
                 r, zx_native_closure(r, commit_html_stream, fn.heap->items, 1), NULL,
                 0, &result);
    r->roots = roots.parent;
    state[STREAM_CHUNKS] = zx_void();
    if (!ok) {
      return zx_promise_reject(r, promise, result);
    }
  }
  return zx_promise_resolve(r, promise, zx_void());
}

static ZxValue html_stream(ZxRuntime *r, Node *node, int safe, ZxValue options,
                           enum HtmlPlacement where) {
  ZxValue state[] = {node->self,           zx_boolean(safe), options,
                     zx_array(r, NULL, 0), zx_void(),        zx_boolean(0),
                     zx_number(where)};
  ZxValue captures[] = {zx_array(r, state, STREAM_SLOTS), zx_number(STREAM_LOCK)};
  ZxValue stream = zx_object(r, NULL, NULL, 0);
  put(r, stream, "getWriter", zx_native_closure(r, html_stream_action, captures, 2));
  return stream;
}
