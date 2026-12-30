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
  int (*info)(void *, int, ...);
  int (*set)(void *, int, ...);
  const HttpOption *(*option)(const char *);
  void *(*append)(void *, const char *);
  void (*release)(void *);
  void *(*open)(void);
  int (*add)(void *, void *);
  int (*step)(void *, int *);
  void *(*result)(void *, int *);
  int (*drop)(void *, void *);
  int (*close)(void *);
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
  HTTP_LOAD(info, easy_getinfo)
  HTTP_LOAD(set, easy_setopt)
  HTTP_LOAD(option, easy_option_by_name)
  HTTP_LOAD(append, slist_append)
  HTTP_LOAD(release, slist_free_all)
  HTTP_LOAD(open, multi_init)
  HTTP_LOAD(add, multi_add_handle)
  HTTP_LOAD(step, multi_perform)
  HTTP_LOAD(result, multi_info_read)
  HTTP_LOAD(drop, multi_remove_handle)
  HTTP_LOAD(close, multi_cleanup)
#undef HTTP_LOAD
  http_client.lib = lib;
}

typedef struct {
  size_t size, capacity;
  char *data;
} HttpBytes;

typedef struct {
  HttpBytes body, headers;
  int status, timed_out, base64;
  long timeout_ms;
  DocumentLoad *navigation;
} HttpResponse;

/* A request that the event loop drives. RESPONSE has a fixed place while the
 * transfer writes to it. */
typedef struct {
  void *handle, *list, *multi;
  HttpResponse response;
} HttpTransfer;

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

/* Numeric CURLINFO values from curl/curl.h. The document host resolves the
 * libcurl ABI dynamically without a link-time dependency on the SDK. */
static void navigation_transfer(DocumentLoad *load, void *handle, double start) {
  enum {
    INFO_DOUBLE = 0x300000,
    INFO_LONG = 0x200000,
    NAMELOOKUP_TIME = INFO_DOUBLE + 4,
    CONNECT_TIME = INFO_DOUBLE + 5,
    PRETRANSFER_TIME = INFO_DOUBLE + 6,
    STARTTRANSFER_TIME = INFO_DOUBLE + 17,
    APPCONNECT_TIME = INFO_DOUBLE + 33,
    HTTP_VERSION = INFO_LONG + 46
  };

  double dns, connect, tls, request, first;
  long version;
  if (http_client.info(handle, NAMELOOKUP_TIME, &dns) ||
      http_client.info(handle, CONNECT_TIME, &connect) ||
      http_client.info(handle, APPCONNECT_TIME, &tls) ||
      http_client.info(handle, PRETRANSFER_TIME, &request) ||
      http_client.info(handle, STARTTRANSFER_TIME, &first) ||
      http_client.info(handle, HTTP_VERSION, &version)) {
    zx_error("cannot read navigation transfer timings");
  }
  load->fetch = start;
  load->lookup = start + dns * 1000;
  load->connect = start + connect * 1000;
  load->tls = tls ? start + tls * 1000 : 0;
  load->request = start + request * 1000;
  load->response = start + first * 1000;
  load->protocol = version == 1    ? "http/1.0"
                   : version == 2  ? "http/1.1"
                   : version == 3  ? "h2"
                   : version == 30 ? "h3"
                                   : "";
}

