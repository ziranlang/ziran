/* An opaque origin carries identity independently of the JavaScript wrapper.
 * Tuple origins store the URL parser's canonical scheme, host and port. */
#include <arpa/inet.h>
static const ZxClass origin_class = {"Origin", NULL, NULL};

static int is_origin(ZxValue v) {
  return v.type == ZX_USERDATA && v.heap->userdata_class == &origin_class;
}

static ZxValue origin_key(ZxValue v) {
  return v.heap->items[0].heap->items[0];
}

/* Same-site comparisons need the public suffix list, including private
 * suffixes. IP addresses and single-label hosts compare as complete hosts. */
static const char *origin_domain(const char *host) {
  struct in_addr address;
  if (host[0] == '[' || !strchr(host, '.') || inet_pton(AF_INET, host, &address) == 1) {
    return host;
  }
  typedef struct psl_ctx_st PslContext;
  static const PslContext *(*builtin)(void);
  static const char *(*registrable)(const PslContext *, const char *);
  if (!registrable) {
    void *library = dlopen("libpsl.so.5", RTLD_LOCAL | RTLD_NOW);
    if (!library) {
      zx_error("Same-site comparison requires libpsl");
    }
    builtin = dlsym(library, "psl_builtin");
    registrable = dlsym(library, "psl_registrable_domain");
    if (!builtin || !registrable) {
      zx_error("Missing libpsl public suffix operations");
    }
  }
  const char *domain = registrable(builtin(), host);
  return domain ? domain : host;
}

static int origin_same_site(ZxRuntime *r, ZxValue a, ZxValue b) {
  if (a.type != ZX_STRING || b.type != ZX_STRING ||
      !zx_same_value(url_part(r, a, "protocol"), url_part(r, b, "protocol"))) {
    return 0;
  }
  char *left = zx_to_utf8(r, url_part(r, a, "host")),
       *right = zx_to_utf8(r, url_part(r, b, "host"));
  char *names[] = {left, right};
  for (int i = 0; i < 2; i++) {
    char *port = strrchr(names[i], ':');
    if (port && (names[i][0] != '[' || port[-1] == ']')) {
      *port = 0;
    }
  }
  int same = !strcmp(origin_domain(left), origin_domain(right));
  free(left);
  free(right);
  return same;
}

static ZxValue compare_origin(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  if (!count || !is_origin(args[0])) {
    dom_exception(r, "TypeError", "Expected an Origin");
  }
  ZxValue a = fn.heap->items[0], b = origin_key(args[0]);
  return zx_boolean(zx_same_value(a, b) ||
                    (zx_truth(fn.heap->items[1]) && origin_same_site(r, a, b)));
}

static ZxValue origin_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  if (count != 2) {
    return zx_void();
  }
  char key[64];
  member_name(args[1], key);
  if (!strcmp(key, "opaque")) {
    return zx_boolean(fn.heap->items[0].type != ZX_STRING);
  }
  if (token_in("isSameSite isSameOrigin", key)) {
    ZxValue captures[] = {fn.heap->items[0], zx_boolean(!strcmp(key, "isSameSite"))};
    return zx_native_closure(r, compare_origin, captures, 2);
  }
  return zx_void();
}

static ZxValue origin_from_url(ZxRuntime *r, ZxValue value) {
  ZxValue url = resolve_url(r, value, zx_void());
  char *raw = zx_to_utf8(r, url);
  if (!strncmp(raw, "blob:", 5)) {
    url = try_url(r, zx_utf8(r, raw + 5), zx_void());
  }
  free(raw);
  if (url.type == ZX_STRING) {
    char *scheme = zx_to_utf8(r, url_part(r, url, "protocol"));
    int tuple = token_in("http: https: ws: wss: ftp:", scheme);
    free(scheme);
    if (tuple) {
      return url_part(r, url, "origin");
    }
  }
  return zx_object(r, NULL, NULL, 0);
}

static ZxValue make_origin(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue key;
  if (!fn.heap->length) {
    key = zx_object(r, NULL, NULL, 0);
  } else if (!count) {
    dom_exception(r, "TypeError", "Origin.from requires a value");
  } else if (is_origin(args[0])) {
    key = origin_key(args[0]);
  } else if (args[0].type == ZX_STRING) {
    key = origin_from_url(r, args[0]);
  } else if (args[0].type == ZX_USERDATA &&
             !strcmp(args[0].heap->userdata_class->name, "URL")) {
    key = origin_from_url(r, field(r, args[0], "href"));
  } else if (args[0].type == ZX_USERDATA &&
             !strcmp(args[0].heap->userdata_class->name, "Window")) {
    Node *doc = unwrap(args[0].heap->items[0].heap->items[0]);
    if (cross_origin_window(r, doc)) {
      dom_exception(r, "TypeError", "Inaccessible window");
    }
    while (!doc->opaque_origin && doc->frame.type == ZX_USERDATA &&
           doc->inherited_base.type == ZX_STRING) {
      doc = tree_root(unwrap(doc->frame));
    }
    key = doc->opaque_origin ? doc->self : origin_from_url(r, document_url(r, doc));
    if (key.type != ZX_STRING) {
      key = doc->self;
    }
  } else {
    dom_exception(r, "TypeError", "Cannot extract an origin from this value");
  }
  ZxValue result =
      zx_userdata(r, &origin_class, NULL, zx_native_closure(r, origin_access, &key, 1));
  link_parent(r, result, class_prototype(r, class_fields(r), "Origin"));
  return result;
}

static void origin_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue type = zx_native_closure(r, make_origin, NULL, 0);
  put(r, fields, "Origin", type);
  give_prototype(r, type, zx_utf8(r, "Origin"));
  ZxValue from = zx_boolean(1);
  put(r, type, "from", zx_native_closure(r, make_origin, &from, 1));
}
