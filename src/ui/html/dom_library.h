/* Web features that are written in JavaScript, in src/ui/html/library. The build
 * compiles them with Ziran and puts their images here. A window runs one when its page
 * first asks for one of the names that the script returns. */
#include "web-library.inc"

static ZxValue library_member(ZxRuntime *r, Node *doc, ZxValue accessor, ZxValue key,
                              const char *name) {
  size_t i = 0, count = sizeof web_libraries / sizeof *web_libraries;
  while (i < count && !token_in(web_libraries[i].names, name)) {
    i++;
  }
  if (i == count) {
    return zx_void();
  }
  ZxRuntime image = {0};
  char message[256];
  if (!zx_protected_load(&image, web_libraries[i].image, web_libraries[i].size, message,
                         sizeof message)) {
    zx_dispose(&image);
    zx_error(message);
  }
  ZxValue result = zx_void(), entry = append_script(r, &image);
  if (!run_entry(r, doc->self, entry, &result)) {
    zx_throw(r, result);
  }
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  for (size_t k = 0; k < result.heap->length; k++) {
    /* The page can have replaced a class before it asks for another one. */
    if (!zx_has(r, accessor.heap->items[1], result.heap->keys[k])) {
      zx_set(r, accessor.heap->items[2], result.heap->keys[k],
             zx_number(PROPERTY_WRITE | PROPERTY_CONFIG));
      zx_set(r, accessor.heap->items[1], result.heap->keys[k], result.heap->items[k]);
    }
  }
  r->roots = roots.parent;
  return zx_get(r, accessor.heap->items[1], key);
}
