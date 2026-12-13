#ifndef ZIRAN_ZX_STYLES_H
#define ZIRAN_ZX_STYLES_H
#include "runtime.h"
#include "../ui/css/css.h"

char *zx_css_inline(ZxRuntime *, ZxValue props);
CssAttribute *zx_css_attributes(ZxRuntime *, ZxValue props, size_t *count);
const char *zx_css_text(ZxRuntime *, ZxValue);
void zx_css_storage_clear(int release);
void zx_css_storage_advance(void);
const char *zx_css_copy_text(const char *value);
void zx_css_copy_node(CssNode *node);
#endif
