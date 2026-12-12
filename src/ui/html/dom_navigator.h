#include <unistd.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>

static int online(void) {
  struct ifaddrs *interfaces = NULL;
  if (getifaddrs(&interfaces)) {
    return 0;
  }
  int connected = 0;
  for (struct ifaddrs *item = interfaces; item; item = item->ifa_next) {
    if (!item->ifa_addr || !(item->ifa_flags & IFF_UP) ||
        (item->ifa_flags & IFF_LOOPBACK)) {
      continue;
    }
    int family = item->ifa_addr->sa_family;
    if (family == AF_INET || family == AF_INET6) {
      connected = 1;
      break;
    }
  }
  freeifaddrs(interfaces);
  return connected;
}

static ZxValue mime_item(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r;
  (void)fn;
  (void)args;
  (void)count;
  /* No viewer plug-ins are installed by the command-line document host. */
  return zx_null();
}

static ZxValue navigator_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)count;
  char name[64];
  member_name(args[1], name);
  if (!strcmp(name, "onLine")) {
    return zx_boolean(online());
  }
  if (!strcmp(name, "hardwareConcurrency")) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    if (n < 1) {
      zx_error("cannot query processor count");
    }
    return zx_number(n);
  }
  return zx_get(r, fn.heap->items[0], args[1]);
}

static ZxValue protocol_handler(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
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

static ZxValue navigator_object(ZxRuntime *r) {
  static const ZxClass cls = {"Navigator", NULL, NULL};
  ZxValue fields = zx_object(r, NULL, NULL, 0);
  put(r, fields, "registerProtocolHandler",
      zx_native_closure(r, protocol_handler, NULL, 0));
  put(r, fields, "unregisterProtocolHandler",
      zx_native_closure(r, protocol_handler, NULL, 0));
  put(r, fields, "userAgent", zx_utf8(r, "Ziran"));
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
  put(r, fields, "languages", zx_array(r, &language, 1));
  /* Programmatic clicks do not grant transient or sticky user activation. */
  ZxValue activation = zx_object(r, NULL, NULL, 0);
  put(r, activation, "hasBeenActive", zx_boolean(0));
  put(r, activation, "isActive", zx_boolean(0));
  put(r, fields, "userActivation", activation);
  put(r, fields, "webdriver", zx_boolean(0));
  ZxValue mime = zx_object(r, NULL, NULL, 0);
  put(r, mime, "length", zx_number(0));
  put(r, mime, "namedItem", zx_native_closure(r, mime_item, NULL, 0));
  put(r, mime, "item", zx_native_closure(r, mime_item, NULL, 0));
  put(r, fields, "mimeTypes", mime);
  put(r, fields, "pdfViewerEnabled", zx_boolean(0));
  return zx_userdata(r, &cls, NULL, zx_native_closure(r, navigator_access, &fields, 1));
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
