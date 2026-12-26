/* The headless document host requests resources without ambient cookies or
 * browser credentials. Resolve libcurl only when a network URL is used. */
#include "../../../modules/json/host.h"
#include <dlfcn.h>

typedef struct {
  const char *name;
  int id, type;
  unsigned flags;
} HttpOption;

static struct {
  void *lib;
  void *(*init)(void);
  void (*cleanup)(void *);
  int (*perform)(void *);
  int (*set)(void *, int, ...);
  const HttpOption *(*option)(const char *);
  void *(*append)(void *, const char *);
  void (*release)(void *);
} http_client;

static void http_backend(void) {
  if (http_client.lib) {
    return;
  }
  void *lib = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    zx_error("network documents require libcurl: %s", dlerror());
  }
#define HTTP_LOAD(member, name)                                                        \
  http_client.member = dlsym(lib, "curl_" #name);                                      \
  if (!http_client.member) {                                                           \
    zx_error("missing libcurl operation: " #name);                                     \
  }
  HTTP_LOAD(init, easy_init)
  HTTP_LOAD(cleanup, easy_cleanup)
  HTTP_LOAD(perform, easy_perform)
  HTTP_LOAD(set, easy_setopt)
  HTTP_LOAD(option, easy_option_by_name)
  HTTP_LOAD(append, slist_append)
  HTTP_LOAD(release, slist_free_all)
#undef HTTP_LOAD
  http_client.lib = lib;
}

typedef struct {
  size_t size, capacity;
  char *data;
} HttpBytes;

typedef struct {
  HttpBytes body, headers;
  int status;
} HttpResponse;

static size_t http_write(char *part, size_t size, size_t count, void *out) {
  HttpBytes *buffer = out;
  const size_t limit = 32 * 1024 * 1024;
  if (!size || count > (limit - buffer->size) / size) {
    return 0;
  }
  size_t length = size * count;
  if (buffer->size + length + 1 > buffer->capacity) {
    buffer->capacity = (buffer->size + length) * 2 + 1;
    char *grown = realloc(buffer->data, buffer->capacity);
    if (!grown) {
      return 0;
    }
    buffer->data = grown;
  }
  memcpy(buffer->data + buffer->size, part, length);
  buffer->size += length;
  buffer->data[buffer->size] = 0;
  return length;
}

static void http_dispose(HttpResponse *response) {
  free(response->body.data);
  free(response->headers.data);
}

static int http_send(HttpResponse *response, const char *url,
                     const char *const *headers, const char *method, const char *body) {
  if (!strncasecmp(url, "data:", 5)) {
    const char *start = strchr(url, ',');
    if (!start || (start - url >= 7 && !strncasecmp(start - 7, ";base64", 7))) {
      return 0;
    }
    char *bytes = strdup(start + 1);
    if (!bytes) {
      zx_error("out of memory");
    }
    bytes[strcspn(bytes, "#")] = 0;
    response->body.data = bytes;
    response->body.size = decode_percent(bytes);
    response->status = 200;
    return 1;
  }
  if (strncasecmp(url, "http://", 7) && strncasecmp(url, "https://", 8)) {
    return 0;
  }
  http_backend();
  void *handle = http_client.init(), *list = NULL;
  if (!handle) {
    return 0;
  }
  int ok = 0;
  for (; headers && *headers; headers++) {
    void *next = http_client.append(list, *headers);
    if (!next) {
      goto finish;
    }
    list = next;
  }
#define HTTP_SET(name, value)                                                          \
  do {                                                                                 \
    const HttpOption *option = http_client.option(#name);                              \
    if (!option || http_client.set(handle, option->id, value)) {                       \
      goto finish;                                                                     \
    }                                                                                  \
  } while (0)
  HTTP_SET(URL, url);
  if (method && strcasecmp(method, "GET")) {
    HTTP_SET(CUSTOMREQUEST, method);
  }
  if (body) {
    HTTP_SET(POSTFIELDS, body);
  }
  HTTP_SET(NOSIGNAL, 1L);
  HTTP_SET(TIMEOUT, 15L);
  HTTP_SET(HTTPHEADER, list);
  HTTP_SET(WRITEFUNCTION, http_write);
  HTTP_SET(WRITEDATA, &response->body);
  HTTP_SET(HEADERFUNCTION, http_write);
  HTTP_SET(HEADERDATA, &response->headers);
#undef HTTP_SET
  if (!http_client.perform(handle) && response->headers.data) {
    for (char *line = response->headers.data; line && *line;) {
      if (!strncmp(line, "HTTP/", 5)) {
        char *space = strchr(line, ' ');
        if (space) {
          response->status = atoi(space + 1);
        }
      }
      line = strchr(line, '\n');
      if (line) {
        line++;
      }
    }
    ok = response->status >= 200;
  }
finish:
  http_client.cleanup(handle);
  http_client.release(list);
  return ok;
}

static int http_request(HttpResponse *response, const char *url,
                        const char *const *headers) {
  return http_send(response, url, headers, NULL, NULL);
}

static void hyperlink_audit(ZxRuntime *r, Node *node) {
  ZxValue base = document_base(r, tree_root(node));
  char *to = zx_to_utf8(r, link_part(r, node, "href"));
  if (strpbrk(to, "\r\n")) {
    free(to);
    return;
  }
  char *header = malloc(strlen(to) + sizeof "Ping-To: ");
  if (!header) {
    zx_error("out of memory");
  }
  sprintf(header, "Ping-To: %s", to);
  const char *headers[] = {"Content-Type: text/ping", header, NULL};
  const char *urls = attribute(node, "ping"), *spaces = " \t\r\n\f";
  while (*(urls += strspn(urls, spaces))) {
    size_t n = strcspn(urls, spaces);
    ZxValue endpoint = resolve_url(r, zx_utf8_bytes(r, urls, n), base);
    char *address = zx_to_utf8(r, endpoint);
    HttpResponse response = {0};
    http_send(&response, address, headers, NULL, "PING");
    http_dispose(&response);
    free(address);
    urls += n;
  }
  free(header);
  free(to);
}

static char *http_header(const HttpResponse *response, const char *name) {
  size_t n = strlen(name);
  const char *value = NULL;
  for (const char *line = response->headers.data; line && *line;) {
    if (!strncasecmp(line, name, n) && line[n] == ':') {
      value = line + n + 1;
      value += strspn(value, " \t");
    }
    line = strchr(line, '\n');
    if (line) {
      line++;
    }
  }
  return value ? strndup(value, strcspn(value, "\r\n")) : NULL;
}

/* A body is read like a blob, or in one of these ways. */
enum { RESPONSE_JSON = BLOB_READERS, RESPONSE_BLOB, RESPONSE_READERS };

static ZxValue response_read(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue response = fn.heap->items[0], body = fn.heap->items[1];
  int reader = (int)fn.heap->items[2].number;
  ZxValue result = zx_promise_new(r);
  if (zx_truth(field(r, response, "bodyUsed"))) {
    return zx_promise_reject(
        r, result, dom_error(r, "TypeError", "response body already consumed"));
  }
  put(r, response, "bodyUsed", zx_boolean(1));
  if (reader == RESPONSE_BLOB) {
    return zx_promise_resolve(r, result, body);
  }
  ZxValue content = blob_content(r, body, reader < BLOB_READERS ? reader : BLOB_TEXT);
  if (reader == RESPONSE_JSON) {
    ZiranJsonHostResult parsed = ziran_json_host_read_binary64(r, content);
    if (parsed.error) {
      return zx_promise_reject(r, result, dom_error(r, "SyntaxError", parsed.error));
    }
    content = parsed.value;
  }
  return zx_promise_resolve(r, result, content);
}

/* Response headers resolve case-insensitively against the received fields. */
static ZxValue response_headers(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)count;
  ZxValue headers = fn.heap->items[0];
  if (!count || args[0].type != ZX_STRING) {
    return zx_null();
  }
  char *name = zx_to_utf8(r, args[0]);
  for (char *c = name; *c; c++) {
    *c = (char)tolower((unsigned char)*c);
  }
  ZxValue value = zx_get(r, headers, zx_utf8(r, name));
  free(name);
  return value.type == ZX_VOID ? zx_null() : value;
}

static ZxValue headers_object(ZxRuntime *r, const HttpResponse *reply, ZxValue init) {
  ZxValue headers = zx_object(r, NULL, NULL, 0);
  if (init.type == ZX_OBJECT) {
    for (size_t i = 0; i < init.heap->length; i++) {
      char *name = zx_to_utf8(r, init.heap->keys[i]);
      for (char *c = name; *c; c++) {
        *c = (char)tolower((unsigned char)*c);
      }
      put(r, headers, name, zx_text(r, init.heap->items[i]));
      free(name);
    }
  }
  if (reply) {
    for (const char *line = reply->headers.data; line && *line;) {
      const char *newline = strchr(line, '\n');
      const char *colon = strchr(line, ':');
      if (strncmp(line, "HTTP/", 5) && colon && (!newline || colon < newline)) {
        size_t length = colon - line;
        char *name = malloc(length + 1);
        if (!name) {
          zx_error("out of memory");
        }
        memcpy(name, line, length);
        name[length] = 0;
        for (char *c = name; *c; c++) {
          *c = (char)tolower((unsigned char)*c);
        }
        const char *value = colon + 1 + strspn(colon + 1, " \t");
        put(r, headers, name, zx_utf8_bytes(r, value, strcspn(value, "\r\n")));
        free(name);
      }
      line = newline ? newline + 1 : NULL;
    }
  }
  ZxValue captures[] = {headers};
  put(r, headers, "get", zx_native_closure(r, response_headers, captures, 1));
  return headers;
}

static ZxValue response_object(ZxRuntime *r, ZxValue address, int status, ZxValue body,
                               ZxValue headers) {
  ZxValue response = zx_object(r, NULL, NULL, 0);
  put(r, response, "url", address);
  put(r, response, "status", zx_number(status));
  put(r, response, "ok", zx_boolean(status >= 200 && status < 300));
  put(r, response, "headers", headers);
  put(r, response, "bodyUsed", zx_boolean(0));
  for (int i = 0; i < RESPONSE_READERS; i++) {
    ZxValue captures[] = {response, body, zx_number(i)};
    put(r, response,
        i == RESPONSE_JSON   ? "json"
        : i == RESPONSE_BLOB ? "blob"
                             : blob_readers[i],
        zx_native_closure(r, response_read, captures, 3));
  }
  return response;
}

static void multipart_text(FILE *stream, ZxRuntime *r, ZxValue item, int header) {
  size_t size;
  char *s = zx_to_utf8_bytes(r, item, &size);
  for (size_t i = 0; i < size; i++) {
    if (s[i] == '\r' || s[i] == '\n') {
      if (s[i] == '\r' && i + 1 < size && s[i + 1] == '\n') {
        i++;
      }
      fputs(header ? "%0D%0A" : "\r\n", stream);
    } else if (header && s[i] == '"') {
      fputs("%22", stream);
    } else {
      fputc((unsigned char)s[i], stream);
    }
  }
  free(s);
}

static ZxValue response_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  ZxValue body = count ? args[0] : zx_void();
  int status = 200;
  if (count > 1 && args[1].type == ZX_OBJECT) {
    ZxValue code = field(r, args[1], "status");
    if (code.type != ZX_VOID) {
      if (code.type != ZX_NUMBER || !(code.number >= 200 && code.number < 600)) {
        dom_exception(r, "RangeError", "invalid HTTP response status");
      }
      status = (int)code.number;
    }
  }
  BlobData *content, *source = zx_userdata_data(body, &blob_class);
  ZxValue blob =
      new_blob(r, source ? field(r, body, "type") : zx_utf8(r, ""), &content);
  if (body.type == ZX_USERDATA && body.heap->userdata_class == &form_data_class) {
    ZxValue items = body.heap->items[0].heap->items[0];
    char boundary[64];
    snprintf(boundary, sizeof boundary, "----ZXFormBoundary%016llx",
             (unsigned long long)(monotonic_ms() * 1000000));
    size_t length = 0;
    char *bytes = NULL;
    FILE *stream = open_memstream(&bytes, &length);
    if (!stream) {
      zx_error("cannot allocate multipart body");
    }
    for (size_t i = 0; i < items.heap->length; i++) {
      ZxValue *pair = items.heap->items[i].heap->items;
      fprintf(stream, "--%s\r\nContent-Disposition: form-data; name=\"", boundary);
      multipart_text(stream, r, pair[0], 1);
      fputs("\"\r\n\r\n", stream);
      multipart_text(stream, r, pair[1], 0);
      fputs("\r\n", stream);
    }
    fprintf(stream, "--%s--\r\n", boundary);
    if (fclose(stream)) {
      free(bytes);
      zx_error("multipart write failed");
    }
    memcpy(extend_blob(content, length), bytes, length);
    free(bytes);
  } else if (body.type != ZX_VOID && body.type != ZX_NULL) {
    blob_part(r, content, body);
  }
  return response_object(r, zx_utf8(r, ""), status, blob,
                         headers_object(r, NULL, count > 1 ? args[1] : zx_void()));
}

