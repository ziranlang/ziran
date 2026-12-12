/* A port's endpoint owns its queue. Transferring a port moves the endpoint
 * to a new wrapper, so the old wrapper can no longer send or receive. */
enum { PORT_OWNER, PORT_PEER, PORT_PENDING, PORT_STARTED, PORT_HANDLER };

static const ZxClass port_class = {"MessagePort", NULL, NULL};
static ZxValue wrap_port(ZxRuntime *r, ZxValue endpoint);

static ZxValue deliver_message(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  ZxValue target = fn.heap->items[0], event = fn.heap->items[1];
  if (target.type == ZX_ARRAY) {
    ZxValue *state = target.heap->items;
    if (state[PORT_PEER].type == ZX_NULL) {
      return zx_void();
    }
    if (!zx_truth(state[PORT_STARTED])) {
      push(r, state[PORT_PENDING], event);
      return zx_void();
    }
    target = state[PORT_OWNER];
  }
  notify_handler(r, target, "onmessage", event);
  return zx_void();
}

static void send_message(ZxRuntime *r, ZxValue target, ZxValue event) {
  ZxValue pair[] = {target, event};
  queue_task(r, zx_native_closure(r, deliver_message, pair, 2), zx_array(r, NULL, 0), 0,
             0, 0);
}

static ZxValue transfer_ports(ZxRuntime *r, ZxValue transfer, ZxValue sender) {
  ZxValue ports = zx_array(r, NULL, 0);
  if (transfer.type == ZX_OBJECT) {
    transfer = field(r, transfer, "transfer");
  }
  if (transfer.type == ZX_VOID) {
    return ports;
  }
  if (transfer.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "transfer list must be an array");
  }
  for (size_t i = 0; i < transfer.heap->length; i++) {
    ZxValue port = transfer.heap->items[i];
    if (port.type != ZX_USERDATA || port.heap->userdata_class != &port_class ||
        port.heap == sender.heap) {
      dom_exception(r, "DataCloneError", "invalid transfer");
    }
    ZxValue state = port.heap->items[0].heap->items[0];
    if (state.heap->items[PORT_OWNER].heap != port.heap) {
      dom_exception(r, "DataCloneError", "port already transferred");
    }
    for (size_t j = 0; j < i; j++) {
      if (transfer.heap->items[j].heap == port.heap) {
        dom_exception(r, "DataCloneError", "duplicate transfer");
      }
    }
  }
  for (size_t i = 0; i < transfer.heap->length; i++) {
    ZxValue state = transfer.heap->items[i].heap->items[0].heap->items[0];
    push(r, ports, wrap_port(r, state));
  }
  return ports;
}

static ZxValue post_message(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "message required");
  }
  ZxValue sender = fn.heap->items[0], target, source = zx_null(),
          origin = zx_utf8(r, ""), transfer = zx_void();
  Node *doc = zx_userdata_data(sender, &node_class);
  if (doc) {
    if (doc->closed) {
      return zx_void();
    }
    Node *owner = unwrap(host_state(r).heap->items[0]);
    target = doc->window;
    source = owner->window;
    origin = url_part(r, document_url(r, owner), "origin");
    ZxValue to = count > 1 ? args[1] : zx_void();
    if (count > 2) {
      transfer = args[2];
    }
    if (to.type == ZX_OBJECT) {
      transfer = field(r, to, "transfer");
      to = field(r, to, "targetOrigin");
    }
    char *text = to.type == ZX_VOID ? NULL : zx_to_utf8(r, to);
    ZxValue destination = url_part(r, document_url(r, doc), "origin");
    int match = text && !strcmp(text, "*");
    if (!match) {
      match = !doc->isolated &&
              zx_truth(zx_binary(r, 6, destination,
                                 !text || !strcmp(text, "/") ? origin : to));
    }
    free(text);
    if (!match) {
      return zx_void();
    }
  } else {
    ZxValue *state = fn.heap->items[1].heap->items;
    if (state[PORT_OWNER].heap != sender.heap || state[PORT_PEER].type == ZX_NULL) {
      return zx_void();
    }
    target = state[PORT_PEER];
    if (count > 1) {
      transfer = args[1];
    }
  }
  ZxValue event = zx_object(r, NULL, NULL, 0);
  put(r, event, "data", clone_value(r, args[0]));
  put(r, event, "ports", transfer_ports(r, transfer, sender));
  put(r, event, "origin", origin);
  put(r, event, "source", source);
  put(r, event, "lastEventId", zx_utf8(r, ""));
  if (doc) {
    ZxValue pair[] = {target, event};
    document_task(r, doc->self, zx_native_closure(r, deliver_message, pair, 2),
                  zx_array(r, NULL, 0), 0, 0, 0);
  } else {
    send_message(r, target, event);
  }
  return zx_void();
}

