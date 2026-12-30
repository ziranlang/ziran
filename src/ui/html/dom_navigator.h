#include <unistd.h>
#include "platform/posix/network.h"

static ZxValue activation_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  Node *doc = unwrap(webidl_state(r, args[1].heap->items[0], HOST_ACTIVATION_KEY));
  return zx_boolean(args[0].number ? doc->sticky_activation
                                   : doc->transient_activation);
}

/* The lists of what shows PDF files, and each Plugin with its types. They are empty on
 * a host without a viewer. The state of each has its items and their names. */
static ZxValue viewer_length(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], (int)args[0].number);
  return zx_number(field(r, state, "items").heap->length);
}

static ZxValue viewer_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  int key = (int)args[0].heap->items[0].number;
  int op = (int)args[0].heap->items[1].number;
  ZxValue state = webidl_state(r, call[0], key);
  if (op == 2) {
    return zx_void();
  }
  if (args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "Expected an index or name");
  }
  ZxValue items = field(r, state, "items"), names = field(r, state, "names");
  if (op == 0) {
    uint32_t index = webidl_uint32(r, call[1]);
    return index < items.heap->length ? items.heap->items[index] : zx_null();
  }
  ZxValue name = zx_text(r, call[1]);
  for (size_t i = 0; i < items.heap->length; i++) {
    if (zx_same_value(names.heap->items[i], name)) {
      return items.heap->items[i];
    }
  }
  return zx_null();
}

static ZxValue viewer_part(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue *part = args[0].heap->items;
  return zx_get(r, webidl_state(r, args[1].heap->items[0], (int)part[0].number),
                part[1]);
}

static void viewer_interface(ZxRuntime *r, ZxValue scope, const char *name, int key,
                             const char *parts) {
  ZxValue proto = webidl_interface(r, scope, name);
  char part[32];
  int length = 0;
  for (; sscanf(parts, "%31s%n", part, &length) == 1; parts += length) {
    ZxValue info[] = {zx_number(key), zx_utf8(r, part)};
    webidl_accessor(r, proto, part, viewer_part, zx_array(r, info, 2));
  }
  if (key == HOST_MIME_TYPE_KEY) {
    return;
  }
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
}

/* An object with ITEMS below their places and, not enumerable, below their NAMES. */
static ZxValue viewer_list(ZxRuntime *r, ZxValue scope, const char *name, int key,
                           ZxValue state) {
  ZxValue items = field(r, state, "items"), names = field(r, state, "names");
  ZxValue list = webidl_instance(r, key, name, state, class_prototype(r, scope, name));
  ZxRoots roots = {r->roots, &list, 1};
  r->roots = &roots;
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue place = zx_text(r, zx_number((double)i));
    define_with(r, list, place, property_of(r, items.heap->items[i], 0, 1));
    define_with(r, list, names.heap->items[i],
                property_of(r, items.heap->items[i], 0, 0));
  }
  r->roots = roots.parent;
  return list;
}

static ZxValue viewer_state(ZxRuntime *r) {
  ZxValue state = own_fields(r);
  put(r, state, "items", zx_array(r, NULL, 0));
  put(r, state, "names", zx_array(r, NULL, 0));
  return state;
}

