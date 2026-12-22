/* The HTML document as a provider. The runner loads it only for images that
 * use the document, so the browser platform stays out of the ZX runner. */
#include "ui/html/dom.h"

static ZxValue html_document(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  return zx_call(r, r->builtins[ZX_BUILTIN_DOCUMENT], NULL, 0);
}

__attribute__((visibility("default"))) void zx_html_prepare(ZxRuntime *r) {
  html_dom_install(r);
  zx_register_native(r, "html.document", html_document);
}

__attribute__((visibility("default"))) double zx_html_timers(ZxRuntime *r, int run) {
  return html_dom_timers(r, run);
}