/* Keep the reason outside the listener table's string keys. Only a live
 * signal has an undefined reason. An explicit null is a valid reason. */
static ZxValue signal_state(ZxRuntime *r, ZxValue signal) {
  ZxValue state = signal_data(r, signal);
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state;
}

static ZxValue abort_signal(ZxRuntime *r, ZxValue proto) {
  ZxValue state = zx_array(r, (ZxValue[]){zx_void()}, 1);
  ZxValue listeners = own_fields(r);
  ZxValue slots[] = {listeners, events_of(r)[EVENTS_KEY], zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  ZxValue signal = with_state(r, "AbortSignal", listeners, proto);
  put(r, signal, "onabort", zx_null());
  return signal;
}

static ZxValue signal_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue reason = signal_state(r, args[1].heap->items[0]).heap->items[0];
  if (args[0].type == ZX_BOOLEAN) {
    return zx_truth(args[0]) ? zx_boolean(reason.type != ZX_VOID) : reason;
  }
  if (reason.type != ZX_VOID) {
    zx_throw(r, reason);
  }
  return zx_void();
}

static ZxValue abort_reason(ZxRuntime *r, const ZxValue *args, size_t count) {
  return count && args[0].type != ZX_VOID
             ? args[0]
             : dom_error(r, "AbortError", "signal is aborted without reason");
}

