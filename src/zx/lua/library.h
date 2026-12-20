#ifndef ZIRAN_ZX_LUA_LIBRARY_H
#define ZIRAN_ZX_LUA_LIBRARY_H
#include "../heap.h"
#include "../lua_ops.h"
#include <stddef.h>

/* Helpers shared by the Lua standard library. Natives receive their Lua
   arguments directly; several results are returned as a value pack. */

typedef struct {
  const char *name;
  ZxNative function;
} LuaFunctionEntry;

int zx_lua_sequence_length(ZxValue, size_t *);
ZxValue zx_lua_table_record(ZxRuntime *, ZxValue);

/* pcall, xpcall and resume prepend status and expand successful results. */
static inline ZxValue lua_status_result(ZxRuntime *r, int ok, ZxValue result) {
  ZxValue values[] = {zx_boolean(ok), result};
  return zx_lua_values(r, ok ? ZX_LUA_EXPAND : 0, values, 2);
}

static inline ZxValue lua_result_pack(ZxRuntime *r, size_t count) {
  ZxValue pack = zx_heap_value(r, ZX_ARRAY, count);
  pack.heap->builtin = ZX_HEAP_PACK;
  return pack;
}

ZxValue lua_text(ZxRuntime *, const char *text);
ZxValue lua_library(ZxRuntime *, ZxValue globals, const char *name,
                    const LuaFunctionEntry *functions);
void lua_set_functions(ZxRuntime *, ZxValue table, const LuaFunctionEntry *functions);

/* Frame and position policy for Lua-source frames, defined in bridge.c. */
ZxFrame *zx_lua_level_frame(ZxRuntime *, unsigned level);
ZxFrame *zx_lua_frame_above(ZxRuntime *, ZxFrame *top, unsigned level);
int zx_lua_frame_chain(ZxRuntime *);
/* Registers the bridge's error and call policy with the neutral core. */
void zx_lua_bridge_init(void);

ZxValue lua_argument(const ZxValue *args, size_t count, size_t index);
int lua_is_nil(ZxValue);
_Noreturn void lua_argument_error(size_t index, const char *function,
                                  const char *message);
_Noreturn void lua_type_error(size_t index, const char *function, const char *expected,
                              ZxValue got);
ZxValue *lua_env_cell(ZxValue fn);
ZxFrame *lua_caller_frame(ZxRuntime *);
ZxValue lua_check_byte_string(ZxRuntime *, const ZxValue *args, size_t count,
                              size_t index, const char *function);
char *lua_check_bytes(ZxRuntime *, const ZxValue *args, size_t count, size_t index,
                      size_t *length, const char *function);
char *lua_optional_bytes(ZxRuntime *, const ZxValue *args, size_t count, size_t index,
                         const char *fallback, size_t *length, const char *function);
double lua_check_number(const ZxValue *args, size_t count, size_t index,
                        const char *function);
double lua_optional_number(const ZxValue *args, size_t count, size_t index,
                           double fallback, const char *function);
long long lua_check_integer(const ZxValue *args, size_t count, size_t index,
                            const char *function);
long long lua_optional_integer(const ZxValue *args, size_t count, size_t index,
                               long long fallback, const char *function);
ZxValue lua_check_table(const ZxValue *args, size_t count, size_t index,
                        const char *function);
ZxValue lua_values(ZxRuntime *, const ZxValue *values, size_t count);
const char *lua_type_name(ZxValue);

void lua_open_base(ZxRuntime *, ZxValue globals, int guest);
void lua_open_package(ZxRuntime *, ZxValue globals, int guest);
void lua_open_string(ZxRuntime *, ZxValue globals);
void lua_open_table(ZxRuntime *, ZxValue globals);
void lua_open_os(ZxRuntime *, ZxValue globals);
void lua_open_io(ZxRuntime *, ZxValue globals);
void lua_open_os_guest(ZxRuntime *, ZxValue globals);
void lua_open_bit(ZxRuntime *, ZxValue globals);
void lua_open_coroutine(ZxRuntime *, ZxValue globals);
void lua_open_debug(ZxRuntime *, ZxValue globals, int guest);
ZxValue lua_debug_current_thread(ZxRuntime *);
int lua_debug_thread_frame(ZxRuntime *, ZxValue thread, ZxFrame **);
#endif
