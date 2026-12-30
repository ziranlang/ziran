/* Display metrics belong to the document that created the interface, even
 * when a getter is borrowed from another frame. Screen dimensions follow the
 * outer page, while VisualViewport uses the individual frame's CSS viewport. */
enum { DISPLAY_BAR, DISPLAY_SCREEN, DISPLAY_ORIENTATION, DISPLAY_VIEW };

enum { DISPLAY_KIND, DISPLAY_DOCUMENT, DISPLAY_CHILD, DISPLAY_HANDLER, DISPLAY_SCROLL };

static const char *const display_types[] = {"BarProp", "Screen", "ScreenOrientation",
                                            "VisualViewport"};

typedef struct {
  int kind;
  const char *name;
} DisplayMember;

static const DisplayMember display_members[] = {
    {DISPLAY_BAR, "visible"},        {DISPLAY_SCREEN, "width"},
    {DISPLAY_SCREEN, "height"},      {DISPLAY_SCREEN, "availWidth"},
    {DISPLAY_SCREEN, "availHeight"}, {DISPLAY_SCREEN, "availLeft"},
    {DISPLAY_SCREEN, "availTop"},    {DISPLAY_SCREEN, "colorDepth"},
    {DISPLAY_SCREEN, "pixelDepth"},  {DISPLAY_SCREEN, "isExtended"},
    {DISPLAY_SCREEN, "orientation"}, {DISPLAY_ORIENTATION, "type"},
    {DISPLAY_ORIENTATION, "angle"},  {DISPLAY_ORIENTATION, "onchange"},
    {DISPLAY_VIEW, "width"},         {DISPLAY_VIEW, "height"},
    {DISPLAY_VIEW, "scale"},         {DISPLAY_VIEW, "offsetLeft"},
    {DISPLAY_VIEW, "offsetTop"},     {DISPLAY_VIEW, "pageLeft"},
    {DISPLAY_VIEW, "pageTop"},       {DISPLAY_VIEW, "onresize"},
    {DISPLAY_VIEW, "onscroll"}};

static Node *display_root(Node *doc) {
  while (doc->frame.type == ZX_USERDATA) {
    Node *outer = tree_root(unwrap(doc->frame));
    if (outer->html.type != HTML_DOCUMENT || outer == doc) {
      break;
    }
    doc = outer;
  }
  return doc;
}

/* Observe the display from its owner realm. An iframe has its own visual
 * viewport but shares the top-level screen with all its siblings. */
static void watch_display(ZxRuntime *r, ZxValue target, ZxValue registry,
                          ZxValue type) {
  ZxValue key[] = {registry, host_state(r).heap->items[HOST_DISPLAY_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), key, 2);
  if (state.type != ZX_ARRAY) {
    return;
  }
  ZxValue *s = state.heap->items;
  int orientation = s[DISPLAY_KIND].number == DISPLAY_ORIENTATION;
  if ((!orientation && s[DISPLAY_KIND].number != DISPLAY_VIEW) ||
      !zx_same_value(type, zx_utf8(r, orientation ? "change" : "resize"))) {
    return;
  }
  Node *doc = unwrap(s[DISPLAY_DOCUMENT]);
  ZxValue view = watch_viewport(r, orientation ? display_root(doc) : doc, zx_void());
  ZxValue displays = view.heap->items[VIEW_DISPLAYS];
  for (size_t i = 0; i < displays.heap->length; i++) {
    if (displays.heap->items[i].heap->items[WATCH_TARGET].heap == target.heap) {
      return;
    }
  }
  ZxValue slots[] = {doc->self, target, listener_list(r, registry, type, 1),
                     zx_boolean(orientation)};
  push(r, displays, zx_array(r, slots, 4));
}

static ZxValue display_read(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  DisplayMember member = display_members[abs(op)];
  const char *name = member.name;
  ZxValue target = args[1].heap->items[0];
  ZxValue registry = member.kind == DISPLAY_BAR ? target : hidden_state(r, target);
  ZxValue state = webidl_state(r, registry, HOST_DISPLAY_KEY);
  ZxValue *s = state.heap->items;
  if (s[DISPLAY_KIND].number != member.kind) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  Node *doc = unwrap(s[DISPLAY_DOCUMENT]);
  if (!strncmp(name, "on", 2)) {
    int slot = !strcmp(name, "onscroll") ? DISPLAY_SCROLL : DISPLAY_HANDLER;
    if (op < 0) {
      ZxValue value =
          args[1].heap->length > 1 ? handler_value(args[1].heap->items[1]) : zx_null();
      s[slot] = value;
      place_handler(r, registry, zx_utf8(r, name + 2), value.type != ZX_NULL, 0);
      if (value.type == ZX_FUNCTION && strcmp(name, "onscroll")) {
        watch_display(r, target, registry, zx_utf8(r, name + 2));
      }
      return zx_void();
    }
    return s[slot];
  }
  if (member.kind == DISPLAY_BAR) {
    // HTML exposes the top-level popup flag, independent of physical chrome.
    return zx_boolean(!display_root(doc)->is_popup);
  }
  if (!strcmp(name, "isExtended")) {
    return zx_boolean(0);
  }
  if (!strcmp(name, "orientation")) {
    return s[DISPLAY_CHILD];
  }
  if (!strcmp(name, "pageTop")) {
    return zx_number(doc->scroll_y);
  }
  if (!strcmp(name, "scale")) {
    return zx_number(1);
  }
  if (token_in("colorDepth pixelDepth", name)) {
    return zx_number(24);
  }
  if (member.kind != DISPLAY_VIEW) {
    doc = display_root(doc);
  }
  if (!strcmp(name, "type")) {
    return zx_utf8(r, viewport_size(r, doc, 1) >= viewport_size(r, doc, 0)
                          ? "landscape-primary"
                          : "portrait-primary");
  }
  if (token_in("width availWidth height availHeight", name)) {
    return zx_number(viewport_size(r, doc, token_in("width availWidth", name)));
  }
  /* Unrotated display, no pinch zoom or independent viewport panning. */
  return zx_number(0);
}

