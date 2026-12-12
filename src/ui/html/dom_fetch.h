/* The headless document host requests resources without ambient cookies or
 * browser credentials. Resolve libcurl only when a network URL is used. */
#include "zx/json.h"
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
                     const char *const *headers, const char *body) {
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
  return http_send(response, url, headers, NULL);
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
    http_send(&response, address, headers, "PING");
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

static ZxValue response_read(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  ZxValue response = fn.heap->items[0], text = fn.heap->items[1];
  ZxValue result = zx_promise_new(r);
  if (zx_truth(field(r, response, "bodyUsed"))) {
    return zx_promise_reject(r, result, zx_utf8(r, "response body already consumed"));
  }
  put(r, response, "bodyUsed", zx_boolean(1));
  if (zx_truth(fn.heap->items[2])) {
    ZxValue parsed = zx_json_parse(r, text, 1);
    if (!zx_truth(field(r, parsed, "ok"))) {
      return zx_promise_reject(r, result, field(r, parsed, "error"));
    }
    text = field(r, parsed, "value");
  }
  return zx_promise_resolve(r, result, text);
}

static ZxValue window_fetch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (count != 1 || args[0].type != ZX_STRING) {
    zx_error("fetch currently accepts a single URL string");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue address = resolve_url(r, args[0], document_base(r, doc));
  char *url = zx_to_utf8(r, address);
  HttpResponse reply = {0};
  int ok = http_request(&reply, url, NULL);
  if (ok && strncasecmp(url, "data:", 5)) {
    char *allowed = http_header(&reply, "Access-Control-Allow-Origin");
    char *origin = zx_to_utf8(r, url_part(r, document_url(r, doc), "origin"));
    char *target = zx_to_utf8(r, url_part(r, address, "origin"));
    ok = !strcmp(origin, target) ||
         (allowed && (!strcmp(allowed, "*") || !strcmp(allowed, origin)));
    free(allowed);
    free(origin);
    free(target);
  }
  free(url);
  ZxValue promise = zx_promise_new(r);
  if (!ok) {
    http_dispose(&reply);
    ZxValue error = zx_object(r, NULL, NULL, 0);
    put(r, error, "name", zx_utf8(r, "TypeError"));
    put(r, error, "message", zx_utf8(r, "Failed to fetch"));
    return zx_promise_reject(r, promise, error);
  }
  ZxValue body =
      zx_utf8_bytes(r, reply.body.data ? reply.body.data : "", reply.body.size);
  http_dispose(&reply);
  ZxValue response = zx_object(r, NULL, NULL, 0);
  put(r, response, "url", address);
  put(r, response, "status", zx_number(reply.status));
  put(r, response, "ok", zx_boolean(reply.status >= 200 && reply.status < 300));
  put(r, response, "bodyUsed", zx_boolean(0));
  for (int i = 0; i < 2; i++) {
    ZxValue captures[] = {response, body, zx_boolean(i)};
    put(r, response, i ? "json" : "text",
        zx_native_closure(r, response_read, captures, 3));
  }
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
  ZxValue parsed = zx_json_parse(r, text, 1);
  ZxValue rules = field(r, parsed, "value");
  if (!zx_truth(field(r, parsed, "ok")) || rules.type != ZX_OBJECT) {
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
  int cross = !zx_truth(zx_binary(r, 6, url_part(r, document_url(r, owner), "origin"),
                                  url_part(r, url, "origin")));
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
  doc->address = url;
  doc->isolated = !ok || cross;
  http_dispose(&reply);
  return doc;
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

static void script_connected(ZxRuntime *r, Node *script) {
  Node *doc = tree_root(script);
  if (doc->html.type != HTML_DOCUMENT || doc->window.type == ZX_VOID ||
      !element_in(script, "script")) {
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
  ZxValue source = src ? script_source(r, zx_utf8(r, src)) : text_content(r, script);
  if (!src && (source.type != ZX_STRING || !source.heap->length)) {
    return;
  }
  script->script_started = 1;
  ZxValue result = zx_void();
  int ok = source.type == ZX_STRING &&
           (module ? run_document_module(r, doc,
                                         src ? zx_utf8(r, src) : document_url(r, doc),
                                         source, &result)
                   : run_window_script(r, doc->window, source, 0, &result));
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
    } else if (element_in(n, "script")) {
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
  if (!run_window_script(r, unwrap(fn.heap->items[0])->window, source, 0, &result)) {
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
