#ifndef ZIRAN_ZX_LUA_DUMP_H
#define ZIRAN_ZX_LUA_DUMP_H
#include "../runtime.h"

ZxValue lua_dump(ZxRuntime *, ZxValue, const ZxValue *, size_t);
int lua_binary_chunk(const char *, size_t);
ZxValue lua_load_binary(ZxRuntime *, const char *, size_t, const char **);

#endif
