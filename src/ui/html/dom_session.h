/* A popup keeps the addresses of the documents it showed. No document survives a
 * navigation, so going back loads the page again and tells it why. */
enum { SESSION_STEPS, SESSION_INDEX, SESSION_SLOTS };

enum { STEP_URL, STEP_REASONS, STEP_SLOTS };

static ZxValue session_step(ZxRuntime *r, ZxValue url) {
  ZxValue step[STEP_SLOTS] = {[STEP_URL] = url, [STEP_REASONS] = zx_void()};
  return zx_array(r, step, STEP_SLOTS);
}

static void session_begin(ZxRuntime *r, Node *doc) {
  ZxValue step = session_step(r, document_url(r, doc));
  ZxValue session[SESSION_SLOTS] = {
      [SESSION_STEPS] = zx_array(r, &step, 1), [SESSION_INDEX] = zx_number(0)};
  doc->session = zx_array(r, session, SESSION_SLOTS);
}

static ZxValue text_or_null(ZxRuntime *, const char *);

/* What kept DOC and the documents of its frames from being stored. FRAME holds DOC, or
 * is NULL for the popup itself. A frame of another origin shows its element only. */
static ZxValue blocking_details(ZxRuntime *r, Node *doc, Node *frame) {
  ZxValue details = own_fields(r);
  ZxRoots roots = {r->roots, &details, 1};
  r->roots = &roots;
  int hidden = frame && doc->isolated;
  put(r, details, "src", text_or_null(r, frame ? attribute(frame, "src") : NULL));
  put(r, details, "id", text_or_null(r, frame ? attribute(frame, "id") : NULL));
  put(r, details, "url", hidden ? zx_null() : document_url(r, doc));
  put(r, details, "name", text_or_null(r, frame ? attribute(frame, "name") : NULL));
  ZxValue reasons = zx_null(), children = zx_null();
  if (!hidden) {
    /* The window that opened a popup shares its browsing context group. */
    ZxValue shared = zx_utf8(r, "non-trivial-browsing-context-group");
    reasons = zx_array(r, &shared, frame ? 0 : 1);
    children = zx_array(r, NULL, 0);
  }
  put(r, details, "reasons", reasons);
  put(r, details, "children", children);
  for (Node *n = hidden ? NULL : first(doc); n; n = following(doc, n)) {
    if (element_in(n, "iframe") && n->content.type == ZX_USERDATA) {
      push(r, children, blocking_details(r, unwrap(n->content), n));
    }
  }
  r->roots = roots.parent;
  return details;
}

static ZxValue session_navigate(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  ZxValue *request = fn.heap->items;
  Node *old = unwrap(request[0]);
  if (old->closed || old->window.type != ZX_USERDATA) {
    return zx_void();
  }
  ZxValue *session = old->session.heap->items, steps = session[SESSION_STEPS];
  size_t index = (size_t)session[SESSION_INDEX].number;
  int traverse = request[3].type == ZX_NUMBER, replace = zx_truth(request[2]);
  ZxValue url = request[1], proxy = old->window, step = zx_void();
  if (traverse) {
    step = steps.heap->items[(size_t)request[3].number];
    url = step.heap->items[STEP_URL];
  }
  ZxValue fields = proxy.heap->items[0].heap->items[1],
          opener = field(r, fields, "opener");
  Node *owner =
      opener.type == ZX_USERDATA ? unwrap(opener.heap->items[0].heap->items[0]) : old;
  DocumentLoad load = begin_document_load();
  if (traverse) {
    load.traversed = 1;
    load.not_restored = step.heap->items[STEP_REASONS];
  }
  char *address = zx_to_utf8(r, url);
  Node *doc = !strcasecmp(address, "about:blank")
                  ? blank_document(r, owner)
                  : network_document(r, owner, address, 1, &load);
  free(address);
  ZxValue live[] = {doc->self, old->self,          proxy,     opener,
                    step,      load.server_timing, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 8};
  r->roots = &roots;
  ZxValue event = new_event(r, "BeforeUnloadEvent", "beforeunload");
  set_part(r, event, "cancelable", zx_boolean(1));
  old->unloading = 1;
  dispatch_event(r, proxy, event);
  dispatch_event(r, proxy, new_event(r, "PageSwapEvent", "pageswap"));
  old->unloading = 0;
  ZxValue *left = steps.heap->items[index].heap->items;
  left[STEP_URL] = document_url(r, old);
  left[STEP_REASONS] = blocking_details(r, old, NULL);
  leave_document(r, old, 0);
  if (traverse) {
    index = (size_t)request[3].number;
  } else {
    index += !replace;
    steps.heap->length = index;
    push(r, steps, session_step(r, document_url(r, doc)));
  }
  session[SESSION_INDEX] = zx_number((double)index);
  doc->session = old->session;
  doc->is_popup = old->is_popup;
  old->window = zx_void();
  create_window(r, doc, proxy, &load);
  live[6] = load.readings[0];
  live[7] = load.readings[1];
  put(r, proxy.heap->items[0].heap->items[1], "opener", opener);
  scan_resources(r, doc);
  finish_document_load(r, doc, &load);
  if (!doc->closed && doc->window.type == ZX_USERDATA) {
    document_load_event(r, doc, doc->window, "pageshow");
    document_load_event(r, doc, doc->window, "pagereveal");
  }
  r->roots = roots.parent;
  return zx_void();
}

static void session_request(ZxRuntime *r, Node *doc, ZxValue url, int replace,
                            ZxValue target) {
  ZxValue captures[] = {doc->self, url, zx_boolean(replace), target};
  document_task(r, doc->self, zx_native_closure(r, session_navigate, captures, 4),
                zx_array(r, NULL, 0), 0, 0, 0);
}

/* Whether a popup moves by DELTA to another of its documents. */
static int session_traverse(ZxRuntime *r, Node *doc, double delta) {
  if (doc->session.type != ZX_ARRAY) {
    return 0;
  }
  ZxValue *session = doc->session.heap->items;
  double last = (double)doc->entries.heap->length - 1,
         next = (double)doc->index + delta;
  double steps = next < 0 ? next : next - last;
  double target = session[SESSION_INDEX].number + steps;
  if (!(target >= 0 && target < session[SESSION_STEPS].heap->length)) {
    return 0;
  }
  session_request(r, doc, zx_void(), 0, zx_number(target));
  return 1;
}

/* Whether URL belongs to another document, which only a popup can load. */
static int session_leaves(ZxRuntime *r, Node *doc, ZxValue url, int replace) {
  if (doc->session.type != ZX_ARRAY) {
    return 0;
  }
  char *from = zx_to_utf8(r, document_url(r, doc)), *to = zx_to_utf8(r, url);
  int network = !strncasecmp(to, "http://", 7) || !strncasecmp(to, "https://", 8);
  from[strcspn(from, "#")] = 0;
  to[strcspn(to, "#")] = 0;
  int leaves = network && strcmp(from, to);
  free(from);
  free(to);
  if (leaves) {
    session_request(r, doc, url, replace, zx_void());
  }
  return leaves;
}
