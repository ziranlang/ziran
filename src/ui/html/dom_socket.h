/* WebSocket extends the event-target object with one libcurl easy handle in
 * connect-only websocket mode. The constructor performs the upgrade request
 * synchronously, then a scheduled task drains frames like a timer callback,
 * so handlers attached after construction still receive open, message and
 * close events. */
#include <unistd.h>

#define WS_TEXT 1u  /* CURLWS_TEXT */
#define WS_CLOSE 8u /* CURLWS_CLOSE, renumbered in libcurl 8.14 */
#define WS_AGAIN 81 /* CURLE_AGAIN */

/* Mirrors the first fields of struct curl_ws_frame (libcurl 8.14 layout) so
 * the dlopened library's frame metadata reads correctly. */
typedef struct {
  int age, flags;
  long long offset, bytesleft;
} WsFrame;

typedef struct {
  void *easy;
  unsigned flags;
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

static void socket_emit(ZxRuntime *r, ZxValue socket, ZxValue event) {
  zx_call(r, field(r, socket, "dispatchEvent"), &event, 1);
}

static void socket_closed(ZxRuntime *r, ZxValue socket, int code, int clean) {
  if ((int)field(r, socket, "readyState").number == 3) {
    return;
  }
  put(r, socket, "readyState", zx_number(3));
  ZxValue event = new_event(r, "Event", zx_utf8(r, "close"), zx_void());
  put(r, event, "code", zx_number(code));
  put(r, event, "wasClean", zx_boolean(clean));
  put(r, event, "reason", zx_utf8(r, ""));
  socket_emit(r, socket, event);
}

/* An abnormal transport failure reports error, then close 1006. */
static void socket_broken(ZxRuntime *r, ZxValue socket) {
  ZxValue error = new_event(r, "Event", zx_utf8(r, "error"), zx_void());
  socket_emit(r, socket, error);
  socket_closed(r, socket, 1006, 0);
}

static void socket_drain(ZxRuntime *r, ZxValue socket, SocketState *state) {
  if ((int)field(r, socket, "readyState").number != 0) {
    return;
  }
  put(r, socket, "readyState", zx_number(1));
  ZxValue open = new_event(r, "Event", zx_utf8(r, "open"), zx_void());
  socket_emit(r, socket, open);
  double deadline = monotonic_ms() + 4000;
  while (monotonic_ms() < deadline && (int)field(r, socket, "readyState").number == 1) {
    char part[4096];
    size_t received = 0;
    const void *meta = NULL;
    int code = ws_api.recv(state->easy, part, sizeof part, &received, &meta);
    if (code == WS_AGAIN) {
      usleep(10000);
      continue;
    }
    if (code) {
      socket_broken(r, socket);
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
        socket_closed(r, socket, status, 1);
      } else if (state->flags & WS_TEXT) {
        ZxValue init = zx_object(r, NULL, NULL, 0);
        put(r, init, "data", zx_utf8_bytes(r, state->buffer, state->length));
        ZxValue message = new_event(r, "MessageEvent", zx_utf8(r, "message"), init);
        socket_emit(r, socket, message);
      }
      state->length = 0;
    } else if (!received) {
      usleep(10000);
    }
  }
  if ((int)field(r, socket, "readyState").number != 3) {
    socket_broken(r, socket);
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

static ZxValue socket_failure_task(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)args;
  (void)count;
  socket_broken(r, fn.heap->items[0]);
  return zx_void();
}

static ZxValue socket_send(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  SocketState *state = zx_userdata_data(fn.heap->items[0], &socket_handle_class);
  ZxValue socket = fn.heap->items[1];
  int phase = (int)field(r, socket, "readyState").number;
  if (phase == 0) {
    dom_exception(r, "InvalidStateError", "websocket is not open");
  }
  if (phase != 1 || !state->easy) {
    return zx_void();
  }
  char *text = count ? zx_to_utf8(r, args[0]) : strdup("");
  if (!text) {
    zx_error("out of memory");
  }
  size_t length = strlen(text), sent = 0;
  int code = ws_api.send(state->easy, text, length, &sent, length, WS_TEXT);
  free(text);
  if (code) {
    socket_broken(r, socket);
  }
  return zx_void();
}

static ZxValue socket_close(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  SocketState *state = zx_userdata_data(fn.heap->items[0], &socket_handle_class);
  ZxValue socket = fn.heap->items[1];
  int code = 1000;
  if (count && args[0].type == ZX_NUMBER &&
      (args[0].number == 1000 || (args[0].number >= 3000 && args[0].number <= 4999))) {
    code = (int)args[0].number;
  }
  if (state->easy && (int)field(r, socket, "readyState").number == 1) {
    unsigned char payload[] = {(unsigned char)(code >> 8), (unsigned char)code};
    size_t sent = 0;
    ws_api.send(state->easy, payload, sizeof payload, &sent, sizeof payload, WS_CLOSE);
  }
  socket_closed(r, socket, code, 1);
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
  if (strncasecmp(url, "ws://", 5) && strncasecmp(url, "wss://", 6)) {
    free(url);
    dom_exception(r, "SyntaxError", "invalid WebSocket URL");
  }
  ZxValue socket = event_target(r, zx_void(), NULL, 0);
  put(r, socket, "url", address);
  put(r, socket, "readyState", zx_number(0));
  put(r, socket, "bufferedAmount", zx_number(0));
  put(r, socket, "extensions", zx_utf8(r, ""));
  put(r, socket, "protocol", zx_utf8(r, ""));
  put(r, socket, "binaryType", zx_utf8(r, "blob"));
  SocketState *state = calloc(1, sizeof *state);
  if (!state) {
    zx_error("out of memory");
  }
  ZxValue handle = zx_userdata(r, &socket_handle_class, state, zx_void());
  ZxValue pair[] = {handle, socket};
  put(r, socket, "send", zx_native_closure(r, socket_send, pair, 2));
  put(r, socket, "close", zx_native_closure(r, socket_close, pair, 2));
  ZxValue failure[] = {socket};
  ZxValue broken = zx_native_closure(r, socket_failure_task, failure, 1);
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
  if (!connected) {
    if (state->easy) {
      http_client.cleanup(state->easy);
      state->easy = NULL;
    }
    free(url);
    document_task(r, fn.heap->items[0], broken, zx_array(r, NULL, 0), 0, 0, 0);
    return socket;
  }
  free(url);
  ZxValue drain[] = {handle, socket};
  document_task(r, fn.heap->items[0], zx_native_closure(r, socket_drain_task, drain, 2),
                zx_array(r, NULL, 0), 0, 0, 0);
  return socket;
}
