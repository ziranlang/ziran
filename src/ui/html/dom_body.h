/* The body of a request or a response: bytes, or a stream that a program made. */
#include "dom_zlib.h"

enum { BODY_BLOB, BODY_PRESENT, BODY_USED, BODY_STREAM, BODY_FIELDS };

/* A body is read like a blob, or in one of these ways. */
enum { RESPONSE_JSON = BLOB_READERS, RESPONSE_BLOB, RESPONSE_FORM, RESPONSE_READERS };

/* What the script of a library returns as NAME, and whether that library runs. */
static ZxValue library_value(ZxRuntime *r, Node *doc, const char *name);
static int library_runs(ZxRuntime *r, Node *doc);

static Node *active_page(ZxRuntime *r) {
  return unwrap(host_state(r).heap->items[0]);
}

/* ACTION is one of those of _body in library/streams.js. */
static ZxValue body_stream(ZxRuntime *r, const char *action, ZxValue value) {
  ZxValue args[] = {zx_utf8(r, action), value};
  return zx_call(r, library_value(r, active_page(r), "_body"), args, 2);
}

static int is_stream(ZxRuntime *r, ZxValue value) {
  return webidl_object(value) && library_runs(r, active_page(r)) &&
         zx_truth(body_stream(r, "is", value));
}

/* BLOB has the bytes and the type. A body from a stream has no bytes before it is read.
 */
static ZxValue body_state(ZxRuntime *r, ZxValue blob, int present, ZxValue stream) {
  ZxValue fields[] = {blob, zx_boolean(present), zx_boolean(0), stream};
  return zx_array(r, fields, BODY_FIELDS);
}

static int body_used(ZxRuntime *r, ZxValue state) {
  ZxValue *body = state.heap->items;
  return zx_truth(body[BODY_USED]) ||
         (body[BODY_STREAM].type != ZX_VOID &&
          zx_truth(body_stream(r, "used", body[BODY_STREAM])));
}

static void require_unused_body(ZxRuntime *r, ZxValue state) {
  ZxValue stream = state.heap->items[BODY_STREAM];
  if (body_used(r, state) ||
      (stream.type != ZX_VOID && zx_truth(field(r, stream, "locked")))) {
    dom_exception(r, "TypeError", "body already consumed");
  }
}

/* A second body with the same content. */
static ZxValue copy_body(ZxRuntime *r, ZxValue state) {
  require_unused_body(r, state);
  ZxValue stream = state.heap->items[BODY_STREAM];
  if (stream.type != ZX_VOID) {
    ZxValue pair = body_stream(r, "tee", stream);
    state.heap->items[BODY_STREAM] = pair.heap->items[0];
    stream = pair.heap->items[1];
  }
  return body_state(r, state.heap->items[BODY_BLOB],
                    zx_truth(state.heap->items[BODY_PRESENT]), stream);
}

static ZxValue multipart_form(ZxRuntime *, BlobData *, const char *boundary);

static ZxValue body_form(ZxRuntime *r, ZxValue blob) {
  char *type = zx_to_utf8(r, field(r, blob, "type"));
  ZxValue form = zx_void();
  if (!strncmp(type, "application/x-www-form-urlencoded", 33)) {
    ZxValue text = blob_content(r, blob, BLOB_TEXT);
    ZxValue pairs = search_params(r, zx_void(), &text, 1);
    form = form_data(r, zx_void(), NULL, 0);
    form.heap->items[0].heap->items[0] = pairs.heap->items[0].heap->items[0];
  } else if (!strncmp(type, "multipart/form-data", 19)) {
    /* Blob types are in lower case, so that a boundary is matched without case. */
    char *boundary = strstr(type, "boundary=");
    if (boundary) {
      boundary += 9;
      boundary += *boundary == '"';
      boundary[strcspn(boundary, "\"; ")] = 0;
      form = multipart_form(r, zx_userdata_data(blob, &blob_class), boundary);
    }
  }
  free(type);
  if (form.type == ZX_VOID) {
    dom_exception(r, "TypeError", "the body is not a form");
  }
  return form;
}

static ZxValue body_content(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue blob = args[0];
  int reader = (int)args[1].number;
  if (reader == RESPONSE_BLOB) {
    return blob;
  }
  if (reader == RESPONSE_FORM) {
    return body_form(r, blob);
  }
  ZxValue content = blob_content(r, blob, reader < BLOB_READERS ? reader : BLOB_TEXT);
  if (reader == RESPONSE_JSON) {
    ZiranJsonHostResult parsed = ziran_json_host_read_binary64(r, content);
    if (parsed.error) {
      dom_exception(r, "SyntaxError", parsed.error);
    }
    content = parsed.value;
  }
  return content;
}

static ZxValue settle_body(ZxRuntime *r, ZxValue promise, ZxValue blob,
                           ZxValue reader) {
  ZxValue args[] = {blob, reader}, content;
  return zx_protected_call(r, zx_native_closure(r, body_content, NULL, 0), args, 2,
                           &content)
             ? zx_promise_resolve(r, promise, content)
             : zx_promise_reject(r, promise, content);
}

/* The stream of a body has ended. The first argument has the promise, the empty blob of
 * the body and the reader. The second is what the stream gave, or its error. */
static ZxValue body_drained(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)count;
  ZxValue *wait = args[0].heap->items;
  if (zx_truth(fn.heap->items[0])) {
    zx_promise_reject(r, wait[0], args[1]);
    return zx_void();
  }
  BlobData *bytes;
  ZxValue blob = new_blob(r, field(r, wait[1], "type"), &bytes);
  blob_part(r, bytes, args[1], 0);
  settle_body(r, wait[0], blob, wait[2]);
  return zx_void();
}

