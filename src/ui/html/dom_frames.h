/* Retain the proxy while replacing its active document and global properties. */
#include "dom_navigation_timing.h"
static void create_window(ZxRuntime *, Node *, ZxValue, DocumentLoad *);

#include "dom_fetch.h"

static int isolated_frame(Node *frame) {
  const char *sandbox = attribute(frame, "sandbox");
  return sandbox && !token_in(sandbox, "allow-same-origin");
}

static void frame_removed(ZxRuntime *, Node *);
static void frame_load(ZxRuntime *, Node *, int);

static int network_address(const char *text) {
  return !strncasecmp(text, "http://", 7) || !strncasecmp(text, "https://", 8);
}

/* The frames that a page came with, except one that shows a page around it. */
static void load_markup_frame(ZxRuntime *r, Node *frame) {
  Node *owner = tree_root(frame);
  const char *src = attribute(frame, "src");
  if (!attribute(frame, "srcdoc") && src && *src && strcmp(src, "about:blank")) {
    ZxValue url = try_url(r, zx_utf8(r, src), document_base(r, owner));
    if (url.type == ZX_NULL) {
      return;
    }
    char *address = zx_to_utf8(r, url);
    int loads = network_address(address);
    free(address);
    for (Node *doc = owner; loads; doc = tree_root(unwrap(doc->frame))) {
      if (zx_same_value(document_url(r, doc), url)) {
        return;
      }
      if (doc->frame.type != ZX_USERDATA) {
        break;
      }
    }
    if (!loads) {
      return;
    }
  }
  frame_load(r, frame, 1);
}

static Node *blank_document(ZxRuntime *r, Node *owner) {
  Node *doc =
      parse_html_document(r, zx_utf8(r, "<html><head></head><body></body></html>"));
  doc->address = zx_utf8(r, "about:blank");
  doc->inherited_base = document_base(r, owner);
  return doc;
}

static void frame_load(ZxRuntime *r, Node *frame, int notify) {
  if (frame->content.type == ZX_USERDATA && unwrap(frame->content)->unloading) {
    return;
  }
  Node *owner = tree_root(frame);
  if (owner->html.type != HTML_DOCUMENT || owner->window.type == ZX_VOID) {
    return;
  }
  const char *srcdoc = attribute(frame, "srcdoc"), *src = attribute(frame, "src");
  DocumentLoad load = begin_document_load();
  Node *child;
  if (srcdoc) {
    child = parse_html_document(r, zx_utf8(r, srcdoc));
    child->address = zx_utf8(r, "about:srcdoc");
  } else if (!src || !*src || !strcmp(src, "about:blank")) {
    /* The initial about:blank document inherits the owner's compatibility
     * mode. It has no doctype of its own. */
    child = blank_document(r, owner);
    child->initial_blank = frame->content.type == ZX_VOID;
    child->inherited_standards = standard_document(owner);
  } else if (!strncasecmp(src, "data:text/html,", 15)) {
    char *body = strdup(src + 15);
    if (!body) {
      zx_error("out of memory");
    }
    size_t length = decode_percent(body);
    load.body_size = length;
    load.received = monotonic_ms();
    ZxValue text = zx_utf8_bytes(r, body, length);
    free(body);
    child = parse_html_document(r, text);
    child->address = zx_utf8(r, src);
    child->opaque_origin = child->isolated = 1;
  } else if (network_address(src)) {
    child = network_document(r, owner, src, 0, &load);
  } else if (!strncmp(src, "blob:", 5)) {
    ZxValue resource = lookup_blob(r, src);
    child = blob_document(r, resource);
    load.body_size = ((BlobData *)zx_userdata_data(resource, &blob_class))->size;
    child->address = zx_utf8(r, src);
  } else {
    ZxValue url = try_url(r, zx_utf8(r, src), document_base(r, owner));
    char *address = url.type == ZX_NULL ? NULL : zx_to_utf8(r, url);
    if (!address || !network_address(address)) {
      free(address);
      zx_error("unsupported frame resource");
    }
    child = network_document(r, owner, address, 0, &load);
    free(address);
  }
  ZxValue previous = frame->content;
  child->frame = frame->self;
  if (srcdoc || !src || !*src || !strcmp(src, "about:blank")) {
    child->inherited_base = document_base(r, owner);
  }
  child->opaque_origin |= isolated_frame(frame);
  child->isolated |= child->opaque_origin;
  if (previous.type == ZX_USERDATA) {
    Node *old = unwrap(previous);
    if (!old->closed && !old->isolated) {
      ZxValue live[] = {child->self, previous, load.readings[0], load.readings[1]};
      ZxRoots roots = {r->roots, live, 4};
      r->roots = &roots;
      ZxValue event = new_event(r, "BeforeUnloadEvent", "beforeunload");
      set_part(r, event, "cancelable", zx_boolean(1));
      old->unloading = 1;
      dispatch_event(r, old->window, event);
      if (frame->content.heap == previous.heap) {
        dispatch_event(r, old->window, new_event(r, "PageSwapEvent", "pageswap"));
      }
      old->unloading = 0;
      if (frame->content.heap == previous.heap) {
        frame_removed(r, frame);
      }
      r->roots = roots.parent;
      if (frame->content.type != ZX_VOID || tree_root(frame) != owner) {
        return;
      }
    }
  }
  frame->content = child->self;
  ZxValue proxy = zx_void();
  if (previous.type == ZX_USERDATA) {
    Node *old = unwrap(previous);
    proxy = old->window;
    old->window = zx_void();
  }
  create_window(r, child, proxy, &load);
  ZxValue keep[] = {child->self, load.readings[0], load.readings[1]};
  ZxRoots roots = {r->roots, keep, 3};
  r->roots = &roots;
  scan_resources(r, child);
  finish_document_load(r, child, &load);
  r->roots = roots.parent;
  if (frame->content.heap != child->self.heap || child->window.type != ZX_USERDATA) {
    return;
  }
  if (!child->isolated) {
    dispatch_event(r, child->window, new_event(r, "PageTransitionEvent", "pageshow"));
    if (frame->content.heap == child->self.heap) {
      dispatch_event(r, child->window, new_event(r, "PageRevealEvent", "pagereveal"));
    }
  }
  if (notify) {
    fire_event(r, frame, "onload", 0, 0);
  }
}

