/* Permissions Policy applies to a browsing context and is inherited through
 * container policies. It is independent of user permission and hardware. */
static const char *const policy_features[] = {"accelerometer",
                                              "autoplay",
                                              "camera",
                                              "clipboard-read",
                                              "clipboard-write",
                                              "display-capture",
                                              "encrypted-media",
                                              "fullscreen",
                                              "geolocation",
                                              "gyroscope",
                                              "magnetometer",
                                              "microphone",
                                              "midi",
                                              "payment",
                                              "picture-in-picture",
                                              "publickey-credentials-get",
                                              "screen-wake-lock",
                                              "usb",
                                              "web-share",
                                              "xr-spatial-tracking"};

static int policy_enabled(ZxRuntime *r, Node *doc, const char *feature,
                          const char *origin) {
  int known = 0;
  for (size_t i = 0; i < sizeof policy_features / sizeof *policy_features; i++) {
    if (!strcmp(feature, policy_features[i])) {
      known = 1;
      break;
    }
  }
  if (!known || doc->window.type == ZX_VOID || doc->closed) {
    return 0;
  }
  int wildcard = !strcmp(feature, "picture-in-picture");
  if (origin && !wildcard) {
    char *local = zx_to_utf8(r, url_part(r, document_url(r, doc), "origin"));
    int same = !strcmp(local, origin);
    free(local);
    if (!same) {
      return 0;
    }
  }
  while (doc->frame.type == ZX_USERDATA) {
    Node *frame = unwrap(doc->frame);
    int allowed =
        wildcard || !doc->isolated ||
        (!strcmp(feature, "fullscreen") && attribute(frame, "allowfullscreen"));
    const char *rules = attribute(frame, "allow");
    while (rules && *rules) {
      rules += strspn(rules, " \t\r\n;");
      size_t n = strcspn(rules, ";");
      size_t key = strcspn(rules, "; \t\r\n");
      if (strlen(feature) == key && !strncmp(rules, feature, key)) {
        char *list = strndup(rules + key, n - key);
        if (!list) {
          zx_error("out of memory");
        }
        char *child_origin = zx_to_utf8(r, url_part(r, document_url(r, doc), "origin"));
        allowed =
            !token_in(list, "'none'") &&
            (strspn(list, " \t\r\n") == strlen(list) || token_in(list, "*") ||
             token_in(list, "'src'") || (!doc->isolated && token_in(list, "'self'")) ||
             (!doc->opaque_origin && token_in(list, child_origin)));
        free(list);
        free(child_origin);
        break;
      }
      rules += n;
    }
    if (!allowed) {
      return 0;
    }
    doc = tree_root(frame);
    if (doc->html.type != HTML_DOCUMENT) {
      return 0;
    }
  }
  return 1;
}

static ZxValue policy_query(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  int op = (int)fn.heap->items[1].number;
  if (op == 0) {
    if (!count) {
      dom_exception(r, "TypeError", "feature name required");
    }
    char *key = zx_to_utf8(r, zx_text(r, args[0]));
    char *origin = count > 1 && args[1].type != ZX_VOID
                       ? zx_to_utf8(r, zx_text(r, args[1]))
                       : NULL;
    int allowed = policy_enabled(r, doc, key, origin);
    free(key);
    free(origin);
    return zx_boolean(allowed);
  }
  ZxValue result = zx_array(r, NULL, 0);
  for (size_t i = 0; i < sizeof policy_features / sizeof *policy_features; i++) {
    if (op == 1 || policy_enabled(r, doc, policy_features[i], NULL)) {
      push(r, result, zx_utf8(r, policy_features[i]));
    }
  }
  return result;
}

static ZxValue feature_policy(ZxRuntime *r, Node *doc) {
  if (doc->policy.type == ZX_VOID) {
    doc->policy = zx_object(r, NULL, NULL, 0);
    const char *methods[] = {"allowsFeature", "features", "allowedFeatures"};
    for (int i = 0; i < 3; i++) {
      ZxValue captures[] = {doc->self, zx_number(i)};
      put(r, doc->policy, methods[i], zx_native_closure(r, policy_query, captures, 2));
    }
  }
  return doc->policy;
}

/* This host has no secondary presentation surface. Validate the document
 * and video before reporting the missing host capability. */