static ZxValue abort_signal_abort(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  signal_state(r, signal).heap->items[0] = abort_reason(r, args, count);
  return signal;
}

static ZxValue controller_abort(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  ZxValue signal = fn.heap->items[0], state = signal_state(r, signal);
  if (state.heap->items[0].type == ZX_VOID) {
    state.heap->items[0] = abort_reason(r, args, count);
    dispatch_event(r, signal, new_event(r, "Event", "abort"));
  }
  return zx_void();
}

static ZxValue abort_controller(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  ZxValue controller = zx_object(r, NULL, NULL, 0);
  put(r, controller, "signal", signal);
  put(r, controller, "abort", zx_native_closure(r, controller_abort, &signal, 1));
  return controller;
}

static void init_signal_interface(ZxRuntime *r, ZxValue fields) {
  ZxValue type = field(r, fields, "AbortSignal"), proto = field(r, type, "prototype");
  put(r, type, "abort", zx_native_closure(r, abort_signal_abort, &proto, 1));
  put(r, proto, "throwIfAborted",
      receiver_function(r, signal_member, zx_void(), "throwIfAborted", 0));
  for (int i = 0; i < 2; i++) {
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    ZxValue prop[] = {proto, zx_utf8(r, i ? "aborted" : "reason"), desc};
    put(r, desc, "get",
        receiver_function(r, signal_member, zx_boolean(i),
                          i ? "get aborted" : "get reason", 0));
    put(r, desc, "configurable", zx_boolean(1));
    put(r, desc, "enumerable", zx_boolean(1));
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), prop, 3);
  }
  ZxValue controller = zx_native_closure(r, abort_controller, &proto, 1);
  give_prototype(r, controller, zx_utf8(r, "AbortController"));
  put(r, fields, "AbortController", controller);
}