static ZxValue frame_window(ZxRuntime *r, Node *frame) {
  if (tree_root(frame)->html.type != HTML_DOCUMENT) {
    return zx_null();
  }
  if (frame->content.type == ZX_VOID) {
    frame_load(r, frame, 0);
  }
  return frame->content.type == ZX_USERDATA ? unwrap(frame->content)->window
                                            : zx_null();
}

/* Ends CHILD. The events of an isolated document stay QUIET for the page around it. */
static void leave_document(ZxRuntime *r, Node *child, int quiet) {
  int visible = !child->closed && !zx_truth(host_state(r).heap->items[HOST_HIDDEN]);
  ZxValue window = child->window;
  ZxRoots roots = {r->roots, &window, 1};
  r->roots = &roots;
  if (!quiet) {
    dispatch_event(r, window, new_event(r, "PageTransitionEvent", "pagehide"));
  }
  child->closed = 1;
  if (visible && !quiet) {
    ZxValue event = new_event(r, "Event", "visibilitychange");
    set_part(r, event, "bubbles", zx_boolean(1));
    dispatch_event(r, child->self, event);
  }
  if (!quiet) {
    dispatch_event(r, window, new_event(r, "Event", "unload"));
  }
  r->roots = roots.parent;
}

/* The window of the SVG picture that an object or embed element shows. The picture of a
 * data: address has an origin of its own, so the page sees the window and no document.
 */
static void picture_document(ZxRuntime *r, Node *node) {
  const char *source = attribute(node, element_in(node, "embed") ? "src" : "data");
  Node *owner = tree_root(node);
  if (!source || owner->html.type != HTML_DOCUMENT || owner->window.type == ZX_VOID) {
    return;
  }
  ZxValue url = try_url(r, zx_utf8(r, source), document_base(r, owner));
  char *address = url.type == ZX_STRING ? zx_to_utf8(r, url) : strdup("");
  Node *child = NULL;
  int local = 0;
  if (!strncasecmp(address, "data:image/svg+xml", 18)) {
    HttpResponse reply = {0};
    if (http_request(&reply, address, NULL)) {
      child = parse_xml_document(r, reply.body.data ? reply.body.data : "",
                                 reply.body.size, "image/svg+xml");
    }
    http_dispose(&reply);
  } else if (!strncmp(address, "blob:", 5)) {
    ZxValue blob = lookup_blob(r, address);
    if (blob.type != ZX_VOID &&
        zx_same_value(field(r, blob, "type"), zx_utf8(r, "image/svg+xml"))) {
      child = blob_document(r, blob);
      local = 1;
    }
  }
  free(address);
  if (!child) {
    return;
  }
  ZxRoots roots = {r->roots, &child->self, 1};
  r->roots = &roots;
  child->address = url;
  child->frame = node->self;
  child->isolated = child->opaque_origin = !local;
  DocumentLoad load = begin_document_load();
  create_window(r, child, zx_void(), &load);
  node->content = child->self;
  r->roots = roots.parent;
  queue_event(r, node->self, new_event(r, "Event", "load"));
}

static void frame_removed(ZxRuntime *r, Node *node) {
  if (element_in(node, "object embed")) {
    node->content = zx_void();
  }
  if (!element_in(node, "iframe") || node->content.type != ZX_USERDATA) {
    return;
  }
  Node *child = unwrap(node->content);
  node->content = zx_void();
  leave_document(r, child, child->isolated);
}

#include "dom_session.h"

