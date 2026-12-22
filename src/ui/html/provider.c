/* The HTML document as a provider. The runner loads it only for images that
 * use the document, so the browser platform stays out of the ZX runner. */
#include "ui/html/dom.h"

__attribute__((visibility("default"))) void zx_html_prepare(ZxRuntime *r) {
  html_dom_install(r);
}

__attribute__((visibility("default"))) double zx_html_timers(ZxRuntime *r, int run) {
  return html_dom_timers(r, run);
}
