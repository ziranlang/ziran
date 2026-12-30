#ifndef ZIRAN_HTML_MISSING_H
#define ZIRAN_HTML_MISSING_H
#include "runtime.h"

/* html.document of a host without HTML documents. Asked with true whether the program
 * shows a page, or with false whether there is a document, it says no. Code that needs
 * the document gets an error. */
static ZxValue html_missing(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  if (count) {
    return zx_void();
  }
  zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR,
                 "the HTML document (ziran/html) and fetch aren't available in native "
                 "programs yet. For requests use the HTTP module: "
                 "import { start, poll } from \"ziran/http/text\"");
  return zx_void();
}
#endif