static void *http_prepare(HttpResponse *response, const char *url,
                          const char *const *headers, const char *method,
                          const char *body, size_t body_size, void **lines) {
  http_backend();
  void *handle = http_client.init();
  *lines = NULL;
  if (!handle) {
    return NULL;
  }
  for (; headers && *headers; headers++) {
    void *next = http_client.append(*lines, *headers);
    if (!next) {
      goto failed;
    }
    *lines = next;
  }
#define HTTP_SET(name, value)                                                          \
  do {                                                                                 \
    const HttpOption *option = http_client.option(#name);                              \
    if (!option || http_client.set(handle, option->id, value)) {                       \
      goto failed;                                                                     \
    }                                                                                  \
  } while (0)
  HTTP_SET(URL, url);
  if (method && strcasecmp(method, "GET")) {
    HTTP_SET(CUSTOMREQUEST, method);
  }
  if (body) {
    if (body_size > LONG_MAX) {
      goto failed;
    }
    HTTP_SET(POSTFIELDSIZE, (long)body_size);
    HTTP_SET(POSTFIELDS, body);
  }
  HTTP_SET(NOSIGNAL, 1L);
  if (method && !strcmp(method, "HEAD")) {
    HTTP_SET(NOBODY, 1L);
  }
  long limit = response->timeout_ms;
  HTTP_SET(TIMEOUT_MS, limit < 0 ? 0L : limit ? limit : 15000L);
  HTTP_SET(HTTPHEADER, *lines);
  HTTP_SET(WRITEFUNCTION, http_write);
  HTTP_SET(WRITEDATA, &response->body);
  HTTP_SET(HEADERFUNCTION, http_write);
  HTTP_SET(HEADERDATA, &response->headers);
#undef HTTP_SET
  return handle;
failed:
  http_client.cleanup(handle);
  http_client.release(*lines);
  return NULL;
}

/* Reads the final status after a transfer ended with the libcurl code RC. */
static int http_received(HttpResponse *response, int rc) {
  response->timed_out = rc == 28; /* CURLE_OPERATION_TIMEDOUT */
  if (rc || !response->headers.data) {
    return 0;
  }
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
  return response->status >= 200;
}

static int http_send(HttpResponse *response, const char *url,
                     const char *const *headers, const char *method, const char *body,
                     size_t body_size) {
  if (!strncasecmp(url, "data:", 5)) {
    const char *start = strchr(url, ',');
    if (!start) {
      return 0;
    }
    response->base64 = start - (url + 5) >= 7 && !strncasecmp(start - 7, ";base64", 7);
    if (response->base64 && !method) {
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
  void *list,
      *handle = http_prepare(response, url, headers, method, body, body_size, &list);
  if (!handle) {
    return 0;
  }
  double start = response->navigation ? monotonic_ms() : 0;
  int rc = http_client.perform(handle);
  if (!rc && response->navigation) {
    response->navigation->received = monotonic_ms();
    navigation_transfer(response->navigation, handle, start);
  }
  http_client.cleanup(handle);
  http_client.release(list);
  return http_received(response, rc);
}

/* Starts a GET request and returns at once. */
static int http_start(HttpTransfer *transfer, const char *url) {
  if (strncasecmp(url, "http://", 7) && strncasecmp(url, "https://", 8)) {
    return 0;
  }
  transfer->response.timeout_ms = -1; /* A server may take its time. */
  transfer->handle =
      http_prepare(&transfer->response, url, NULL, NULL, NULL, 0, &transfer->list);
  transfer->multi = transfer->handle ? http_client.open() : NULL;
  if (!transfer->multi || http_client.add(transfer->multi, transfer->handle)) {
    return 0;
  }
  return 1;
}

static void http_stop(HttpTransfer *transfer) {
  if (transfer->multi) {
    http_client.drop(transfer->multi, transfer->handle);
    http_client.close(transfer->multi);
  }
  if (transfer->handle) {
    http_client.cleanup(transfer->handle);
    http_client.release(transfer->list);
  }
  http_dispose(&transfer->response);
  memset(transfer, 0, sizeof *transfer);
}

/* Moves the data that arrived: 1 while the transfer runs, 0 once the response is
 * complete and -1 after a failure. */
static int http_step(HttpTransfer *transfer) {
  int running = 0, left = 0;
  if (http_client.step(transfer->multi, &running)) {
    return -1;
  }
  if (running) {
    return 1;
  }

  /* struct CURLMsg from curl/multi.h: the kind, the handle and the result. */
  struct {
    int kind;
    void *handle;

    union {
      void *whatever;
      int result;
    } data;
  } *message = http_client.result(transfer->multi, &left);

  int rc = message ? message->data.result : -1;
  return http_received(&transfer->response, rc) ? 0 : -1;
}

static int http_request(HttpResponse *response, const char *url,
                        const char *const *headers) {
  return http_send(response, url, headers, NULL, NULL, 0);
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
    http_send(&response, address, headers, NULL, "PING", 4);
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

#include "dom_headers.h"

#include "dom_body.h"

static ZxValue received_headers(ZxRuntime *r, const HttpResponse *reply) {
  ZxValue headers = new_headers(r, zx_void(), 1);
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
        if (strcmp(name, "set-cookie") && strcmp(name, "set-cookie2")) {
          header_append(
              r, header_list(headers), zx_utf8(r, name),
              header_value(r, zx_utf8_bytes(r, value, strcspn(value, "\r\n"))));
        }
        free(name);
      }
      line = newline ? newline + 1 : NULL;
    }
  }
  return headers;
}

static ZxValue response_clone(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue response_object(ZxRuntime *r, ZxValue address, int status, ZxValue body,
                               ZxValue headers, ZxValue reason) {
  ZxValue response = zx_object(r, NULL, NULL, 0);
  put(r, response, "url", address);
  put(r, response, "statusText", reason);
  put(r, response, "type", zx_utf8(r, address.heap->length ? "basic" : "default"));
  put(r, response, "redirected", zx_boolean(0));
  ZxValue state[] = {response, body};
  put(r, response, "clone", zx_native_closure(r, response_clone, state, 2));
  put(r, response, "status", zx_number(status));
  put(r, response, "ok", zx_boolean(status >= 200 && status < 300));
  put(r, response, "headers", headers);
  body_members(r, response, body);
  return response;
}

static ZxValue response_clone(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)args;
  (void)count;
  ZxValue original = fn.heap->items[0], body = copy_body(r, fn.heap->items[1]);
  ZxValue url = field(r, original, "url");
  ZxValue headers =
      new_headers(r, field(r, original, "headers"), url.heap->length != 0);
  return response_object(r, url, (int)field(r, original, "status").number, body,
                         headers, field(r, original, "statusText"));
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

/* The state of the body that BODY, a value from a program, stands for. */
static ZxValue fetch_body(ZxRuntime *r, ZxValue body, ZxValue headers) {
  ZxValue list = header_list(headers), key = zx_utf8(r, "content-type");
  ZxValue type = header_lookup(r, list, key);
  int form = body.type == ZX_USERDATA && body.heap->userdata_class == &form_data_class;
  char boundary[64];
  if (form) {
    snprintf(boundary, sizeof boundary, "----ZXFormBoundary%016llx",
             (unsigned long long)(monotonic_ms() * 1000000));
  }
  int params = body.type == ZX_USERDATA && body.heap->userdata_class == &params_class;
  if (type.type == ZX_NULL) {
    type = zx_utf8(r, "");
    if (form) {
      type = zx_join_strings(r, zx_utf8(r, "multipart/form-data; boundary="),
                             zx_utf8(r, boundary));
    } else if (zx_userdata_data(body, &blob_class)) {
      type = field(r, body, "type");
    } else if (params) {
      type = zx_utf8(r, "application/x-www-form-urlencoded;charset=UTF-8");
    } else if (body.type == ZX_STRING) {
      type = zx_utf8(r, "text/plain;charset=UTF-8");
    }
    if (type.heap->length) {
      header_append(r, list, key, type);
    }
  }
  BlobData *content;
  ZxValue blob = new_blob(r, type, &content);
  if (is_stream(r, body)) {
    ZxValue state = body_state(r, blob, 1, body);
    require_unused_body(r, state);
    return state;
  }
  if (form) {
    ZxValue items = body.heap->items[0].heap->items[0];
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
    blob_part(r, content, body, 0);
  }
  return body_state(r, blob, body.type != ZX_VOID && body.type != ZX_NULL, zx_void());
}

static ZxValue response_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  ZxValue body = count ? args[0] : zx_void();
  int status = 200;
  ZxValue init = zx_void(), reason = zx_utf8(r, "");
  if (count > 1 && args[1].type == ZX_OBJECT) {
    init = field(r, args[1], "headers");
    ZxValue text = field(r, args[1], "statusText");
    if (text.type != ZX_VOID) {
      reason = zx_text(r, text);
      for (size_t i = 0; i < reason.heap->length; i++) {
        unsigned c = reason.heap->text[i];
        if ((c < 32 && c != 9) || c == 127 || c > 255) {
          dom_exception(r, "TypeError", "invalid HTTP status text");
        }
      }
    }
    ZxValue code = field(r, args[1], "status");
    if (code.type != ZX_VOID) {
      if (code.type != ZX_NUMBER || !(code.number >= 200 && code.number < 600)) {
        dom_exception(r, "RangeError", "invalid HTTP response status");
      }
      status = (int)code.number;
    }
  }
  int has_body = body.type != ZX_VOID && body.type != ZX_NULL;
  if (has_body && (status == 204 || status == 205 || status == 304)) {
    dom_exception(r, "TypeError", "status disallows a response body");
  }
  ZxValue headers = new_headers(r, init, 0);
  return response_object(r, zx_utf8(r, ""), status, fetch_body(r, body, headers),
                         headers, reason);
}

static ZxValue language_value(ZxRuntime *, ZxValue document, ZxValue name);

/* Response.error, Response.redirect and Response.json. */
static ZxValue response_static(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  int kind = (int)fn.heap->items[0].number;
  if (!kind) {
    ZxValue none = fetch_body(r, zx_void(), new_headers(r, zx_void(), 0));
    ZxValue response = response_object(r, zx_utf8(r, ""), 0, none,
                                       new_headers(r, zx_void(), 1), zx_utf8(r, ""));
    put(r, response, "type", zx_utf8(r, "error"));
    return response;
  }
  if (!count) {
    dom_exception(r, "TypeError", "1 argument required, but only 0 present.");
  }
  if (kind == 1) {
    ZxValue address = resolve_url(r, args[0], document_base(r, active_page(r)));
    double status =
        count > 1 && args[1].type != ZX_VOID ? event_number(r, args[1], 0) : 302;
    if (status != 301 && status != 302 && status != 303 && status != 307 &&
        status != 308) {
      dom_exception(r, "RangeError", "invalid redirect status");
    }
    ZxValue headers = new_headers(r, zx_void(), 1);
    header_append(r, header_list(headers), zx_utf8(r, "location"), address);
    return response_object(r, zx_utf8(r, ""), (int)status,
                           fetch_body(r, zx_void(), new_headers(r, zx_void(), 0)),
                           headers, zx_utf8(r, ""));
  }
  ZxValue json =
      zx_call(r,
              field(r, language_value(r, active_page(r)->self, zx_utf8(r, "JSON")),
                    "stringify"),
              args, 1);
  if (json.type != ZX_STRING) {
    dom_exception(r, "TypeError", "the value has no JSON form");
  }
  ZxValue init = own_fields(r), given = count > 1 ? args[1] : zx_void();
  if (webidl_object(given)) {
    put(r, init, "status", field(r, given, "status"));
    put(r, init, "statusText", field(r, given, "statusText"));
  }
  ZxValue headers =
      new_headers(r, webidl_object(given) ? field(r, given, "headers") : zx_void(), 0);
  ZxValue key = zx_utf8(r, "content-type");
  if (header_lookup(r, header_list(headers), key).type == ZX_NULL) {
    header_append(r, header_list(headers), key, zx_utf8(r, "application/json"));
  }
  put(r, init, "headers", headers);
  ZxValue arguments[] = {json, init};
  return response_constructor(r, zx_void(), arguments, 2);
}

static ZxValue response_class(ZxRuntime *r) {
  static const char *const names[] = {"error", "redirect", "json"};
  ZxValue made = zx_native_closure(r, response_constructor, NULL, 0);
  for (int i = 0; i < 3; i++) {
    ZxValue kind = zx_number(i);
    put(r, made, names[i], zx_native_closure(r, response_static, &kind, 1));
  }
  return made;
}

#include "dom_abort.h"
#include "dom_request.h"

/* Both Fetch and XMLHttpRequest consume the same bytes and filtered headers. */
typedef struct {
  ZxValue headers, body, reason;
  int status, timed_out;
} FetchResult;

/* Acquire an object URL at send time, before loadstart listeners or other
 * tasks can revoke it. Null denotes an inaccessible object URL. */
static ZxValue acquire_blob_url(ZxRuntime *r, Node *doc, ZxValue address,
                                ZxValue method) {
  if (!zx_same_value(url_part(r, address, "protocol"), zx_utf8(r, "blob:"))) {
    return zx_void();
  }
  char *url = zx_to_utf8(r, address);
  char *origin = zx_to_utf8(r, field(r, doc->window, "origin"));
  size_t length = strlen(origin);
  int local = !strncmp(url + 5, origin, length) && url[5 + length] == '/';
  ZxValue blob = local && zx_same_value(method, zx_utf8(r, "GET")) ? lookup_blob(r, url)
                                                                   : zx_void();
  free(origin);
  free(url);
  return blob.type == ZX_VOID ? zx_null() : blob;
}

static FetchResult fetch_resource(ZxRuntime *r, Node *doc, ZxValue address,
                                  ZxValue method_value, ZxValue request_headers,
                                  BlobData *body, long timeout_ms, int credentials,
                                  ZxValue blob) {
  if (blob.type != ZX_VOID) {
    BlobData *data = zx_userdata_data(blob, &blob_class);
    if (!data) {
      return (FetchResult){0};
    }
    ZxValue headers = new_headers(r, zx_void(), 1), list = header_list(headers);
    header_append(r, list, zx_utf8(r, "content-type"), field(r, blob, "type"));
    header_append(r, list, zx_utf8(r, "content-length"),
                  zx_text(r, zx_number((double)data->size)));
    return (FetchResult){headers, blob, zx_utf8(r, "OK"), 200, 0};
  }
  char *method = zx_to_utf8(r, method_value);
  char *url = zx_to_utf8(r, address);
  ZxValue list = header_list(request_headers);
  size_t n = list.heap->length;
  const char **lines = calloc(n + 1, sizeof *lines);
  if (!lines) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < n; i++) {
    ZxValue *pair = list.heap->items[i].heap->items;
    char *name = zx_to_utf8(r, pair[0]);
    char *value = zx_to_utf8(r, pair[1]);
    size_t length = strlen(name) + strlen(value) + 3;
    char *line = malloc(length);
    if (!line) {
      zx_error("out of memory");
    }
    snprintf(line, length, "%s: %s", name, value);
    free(name);
    free(value);
    lines[i] = line;
  }
  HttpResponse reply = {.timeout_ms = timeout_ms};
  int ok = http_send(&reply, url, lines, method, body ? body->bytes : NULL,
                     body ? body->size : 0);
  for (size_t i = 0; i < n; i++) {
    free((void *)lines[i]);
  }
  free(lines);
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
      char *allow_credentials = http_header(&reply, "Access-Control-Allow-Credentials");
      ok = !strcmp(origin, target) ||
           (allowed && ((!credentials && !strcmp(allowed, "*")) ||
                        (!strcmp(allowed, origin) &&
                         (!credentials ||
                          (allow_credentials && !strcmp(allow_credentials, "true"))))));
      free(allow_credentials);
      free(allowed);
      free(origin);
      free(target);
    }
  }
  if (!ok) {
    free(url);
    http_dispose(&reply);
    return (FetchResult){.timed_out = reply.timed_out};
  }
  ZxValue response_headers = received_headers(r, &reply);
  ZxValue reason = zx_utf8(r, "");
  if (!strncasecmp(url, "data:", 5)) {
    const char *start = url + 5, *end = strchr(start, ',');
    if (reply.base64) {
      end -= 7;
    }
    ZxValue mime = zx_utf8_bytes(r, start, end - start);
    if (start == end || *start == ';') {
      mime = start == end ? zx_utf8(r, "text/plain;charset=US-ASCII")
                          : zx_join_strings(r, zx_utf8(r, "text/plain"), mime);
    }
    header_append(r, header_list(response_headers), zx_utf8(r, "content-type"), mime);
    reason = zx_utf8(r, "OK");
  } else {
    for (const char *line = reply.headers.data; line && *line;) {
      size_t length = strcspn(line, "\r\n");
      if (!strncmp(line, "HTTP/", 5)) {
        const char *space = memchr(line, ' ', length);
        if (space && line + length - space >= 5) {
          reason = zx_utf8_bytes(r, space + 5, line + length - space - 5);
        }
      }
      line += length;
      line += strspn(line, "\r\n");
    }
  }
  free(url);
  ZxValue type =
      header_lookup(r, header_list(response_headers), zx_utf8(r, "content-type"));
  BlobData *content;
  ZxValue payload =
      new_blob(r, type.type == ZX_STRING ? type : zx_utf8(r, ""), &content);
  if (reply.base64) {
    ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_FROM_BASE64),
                        zx_utf8_bytes(r, reply.body.data, reply.body.size)},
            decoded;
    if (!zx_protected_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 3,
                           &decoded)) {
      http_dispose(&reply);
      return (FetchResult){0};
    }
    blob_part(r, content, decoded, 0);
  } else if (reply.body.size) {
    memcpy(extend_blob(content, reply.body.size), reply.body.data, reply.body.size);
  }
  int status = reply.status;
  http_dispose(&reply);
  return (FetchResult){response_headers, payload, reason, status, 0};
}

