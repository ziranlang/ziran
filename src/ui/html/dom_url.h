/* Resolve references before asking the HTML URL parser to normalize network
 * hosts, ports, percent escapes and dot segments. Opaque URLs have no host. */
static ZxValue try_url(ZxRuntime *r, ZxValue input, ZxValue base) {
  char *prefix = NULL;
  if (base.type != ZX_VOID) {
    char *raw = zx_to_utf8(r, zx_text(r, base));
    prefix = html_url_normalize(raw);
    free(raw);
    if (!prefix) {
      return zx_null();
    }
  }
  char *text = zx_to_utf8(r, zx_text(r, input));
  size_t length = strcspn(text, ":/?#");
  if (!length || text[length] != ':') {
    if (!prefix) {
      free(text);
      return zx_null();
    }
    char *end = prefix + strcspn(prefix, "#");
    if (*text && *text != '#') {
      end = prefix + strcspn(prefix, "?#");
      if (*text != '?') {
        char *scheme = strstr(prefix, "://");
        if (!scheme) {
          free(prefix);
          free(text);
          return zx_null();
        }
        char *path = scheme + 3 + strcspn(scheme + 3, "/?#");
        if (text[0] == '/' && text[1] == '/') {
          end = scheme + 1;
        } else if (*text == '/') {
          end = path;
        } else {
          while (end > path && end[-1] != '/') {
            end--;
          }
        }
      }
    }
    size_t n = (size_t)(end - prefix), m = strlen(text);
    char *joined = malloc(n + m + 2);
    if (!joined) {
      zx_error("out of memory");
    }
    memcpy(joined, prefix, n);
    if (n && prefix[n - 1] != '/' && *text && !strchr("?#/", *text)) {
      joined[n++] = '/';
    }
    memcpy(joined + n, text, m + 1);
    free(text);
    text = joined;
  }
  free(prefix);
  char *canonical = html_url_normalize(text);
  free(text);
  if (!canonical) {
    return zx_null();
  }
  ZxValue result = zx_utf8(r, canonical);
  free(canonical);
  return result;
}

static ZxValue resolve_url(ZxRuntime *r, ZxValue input, ZxValue base) {
  ZxValue url = try_url(r, input, base);
  if (url.type == ZX_NULL) {
    dom_exception(r, "TypeError", "invalid URL");
  }
  return url;
}

static ZxValue url_part(ZxRuntime *r, ZxValue address, const char *name) {
  if (!strcmp(name, "href")) {
    return address;
  }
  char *url = zx_to_utf8(r, address);
  const char *colon = strchr(url, ':');
  int authority = colon && !strncmp(colon, "://", 3);
  const char *host = authority ? colon + 3 : url;
  const char *path = authority ? host + strcspn(host, "/?#") : colon ? colon + 1 : url;
  const char *user = host, *at = authority ? memchr(host, '@', path - host) : NULL;
  const char *password = at ? memchr(user, ':', at - user) : NULL;
  if (at) {
    host = at + 1;
  }
  const char *port = authority ? host + strcspn(host, ":/?#") : host;
  const char *query = path + strcspn(path, "?#");
  const char *hash = query + strcspn(query, "#");
  const char *first = url, *end = url;
  if (!strcmp(name, "protocol") && colon) {
    end = colon + 1;
  }
  if (!strcmp(name, "origin")) {
    if (authority) {
      if (at) {
        memmove((char *)user, host, path - host);
      }
      end = user + (path - host);
    } else {
      first = "null";
      end = first + 4;
    }
  } else if (!strcmp(name, "username") && at) {
    first = user;
    end = password ? password : at;
  } else if (!strcmp(name, "password") && password) {
    first = password + 1;
    end = at;
  } else if (!strcmp(name, "host") && authority) {
    first = host;
    end = path;
  } else if (!strcmp(name, "hostname") && authority) {
    first = host;
    end = port;
  } else if (!strcmp(name, "port") && authority && port < path) {
    first = port + 1;
    end = path;
  } else if (!strcmp(name, "pathname")) {
    first = path;
    end = query;
  } else if (!strcmp(name, "search") && *query == '?' && query + 1 < hash) {
    first = query;
    end = hash;
  } else if (!strcmp(name, "hash") && *hash && hash[1]) {
    first = hash;
    end = hash + strlen(hash);
  }
  ZxValue result = zx_utf8_bytes(r, first, (size_t)(end - first));
  free(url);
  return result;
}

