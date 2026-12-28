/* WebSocket extends the event-target object with one libcurl easy handle in
 * connect-only websocket mode. The constructor performs the upgrade request
 * synchronously, then a scheduled task drains frames like a timer callback,
 * so handlers attached after construction still receive open, message and
 * close events. */
#include <unistd.h>

#define WS_TEXT 1u   /* CURLWS_TEXT */
#define WS_BINARY 2u /* CURLWS_BINARY */
#define WS_CLOSE 8u  /* CURLWS_CLOSE, renumbered in libcurl 8.14 */
#define WS_AGAIN 81  /* CURLE_AGAIN */

/* Mirrors the first fields of struct curl_ws_frame (libcurl 8.14 layout) so
 * the dlopened library's frame metadata reads correctly. */
typedef struct {
  int age, flags;
  long long offset, bytesleft;
} WsFrame;

typedef struct {
  void *easy;
  unsigned flags;
  int phase, array_buffer;
  double buffered, transmitted;
  char *buffer;
  size_t length, capacity;
} SocketState;

static struct {
  int (*recv)(void *, void *, size_t, size_t *, const void **);
  int (*send)(void *, const void *, size_t, size_t *, size_t, unsigned int);
} ws_api;

/* Websocket symbols stay optional so fetch keeps working against a libcurl
 * build without websocket support. */
static int ws_backend(void) {
  if (ws_api.recv) {
    return 1;
  }
  http_backend();
  ws_api.recv = dlsym(http_client.lib, "curl_ws_recv");
  ws_api.send = dlsym(http_client.lib, "curl_ws_send");
  return ws_api.recv && ws_api.send;
}

static void socket_release(void *data) {
  SocketState *state = data;
  free(state->buffer);
  if (state->easy) {
    http_client.cleanup(state->easy);
    state->easy = NULL;
  }
  free(state);
}

static const ZxClass socket_handle_class = {"WebSocketHandle", socket_release, NULL};

enum { SOCKET_PHASE, SOCKET_BUFFERED, SOCKET_BINARY };

static ZxValue socket_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue call = args[1], socket = call.heap->items[0];
  SocketState *state =
      zx_userdata_data(hidden_state(r, hidden_state(r, socket)), &socket_handle_class);
  if (!state) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  switch ((int)args[0].number) {
  case SOCKET_PHASE:
    return zx_number(state->phase);
  case SOCKET_BUFFERED:
    return zx_number(state->buffered);
  case SOCKET_BINARY:
    return zx_utf8(r, state->array_buffer ? "arraybuffer" : "blob");
  }
  ZxValue value = call.heap->length > 1 ? zx_text(r, call.heap->items[1]) : zx_void();
  if (zx_same_value(value, zx_utf8(r, "arraybuffer"))) {
    state->array_buffer = 1;
  } else if (zx_same_value(value, zx_utf8(r, "blob"))) {
    state->array_buffer = 0;
  }
  return zx_void();
}

/* Bytes sent by a listener remain observable until the next network event. */
static void socket_emit(ZxRuntime *r, ZxValue socket, SocketState *state,
                        ZxValue event) {
  state->buffered -= state->transmitted;
  state->transmitted = 0;
  dispatch_event(r, socket, event);
}

static void socket_closed(ZxRuntime *r, ZxValue socket, SocketState *state, int code,
                          ZxValue reason, int clean) {
  if (state->phase == 3) {
    return;
  }
  state->phase = 3;
  if (!clean) {
    socket_emit(r, socket, state, new_event(r, "Event", "error"));
  }
  ZxValue event = new_event(r, "CloseEvent", "close");
  set_part(r, event, "code", zx_number(code));
  set_part(r, event, "reason", reason);
  set_part(r, event, "wasClean", zx_boolean(clean));
  socket_emit(r, socket, state, event);
}

static void socket_broken(ZxRuntime *r, ZxValue socket, SocketState *state) {
  socket_closed(r, socket, state, 1006, zx_utf8(r, ""), 0);
}

static ZxValue socket_binary(ZxRuntime *r, SocketState *state) {
  const char *bytes = state->length ? state->buffer : "";
  if (state->array_buffer) {
    return field(r, zx_numeric_array(r, ZX_TA_U8, bytes, state->length), "buffer");
  }
  BlobData *blob;
  ZxValue result = new_blob(r, zx_utf8(r, ""), &blob);
  memcpy(extend_blob(blob, state->length), bytes, state->length);
  return result;
}

