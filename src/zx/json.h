#ifndef ZIRAN_ZX_JSON_H
#define ZIRAN_ZX_JSON_H
#include "runtime.h"
ZxValue zx_json_parse(ZxRuntime *, ZxValue, int safe);
ZxValue zx_json_stringify(ZxRuntime *, ZxValue);
/* Returns allocated UTF-8, or NULL when the value has no JSON representation. */
char *zx_json_stringify_utf8(ZxValue, size_t *length);
ZxValue zx_object_keys(ZxRuntime *, ZxValue);
#endif