static void resource_timing(ZxRuntime *, Node *, ZxValue, const char *, double, double,
                            int);

static double fetched_size(FetchResult result) {
  BlobData *body = zx_userdata_data(result.body, &blob_class);
  return body ? (double)body->size : 0;
}

static ZxValue send_request(ZxRuntime *r, Node *doc, ZxValue request) {
  ZxValue *state = request.heap->items[0].heap->items;
  ZxValue options = state[REQUEST_PROPERTIES];
  ZxValue signal = signal_state(r, field(r, options, "signal"));
  if (signal.heap->items[SIGNAL_REASON].type != ZX_VOID) {
    return zx_promise_reject(r, zx_promise_new(r), signal.heap->items[SIGNAL_REASON]);
  }
  ZxValue method_value = field(r, options, "method");
  ZxValue address = field(r, options, "url");
  ZxValue *sent = state[REQUEST_BODY].heap->items;
  BlobData *body = zx_truth(sent[BODY_PRESENT])
                       ? zx_userdata_data(sent[BODY_BLOB], &blob_class)
                       : NULL;
  ZxValue blob = acquire_blob_url(r, doc, address, method_value);
  double start = monotonic_ms();
  FetchResult result = fetch_resource(r, doc, address, method_value,
                                      field(r, options, "headers"), body, 0, 0, blob);
  resource_timing(r, doc, address, "fetch", start, fetched_size(result), result.status);
  ZxValue promise = zx_promise_new(r);
  int status = result.status;
  if (!status) {
    return zx_promise_reject(r, promise, dom_error(r, "TypeError", "Failed to fetch"));
  }
  int has_body = status != 204 && status != 205 && status != 304 &&
                 !(method_value.type == ZX_STRING &&
                   zx_same_value(method_value, zx_utf8(r, "HEAD")));
  ZxValue response = response_object(r, address, status,
                                     body_state(r, result.body, has_body, zx_void()),
                                     result.headers, result.reason);
  return zx_promise_resolve(r, promise, response);
}