static ZxValue window_fetch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (count < 1 || args[0].type != ZX_STRING) {
    zx_error("fetch requires a URL string");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue options = count > 1 && args[1].type == ZX_OBJECT ? args[1] : zx_void();
  int requested = options.type == ZX_OBJECT;
  ZxValue signal = requested ? field(r, options, "signal") : zx_void();
  if (signal.type != ZX_VOID && signal.type != ZX_NULL) {
    ZxValue data = signal_data(r, signal);
    if (data.type != ZX_ARRAY) {
      return zx_promise_reject(r, zx_promise_new(r),
                               dom_error(r, "TypeError", "Expected an AbortSignal"));
    }
    if (data.heap->items[0].type != ZX_VOID) {
      return zx_promise_reject(r, zx_promise_new(r), data.heap->items[0]);
    }
  }
  ZxValue method_value = requested ? field(r, options, "method") : zx_void();
  char *method = method_value.type == ZX_STRING ? zx_to_utf8(r, method_value) : NULL;
  if (method) {
    if (strpbrk(method, " \t\r\n")) {
      free(method);
      dom_exception(r, "TypeError", "invalid request method");
    }
    for (char *c = method; *c; c++) {
      *c = (char)toupper((unsigned char)*c);
    }
  }
  ZxValue body_value = requested ? field(r, options, "body") : zx_void();
  char *body = body_value.type == ZX_STRING ? zx_to_utf8(r, body_value) : NULL;
  const char *request_headers[32] = {NULL};
  size_t header_count = 0;
  ZxValue headers = requested ? field(r, options, "headers") : zx_void();
  if (headers.type == ZX_OBJECT) {
    for (size_t i = 0; i < headers.heap->length && header_count + 1 < 32; i++) {
      char *name = zx_to_utf8(r, headers.heap->keys[i]);
      char *value = zx_to_utf8(r, headers.heap->items[i]);
      if (strpbrk(name, " \t\r\n\f:") || strpbrk(value, "\r\n")) {
        free(name);
        free(value);
        continue;
      }
      size_t length = strlen(name) + strlen(value) + 3;
      char *line = malloc(length);
      if (!line) {
        zx_error("out of memory");
      }
      snprintf(line, length, "%s: %s", name, value);
      free(name);
      free(value);
      request_headers[header_count++] = line;
    }
  }
  ZxValue address = resolve_url(r, args[0], document_base(r, doc));
  char *url = zx_to_utf8(r, address);
  HttpResponse reply = {0};
  int ok = http_send(&reply, url, request_headers, method, body);
  free(body);
  for (size_t i = 0; i < header_count; i++) {
    free((void *)request_headers[i]);
  }
  free(method);
  if (ok && strncasecmp(url, "data:", 5)) {
    /* CORS applies when the calling document itself has an HTTP origin. A
     * standalone document acts as its own client, like a command-line fetch. */
    char *source = zx_to_utf8(r, document_url(r, doc));
    int http_document =
        !strncasecmp(source, "http://", 7) || !strncasecmp(source, "https://", 8);
    free(source);
    if (http_document) {
      char *allowed = http_header(&reply, "Access-Control-Allow-Origin");
      char *origin = zx_to_utf8(r, url_part(r, document_url(r, doc), "origin"));
      char *target = zx_to_utf8(r, url_part(r, address, "origin"));
      ok = !strcmp(origin, target) ||
           (allowed && (!strcmp(allowed, "*") || !strcmp(allowed, origin)));
      free(allowed);
      free(origin);
      free(target);
    }
  }
  free(url);
  ZxValue promise = zx_promise_new(r);
  if (!ok) {
    http_dispose(&reply);
    return zx_promise_reject(r, promise, dom_error(r, "TypeError", "Failed to fetch"));
  }
  ZxValue response_headers = headers_object(r, &reply, zx_void());
  ZxValue type = field(r, response_headers, "content-type");
  BlobData *content;
  ZxValue payload =
      new_blob(r, type.type == ZX_STRING ? type : zx_utf8(r, ""), &content);
  if (reply.body.size) {
    memcpy(extend_blob(content, reply.body.size), reply.body.data, reply.body.size);
  }
  int status = reply.status;
  http_dispose(&reply);
  ZxValue response = response_object(r, address, status, payload, response_headers);
  return zx_promise_resolve(r, promise, response);
}

