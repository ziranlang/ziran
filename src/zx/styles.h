#ifndef ZIRAN_ZX_STYLES_H
#define ZIRAN_ZX_STYLES_H
#include "runtime.h"
#include "../ui/css/css.h"

char *zx_css_inline(ZxRuntime *, ZxValue props);
CssAttribute *zx_css_attributes(ZxRuntime *, ZxValue props, size_t *count);
/* Gives a node an attribute without a value, or takes it away. */
void zx_css_flag(CssNode *, const char *name, int present);
const char *zx_css_text(ZxRuntime *, ZxValue);
void zx_css_storage_clear(int release);
void zx_css_storage_advance(void);
int zx_css_storage_compact(void);
const char *zx_css_copy_text(const char *value);
void zx_css_copy_node(CssNode *node);
#endif
