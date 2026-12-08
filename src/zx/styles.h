#ifndef ZIRAN_ZX_STYLES_H
#define ZIRAN_ZX_STYLES_H
#include "runtime.h"
#include "../ui/css/css.h"

char *zx_css_inline(ZxRuntime *, ZxValue props);
CssAttribute *zx_css_attributes(ZxRuntime *, ZxValue props, size_t *count);
void zx_css_attributes_free(CssAttribute *, size_t count);
#endif