static void preload_url(ZxRuntime *r, ZxValue base, ZxValue input,
                        const char *const *headers) {
  if (input.type != ZX_STRING) {
    return;
  }
  char *url = zx_to_utf8(r, resolve_url(r, input, base));
  HttpResponse response = {0};
  http_request(&response, url, headers);
  http_dispose(&response);
  free(url);
}

static int rule_string(ZxRuntime *r, ZxValue rule, const char *key,
                       const char *allowed) {
  ZxValue value = field(r, rule, key);
  if (value.type == ZX_VOID) {
    return 1;
  }
  if (value.type != ZX_STRING) {
    return 0;
  }
  char *text = zx_to_utf8(r, value);
  int valid = token_in(allowed, text);
  free(text);
  return valid;
}

static void prefetch_rule(ZxRuntime *r, ZxValue rule, ZxValue base) {
  if (rule.type != ZX_OBJECT) {
    return;
  }
  for (size_t i = 0; i < rule.heap->length; i++) {
    char *name = zx_to_utf8(r, rule.heap->keys[i]);
    int known = token_in("source urls eagerness referrer_policy requires tag", name);
    free(name);
    if (!known) {
      return;
    }
  }
  ZxValue urls = field(r, rule, "urls"), requirements = field(r, rule, "requires");
  if (urls.type != ZX_ARRAY || !rule_string(r, rule, "source", "list") ||
      !rule_string(r, rule, "eagerness", "immediate eager") ||
      !rule_string(r, rule, "referrer_policy",
                   "no-referrer strict-origin-when-cross-origin") ||
      (requirements.type != ZX_VOID &&
       (requirements.type != ZX_ARRAY || requirements.heap->length))) {
    /* No interaction signal or anonymizing proxy is available in this host. */
    return;
  }
  ZxValue tag = field(r, rule, "tag");
  char header[512];
  const char *headers[] = {"Sec-Purpose: prefetch", NULL, NULL};
  if (tag.type != ZX_VOID) {
    if (tag.type != ZX_STRING) {
      return;
    }
    char *label = zx_to_utf8(r, tag);
    if (strlen(label) >= sizeof header - 32 || strpbrk(label, "\r\n\"\\")) {
      free(label);
      return;
    }
    snprintf(header, sizeof header, "Sec-Speculation-Tags: \"%s\"", label);
    free(label);
    headers[1] = header;
  }
  for (size_t i = 0; i < urls.heap->length; i++) {
    preload_url(r, base, urls.heap->items[i], headers);
  }
}