static ZxValue picture_in_picture_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                         size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  ZxValue promise = zx_promise_new(r);
  if (node->html.type == HTML_DOCUMENT) {
    return zx_promise_reject(
        r, promise,
        dom_error(r, "InvalidStateError", "No video is in picture-in-picture mode"));
  }
  ZxValue owner = tree_document(node);
  Node *doc = unwrap(owner.type == ZX_USERDATA ? owner : host_state(r).heap->items[0]);
  if (doc->closed || doc->window.type == ZX_VOID) {
    return zx_promise_reject(
        r, promise, dom_error(r, "InvalidStateError", "The document is not active"));
  }
  if (!policy_enabled(r, doc, "picture-in-picture", NULL)) {
    return zx_promise_reject(
        r, promise,
        dom_error(r, "SecurityError", "Picture-in-picture is disallowed by policy"));
  }
  if (node->media.type == ZX_VOID || field(r, node->media, "readyState").number == 0 ||
      attribute(node, "disablepictureinpicture")) {
    return zx_promise_reject(
        r, promise,
        dom_error(r, "InvalidStateError",
                  "The video cannot enter picture-in-picture mode"));
  }
  return zx_promise_reject(
      r, promise,
      dom_error(r, "NotSupportedError", "No picture-in-picture surface is available"));
}

static ZxValue pointer_lock_error(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)args;
  (void)count;
  fire_event(r, unwrap(fn.heap->items[0]), "onpointerlockerror", 1, 0);
  return zx_void();
}

/* No input provider currently offers exclusive pointer capture. Validate the
 * request before reporting that limitation, and queue the event after rejection. */
static ZxValue request_pointer_lock(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  (void)fn;
  (void)count;
  Node *target = zx_userdata_data(args[1].heap->items[0], &node_class);
  if (!target || target->html.type != HTML_ELEMENT) {
    return zx_promise_reject(r, zx_promise_new(r),
                             dom_error(r, "TypeError", "Illegal invocation"));
  }
  ZxValue options = args[1].heap->length > 1 ? args[1].heap->items[1] : zx_void();
  if (options.type != ZX_VOID && options.type != ZX_NULL) {
    if (!webidl_object(options)) {
      return zx_promise_reject(
          r, zx_promise_new(r),
          dom_error(r, "TypeError", "Expected PointerLockOptions"));
    }
    (void)field(r, options, "unadjustedMovement");
  }
  Node *doc = zx_userdata_data(tree_document(target), &node_class);
  const char *error = "NotSupportedError", *reason = "Pointer capture is unavailable";
  const char *sandbox = doc && doc->frame.type == ZX_USERDATA
                            ? attribute(unwrap(doc->frame), "sandbox")
                            : NULL;
  if (!doc || !custom_is_connected(target) || doc->closed ||
      doc->window.type == ZX_VOID) {
    error = "WrongDocumentError";
    reason = "Pointer lock requires an element in an active document";
  } else if (sandbox && !token_in(sandbox, "allow-pointer-lock")) {
    error = "SecurityError";
    reason = "Pointer lock is disallowed by the sandbox";
  } else if (!doc->transient_activation) {
    error = "NotAllowedError";
    reason = "Pointer lock requires transient user activation";
  }
  if (doc && !doc->closed && doc->window.type != ZX_VOID) {
    document_task(r, doc->self, zx_native_closure(r, pointer_lock_error, &doc->self, 1),
                  zx_array(r, NULL, 0), 0, 0, 0);
  }
  return zx_promise_reject(r, zx_promise_new(r), dom_error(r, error, reason));
}

static ZxValue fullscreen_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  Node *target = unwrap(fn.heap->items[0]);
  Node *owner = unwrap(fn.heap->items[1]);
  fire_event(r, tree_root(target) == owner ? target : owner,
             zx_truth(fn.heap->items[2]) ? "onfullscreenchange" : "onfullscreenerror",
             1, 0);
  return zx_void();
}

static int fullscreen_enabled(ZxRuntime *r, Node *doc) {
  return doc->html.type == HTML_DOCUMENT &&
         policy_enabled(r, doc, "fullscreen", NULL) && r->viewport;
}

