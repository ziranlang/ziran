/* The members of a window that it makes when a program first asks for them: the names
 * of the language itself, and what a browser says about its screen. */

static const char window_values[] =
    "clientInformation devicePixelRatio external name offscreenBuffering outerHeight "
    "outerWidth pageXOffset screen screenLeft screenTop screenX screenY scrollX status "
    "visualViewport";
static const char window_functions[] =
    "alert blur cancelIdleCallback captureEvents close focus moveBy moveTo prompt "
    "releaseEvents reportError requestIdleCallback resizeBy resizeTo scroll scrollBy "
    "scrollTo";

static int late_member(const char *name) {
  return !strcmp(name, "crypto") || token_in(language_names, name) ||
         token_in(window_values, name) || token_in(window_functions, name);
}

static ZxValue scroll_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  Node *doc = unwrap(fn.heap->items[0]);
  doc->scroll_pending = 0;
  fire_event(r, doc, "onscroll", 0, 0);
  return zx_void();
}

/* Shows the page from TOP on, as far as it goes. */
static void scroll_page(ZxRuntime *r, Node *doc, double top) {
  GeometryQuery query = {0};
  double end = document_geometry(r, doc, &query) - viewport_size(r, doc, 0),
         y = fmin(fmax(0, end), fmax(0, top));
  if (y != doc->scroll_y) {
    doc->scroll_y = y;
    if (doc->scroll_pending) {
      return;
    }
    doc->scroll_pending = 1;
    document_task(r, doc->self, zx_native_closure(r, scroll_event, &doc->self, 1),
                  zx_array(r, NULL, 0), 1000.0 / 60, 0, 1);
  }
}

static double finite_number(ZxRuntime *r, ZxValue value) {
  double number = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1).number;
  return isfinite(number) ? number : 0;
}

/* scrollTo(x, y), scrollTo({ top }) and scrollBy */
static void scroll_window(ZxRuntime *r, Node *doc, int adds, const ZxValue *args,
                          size_t count) {
  ZxValue top = count > 1                                 ? args[1]
                : count == 1 && args[0].type == ZX_OBJECT ? field(r, args[0], "top")
                                                          : zx_void();
  if (count == 1 && args[0].type != ZX_OBJECT && args[0].type != ZX_VOID &&
      args[0].type != ZX_NULL) {
    failed(r, "TypeError", "Window", adds ? "scrollBy" : "scrollTo",
           "The provided value is not of type 'ScrollToOptions'.");
  }
  if (top.type != ZX_VOID) {
    scroll_page(r, doc, finite_number(r, top) + (adds ? doc->scroll_y : 0));
  }
}

/* deadline.timeRemaining() */
static ZxValue idle_time(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return zx_number(fmax(0, fn.heap->items[0].number + 50 - monotonic_ms()));
}

static ZxValue idle_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue deadline = zx_object(r, NULL, NULL, 0), start = zx_number(monotonic_ms());
  put(r, deadline, "didTimeout", zx_boolean(0));
  put(r, deadline, "timeRemaining", zx_native_closure(r, idle_time, &start, 1));
  return zx_call(r, fn.heap->items[0], &deadline, 1);
}

/* The functions of window_functions. FN holds the document and the name. */
static ZxValue window_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  char name[64];
  member_name(fn.heap->items[1], name);
  if (token_in("scroll scrollTo scrollBy", name)) {
    scroll_window(r, doc, !strcmp(name, "scrollBy"), args, count);
  } else if (!strcmp(name, "requestIdleCallback")) {
    if (!count || args[0].type != ZX_FUNCTION) {
      failed(r, "TypeError", "Window", name,
             count ? "parameter 1 is not of type 'Function'."
                   : "1 argument required, but only 0 present.");
    }
    return document_task(r, doc->self, zx_native_closure(r, idle_call, args, 1),
                         zx_array(r, NULL, 0), 1, 0, 0);
  } else if (!strcmp(name, "cancelIdleCallback")) {
    zx_call(r, field(r, doc->window, "clearTimeout"), args, count);
  } else if (!strcmp(name, "reportError")) {
    need_arguments(r, "Window", name, count, 1);
    script_error(r, doc, args[0]);
  } else if (!strcmp(name, "close") &&
             field(r, doc->window, "opener").type != ZX_NULL) {
    doc->closed = 1;
  }
  return zx_void(); /* A host without windows of its own moves and focuses none. */
}

