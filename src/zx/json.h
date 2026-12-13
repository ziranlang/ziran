#ifndef ZIRAN_ZX_JSON_H
#define ZIRAN_ZX_JSON_H
#include "runtime.h"
ZxValue zx_json_parse(ZxRuntime *, ZxValue, int safe);
ZxValue zx_json_parse_reviver(ZxRuntime *, ZxValue, ZxValue reviver);
ZxValue zx_json_revive(ZxRuntime *, ZxValue value, ZxValue record, ZxValue reviver);
void zx_json_member(ZxRuntime *, ZxValue object, ZxValue key, ZxValue value);
ZxValue zx_json_raw_text(ZxValue);
ZxValue zx_json_stringify(ZxRuntime *, ZxValue);
ZxValue zx_json_write(ZxRuntime *, ZxValue, ZxValue replacer, ZxValue gap);
ZxValue zx_json_property(ZxRuntime *, ZxValue holder, ZxValue key, ZxValue value,
                         ZxValue replacer);
int zx_json_array_length(ZxRuntime *, ZxValue, size_t *);
ZxValue zx_object_keys(ZxRuntime *, ZxValue);
ZxValue zx_object_names(ZxRuntime *, ZxValue, int);
int zx_enumerable(ZxRuntime *, ZxValue, ZxValue);
#endif