static void socket_drain(ZxRuntime *r, ZxValue socket, SocketState *state) {
  if (state->phase != 0 || !state->easy) {
    if (state->easy) {
      http_client.cleanup(state->easy);
      state->easy = NULL;
    }
    socket_broken(r, socket, state);
    return;
  }
  state->phase = 1;
  ZxValue open = new_event(r, "Event", "open");
  socket_emit(r, socket, state, open);
  double deadline = monotonic_ms() + 4000;
  while (monotonic_ms() < deadline && state->phase != 3) {
    char part[4096];
    size_t received = 0;
    const void *meta = NULL;
    int code = ws_api.recv(state->easy, part, sizeof part, &received, &meta);
    if (code == WS_AGAIN) {
      usleep(10000);
      continue;
    }
    if (code) {
      socket_broken(r, socket, state);
      break;
    }
    const WsFrame *frame = meta;
    if (frame && frame->offset == 0) {
      state->length = 0;
      state->flags = (unsigned)frame->flags;
    }
    if (received) {
      if (state->length + received > state->capacity) {
        state->capacity = (state->length + received) * 2 + 1;
        char *grown = realloc(state->buffer, state->capacity);
        if (!grown) {
          zx_error("out of memory");
        }
        state->buffer = grown;
      }
      memcpy(state->buffer + state->length, part, received);
      state->length += received;
    }
    if (frame && frame->bytesleft == 0) {
      if (state->flags & WS_CLOSE) {
        int status = state->length >= 2 ? (unsigned char)state->buffer[0] * 256 +
                                              (unsigned char)state->buffer[1]
                                        : 1005;
        ZxValue reason = state->length > 2
                             ? zx_utf8_bytes(r, state->buffer + 2, state->length - 2)
                             : zx_utf8(r, "");
        socket_closed(r, socket, state, status, reason, 1);
      } else if (state->phase == 1 && (state->flags & (WS_TEXT | WS_BINARY))) {
        ZxValue message = new_event(r, "MessageEvent", "message");
        set_part(
            r, message, "data",
            (state->flags & WS_BINARY)
                ? socket_binary(r, state)
                : zx_utf8_bytes(r, state->length ? state->buffer : "", state->length));
        socket_emit(r, socket, state, message);
      }
      state->length = 0;
    } else if (!received) {
      usleep(10000);
    }
  }
  if (state->phase != 3) {
    socket_broken(r, socket, state);
  }
  free(state->buffer);
  state->buffer = NULL;
  state->capacity = state->length = 0;
  if (state->easy) {
    http_client.cleanup(state->easy);
    state->easy = NULL;
  }
}

static ZxValue socket_drain_task(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)args;
  (void)count;
  socket_drain(r, fn.heap->items[1],
               zx_userdata_data(fn.heap->items[0], &socket_handle_class));
  return zx_void();
}

static ZxValue socket_send(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  SocketState *state = zx_userdata_data(fn.heap->items[0], &socket_handle_class);
  ZxValue socket = fn.heap->items[1];
  need_arguments(r, "WebSocket", "send", count, 1);
  if (state->phase == 0) {
    dom_exception(r, "InvalidStateError", "websocket is not open");
  }
  int binary =
      args[0].type == ZX_USERDATA && token_in("Blob ArrayBuffer TypedArray DataView",
                                              args[0].heap->userdata_class->name);
  BlobData data = {0};
  blob_part(r, &data, args[0], 0);
  state->buffered += data.size;
  int failed = 0;
  if (state->phase == 1) {
    size_t sent = 0;
    int code = ws_api.send(state->easy, data.bytes, data.size, &sent, data.size,
                           binary ? WS_BINARY : WS_TEXT);
    state->transmitted += sent;
    failed = code || sent != data.size;
  }
  free(data.bytes);
  if (failed) {
    socket_broken(r, socket, state);
  }
  return zx_void();
}

static ZxValue socket_close(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  SocketState *state = zx_userdata_data(fn.heap->items[0], &socket_handle_class);
  int has_code = count && args[0].type != ZX_VOID;
  int code = 1000;
  if (has_code) {
    double n = webidl_number(r, args[0]).number;
    code = isfinite(n) ? (uint16_t)(int)fmod(trunc(n), 65536.0) : 0;
  }
  ZxValue reason =
      count > 1 && args[1].type != ZX_VOID ? zx_text(r, args[1]) : zx_utf8(r, "");
  if (code != 1000 && (code < 3000 || code > 4999)) {
    throw_dom_exception(r, "InvalidAccessError", "Invalid WebSocket close code");
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, reason, &length);
  if (length > 123) {
    free(bytes);
    throw_dom_exception(r, "SyntaxError", "WebSocket close reason exceeds 123 bytes");
  }
  unsigned char payload[125] = {(unsigned char)(code >> 8), (unsigned char)code};
  memcpy(payload + 2, bytes, length);
  free(bytes);
  if (state->phase >= 2) {
    return zx_void();
  }
  int open = state->phase == 1;
  state->phase = 2;
  /* The already queued connection task reports an interrupted handshake. */
  if (open) {
    size_t sent = 0, size = has_code || length ? length + 2 : 0;
    if (ws_api.send(state->easy, payload, size, &sent, size, WS_CLOSE) ||
        sent != size) {
      socket_broken(r, fn.heap->items[1], state);
    }
  }
  return zx_void();
}