static void speculation_rules(ZxRuntime *r, ZxValue base, ZxValue text) {
  ZiranJsonHostResult parsed = ziran_json_host_read_binary64(r, text);
  ZxValue rules = parsed.value;
  if (parsed.error || rules.type != ZX_OBJECT) {
    return;
  }
  ZxValue prefetch = field(r, rules, "prefetch");
  if (prefetch.type == ZX_ARRAY) {
    for (size_t i = 0; i < prefetch.heap->length; i++) {
      prefetch_rule(r, prefetch.heap->items[i], base);
    }
  }
}

static void resource_headers(ZxRuntime *r, HttpResponse *response, ZxValue url) {
  char *link = http_header(response, "Link");
  if (link) {
    char *end = strchr(link, '>');
    if (link[0] == '<' && end &&
        (strstr(end, "rel=preload") || strstr(end, "rel=\"preload\""))) {
      *end = 0;
      preload_url(r, url, zx_utf8(r, link + 1), NULL);
    }
    free(link);
  }
  char *rules = http_header(response, "Speculation-Rules");
  if (rules) {
    size_t n = strlen(rules);
    if (n >= 2 && rules[0] == '"' && rules[n - 1] == '"') {
      ZxValue source = resolve_url(r, zx_utf8_bytes(r, rules + 1, n - 2), url);
      char *address = zx_to_utf8(r, source);
      HttpResponse json = {0};
      if (http_request(&json, address, NULL) && json.status == 200 && json.body.size) {
        char *mime = http_header(&json, "Content-Type");
        const char *type = "application/speculationrules+json";
        if (mime && !strncasecmp(mime, type, strlen(type)) &&
            (!mime[strlen(type)] || mime[strlen(type)] == ';')) {
          speculation_rules(r, source,
                            zx_utf8_bytes(r, json.body.data, json.body.size));
        }
        free(mime);
      }
      http_dispose(&json);
      free(address);
    }
    free(rules);
  }
}

static Node *network_document(ZxRuntime *r, Node *owner, const char *src, int popup) {
  ZxValue url = resolve_url(r, zx_utf8(r, src), document_base(r, owner));
  char *address = zx_to_utf8(r, url);
  HttpResponse reply = {0};
  int ok = http_request(&reply, address, NULL);
  free(address);
  for (int redirects = 0; ok && redirects < 8; redirects++) {
    char *refresh = http_header(&reply, "Refresh");
    if (!refresh || strncasecmp(refresh, "0; url=", 7)) {
      free(refresh);
      break;
    }
    url = resolve_url(r, zx_utf8(r, refresh + 7), url);
    free(refresh);
    http_dispose(&reply);
    reply = (HttpResponse){0};
    address = zx_to_utf8(r, url);
    ok = http_request(&reply, address, NULL);
    free(address);
  }
  char *options = popup ? NULL : http_header(&reply, "X-Frame-Options");
  int cross = !zx_same_value(url_part(r, document_url(r, owner), "origin"),
                             url_part(r, url, "origin"));
  if (options &&
      (!strcasecmp(options, "deny") || (cross && !strcasecmp(options, "sameorigin")))) {
    ok = 0;
  }
  free(options);
  if (ok) {
    resource_headers(r, &reply, url);
  }
  char *type = http_header(&reply, "Content-Type");
  char *body = reply.body.data;
  size_t length = reply.body.size;
  if (ok && body && type && !strncasecmp(type, "multipart/x-mixed-replace;", 26)) {
    char *boundary = strstr(type, "boundary=");
    char *start = strstr(body, "\r\n\r\n");
    if (boundary && start) {
      char *last = NULL;
      for (char *part = start + 4; (part = strstr(part, "\r\n--")); part += 4) {
        if (!strncmp(part + 4, boundary + 9, strlen(boundary + 9))) {
          last = part;
          if (!strncmp(part + 4 + strlen(boundary + 9), "--", 2)) {
            break;
          }
          start = strstr(part + 4, "\r\n\r\n");
          if (!start) {
            break;
          }
        }
      }
      if (start && last && last >= start + 4) {
        body = start + 4;
        length = (size_t)(last - body);
      }
    }
  }
  free(type);
  Node *doc = ok && length ? parse_html_document(r, zx_utf8_bytes(r, body, length))
                           : new_html_document(r);
  char *policy = http_header(&reply, "Cross-Origin-Opener-Policy");
  doc->separate_group = popup && cross && policy && !strcasecmp(policy, "same-origin");
  free(policy);
  char *embedder = http_header(&reply, "Cross-Origin-Embedder-Policy");
  doc->require_corp = embedder && !strcasecmp(embedder, "require-corp");
  free(embedder);
  doc->address = url;
  doc->isolated = !ok || cross;
  http_dispose(&reply);
  return doc;
}