/* Makes plugins and mimeTypes in the STATE of a navigator. */
static void viewer_lists(ZxRuntime *r, ZxValue state) {
  static const char *const plugins[] = {
      "PDF Viewer", "Chrome PDF Viewer", "Chromium PDF Viewer",
      "Microsoft Edge PDF Viewer", "WebKit built-in PDF"};
  static const char *const types[] = {"application/pdf", "text/pdf"};
  ZxValue scope = field(r, state, "scope"), description = zx_void();
  ZxValue made = viewer_state(r), kinds = viewer_state(r);
  ZxValue live[] = {made, kinds, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  int enabled = pdf_viewer_enabled();
  live[2] = description = zx_utf8(r, "Portable Document Format");
  for (int i = 0; enabled && i < 2; i++) {
    ZxValue type = live[3] = own_fields(r);
    put(r, type, "type", zx_utf8(r, types[i]));
    put(r, type, "description", description);
    put(r, type, "suffixes", zx_utf8(r, "pdf"));
    push(r, field(r, kinds, "names"), field(r, type, "type"));
    push(r, field(r, kinds, "items"),
         webidl_instance(r, HOST_MIME_TYPE_KEY, "MimeType", type,
                         class_prototype(r, scope, "MimeType")));
  }
  for (int i = 0; enabled && i < 5; i++) {
    ZxValue plugin = live[3] = own_fields(r);
    put(r, plugin, "name", zx_utf8(r, plugins[i]));
    put(r, plugin, "description", description);
    put(r, plugin, "filename", zx_utf8(r, "internal-pdf-viewer"));
    put(r, plugin, "items", field(r, kinds, "items"));
    put(r, plugin, "names", field(r, kinds, "names"));
    push(r, field(r, made, "names"), field(r, plugin, "name"));
    push(r, field(r, made, "items"),
         viewer_list(r, scope, "Plugin", HOST_PLUGIN_KEY, plugin));
  }
  for (int i = 0; enabled && i < 2; i++) {
    put(r, webidl_state(r, field(r, kinds, "items").heap->items[i], HOST_MIME_TYPE_KEY),
        "enabledPlugin", field(r, made, "items").heap->items[0]);
  }
  put(r, state, "plugins",
      viewer_list(r, scope, "PluginArray", HOST_PLUGINS_KEY, made));
  put(r, state, "mimeTypes",
      viewer_list(r, scope, "MimeTypeArray", HOST_MIME_TYPES_KEY, kinds));
  r->roots = roots.parent;
}

static ZxValue preferred_languages(ZxRuntime *, ZxValue, const char *);

static const struct {
  const char *name;
  int window_only;
} navigator_properties[] = {
    {"appCodeName", 0},      {"appName", 0},   {"appVersion", 0},
    {"platform", 0},         {"product", 0},   {"userAgent", 0},
    {"language", 0},         {"languages", 0}, {"hardwareConcurrency", 0},
    {"onLine", 0},           {"locks", 0},     {"productSub", 1},
    {"vendor", 1},           {"vendorSub", 1}, {"maxTouchPoints", 1},
    {"userActivation", 1},   {"webdriver", 1}, {"doNotTrack", 1},
    {"cookieEnabled", 1},    {"mimeTypes", 1}, {"plugins", 1},
    {"pdfViewerEnabled", 1}, {"oscpu", 1},     {NULL, 0}};

/* What page libraries give a navigator: objects, and methods. The names that the
 * libraries return for them have a _ at the start. */
static const char *const navigator_libraries[] = {
    "mediaSession",  "permissions",  "geolocation",       "wakeLock",
    "clipboard",     "login",        "storage",           "credentials",
    "serviceWorker", "mediaDevices", "mediaCapabilities", NULL};
static const char *const navigator_methods[] = {"setAppBadge", "clearAppBadge",
                                                "getGamepads", "requestMIDIAccess",
                                                "vibrate",     NULL};

static ZxValue library_value(ZxRuntime *, Node *, const char *);

static ZxValue navigator_library(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
  Node *doc = unwrap(field(r, state, "document"));
  int slot = (int)args[0].number, method = slot < 0;
  const char *name = method ? navigator_methods[-slot - 1] : navigator_libraries[slot];
  char key[64];
  snprintf(key, sizeof key, "_%s", name);
  ZxValue value = library_value(r, doc, key);
  return method ? zx_call(r, value, args[1].heap->items + 1, args[1].heap->length - 1)
                : value;
}

static ZxValue navigator_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue state = webidl_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
  int slot = (int)args[0].number;
  if (slot < 0) {
    return zx_boolean(0); /* javaEnabled() and taintEnabled() */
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
  if (!strcmp(name, "pdfViewerEnabled")) {
    return zx_boolean(pdf_viewer_enabled());
  }
  if (token_in("plugins mimeTypes", name) && field(r, state, name).type == ZX_VOID) {
    viewer_lists(r, state);
  }
  if (token_in("language languages", name)) {
    return preferred_languages(r, state, name);
  }
  return field(r, state, name);
}

static ZxValue protocol_handler(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  webidl_state(r, args[1].heap->items[0], HOST_NAVIGATOR_KEY);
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
  ZxValue proto = webidl_interface(r, scope, name), fields = own_fields(r);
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
  put(r, fields, "generation", zx_number(0));
  put(r, fields, "locks", lock_manager(r, scope));
  if (doc) {
    put(r, fields, "maxTouchPoints", zx_number(DOM_MAX_TOUCH_POINTS));
    put(r, fields, "productSub", zx_utf8(r, "20100101"));
    put(r, fields, "oscpu", zx_utf8(r, ""));
    put(r, fields, "vendor", zx_utf8(r, ""));
    put(r, fields, "vendorSub", zx_utf8(r, ""));
    put(r, fields, "webdriver", zx_boolean(0));
    /* The standalone host has no tracking preference configured. */
    put(r, fields, "doNotTrack", zx_null());
    put(r, fields, "cookieEnabled", zx_boolean(!doc->opaque_origin));
    put(r, fields, "scope", scope);
    put(r, fields, "document", doc->self);
    for (int i = 0; navigator_libraries[i]; i++) {
      webidl_getter(r, proto, navigator_libraries[i], navigator_library, i);
    }
    for (int i = 0; navigator_methods[i]; i++) {
      put(r, proto, navigator_methods[i],
          receiver_function(r, navigator_library, zx_number(-i - 1),
                            navigator_methods[i], 0));
    }
    viewer_interface(r, scope, "PluginArray", HOST_PLUGINS_KEY, "");
    viewer_interface(r, scope, "MimeTypeArray", HOST_MIME_TYPES_KEY, "");
    viewer_interface(r, scope, "Plugin", HOST_PLUGIN_KEY, "name description filename");
    viewer_interface(r, scope, "MimeType", HOST_MIME_TYPE_KEY,
                     "type description suffixes enabledPlugin");
    put(r, proto, "taintEnabled",
        receiver_function(r, navigator_access, zx_number(-1), "taintEnabled", 0));
    put(r, proto, "javaEnabled",
        receiver_function(r, navigator_access, zx_number(-1), "javaEnabled", 0));
    const char *methods[] = {"registerProtocolHandler", "unregisterProtocolHandler"};
    for (int i = 0; i < 2; i++) {
      put(r, proto, methods[i],
          receiver_function(r, protocol_handler, zx_void(), methods[i], 2));
    }
    /* Synthetic clicks never grant activation. Read the same document state that
     * fullscreen consumes. */
    ZxValue active = webidl_interface(r, scope, "UserActivation");
    webidl_getter(r, active, "isActive", activation_member, 0);
    webidl_getter(r, active, "hasBeenActive", activation_member, 1);
    put(r, fields, "userActivation",
        webidl_instance(r, HOST_ACTIVATION_KEY, "UserActivation", doc->self, active));
  }
  ZxValue result = webidl_instance(r, HOST_NAVIGATOR_KEY, name, fields, proto);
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