/* Gives the outcome of one promise, the second argument, to another one, the first. */
static ZxValue pass_outcome(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)count;
  return zx_truth(fn.heap->items[0]) ? zx_promise_reject(r, args[0], args[1])
                                     : zx_promise_resolve(r, args[0], args[1]);
}

/* The body of a request has been read from its stream. The first argument has the
 * request, the promise of fetch() and the document. */
static ZxValue send_drained(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue *wait = args[0].heap->items;
  ZxValue *body = wait[0].heap->items[0].heap->items[REQUEST_BODY].heap->items;
  BlobData *bytes;
  body[BODY_BLOB] = new_blob(r, zx_utf8(r, ""), &bytes);
  blob_part(r, bytes, args[1], 0);
  ZxValue ok = zx_boolean(0), fail = zx_boolean(1);
  zx_awaitable_react(r, send_request(r, unwrap(wait[2]), wait[0]),
                     zx_native_closure(r, pass_outcome, &ok, 1),
                     zx_native_closure(r, pass_outcome, &fail, 1), wait[1]);
  return zx_void();
}

static ZxValue drain_failed(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  return zx_promise_reject(r, args[0].heap->items[1], args[1]);
}

static ZxValue window_fetch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  ZxValue document = fn.heap->items[0], request;
  ZxValue build = zx_native_closure(r, request_constructor, &document, 1);
  if (!zx_protected_call(r, build, args, count, &request)) {
    return zx_promise_reject(r, zx_promise_new(r), request);
  }
  ZxRoots roots = {r->roots, &request, 1};
  r->roots = &roots;
  ZxValue result, *body = request.heap->items[0].heap->items[REQUEST_BODY].heap->items;
  if (body[BODY_STREAM].type == ZX_VOID) {
    result = send_request(r, unwrap(document), request);
  } else {
    ZxValue wait[] = {request, zx_promise_new(r), document};
    result = wait[1];
    zx_awaitable_react(r, body_stream(r, "drain", body[BODY_STREAM]),
                       zx_native_closure(r, send_drained, NULL, 0),
                       zx_native_closure(r, drain_failed, NULL, 0),
                       zx_array(r, wait, 3));
  }
  r->roots = roots.parent;
  return result;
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