static ZxValue network_image(ZxRuntime *r, const char *url) {
  Node *doc = unwrap(host_state(r).heap->items[0]);
  HttpResponse reply = {0};
  int ok = http_request(&reply, url, NULL) && reply.status >= 200 && reply.status < 300;
  char *type = http_header(&reply, "Content-Type"),
       *policy = http_header(&reply, "Cross-Origin-Resource-Policy");
  int same = zx_same_value(url_part(r, document_url(r, doc), "origin"),
                           url_part(r, zx_utf8(r, url), "origin"));
  if (!same && (doc->require_corp || policy) &&
      (!policy || strcasecmp(policy, "cross-origin"))) {
    ok = 0;
  }
  ZxValue result = zx_void();
  if (ok && type && !strncasecmp(type, "image/", 6)) {
    type[strcspn(type, "; ")] = 0;
    result =
        decode_pixels(r, type, (const unsigned char *)reply.body.data, reply.body.size);
  }
  free(type);
  free(policy);
  http_dispose(&reply);
  return result;
}

static void stylesheet_connected(ZxRuntime *r, Node *node) {
  if (!token_in(attribute(node, "rel"), "stylesheet") || !attribute(node, "href")) {
    return;
  }
  char *url = zx_to_utf8(r, link_part(r, node, "href"));
  HttpResponse response = {0};
  int ok = http_request(&response, url, NULL) && response.status >= 200 &&
           response.status < 300;
  char *mime = http_header(&response, "Content-Type");
  if (!strncasecmp(url, "data:", 5)) {
    ok = ok && !strncasecmp(url + 5, "text/css", 8) &&
         (url[13] == ',' || url[13] == ';');
  } else {
    ok =
        ok && mime && !strncasecmp(mime, "text/css", 8) && (!mime[8] || mime[8] == ';');
  }
  node->sheet = zx_void();
  node->linked_css = ok ? zx_utf8_bytes(r, response.body.data ? response.body.data : "",
                                        response.body.size)
                        : zx_void();
  free(mime);
  free(url);
  http_dispose(&response);
  fire_event(r, node, ok ? "onload" : "onerror", 0, 0);
}

#include "dom_modules.h"

static ZxValue script_supports(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  if (!count || args[0].type != ZX_STRING) {
    return zx_boolean(0);
  }
  char *type = zx_to_utf8(r, args[0]);
  int supported = token_in("classic module importmap speculationrules", type);
  free(type);
  return zx_boolean(supported);
}

/* Tells the window of an error that nothing has caught. Whether a listener takes it. */
static int error_taken(ZxRuntime *r, Node *doc, ZxValue error) {
  ZxValue *reporting = &host_state(r).heap->items[HOST_REPORTING];
  if (zx_truth(*reporting)) {
    return 0; /* The error of a listener for errors. */
  }
  ZxRoots roots = {r->roots, &error, 1};
  r->roots = &roots;
  ZxValue event = new_event(r, "ErrorEvent", "error");
  set_part(r, event, "error", error);
  set_part(r, event, "filename", document_url(r, doc));
  ZxValue text = zx_utf8(r, "Uncaught "), said = error;
  if (error.type == ZX_OBJECT && zx_has(r, error, zx_utf8(r, "message"))) {
    text = zx_join_strings(r, text, zx_text(r, field(r, error, "name")));
    text = zx_join_strings(r, text, zx_utf8(r, ": "));
    said = field(r, error, "message");
  }
  set_part(r, event, "message", zx_join_strings(r, text, zx_text(r, said)));
  set_part(r, event, "cancelable", zx_boolean(1));
  *reporting = zx_boolean(1);
  int taken = !dispatch_event(r, doc->window, event);
  host_state(r).heap->items[HOST_REPORTING] = zx_boolean(0);
  r->roots = roots.parent;
  return taken;
}

/* An error that a script does not catch is reported unless a listener takes it. The
 * page goes on. */