static ZxValue document_url(ZxRuntime *r, Node *doc) {
  return doc->address.type == ZX_STRING ? doc->address : zx_utf8(r, "about:blank");
}

static ZxValue document_base(ZxRuntime *r, Node *doc) {
  ZxValue base = doc->inherited_base.type == ZX_STRING ? doc->inherited_base
                                                       : document_url(r, doc);
  for (Node *n = first(doc); n; n = following(doc, n)) {
    if (!element_in(n, "base") || !attribute(n, "href")) {
      continue;
    }
    const char *href = attribute(n, "href");
    if (strchr(href, ':') || *href == '#') {
      return resolve_url(r, zx_utf8(r, href), base);
    }
    char *text = zx_to_utf8(r, base);
    int network = strstr(text, "://") != NULL;
    free(text);
    if (network) {
      return resolve_url(r, zx_utf8(r, href), base);
    }
    break;
  }
  return base;
}

static const char *legacy_resource_attribute(Node *node, const char *name) {
  if (!strcmp(name, "background") && element_in(node, "body")) {
    return "background";
  }
  if (!strcmp(name, "lowsrc") && element_in(node, "img")) {
    return "lowsrc";
  }
  return !strcmp(name, "codeBase") && element_in(node, "object") ? "codebase" : NULL;
}

static ZxValue element_url(ZxRuntime *r, Node *node, const char *href) {
  ZxValue base = element_in(node, "base") ? document_url(r, tree_root(node))
                                          : document_base(r, tree_root(node));
  char *text = zx_to_utf8(r, base);
  int network = strstr(text, "://") != NULL;
  free(text);
  ZxValue url = zx_utf8(r, href);
  if (network || *href == '#' || strchr(href, ':')) {
    url = resolve_url(r, url, base);
  }
  return url;
}

static ZxValue link_part(ZxRuntime *r, Node *node, const char *name) {
  const char *href = attribute(node, "href");
  return href ? url_part(r, element_url(r, node, href), name) : zx_utf8(r, "");
}

static ZxValue url_userinfo(ZxRuntime *r, ZxValue url, const char *key, ZxValue value) {
  size_t length;
  char *text = zx_to_utf8_bytes(r, value, &length);
  char *address = zx_to_utf8(r, url), *changed;
  int status =
      html_url_set_userinfo(address, !strcmp(key, "password"), text, length, &changed);
  free(address);
  free(text);
  if (status < 0) {
    zx_error("out of memory");
  }
  if (!status) {
    return zx_void();
  }
  ZxValue result = zx_utf8(r, changed);
  free(changed);
  return result;
}

static ZxValue url_to_string(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  return field(r, fn.heap->items[0], "href");
}

#include "dom_reflect.h"

static ZxValue url_params(ZxRuntime *, ZxValue);
static void refresh_url_params(ZxRuntime *, ZxValue);

static ZxValue url_query(ZxRuntime *r, ZxValue url, ZxValue search) {
  char *text = zx_to_utf8(r, url);
  const char *hash = text + strcspn(text, "#");
  ZxValue head = zx_utf8_bytes(r, text, strcspn(text, "?#"));
  ZxValue tail = zx_utf8(r, hash);
  free(text);
  if (search.heap->length && search.heap->text[0] != '?') {
    head = zx_join_strings(r, head, zx_utf8(r, "?"));
  }
  return zx_join_strings(r, zx_join_strings(r, head, search), tail);
}

static int session_leaves(ZxRuntime *, Node *, ZxValue, int);

static void location_navigate(ZxRuntime *r, Node *doc, ZxValue url, int replace) {
  char *scheme = zx_to_utf8(r, url_part(r, url, "protocol"));
  int script = !strcasecmp(scheme, "javascript:");
  free(scheme);
  if (script) {
    javascript_navigation(r, doc, url);
  } else if (!session_leaves(r, doc, url, replace)) {
    navigate_fragment(r, doc, url, replace);
  }
}

static ZxValue location_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  if (fn.heap->items[1].type == ZX_VOID) {
    Node *doc = unwrap(fn.heap->items[0]);
    if (doc->window.type == ZX_USERDATA && !doc->closed) {
      zx_call(r, field(r, doc->navigation, "reload"), NULL, 0);
    }
    return zx_void();
  }
  if (!count) {
    dom_exception(r, "TypeError", "missing location URL");
  }
  Node *doc = unwrap(fn.heap->items[0]);
  ZxValue url = try_url(r, args[0], document_url(r, doc));
  if (url.type == ZX_NULL) {
    dom_exception(r, "SyntaxError", "invalid location URL");
  }
  location_navigate(r, doc, url, zx_truth(fn.heap->items[1]));
  return zx_void();
}