static ZxValue websocket_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t count) {
  if (count < 1 || args[0].type != ZX_STRING) {
    dom_exception(r, "TypeError", "WebSocket requires a URL string");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue address = resolve_url(r, args[0], document_base(r, doc));
  char *url = zx_to_utf8(r, address);
  if (strchr(url, '#') ||
      (strncasecmp(url, "ws://", 5) && strncasecmp(url, "wss://", 6))) {
    free(url);
    throw_dom_exception(r, "SyntaxError", "invalid WebSocket URL");
  }
  ZxValue listeners = own_fields(r);
  ZxValue socket = with_state(r, "WebSocket", listeners, field(r, fn, "prototype"));
  put(r, socket, "url", address);
  put(r, socket, "extensions", zx_utf8(r, ""));
  put(r, socket, "protocol", zx_utf8(r, ""));
  put(r, socket, "onopen", zx_null());
  put(r, socket, "onmessage", zx_null());
  put(r, socket, "onerror", zx_null());
  put(r, socket, "onclose", zx_null());
  SocketState *state = calloc(1, sizeof *state);
  if (!state) {
    zx_error("out of memory");
  }
  ZxValue handle = zx_userdata(r, &socket_handle_class, state, zx_void());
  ZxValue slots[] = {listeners, events_of(r)[EVENTS_KEY], zx_utf8(r, "Object"), handle};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  ZxValue pair[] = {handle, socket};
  put(r, socket, "send", zx_native_closure(r, socket_send, pair, 2));
  put(r, socket, "close", zx_native_closure(r, socket_close, pair, 2));
  int connected = 0;
  if (ws_backend() && (state->easy = http_client.init())) {
    const HttpOption *address_option = http_client.option("URL"),
                     *connect_only = http_client.option("CONNECT_ONLY"),
                     *no_signal = http_client.option("NOSIGNAL"),
                     *connect_timeout = http_client.option("CONNECTTIMEOUT");
    connected = address_option && connect_only && no_signal && connect_timeout &&
                !http_client.set(state->easy, address_option->id, url) &&
                !http_client.set(state->easy, connect_only->id, 2L) &&
                !http_client.set(state->easy, no_signal->id, 1L) &&
                !http_client.set(state->easy, connect_timeout->id, 10L) &&
                !http_client.perform(state->easy);
  }
  if (!connected && state->easy) {
    http_client.cleanup(state->easy);
    state->easy = NULL;
  }
  free(url);
  document_task(r, fn.heap->items[0], zx_native_closure(r, socket_drain_task, pair, 2),
                zx_array(r, NULL, 0), 0, 0, 0);
  return socket;
}

static void websocket_globals(ZxRuntime *r, ZxValue fields, Node *doc) {
  static const char *const names[] = {"CONNECTING", "OPEN", "CLOSING", "CLOSED"};
  ZxValue ctor = zx_native_closure(r, websocket_constructor, &doc->self, 1);
  put(r, fields, "WebSocket", ctor);
  give_prototype(r, ctor, zx_utf8(r, "WebSocket"));
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  ZxValue proto = field(r, ctor, "prototype");
  webidl_getter(r, proto, "readyState", socket_property, SOCKET_PHASE);
  webidl_getter(r, proto, "bufferedAmount", socket_property, SOCKET_BUFFERED);
  ZxValue binary = own_fields(r);
  put(r, binary, "get",
      receiver_function(r, socket_property, zx_number(SOCKET_BINARY), "get binaryType",
                        0));
  put(r, binary, "set",
      receiver_function(r, socket_property, zx_number(-SOCKET_BINARY), "set binaryType",
                        1));
  put(r, binary, "enumerable", zx_boolean(1));
  put(r, binary, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, "binaryType"), binary);
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    ZxValue desc = property_of(r, zx_number(i), 0, 1);
    put(r, desc, "configurable", zx_boolean(0));
    define_with(r, ctor, zx_utf8(r, names[i]), desc);
    define_with(r, proto, zx_utf8(r, names[i]), desc);
  }
}