static void script_error(ZxRuntime *r, Node *doc, ZxValue error) {
  ZxRoots roots = {r->roots, &error, 1};
  r->roots = &roots;
  if (!error_taken(r, doc, error)) {
    zx_report_lost(r, error, NULL, 0);
  }
  r->roots = roots.parent;
}

static void script_connected(ZxRuntime *r, Node *script) {
  Node *doc = tree_root(script);
  if (doc->html.type != HTML_DOCUMENT || doc->window.type == ZX_VOID) {
    return;
  }
  if (element_in(script, "link")) {
    stylesheet_connected(r, script);
    return;
  }
  if (!element_in(script, "script")) {
    return;
  }
  const char *type = attribute(script, "type");
  if (script->script_started) {
    return;
  }
  if (doc->frame.type == ZX_USERDATA) {
    const char *sandbox = attribute(unwrap(doc->frame), "sandbox");
    if (sandbox && !token_in(sandbox, "allow-scripts")) {
      return;
    }
  }
  if (type && !strcasecmp(type, "speculationrules")) {
    script->script_started = 1;
    speculation_rules(r, document_base(r, doc), text_content(r, script));
    return;
  }
  if (type && !strcasecmp(type, "importmap")) {
    script->script_started = 1;
    if (attribute(script, "src") ||
        !register_import_map(r, doc, text_content(r, script))) {
      fire_event(r, script, "onerror", 0, 0);
    }
    return;
  }
  int module = type && !strcasecmp(type, "module");
  if (type && *type && !module && !javascript_mime(type)) {
    return;
  }
  const char *src = attribute(script, "src");
  ZxValue source =
      src ? script_source(r, zx_utf8(r, src), module) : text_content(r, script);
  if (!src && (source.type != ZX_STRING || !source.heap->length)) {
    return;
  }
  script->script_started = 1;
  ZxValue result = zx_void(), outer = doc->current_script;
  doc->current_script = module ? zx_void() : script->self;
  int ok = source.type == ZX_STRING &&
           (module ? run_document_module(r, doc,
                                         src ? zx_utf8(r, src) : document_url(r, doc),
                                         source, &result)
                   : run_window_script(r, doc->window, source, 0, &result));
  doc->current_script = outer;
  if (!ok && source.type == ZX_STRING) {
    script_error(r, doc, result);
  }
  if (src || !ok) {
    fire_event(r, script, ok ? "onload" : "onerror", 0, 0);
  }
}

static void scan_resources(ZxRuntime *r, Node *doc) {
  for (Node *n = first(doc); n; n = following(doc, n)) {
    if (element_in(n, "img")) {
      const char *src = attribute(n, "src");
      if (src &&
          (!strncasecmp(src, "http://", 7) || !strncasecmp(src, "https://", 8))) {
        preload_url(r, document_base(r, doc), zx_utf8(r, src), NULL);
      }
    } else if (element_in(n, "script link")) {
      script_connected(r, n);
    }
  }
}

static void javascript_navigation(ZxRuntime *r, Node *doc, ZxValue url) {
  char *address = zx_to_utf8(r, url);
  char *body = strchr(address, ':') + 1;
  size_t length = decode_percent(body);
  ZxValue source = zx_utf8_bytes(r, body, length);
  free(address);
  ZxValue result;
  if (!cross_origin_window(r, doc) &&
      !run_window_script(r, doc->window, source, 0, &result)) {
    zx_throw(r, result);
  }
}

static ZxValue window_eval(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  if (!count || args[0].type != ZX_STRING) {
    return count ? args[0] : zx_void();
  }
  ZxValue source = zx_binary(r, 0, zx_utf8(r, "return ("), args[0]);
  source = zx_binary(r, 0, source, zx_utf8(r, "\n);"));
  ZxValue result;
  ZxValue doc = fn.heap->items[0];
  if (doc.type == ZX_FUNCTION) {
    doc = zx_call(r, doc, NULL, 0);
  }
  if (!run_window_script(r, unwrap(doc)->window, source, 0, &result)) {
    zx_throw(r, result);
  }
  return result;
}

static ZxValue function_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  ZxValue source = zx_utf8(r, "function(");
  for (size_t i = 0; i + 1 < count; i++) {
    if (i) {
      source = zx_binary(r, 0, source, zx_utf8(r, ","));
    }
    source = zx_binary(r, 0, source, zx_text(r, args[i]));
  }
  source = zx_binary(r, 0, source, zx_utf8(r, "){\n"));
  if (count) {
    source = zx_binary(r, 0, source, zx_text(r, args[count - 1]));
  }
  source = zx_binary(r, 0, source, zx_utf8(r, "\n}"));
  return window_eval(r, fn, &source, 1);
}