static ZxValue url_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  ZxValue state = fn.heap->items[0];
  Node *doc = zx_userdata_data(state, &node_class);
  ZxValue url = doc ? document_url(r, doc) : state.heap->items[0];
  char key[64];
  member_name(args[1], key);
  if (doc && !token_in(location_members, key)) {
    if (count == 3) {
      write_expando(r, fn, args[1], args[2], args[0]);
      return zx_void();
    }
    return zx_get(r, fn.heap->items[1], args[1]);
  }
  if (count == 3) {
    if (!strcmp(key, "hash")) {
      char *text = zx_to_utf8(r, url);
      text[strcspn(text, "#")] = 0;
      url = zx_utf8(r, text);
      free(text);
      ZxValue fragment = zx_text(r, args[2]);
      if (fragment.heap->length && fragment.heap->text[0] != '#') {
        url = zx_join_strings(r, url, zx_utf8(r, "#"));
      }
      url = zx_join_strings(r, url, fragment);
    } else if (!strcmp(key, "href")) {
      url = resolve_url(r, args[2], doc ? url : zx_void());
    } else if (!doc && !strcmp(key, "search")) {
      url = resolve_url(r, url_query(r, url, zx_text(r, args[2])), zx_void());
    } else if (!doc && token_in("username password", key)) {
      ZxValue value = zx_text(r, args[2]);
      ZxValue changed = url_userinfo(r, state.heap->items[0], key, value);
      if (changed.type == ZX_STRING) {
        state.heap->items[0] = changed;
      }
      return zx_void();
    } else if (!strcmp(key, "searchParams")) {
      zx_error("unsupported URL setter %s", key);
    } else {
      write_own(r, &fn.heap->items[1], args[1], args[2]);
      return zx_void();
    }
    if (doc) {
      location_navigate(r, doc, url, 0);
    } else {
      state.heap->items[0] = url;
      if (strcmp(key, "hash")) {
        refresh_url_params(r, state);
      }
    }
    return zx_void();
  }
  if (token_in("toString toJSON", key)) {
    return zx_native_closure(r, url_to_string, args, 1);
  }
  if (doc && token_in("assign replace reload", key)) {
    ZxValue data[] = {state, !strcmp(key, "reload")
                                 ? zx_void()
                                 : zx_boolean(!strcmp(key, "replace"))};
    return zx_native_closure(r, location_method, data, 2);
  }
  if (doc && !strcmp(key, "ancestorOrigins")) {
    ZxValue result = zx_array(r, NULL, 0);
    while (doc->frame.type == ZX_USERDATA) {
      doc = tree_root(unwrap(doc->frame));
      push(r, result, url_part(r, document_url(r, doc), "origin"));
    }
    return list_new(r, STRING_LIST, NULL, FOUND, zx_void(), zx_void(), result);
  }
  if (token_in("href origin hash search pathname host hostname port protocol username "
               "password",
               key)) {
    return url_part(r, url, key);
  }
  if (!doc && !strcmp(key, "searchParams")) {
    return url_params(r, state);
  }
  return read_own(r, fn.heap->items[1], args[1]);
}

static ZxValue url_object(ZxRuntime *r, ZxValue state) {
  static const ZxClass url_class = {"URL", NULL, NULL},
                       location_class = {"Location", NULL, NULL};
  if (state.type == ZX_ARRAY) {
    ZxValue data[] = {state, zx_void()};
    return zx_userdata(r, &url_class, NULL, zx_native_closure(r, url_access, data, 2));
  }
  ZxValue captures[] = {state, zx_object(r, NULL, NULL, 0), zx_object(r, NULL, NULL, 0),
                        zx_object(r, NULL, NULL, 0)};
  return zx_userdata(r, &location_class, NULL,
                     zx_native_closure(r, url_access, captures, 4));
}

static ZxValue url_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  if (!count) {
    zx_error("URL requires an address");
  }
  ZxValue url = resolve_url(r, args[0], count > 1 ? args[1] : zx_void());
  return url_object(r, zx_array(r, &url, 1));
}

static ZxValue url_parse(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "URL parsing requires an address");
  }
  ZxValue url = try_url(r, args[0], count > 1 ? args[1] : zx_void());
  if (fn.heap->items[0].number) {
    return zx_boolean(url.type != ZX_NULL);
  }
  return url.type == ZX_NULL ? url : url_object(r, zx_array(r, &url, 1));
}
