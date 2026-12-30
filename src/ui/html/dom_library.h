/* Web features that are written in JavaScript, in src/ui/html/library. The build
 * compiles them with Ziran and puts their images here. A window runs one when its page
 * first asks for one of the names that the script returns. A name with _ at its start
 * is for this engine only. */
#include "web-library.inc"

/* What the scripts ask from the engine. The first argument says what. */
static ZxValue library_host(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  char action[32];
  member_name(args[0], action);
  if (!strcmp(action, "task")) {
    return queue_task(r, args[1], zx_array(r, NULL, 0), 0, 0, 0);
  }
  if (!strcmp(action, "layout")) { /* Calls the function when the layout may differ. */
    ZxValue *watch = &host_state(r).heap->items[HOST_LAYOUT],
            page = active_page(r)->self;
    if (watch->type != ZX_ARRAY) {
      ZxValue due = zx_void();
      *watch = zx_array(r, &due, 1);
    }
    size_t i = 1;
    while (i < watch->heap->length &&
           watch->heap->items[i].heap->items[0].heap != page.heap) {
      i++;
    }
    if (i == watch->heap->length) {
      ZxValue pair[] = {page, args[1]};
      push(r, *watch, zx_array(r, pair, 2));
    }
    layout_touched(r);
    return zx_void();
  }
  if (!strcmp(action, "cookies")) {
    ZxValue jar = cookie_jar(r, active_page(r));
    return zx_array(r, jar.heap->items, jar.heap->length);
  }
  if (!strcmp(action, "keep cookie")) { /* name, value, path, expires, sameSite, … */
    ZxValue record[] = {args[1],       args[2], args[3], args[4],
                        zx_boolean(1), args[5], args[6]};
    Node *doc = active_page(r);
    keep_cookie(r, doc, cookie_jar(r, doc), record);
    return zx_void();
  }
  if (!strcmp(action, "watch cookies")) {
    put(r, active_page(r)->self, "[[cookies]]", args[1]);
    return zx_void();
  }
  if (!strcmp(action, "opaque")) { /* Whether the page may not keep data. */
    return zx_boolean(active_page(r)->opaque_origin);
  }
  if (!strcmp(action, "dispatch")) {
    event_state(r, args[2]).heap->items[EVENT_TRUSTED] = zx_boolean(1);
    return zx_boolean(dispatch_along(r, args[1], args[2], args[3]));
  }
  return !strcmp(action, "compressor") ? new_compressor(r, args + 1)
                                       : run_compressor(r, args + 1);
}

/* The names that scripts gave to the engine for DOC, or void. */
static ZxValue library_values(ZxRuntime *r, Node *doc) {
  return field(r, doc->self, "[[libraries]]");
}

static int library_runs(ZxRuntime *r, Node *doc) {
  return library_values(r, doc).type != ZX_VOID;
}

/* Runs the script that returns NAME. FIELDS and FLAGS are those of the window. */
static int run_library(ZxRuntime *r, Node *doc, ZxValue fields, ZxValue flags,
                       const char *name) {
  size_t i = 0, count = sizeof web_libraries / sizeof *web_libraries;
  while (i < count && !token_in(web_libraries[i].names, name)) {
    i++;
  }
  if (i == count) {
    return 0;
  }
  ZxRuntime image = {0};
  char message[256];
  if (!zx_protected_load(&image, web_libraries[i].image, web_libraries[i].size, message,
                         sizeof message)) {
    zx_dispose(&image);
    zx_error(message);
  }
  ZxValue live[] = {zx_void(), library_values(r, doc)}, *result = &live[0];
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (!run_entry(r, doc->self, append_script(r, &image), result)) {
    zx_throw(r, *result);
  }
  if (live[1].type == ZX_VOID) {
    live[1] = own_fields(r);
    put(r, doc->self, "[[libraries]]", live[1]);
  }
  ZxValue host = zx_utf8(r, "_host");
  for (size_t k = 0; k < result->heap->length; k++) {
    ZxValue key = result->heap->keys[k], value = result->heap->items[k];
    if (zx_same_value(key, host)) {
      ZxValue calls = zx_native_closure(r, library_host, NULL, 0);
      zx_call(r, value, &calls, 1);
    } else if (key.heap->text[0] == '_') {
      zx_set(r, live[1], key, value);
    } else if (!zx_has(r, fields, key)) {
      /* The page can have replaced a class before it asks for another one. */
      zx_set(r, flags, key, zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
      zx_set(r, fields, key, value);
    }
  }
  r->roots = roots.parent;
  return 1;
}

static ZxValue library_value(ZxRuntime *r, Node *doc, const char *name) {
  ZxValue key = zx_utf8(r, name);
  if (!library_runs(r, doc) || !zx_has(r, library_values(r, doc), key)) {
    ZxValue *window = doc->window.heap->items[0].heap->items;
    run_library(r, doc, window[1], window[2], name);
  }
  return zx_get(r, library_values(r, doc), key);
}