static Node *network_document(ZxRuntime *r, Node *owner, const char *src, int popup,
                              DocumentLoad *load) {
  ZxValue url = resolve_url(r, zx_utf8(r, src), document_base(r, owner));
  char *address = zx_to_utf8(r, url);
  HttpResponse reply = {.navigation = load};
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
    reply = (HttpResponse){.navigation = load};
    address = zx_to_utf8(r, url);
    ok = http_request(&reply, address, NULL);
    free(address);
  }
  if (ok) {
    load->status = reply.status;
    load->body_size = reply.body.size;
    ZxValue headers = received_headers(r, &reply);
    load->server_timing =
        header_lookup(r, header_list(headers), zx_utf8(r, "server-timing"));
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
  Node *doc = NULL;
  if (ok && length && type && !strncasecmp(type, "application/pdf", 15) &&
      strchr("; ", type[15]) && pdf_viewer_enabled()) {
    doc = pdf_document(r, body, length);
    ok = doc != NULL;
  }
  free(type);
  if (!doc) {
    doc = ok && length ? parse_html_document(r, zx_utf8_bytes(r, body, length))
                       : new_html_document(r);
  }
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

/* Loads what the rules of SHEET import, seen from the address BASE. Returns the number
 * of imports, or -1 if one failed. */
static int load_imports(ZxRuntime *r, ZxValue sheet, ZxValue base, int depth) {
  ZxValue items = list_state(sheet_rules(r, sheet))[LIST_ITEMS];
  int count = 0, failed = 0;
  for (size_t i = 0; i < items.heap->length && depth < 8; i++) {
    ZxValue rule = items.heap->items[i];
    if (list_class(rule) != IMPORT_RULE ||
        list_state(rule)[RULE_LOADED].type != ZX_VOID) {
      continue;
    }
    count++;
    list_state(rule)[RULE_LOADED] = zx_null();
    ZxValue url = try_url(r, list_state(rule)[RULE_FACTS].heap->items[0], base);
    char *address = url.type == ZX_STRING ? zx_to_utf8(r, url) : NULL;
    HttpResponse response = {0};
    int ok = address && http_request(&response, address, NULL) &&
             response.status >= 200 && response.status < 300;
    char *mime = ok ? http_header(&response, "Content-Type") : NULL;
    ok = ok && (!strncasecmp(address, "data:", 5)
                    ? !strncasecmp(address + 5, "text/css", 8)
                    : mime && !strncasecmp(mime, "text/css", 8));
    if (ok) {
      ZxValue made =
          sheet_new(r, zx_null(),
                    zx_utf8_bytes(r, response.body.data ? response.body.data : "",
                                  response.body.size));
      list_state(rule)[RULE_LOADED] = made;
      list_state(made)[SHEET_BUILT] = zx_boolean(0);
      list_state(made)[SHEET_HREF] = url;
      list_state(made)[SHEET_IMPORT] = rule;
      load_imports(r, made, url, depth + 1);
    }
    failed |= !ok;
    free(mime);
    free(address);
    if (address) {
      http_dispose(&response);
    }
  }
  if (count) {
    layout_touched(r);
  }
  return failed ? -1 : count;
}

/* A style element that enters a page loads what it imports, and says so in a task. */
static void style_connected(ZxRuntime *r, Node *node) {
  ZxValue sheet = sheet_of(r, node);
  if (sheet.type != ZX_USERDATA) {
    return;
  }
  char *css = zx_to_utf8(r, list_state(sheet)[SHEET_SOURCE]);
  int imports = strcasestr(css, "@import") != NULL;
  free(css);
  int loaded =
      imports ? load_imports(r, sheet, document_base(r, tree_root(node)), 0) : 0;
  queue_event(r, node->self, new_event(r, "Event", loaded < 0 ? "error" : "load"));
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
  if (ok && node->linked_css.type == ZX_STRING && response.body.data &&
      strcasestr(response.body.data, "@import")) {
    ZxValue sheet = sheet_of(r, node);
    if (sheet.type == ZX_USERDATA) {
      ok = load_imports(r, sheet, zx_utf8(r, url), 0) >= 0;
    }
  }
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
  if (element_in(script, "style")) {
    style_connected(r, script);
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
    speculation_rules(r, document_base(r, doc), descendant_text(r, script, CHILD_TEXT));
    return;
  }
  if (type && !strcasecmp(type, "importmap")) {
    script->script_started = 1;
    if (attribute(script, "src") ||
        !register_import_map(r, doc, descendant_text(r, script, CHILD_TEXT))) {
      fire_event(r, script, "onerror", 0, 0);
    }
    return;
  }
  int module = type && !strcasecmp(type, "module");
  if (type && *type && !module && !javascript_mime(type)) {
    return;
  }
  const char *src = attribute(script, "src");
  ZxValue source = src ? script_source(r, zx_utf8(r, src), module)
                       : descendant_text(r, script, CHILD_TEXT);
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

static void load_markup_frame(ZxRuntime *, Node *);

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
    } else if (element_in(n, "iframe") && n->content.type == ZX_VOID) {
      load_markup_frame(r, n);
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
  ZxRuntime image = {0};
  int expression = compile_script(r, source, 0, 1, &image);
  if (!expression) {
    zx_dispose(&image);
    image = (ZxRuntime){0};
    if (!compile_script(r, args[0], 0, 1, &image)) {
      zx_dispose(&image);
      dom_exception(r, "SyntaxError", "the text is not a script");
    }
  }
  if (!run_entry(r, unwrap(doc)->self, append_script(r, &image), &result)) {
    zx_throw(r, result);
  }
  /* The value of the last statement of a script is not known. */
  return expression ? result : zx_void();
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