static void start_port(ZxRuntime *r, ZxValue endpoint) {
  ZxValue *state = endpoint.heap->items;
  state[PORT_STARTED] = zx_boolean(1);
  ZxValue queue = state[PORT_PENDING];
  for (size_t i = 0; i < queue.heap->length; i++) {
    send_message(r, endpoint, queue.heap->items[i]);
  }
  queue.heap->length = 0;
}

static ZxValue port_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  ZxValue endpoint = fn.heap->items[1], *state = endpoint.heap->items;
  if (state[PORT_OWNER].heap != fn.heap->items[0].heap) {
    return zx_void();
  }
  if (zx_truth(fn.heap->items[2])) {
    start_port(r, endpoint);
  } else if (state[PORT_PEER].type == ZX_ARRAY) {
    state[PORT_PEER].heap->items[PORT_PEER] = zx_null();
    state[PORT_PEER] = zx_null();
    state[PORT_PENDING].heap->length = 0;
  }
  return zx_void();
}

static ZxValue port_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue endpoint = fn.heap->items[0], *state = endpoint.heap->items;
  char name[64];
  member_name(args[1], name);
  if (!strcmp(name, "onmessage")) {
    if (state[PORT_OWNER].heap != args[0].heap) {
      return zx_null();
    }
    if (count == 3) {
      state[PORT_HANDLER] = args[2].type == ZX_FUNCTION ? args[2] : zx_null();
      if (args[2].type == ZX_FUNCTION) {
        start_port(r, endpoint);
      }
    }
    return state[PORT_HANDLER];
  }
  ZxValue captures[] = {args[0], endpoint, zx_boolean(!strcmp(name, "start"))};
  if (!strcmp(name, "postMessage")) {
    return zx_native_closure(r, post_message, captures, 2);
  }
  if (token_in("start close", name)) {
    return zx_native_closure(r, port_action, captures, 3);
  }
  return zx_void();
}

static ZxValue wrap_port(ZxRuntime *r, ZxValue endpoint) {
  ZxValue port = zx_userdata(r, &port_class, NULL,
                             zx_native_closure(r, port_access, &endpoint, 1));
  endpoint.heap->items[PORT_OWNER] = port;
  endpoint.heap->items[PORT_HANDLER] = zx_null();
  endpoint.heap->items[PORT_STARTED] = zx_boolean(0);
  return port;
}

static ZxValue message_channel(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  ZxValue channel = zx_object(r, NULL, NULL, 0);
  ZxValue state[] = {zx_void(), zx_null(), zx_array(r, NULL, 0), zx_boolean(0),
                     zx_null()};
  ZxValue first = zx_array(r, state, 5);
  state[PORT_PEER] = first;
  state[PORT_PENDING] = zx_array(r, NULL, 0);
  ZxValue second = zx_array(r, state, 5);
  first.heap->items[PORT_PEER] = second;
  put(r, channel, "port1", wrap_port(r, first));
  put(r, channel, "port2", wrap_port(r, second));
  return channel;
}