static ZxValue named_frame(ZxRuntime *r, Node *doc, const char *name, double index) {
  int count = 0;
  for (Node *n = first(doc); n; n = following(doc, n)) {
    if (!element_in(n, "iframe frame")) {
      continue;
    }
    const char *target = attribute(n, "name");
    if (index == count || (name && *name && target && !strcmp(name, target))) {
      return frame_window(r, n);
    }
    count++;
  }
  return !name && index < 0 ? zx_number(count) : zx_void();
}

// A popup feature overrides the legacy chrome feature combination. The last
// occurrence of a feature wins. Opener policy flags do not affect chrome.
static int popup_requested(char *features) {
  int popup = -1, any = 0, location = 0, toolbar = 0, menubar = 0, resizable = 1,
      scrollbars = 0, status = 0;
  const char *space = " \t\n\r\f", *separators = " \t\n\r\f,=";
  for (char *p = features; *p;) {
    p += strspn(p, separators);
    if (!*p) {
      break;
    }
    char *key = p;
    p += strcspn(p, separators);
    char *end = p;
    p += strspn(p, space);
    int enabled = 1;
    if (*p == '=') {
      p += strspn(p, "= \t\n\r\f");
      char *value = p;
      p += strcspn(p, separators);
      char stop = *p;
      *p = 0;
      enabled = !*value || !strcasecmp(value, "yes") || !strcasecmp(value, "true") ||
                strtol(value, NULL, 10) != 0;
      *p = stop;
    }
    char stop = *end;
    *end = 0;
    if (strcasecmp(key, "noopener") && strcasecmp(key, "noreferrer")) {
      any = 1;
      if (!strcasecmp(key, "popup")) {
        popup = enabled;
      } else if (!strcasecmp(key, "location")) {
        location = enabled;
      } else if (!strcasecmp(key, "toolbar")) {
        toolbar = enabled;
      } else if (!strcasecmp(key, "menubar")) {
        menubar = enabled;
      } else if (!strcasecmp(key, "resizable")) {
        resizable = enabled;
      } else if (!strcasecmp(key, "scrollbars")) {
        scrollbars = enabled;
      } else if (!strcasecmp(key, "status")) {
        status = enabled;
      }
    }
    *end = stop;
  }
  return popup >= 0 ? popup
                    : any && ((!location && !toolbar) || !menubar || !resizable ||
                              !scrollbars || !status);
}

static ZxValue window_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  char op[64];
  member_name(fn.heap->items[1], op);
  if (!strcmp(op, "stop")) {
    /* Commit input already consumed by document.write, then stop accepting
     * further parser input. Discarding the buffer loses the visible tree. */
    if (doc->stream.type == ZX_STRING) {
      document_stream(r, doc, "stop", NULL, 0);
    }
    return zx_void();
  }
  if (token_in("alert confirm prompt", op)) {
    if (doc->frame.type == ZX_USERDATA) {
      const char *tokens = attribute(unwrap(doc->frame), "sandbox");
      if (tokens && !token_in(tokens, "allow-modals")) {
        return !strcmp(op, "confirm")  ? zx_boolean(0)
               : !strcmp(op, "prompt") ? zx_null()
                                       : zx_void();
      }
    }
    zx_error("no dialog host available");
  }
  if (count && args[0].type == ZX_STRING && zx_truth(args[0])) {
    char *url = zx_to_utf8(r, args[0]);
    DocumentLoad load = begin_document_load();
    Node *popup = !strcasecmp(url, "about:blank")
                      ? blank_document(r, doc)
                      : network_document(r, doc, url, 1, &load);
    free(url);
    if (count >= 3 && args[2].type != ZX_VOID) {
      char *features = zx_to_utf8(r, args[2]);
      popup->is_popup = popup_requested(features);
      free(features);
    }
    session_begin(r, popup);
    create_window(r, popup, zx_void(), &load);
    ZxValue fields = popup->window.heap->items[0].heap->items[1];
    if (!popup->separate_group) {
      put(r, fields, "opener", doc->window);
      push(r, host_state(r).heap->items[HOST_POPUPS], popup->window);
    } else {
      /* The caller's proxy is severed by the browsing context group switch. */
      popup->closed = 1;
    }
    ZxValue keep[] = {popup->self, load.readings[0], load.readings[1]};
    ZxRoots root = {r->roots, keep, 3};
    r->roots = &root;
    scan_resources(r, popup);
    finish_document_load(r, popup, &load);
    r->roots = root.parent;
    return popup->window;
  }
  if (count < 2 || zx_truth(args[0])) {
    zx_error("opening a new browsing context is unsupported");
  }
  char *name = zx_to_utf8(r, args[1]);
  ZxValue result = !strcasecmp(name, "_self")     ? doc->window
                   : !strcasecmp(name, "_top")    ? field(r, doc->window, "top")
                   : !strcasecmp(name, "_parent") ? field(r, doc->window, "parent")
                                                  : named_frame(r, doc, name, -1);
  free(name);
  if (result.type == ZX_VOID) {
    zx_error("unknown browsing context");
  }
  return result;
}