/* crypto.getRandomValues(view) and crypto.randomUUID() */
static ZxValue random_values(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  static const char *const type = "Crypto", *const method = "getRandomValues";
  (void)fn;
  need_arguments(r, type, method, count, 1);
  int kind = 0;
  size_t length = 0;
  void *bytes = (void *)zx_numeric_elements(args[0], &kind, &length);
  if (!bytes && !kind) {
    failed(r, "TypeError", type, method,
           "parameter 1 is not of type 'ArrayBufferView'.");
  }
  if (kind == ZX_TA_F16 || kind == ZX_TA_F32 || kind == ZX_TA_F64) {
    char why[128];
    snprintf(why, sizeof why,
             "The provided ArrayBufferView is of type '%s', which is not an integer "
             "array type.",
             kind == ZX_TA_F16   ? "Float16"
             : kind == ZX_TA_F32 ? "Float32"
                                 : "Float64");
    failed(r, "TypeMismatchError", type, method, why);
  }
  length *= zx_typed_bytes(kind);
  if (length > 65536) {
    char why[128];
    snprintf(why, sizeof why,
             "The ArrayBufferView's byte length (%zu) exceeds the number of bytes of "
             "entropy available via this API (65536).",
             length);
    failed(r, "QuotaExceededError", type, method, why);
  }
  random_bytes(bytes, length);
  return args[0];
}

static ZxValue random_uuid(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  char id[37];
  random_id(id);
  return zx_utf8(r, id);
}

static ZxValue window_crypto(ZxRuntime *r) {
  ZxValue made = zx_object(r, NULL, NULL, 0);
  define_hidden(r, made, "getRandomValues",
                zx_native_closure(r, random_values, NULL, 0), 1);
  define_hidden(r, made, "randomUUID", zx_native_closure(r, random_uuid, NULL, 0), 1);
  return made;
}

/* A value of window_values. The numbers can change, so nobody keeps them. */
static ZxValue window_value(ZxRuntime *r, Node *doc, const char *name) {
  double width = viewport_size(r, doc, 1), height = viewport_size(r, doc, 0);
  if (!strcmp(name, "devicePixelRatio")) {
    return zx_number(1);
  }
  if (token_in("outerWidth outerHeight", name)) {
    return zx_number(!strcmp(name, "outerWidth") ? width : height);
  }
  if (!strcmp(name, "clientInformation")) {
    return field(r, doc->window, "navigator");
  }
  if (!strcmp(name, "offscreenBuffering")) {
    return zx_boolean(1);
  }
  if (token_in("name status", name)) {
    const char *own = doc->frame.type == ZX_USERDATA && !strcmp(name, "name")
                          ? attribute(unwrap(doc->frame), "name")
                          : NULL;
    return zx_utf8(r, own ? own : "");
  }
  int screen = !strcmp(name, "screen");
  if (!screen && strcmp(name, "visualViewport")) {
    return !strcmp(name, "external") ? zx_object(r, NULL, NULL, 0) : zx_number(0);
  }
  ZxValue made = zx_object(r, NULL, NULL, 0);
  put(r, made, "width", zx_number(width));
  put(r, made, "height", zx_number(height));
  if (screen) {
    put(r, made, "availWidth", zx_number(width));
    put(r, made, "availHeight", zx_number(height));
    put(r, made, "availLeft", zx_number(0));
    put(r, made, "availTop", zx_number(0));
    put(r, made, "colorDepth", zx_number(24));
    put(r, made, "pixelDepth", zx_number(24));
    put(r, made, "isExtended", zx_boolean(0));
  } else {
    put(r, made, "scale", zx_number(1));
    put(r, made, "offsetLeft", zx_number(0));
    put(r, made, "offsetTop", zx_number(0));
    put(r, made, "pageLeft", zx_number(0));
    put(r, made, "pageTop", zx_number(doc->scroll_y));
  }
  return made;
}

/* The member NAME of the window of DOC that nobody has asked for or written before. */
static ZxValue make_member(ZxRuntime *r, Node *doc, ZxValue accessor, ZxValue key,
                           const char *name) {
  ZxValue result;
  if (token_in(window_values, name)) {
    return window_value(r, doc, name);
  }
  if (token_in(window_functions, name)) {
    ZxValue pair[] = {doc->self, key};
    result = zx_native_closure(
        r, token_in("alert prompt", name) ? window_action : window_function, pair, 2);
  } else if (!strcmp(name, "crypto")) {
    result = window_crypto(r);
  } else if (token_in(language_names, name)) {
    result = language_value(r, doc->self, key);
  } else {
    return zx_void();
  }
  int constant = token_in("Infinity NaN undefined", name);
  zx_set(r, accessor.heap->items[2], key,
         zx_number(constant ? 0 : PROPERTY_WRITE | PROPERTY_CONFIG));
  zx_set(r, accessor.heap->items[1], key, result);
  return result;
}
