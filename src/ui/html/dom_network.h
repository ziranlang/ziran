/* Pages hear when the host gains or loses its last network interface. Only a
 * page with a listener for it makes the event loop look at the interfaces. */
enum { NETWORK_INTERVAL_MS = 250 };

static void watch_network(ZxRuntime *r, ZxValue type) {
  ZxValue *state = host_state(r).heap->items;
  if (state[HOST_NETWORK].type != ZX_NUMBER &&
      (zx_same_value(type, zx_utf8(r, "online")) ||
       zx_same_value(type, zx_utf8(r, "offline")))) {
    state[HOST_NETWORK] = zx_number(zx_network_connected() > 0);
    state[HOST_NETWORK_DUE] = zx_number(monotonic_ms() + NETWORK_INTERVAL_MS);
  }
}

/* The documents that are open, with those of popups, frames after what holds them. The
 * list is a snapshot, because listeners can remove or navigate frames. */
static ZxValue live_documents(ZxRuntime *r) {
  ZxValue documents = zx_array(r, host_state(r).heap->items, 1),
          popups = host_state(r).heap->items[HOST_POPUPS];
  for (size_t i = 0; i < popups.heap->length;) {
    ZxValue shown = popups.heap->items[i].heap->items[0].heap->items[0];
    if (unwrap(shown)->closed) {
      remove_index(popups, i);
    } else {
      push(r, documents, shown);
      i++;
    }
  }
  for (size_t i = 0; i < documents.heap->length; i++) {
    Node *doc = unwrap(documents.heap->items[i]);
    for (Node *n = first(doc); n; n = following(doc, n)) {
      if (element_in(n, "iframe frame") && n->content.type == ZX_USERDATA) {
        push(r, documents, n->content);
      }
    }
  }
  return documents;
}

/* The time in ms until the next look, or 0 after a change was reported. */
static double network_changed(ZxRuntime *r, double now, int run) {
  ZxValue *state = host_state(r).heap->items;
  double due = state[HOST_NETWORK_DUE].number;
  if (now < due) {
    return due - now;
  }
  int connected = zx_network_connected();
  state[HOST_NETWORK_DUE] = zx_number(now + NETWORK_INTERVAL_MS);
  if (connected < 0 || connected == (int)state[HOST_NETWORK].number) {
    return NETWORK_INTERVAL_MS;
  }
  if (!run) {
    state[HOST_NETWORK_DUE] = zx_number(now); /* The next turn reports it. */
    return 0;
  }
  state[HOST_NETWORK] = zx_number(connected);
  const char *type = connected ? "online" : "offline";
  if (state[0].type != ZX_USERDATA) { /* a worker */
    ZxValue scope = field(r, state[0], "defaultView");
    if (scope.type != ZX_VOID) {
      dispatch_event(r, scope, new_event(r, "Event", type));
    }
    return 0;
  }
  ZxValue documents = live_documents(r);
  ZxRoots roots = {r->roots, &documents, 1};
  r->roots = &roots;
  for (size_t i = 0; i < documents.heap->length; i++) {
    Node *doc = unwrap(documents.heap->items[i]);
    if (!doc->closed && doc->window.type != ZX_VOID) {
      dispatch_event(r, doc->window, new_event(r, "Event", type));
    }
  }
  r->roots = roots.parent;
  return 0;
}
