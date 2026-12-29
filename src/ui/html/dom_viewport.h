/* Keep a snapshot only while a window, display object or media query has a
 * listener. Reading matches alone does not subscribe a page to resizes. */
enum { VIEW_DOCUMENT, VIEW_WIDTH, VIEW_HEIGHT, VIEW_QUERIES, VIEW_LIST, VIEW_DISPLAYS };

enum { WATCH_DOC, WATCH_TARGET, WATCH_LIST, WATCH_ORIENTATION };

static int query_result(ZxRuntime *r, Node *doc, ZxValue state) {
  char *text = zx_to_utf8(r, state.heap->items[QUERY_MEDIA]);
  int result = media_matches(r, doc, text);
  free(text);
  return result;
}

static ZxValue watch_viewport(ZxRuntime *r, Node *doc, ZxValue query) {
  ZxValue *views = &host_state(r).heap->items[HOST_VIEWPORTS];
  if (views->type == ZX_VOID) {
    *views = zx_array(r, NULL, 0);
  }
  ZxValue view = zx_void();
  for (size_t i = 0; i < views->heap->length; i++) {
    if (views->heap->items[i].heap->items[VIEW_DOCUMENT].heap == doc->self.heap) {
      view = views->heap->items[i];
      break;
    }
  }
  if (view.type == ZX_VOID) {
    ZxValue slots[] = {doc->self,
                       zx_number(viewport_size(r, doc, 1)),
                       zx_number(viewport_size(r, doc, 0)),
                       zx_array(r, NULL, 0),
                       listener_list(r, doc->window_listeners, zx_utf8(r, "resize"), 1),
                       zx_array(r, NULL, 0)};
    view = zx_array(r, slots, 6);
    push(r, *views, view);
  }
  if (query.type == ZX_ARRAY) {
    ZxValue queries = view.heap->items[VIEW_QUERIES];
    for (size_t i = 0; i < queries.heap->length; i++) {
      if (queries.heap->items[i].heap == query.heap) {
        return view;
      }
    }
    query.heap->items[QUERY_MATCH] = zx_boolean(query_result(r, doc, query));
    push(r, queries, query);
  }
  return view;
}

static ZxValue query_handler(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue state = fn.heap->items[0];
  if (count) {
    ZxValue value = handler_value(args[0]);
    state.heap->items[QUERY_HANDLER] = value;
    place_handler(r, hidden_state(r, state.heap->items[QUERY_TARGET]),
                  zx_utf8(r, "change"), value.type == ZX_FUNCTION, 0);
    if (value.type == ZX_FUNCTION) {
      watch_viewport(r, unwrap(state.heap->items[QUERY_DOCUMENT]), state);
    }
  }
  return state.heap->items[QUERY_HANDLER];
}

static ZxValue init_query_observer(ZxRuntime *r, ZxValue query, ZxValue document,
                                   ZxValue media) {
  ZxValue slots[] = {
      document,  media,
      query,     zx_void(),
      zx_null(), listener_list(r, hidden_state(r, query), zx_utf8(r, "change"), 1)};
  ZxValue state = zx_array(r, slots, 6);
  ZxValue hidden[] = {hidden_state(r, query), host_state(r).heap->items[HOST_QUERY_KEY],
                      zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), hidden, 4);
  ZxValue access = zx_native_closure(r, query_handler, &state, 1);
  ZxValue desc = zx_object(r, NULL, NULL, 0),
          prop[] = {query, zx_utf8(r, "onchange"), desc};
  put(r, desc, "get", access);
  put(r, desc, "set", access);
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), prop, 3);
  return state;
}

/* The event inherits its target window's prototype. Restore the active page
 * before calling listeners so a parent callback still navigates the parent. */
static ZxValue viewport_event(ZxRuntime *r, Node *doc, const char *class,
                              const char *type) {
  ZxValue *host = host_state(r).heap->items, previous = host[0];
  ZxRoots roots = {r->roots, &previous, 1};
  r->roots = &roots;
  host[0] = doc->self;
  ZxValue event = new_event(r, class, type);
  host[0] = previous;
  r->roots = roots.parent;
  return event;
}

/* At an event-loop boundary consecutive writes have settled. Send resize
 * before change and let new listeners observe the following turn. */
static int viewport_changed(ZxRuntime *r, int run) {
  ZxValue views = host_state(r).heap->items[HOST_VIEWPORTS];
  for (size_t i = views.heap->length; i > 0; i--) {
    ZxValue *view = views.heap->items[i - 1].heap->items;
    Node *doc = unwrap(view[VIEW_DOCUMENT]);
    ZxValue queries = view[VIEW_QUERIES];
    for (size_t j = queries.heap->length; j > 0; j--) {
      ZxValue *q = queries.heap->items[j - 1].heap->items;
      if (!q[QUERY_LIST].heap->length) {
        remove_index(queries, j - 1);
      }
    }
    ZxValue displays = view[VIEW_DISPLAYS];
    for (size_t j = displays.heap->length; j > 0; j--) {
      ZxValue *d = displays.heap->items[j - 1].heap->items;
      Node *owner = unwrap(d[WATCH_DOC]);
      if (!d[WATCH_LIST].heap->length || owner->closed ||
          owner->window.type != ZX_USERDATA ||
          (owner->frame.type == ZX_USERDATA &&
           tree_root(unwrap(owner->frame))->html.type != HTML_DOCUMENT)) {
        remove_index(displays, j - 1);
      }
    }
    if (doc->closed || doc->window.type != ZX_USERDATA ||
        (doc->frame.type == ZX_USERDATA &&
         tree_root(unwrap(doc->frame))->html.type != HTML_DOCUMENT) ||
        (!queries.heap->length && !view[VIEW_LIST].heap->length &&
         !displays.heap->length)) {
      remove_index(views, i - 1);
      continue;
    }
    double width = viewport_size(r, doc, 1), height = viewport_size(r, doc, 0);
    if (width == view[VIEW_WIDTH].number && height == view[VIEW_HEIGHT].number) {
      continue;
    }
    if (!run) {
      return 1;
    }
    int rotated =
        (width >= height) != (view[VIEW_WIDTH].number >= view[VIEW_HEIGHT].number);
    size_t watched = displays.heap->length;
    view[VIEW_WIDTH] = zx_number(width);
    view[VIEW_HEIGHT] = zx_number(height);
    size_t count = queries.heap->length;
    dispatch_event(r, doc->window, viewport_event(r, doc, "Event", "resize"));
    for (size_t j = 0; j < watched; j++) {
      ZxValue *d = displays.heap->items[j].heap->items;
      Node *owner = unwrap(d[WATCH_DOC]);
      int orientation = zx_truth(d[WATCH_ORIENTATION]);
      if ((!orientation || rotated) && !owner->closed &&
          owner->window.type == ZX_USERDATA) {
        dispatch_event(
            r, d[WATCH_TARGET],
            viewport_event(r, owner, "Event", orientation ? "change" : "resize"));
      }
    }
    for (size_t j = 0; j < count && doc->window.type == ZX_USERDATA; j++) {
      ZxValue state = queries.heap->items[j], *q = state.heap->items;
      int matches = query_result(r, doc, state);
      if (zx_truth(q[QUERY_MATCH]) != matches) {
        q[QUERY_MATCH] = zx_boolean(matches);
        ZxValue event = viewport_event(r, doc, "MediaQueryListEvent", "change");
        set_part(r, event, "matches", q[QUERY_MATCH]);
        set_part(r, event, "media", q[QUERY_MEDIA]);
        dispatch_event(r, q[QUERY_TARGET], event);
      }
    }
    return 1;
  }
  return 0;
}
