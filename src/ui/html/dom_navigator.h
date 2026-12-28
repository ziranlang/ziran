#include <unistd.h>
#include "platform/posix/network.h"

/* One prototype per realm. Private keys distinguish the interfaces, even when
 * an accessor is called across frames or installed on a different object. */
static ZxValue navigator_interface(ZxRuntime *r, ZxValue scope, const char *name) {
  ZxValue type = zx_native_closure(r, illegal_constructor, NULL, 0);
  put(r, scope, name, type);
  give_prototype(r, type, zx_utf8(r, name));
  return field(r, type, "prototype");
}

static ZxValue navigator_instance(ZxRuntime *r, int key, const char *name,
                                  ZxValue state, ZxValue proto) {
  ZxValue args[] = {zx_void(), host_state(r).heap->items[key], zx_utf8(r, name), state,
                    proto};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 5);
}

static ZxValue navigator_state(ZxRuntime *r, ZxValue object, int key) {
  ZxValue args[] = {object, host_state(r).heap->items[key]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  if (state.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state;
}

static ZxValue activation_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  Node *doc = unwrap(navigator_state(r, args[1].heap->items[0], HOST_ACTIVATION_KEY));
  return zx_boolean(args[0].number ? doc->sticky_activation
                                   : doc->transient_activation);
}

/* The standalone host has no inline PDF viewer. The lists are empty but
 * retain the Web IDL conversions, own identity and iteration semantics. */
static ZxValue viewer_length(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue list = navigator_state(r, args[1].heap->items[0], (int)args[0].number);
  return zx_number(list.heap->length);
}

static ZxValue viewer_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  int key = (int)args[0].heap->items[0].number;
  int op = (int)args[0].heap->items[1].number;
  navigator_state(r, call[0], key);
  if (op == 2) {
    return zx_void();
  }
  if (args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Expected an index or name");
  }
  if (op == 0) {
    webidl_number(r, call[1]);
  } else {
    zx_text(r, call[1]);
  }
  return zx_null();
}

static ZxValue viewer_list(ZxRuntime *r, ZxValue scope, int key) {
  const char *name = key == HOST_PLUGINS_KEY ? "PluginArray" : "MimeTypeArray";
  ZxValue proto = navigator_interface(r, scope, name);
  webidl_getter(r, proto, "length", viewer_length, key);
  const char *methods[] = {"item", "namedItem", "refresh"};
  for (int i = 0; i < (key == HOST_PLUGINS_KEY ? 3 : 2); i++) {
    ZxValue op[] = {zx_number(key), zx_number(i)};
    put(r, proto, methods[i],
        receiver_function(r, viewer_member, zx_array(r, op, 2), methods[i],
                          i == 2 ? 0 : 1));
  }
  ZxValue items = zx_array(r, NULL, 0), iterator = well_known(r, "iterator");
  define_with(r, proto, iterator, property_of(r, zx_get(r, items, iterator), 1, 0));
  return navigator_instance(r, key, name, items, proto);
}

static const struct {
  const char *name;
  int window_only;
} navigator_properties[] = {
    {"appCodeName", 0}, {"appName", 0},        {"appVersion", 0},
    {"platform", 0},    {"product", 0},        {"userAgent", 0},
    {"language", 0},    {"languages", 0},      {"hardwareConcurrency", 0},
    {"onLine", 0},      {"productSub", 1},     {"vendor", 1},
    {"vendorSub", 1},   {"maxTouchPoints", 1}, {"userActivation", 1},
    {"webdriver", 1},   {"doNotTrack", 1},     {"cookieEnabled", 1},
    {"mimeTypes", 1},   {"plugins", 1},        {"pdfViewerEnabled", 1},
    {NULL, 0}};

static ZxValue navigator_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = navigator_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
  int slot = (int)args[0].number;
  if (slot < 0) {
    return zx_boolean(0); /* javaEnabled() */
  }
  const char *name = navigator_properties[slot].name;
  if (!strcmp(name, "onLine")) {
    return zx_boolean(zx_network_connected() > 0);
  }
  if (!strcmp(name, "hardwareConcurrency")) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) {
      zx_error("cannot query processor count");
    }
    return zx_number(n);
  }
  return field(r, state, name);
}

static ZxValue protocol_handler(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  navigator_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
  count = args[1].heap->length - 1;
  args = args[1].heap->items + 1;
  if (count < 2) {
    dom_exception(r, "TypeError", "a scheme and a handler URL are required");
  }
  char *scheme = zx_to_utf8(r, args[0]);
  for (char *p = scheme; *p; p++) {
    *p = (char)tolower((unsigned char)*p);
  }
  int valid = !strncmp(scheme, "web+", 4) && scheme[4] &&
              strspn(scheme + 4, "abcdefghijklmnopqrstuvwxyz") == strlen(scheme + 4);
  valid |= token_in("bitcoin ftp ftps geo im irc ircs magnet mailto matrix mms news "
                    "nntp openpgp4fpr sftp sip sms smsto ssh tel urn webcal wtai xmpp",
                    scheme);
  free(scheme);
  if (!valid) {
    dom_exception(r, "SecurityError", "disallowed protocol handler scheme");
  }
  char *url = zx_to_utf8(r, args[1]);
  int placeholder = strstr(url, "%s") != NULL;
  free(url);
  if (!placeholder) {
    dom_exception(r, "SyntaxError", "protocol handler URL requires %s");
  }
  /* The standalone document has no trusted HTTP(S) origin for registration. */
  dom_exception(r, "SecurityError",
                "no secure origin for protocol handler registration");
}