static ZxValue display_object(ZxRuntime *r, Node *doc, ZxValue proto, int kind,
                              ZxValue child) {
  ZxValue slots[] = {zx_number(kind), doc->self, child, zx_null(), zx_null()};
  ZxValue state = zx_array(r, slots, 5);
  if (kind == DISPLAY_BAR) {
    return webidl_instance(r, HOST_DISPLAY_KEY, display_types[kind], state, proto);
  }
  ZxValue registry = own_fields(r);
  ZxValue args[] = {registry, host_state(r).heap->items[HOST_DISPLAY_KEY],
                    zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 4);
  return with_state(r, display_types[kind], registry, proto);
}

// The obsolete search-provider operations are specified to do nothing.
static ZxValue external_search(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  webidl_state(r, args[1].heap->items[0], HOST_EXTERNAL_KEY);
  return zx_void();
}

/* screen.orientation.lock() and unlock(). A desktop window cannot turn its screen. */
static ZxValue turn_screen(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  ZxValue state =
      webidl_state(r, hidden_state(r, args[1].heap->items[0]), HOST_DISPLAY_KEY);
  if (!zx_truth(args[0])) {
    return zx_void();
  }
  Node *doc = unwrap(state.heap->items[DISPLAY_DOCUMENT]);
  const char *sandbox =
      doc->frame.type == ZX_USERDATA ? attribute(unwrap(doc->frame), "sandbox") : NULL;
  int refused = sandbox && !token_in(sandbox, "allow-orientation-lock");
  return zx_promise_reject(
      r, zx_promise_new(r),
      dom_error(r, refused ? "SecurityError" : "NotSupportedError",
                refused
                    ? "The window is in a sandbox without orientation locks"
                    : "screen.orientation.lock() is not available on this device."));
}

static void display_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  ZxValue external = webidl_interface(r, fields, "External");
  const char *methods[] = {"AddSearchProvider", "IsSearchProviderInstalled"};
  for (int i = 0; i < 2; i++) {
    put(r, external, methods[i],
        receiver_function(r, external_search, zx_void(), methods[i], 0));
  }
  put(r, fields, "external",
      webidl_instance(r, HOST_EXTERNAL_KEY, "External", doc->self, external));
  ZxValue protos[4];
  for (size_t i = 0; i < sizeof display_types / sizeof *display_types; i++) {
    protos[i] = webidl_interface(r, fields, display_types[i]);
  }
  for (size_t i = 0; i < sizeof display_members / sizeof *display_members; i++) {
    DisplayMember member = display_members[i];
    ZxValue proto = protos[member.kind];
    if (strncmp(member.name, "on", 2)) {
      webidl_getter(r, proto, member.name, display_read, (int)i);
      continue;
    }
    ZxValue desc = own_fields(r);
    char get[32], set[32];
    snprintf(get, sizeof get, "get %s", member.name);
    snprintf(set, sizeof set, "set %s", member.name);
    put(r, desc, "get", receiver_function(r, display_read, zx_number(i), get, 0));
    put(r, desc, "set", receiver_function(r, display_read, zx_number(-(int)i), set, 1));
    put(r, desc, "enumerable", zx_boolean(1));
    put(r, desc, "configurable", zx_boolean(1));
    define_with(r, proto, zx_utf8(r, member.name), desc);
  }
  put(r, protos[DISPLAY_ORIENTATION], "lock",
      receiver_function(r, turn_screen, zx_boolean(1), "lock", 1));
  put(r, protos[DISPLAY_ORIENTATION], "unlock",
      receiver_function(r, turn_screen, zx_boolean(0), "unlock", 0));
  const char *bars[] = {"locationbar", "menubar",   "personalbar",
                        "scrollbars",  "statusbar", "toolbar"};
  for (size_t i = 0; i < sizeof bars / sizeof *bars; i++) {
    put(r, fields, bars[i],
        display_object(r, doc, protos[DISPLAY_BAR], DISPLAY_BAR, zx_void()));
  }
  ZxValue orientation = display_object(r, doc, protos[DISPLAY_ORIENTATION],
                                       DISPLAY_ORIENTATION, zx_void());
  put(r, fields, "screen",
      display_object(r, doc, protos[DISPLAY_SCREEN], DISPLAY_SCREEN, orientation));
  put(r, fields, "visualViewport",
      display_object(r, doc, protos[DISPLAY_VIEW], DISPLAY_VIEW, zx_void()));
}