static ZxValue read_body(ZxRuntime *r, ZxValue state, int reader) {
  ZxValue *body = state.heap->items, promise = zx_promise_new(r);
  if (body[BODY_STREAM].type == ZX_VOID) {
    body[BODY_USED] = body[BODY_PRESENT];
    return settle_body(r, promise, body[BODY_BLOB], zx_number(reader));
  }
  ZxValue wait[] = {promise, body[BODY_BLOB], zx_number(reader)};
  ZxValue ok = zx_boolean(0), fail = zx_boolean(1);
  zx_awaitable_react(r, body_stream(r, "drain", body[BODY_STREAM]),
                     zx_native_closure(r, body_drained, &ok, 1),
                     zx_native_closure(r, body_drained, &fail, 1),
                     zx_array(r, wait, 3));
  return promise;
}

static ZxValue check_body(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  require_unused_body(r, args[0]);
  return zx_void();
}

static ZxValue response_read(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue state = fn.heap->items[0], error;
  if (!zx_protected_call(r, zx_native_closure(r, check_body, NULL, 0), &state, 1,
                         &error)) {
    return zx_promise_reject(r, zx_promise_new(r), error);
  }
  return read_body(r, state, (int)fn.heap->items[1].number);
}

static ZxValue body_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  ZxValue state = fn.heap->items[0], *body = state.heap->items;
  if (zx_truth(fn.heap->items[1])) {
    return zx_boolean(body_used(r, state));
  }
  if (!zx_truth(body[BODY_PRESENT])) {
    return zx_null();
  }
  if (body[BODY_STREAM].type == ZX_VOID) {
    body[BODY_STREAM] = body_stream(r, zx_truth(body[BODY_USED]) ? "read" : "open",
                                    blob_content(r, body[BODY_BLOB], BLOB_BYTES));
  }
  return body[BODY_STREAM];
}

/* Gives OBJECT, a request or a response, the members for the body in STATE. */
static void body_members(ZxRuntime *r, ZxValue object, ZxValue state) {
  static const char *const names[] = {"json", "blob", "formData"};
  for (int i = 0; i < RESPONSE_READERS; i++) {
    ZxValue captures[] = {state, zx_number(i)};
    put(r, object, i < BLOB_READERS ? blob_readers[i] : names[i - BLOB_READERS],
        zx_native_closure(r, response_read, captures, 2));
  }
  for (int i = 0; i < 2; i++) {
    ZxValue captures[] = {state, zx_boolean(i)};
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    put(r, desc, "get", zx_native_closure(r, body_getter, captures, 2));
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, object, zx_utf8(r, i ? "bodyUsed" : "body"), desc);
  }
}

static ZxValue blob_stream(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  return body_stream(r, "open", blob_content(r, fn.heap->items[0], BLOB_BYTES));
}

/* The value of the parameter NAME in the first line of HEADER, or null. */
static char *disposition(const char *header, const char *name) {
  size_t length = strlen(name);
  for (const char *at = header; (at = strstr(at, name)); at += length) {
    if ((at[-1] == ' ' || at[-1] == ';') && at[length] == '=' &&
        at[length + 1] == '"') {
      at += length + 2;
      const char *end = strchr(at, '"');
      return end ? strndup(at, end - at) : NULL;
    }
  }
  return NULL;
}

static ZxValue multipart_form(ZxRuntime *r, BlobData *body, const char *boundary) {
  ZxValue form = form_data(r, zx_void(), NULL, 0);
  ZxValue list = form.heap->items[0].heap->items[0];
  char mark[256];
  size_t length = snprintf(mark, sizeof mark, "\r\n--%s", boundary);
  if (length >= sizeof mark || body->size < length ||
      strncasecmp(body->bytes, mark + 2, length - 2)) {
    return zx_void();
  }
  const char *at = body->bytes + length - 2, *end = body->bytes + body->size;
  while (end - at > 2 && !strncmp(at, "\r\n", 2)) {
    const char *head = at + 2, *content = head;
    while (content < end && strncmp(content, "\r\n\r\n", 4)) {
      content++;
    }
    const char *stop = content += 4;
    while (stop < end && strncasecmp(stop, mark, length)) {
      stop++;
    }
    if (stop >= end) {
      return zx_void();
    }
    char *header = strndup(head, content - head);
    char *name = header ? disposition(header, "name") : NULL;
    char *file = header ? disposition(header, "filename") : NULL;
    if (!name) {
      free(header);
      free(file);
      return zx_void();
    }
    ZxValue pair[] = {zx_utf8(r, name), zx_utf8_bytes(r, content, stop - content)};
    if (file) {
      ZxValue bytes = zx_numeric_array(r, ZX_TA_U8, content, stop - content);
      ZxValue options = zx_object(r, NULL, NULL, 0);
      char *type = strcasestr(header, "\r\ncontent-type:");
      type = type ? type + 15 + strspn(type + 15, " ") : NULL;
      put(r, options, "type",
          type ? zx_utf8_bytes(r, type, strcspn(type, "\r\n"))
               : zx_utf8(r, "application/octet-stream"));
      ZxValue parts[] = {zx_array(r, &bytes, 1), zx_utf8(r, file), options};
      pair[1] = file_constructor(r, zx_void(), parts, 3);
    }
    push(r, list, zx_array(r, pair, 2));
    free(header);
    free(name);
    free(file);
    at = stop + length;
  }
  return form;
}

/* What scripts of the page libraries ask from here. The first argument says what. */
static ZxValue library_host(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  char *action = zx_to_utf8(r, args[0]);
  int start = !strcmp(action, "compressor");
  free(action);
  return start ? new_compressor(r, args + 1) : run_compressor(r, args + 1);
}