static ZxValue navigator_object(ZxRuntime *r, ZxValue scope, Node *doc) {
  const char *name = doc ? "Navigator" : "WorkerNavigator";
  ZxValue proto = navigator_interface(r, scope, name), fields = own_fields(r);
  ZxRoots roots = {r->roots, &fields, 1};
  r->roots = &roots;
  for (int i = 0; navigator_properties[i].name; ++i) {
    if (doc || !navigator_properties[i].window_only) {
      webidl_getter(r, proto, navigator_properties[i].name, navigator_access, i);
    }
  }
  put(r, fields, "appCodeName", zx_utf8(r, "Mozilla"));
  put(r, fields, "appName", zx_utf8(r, "Netscape"));
  put(r, fields, "product", zx_utf8(r, "Gecko"));
  put(r, fields, "userAgent", zx_utf8(r, "Ziran"));
  /* A user agent without the Mozilla/5.0 prefix has an empty appVersion. */
  put(r, fields, "appVersion", zx_utf8(r, ""));
#if defined(_WIN32)
  put(r, fields, "platform", zx_utf8(r, "Win32"));
#elif defined(__APPLE__)
  put(r, fields, "platform", zx_utf8(r, "MacIntel"));
#elif defined(__x86_64__)
  put(r, fields, "platform", zx_utf8(r, "Linux x86_64"));
#elif defined(__aarch64__)
  put(r, fields, "platform", zx_utf8(r, "Linux aarch64"));
#else
  put(r, fields, "platform", zx_utf8(r, "Linux"));
#endif
  char *locale =
      zx_to_utf8(r, zx_call(r, zx_builtin(r, ZX_BUILTIN_HOST_LOCALE), NULL, 0));
  locale[strcspn(locale, ".@")] = 0;
  for (char *p = locale; *p; p++) {
    if (*p == '_') {
      *p = '-';
    }
  }
  ZxValue language = zx_utf8(
      r, !strcmp(locale, "C") || !strcmp(locale, "POSIX") || !*locale ? "und" : locale);
  free(locale);
  put(r, fields, "language", language);
  put(r, fields, "languages", frozen_list(r, zx_array(r, &language, 1)));
  if (doc) {
    put(r, fields, "maxTouchPoints", zx_number(DOM_MAX_TOUCH_POINTS));
    put(r, fields, "productSub", zx_utf8(r, "20100101"));
    put(r, fields, "vendor", zx_utf8(r, ""));
    put(r, fields, "vendorSub", zx_utf8(r, ""));
    put(r, fields, "webdriver", zx_boolean(0));
    /* The standalone host has no tracking preference configured. */
    put(r, fields, "doNotTrack", zx_null());
    put(r, fields, "cookieEnabled", zx_boolean(!doc->opaque_origin));
    put(r, fields, "pdfViewerEnabled", zx_boolean(0));
    put(r, fields, "mimeTypes", viewer_list(r, scope, HOST_MIME_TYPES_KEY));
    put(r, fields, "plugins", viewer_list(r, scope, HOST_PLUGINS_KEY));
    put(r, proto, "javaEnabled",
        receiver_function(r, navigator_access, zx_number(-1), "javaEnabled", 0));
    const char *methods[] = {"registerProtocolHandler", "unregisterProtocolHandler"};
    for (int i = 0; i < 2; i++) {
      put(r, proto, methods[i],
          receiver_function(r, protocol_handler, zx_void(), methods[i], 2));
    }
    /* Synthetic clicks never grant activation. Read the same document state that
     * fullscreen consumes. */
    ZxValue active = navigator_interface(r, scope, "UserActivation");
    webidl_getter(r, active, "isActive", activation_member, 0);
    webidl_getter(r, active, "hasBeenActive", activation_member, 1);
    put(r, fields, "userActivation",
        navigator_instance(r, HOST_ACTIVATION_KEY, "UserActivation", doc->self,
                           active));
  }
  ZxValue result = navigator_instance(r, HOST_NAVIGATOR_KEY, name, fields, proto);
  r->roots = roots.parent;
  return result;
}

static ZxValue find_in_page(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (!count) {
    return zx_boolean(0);
  }
  Node *doc = unwrap(fn.heap->items[0]);
  char *needle = zx_to_utf8(r, args[0]);
  int sensitive = count > 1 && zx_truth(args[1]);
  Node *found = NULL;
  for (Node *n = first(doc); n && *needle; n = following(doc, n)) {
    if (n->html.type != HTML_TEXT) {
      continue;
    }
    int hidden = 0;
    for (Node *p = parent(n); p; p = parent(p)) {
      const char *attr = attribute(p, "hidden");
      if (element_in(p, "script style head template") ||
          (attr && strcasecmp(attr, "until-found"))) {
        hidden = 1;
        break;
      }
    }
    if (hidden) {
      continue;
    }
    size_t length = strlen(needle);
    for (size_t i = 0; i + length <= n->html.data_length; i++) {
      const char *text = n->html.data + i;
      if (!(sensitive ? strncmp(text, needle, length)
                      : strncasecmp(text, needle, length))) {
        found = n;
        break;
      }
    }
    if (found) {
      break;
    }
  }
  free(needle);
  if (found) {
    for (Node *p = parent(found); p; p = parent(p)) {
      if (element_in(p, "details") && !attribute(p, "open")) {
        write_attribute(r, p, "open", zx_utf8(r, ""), 0);
      }
      if (attribute(p, "hidden")) {
        write_attribute(r, p, "hidden", zx_void(), 1);
      }
    }
  }
  return zx_boolean(found != NULL);
}
