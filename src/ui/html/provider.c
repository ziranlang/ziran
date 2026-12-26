/* The HTML document as a provider. The runner loads it only for images that
 * use the document, so the browser platform stays out of the ZX runner. */
#include "ui/html/dom.h"
#include "services.h"
#include <string.h>

static ZxValue document_service(ZxRuntime *r, void *state, ZxValue request) {
  (void)state;
  (void)request;
  return zx_call(r, r->builtins[ZX_BUILTIN_DOCUMENT], NULL, 0);
}

static void window_changed(ZxRuntime *r, void *state, const char *name) {
  (void)state;
  if (!strcmp(name, "active") || !strcmp(name, "background")) {
    html_dom_visibility(r, !strcmp(name, "background"));
  }
}

__attribute__((visibility("default"))) void zx_html_prepare(ZxRuntime *r) {
  html_dom_install(r);
  zx_register_service(r, "html.document", document_service, NULL, NULL);
  zx_register_service_window(r, "html.document", window_changed);
}

__attribute__((visibility("default"))) double zx_html_timers(ZxRuntime *r, int run) {
  return html_dom_timers(r, run);
}

/* Whether the program has made the document that its imports let it use. */
__attribute__((visibility("default"))) int zx_html_active(ZxRuntime *r) {
  return r->builtins[ZX_BUILTIN_DOCUMENT].heap->items[0].heap->items[0].type != ZX_VOID;
}