static ZxValue fullscreen_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  Node *node = unwrap(fn.heap->items[0]);
  int exit = node->html.type == HTML_DOCUMENT;
  /* Convert the options before checking connectivity: a dictionary getter
   * may move the target into a different document. */
  if (!exit && count && args[0].type != ZX_VOID && args[0].type != ZX_NULL) {
    if (!webidl_object(args[0])) {
      return zx_promise_reject(r, zx_promise_new(r),
                               dom_error(r, "TypeError", "Expected FullscreenOptions"));
    }
    ZxValue ui = field(r, args[0], "navigationUI");
    if (ui.type != ZX_VOID) {
      ZxValue value = exception_text(r, ui);
      if (!zx_same_value(value, zx_utf8(r, "auto")) &&
          !zx_same_value(value, zx_utf8(r, "hide")) &&
          !zx_same_value(value, zx_utf8(r, "show"))) {
        return zx_promise_reject(r, zx_promise_new(r),
                                 dom_error(r, "TypeError", "Invalid navigationUI"));
      }
    }
  }
  Node *doc = tree_root(node);
  ZxValue promise = zx_promise_new(r);
  const char *reason = NULL;
  if (doc->html.type != HTML_DOCUMENT || doc->closed || doc->window.type == ZX_VOID) {
    reason = "document is not active";
  } else if (exit) {
    if (doc->fullscreen.type != ZX_USERDATA) {
      reason = "document is not fullscreen";
    } else {
      node = unwrap(doc->fullscreen);
      doc->fullscreen = zx_void();
    }
  } else if (node->popover_open || element_in(node, "dialog") ||
             !policy_enabled(r, doc, "fullscreen", NULL)) {
    reason = "element cannot enter fullscreen";
    if (!policy_enabled(r, doc, "fullscreen", NULL)) {
      ZxValue feature = zx_utf8(r, "fullscreen");
      zx_call(r, library_value(r, doc, "_refused"), &feature, 1);
    }
  } else {
    if (!doc->transient_activation) {
      reason = "fullscreen requires transient user activation";
    } else if (!fullscreen_enabled(r, doc)) {
      reason = "no presentation viewport";
    } else {
      doc->transient_activation = 0;
      ZxRoots roots = {r->roots, &promise, 1};
      r->roots = &roots;
      dismiss_popovers(r, doc, node, NULL, 1);
      r->roots = roots.parent;
      doc->fullscreen = node->self;
    }
  }
  if (doc->html.type == HTML_DOCUMENT && doc->window.type != ZX_VOID &&
      (!exit || !reason)) {
    ZxValue captures[] = {node->self, doc->self, zx_boolean(!reason)};
    document_task(r, doc->self, zx_native_closure(r, fullscreen_event, captures, 3),
                  zx_array(r, NULL, 0), 0, 0, 0);
  }
  if (reason) {
    return zx_promise_reject(r, promise, dom_error(r, "TypeError", reason));
  }
  return zx_promise_resolve(r, promise, zx_void());
}

/* A display-independent window can run the print lifecycle but has no
 * printer UI. Sandbox restrictions apply before either event fires. */
static void print_event(ZxRuntime *r, Node *doc, const char *type) {
  dispatch_event(r, doc->window, new_event(r, "Event", type));
}

static ZxValue print_lifecycle(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  print_event(r, doc, "beforeprint");
  print_event(r, doc, "afterprint");
  return zx_void();
}

static ZxValue print_window(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  if (doc->closed || doc->printing) {
    return zx_void();
  }
  if (doc->frame.type == ZX_USERDATA) {
    const char *sandbox = attribute(unwrap(doc->frame), "sandbox");
    if (sandbox && !token_in(sandbox, "allow-modals")) {
      return zx_void();
    }
  }
  if (doc->stream.type == ZX_STRING) {
    doc->print_pending = 1;
    return zx_void();
  }
  doc->printing = 1;
  ZxValue result;
  int ok = zx_protected_call(r, zx_native_closure(r, print_lifecycle, &doc->self, 1),
                             NULL, 0, &result);
  doc->printing = 0;
  if (!ok) {
    zx_throw(r, result);
  }
  return zx_void();
}

static void window_events(ZxRuntime *r, Node *doc, ZxValue fields) {
  doc->window_listeners = zx_object(r, NULL, NULL, 0);
  own_listener_methods(r, doc->window, fields);
  put(r, fields, "print", zx_native_closure(r, print_window, &doc->self, 1));
}
