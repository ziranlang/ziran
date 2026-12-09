#ifndef ZIRAN_ZX_HEAP_H
#define ZIRAN_ZX_HEAP_H
#include "runtime.h"

/* Values of ZxHeap.builtin that are not builtin function numbers. */
enum { ZX_HEAP_CLOSURE = -1, ZX_HEAP_NATIVE = -2 };

ZxValue zx_heap_value(ZxRuntime *, int type, size_t length);
ZxValue zx_native_call(ZxRuntime *, ZxValue function, const ZxValue *args,
                       size_t count);
ZxValue zx_userdata_get(ZxRuntime *, ZxValue userdata, ZxValue key);
void zx_natives_mark(ZxRuntime *, void (*mark)(ZxValue));
void zx_natives_dispose(ZxRuntime *);
int zx_native_name(const uint16_t *text, size_t length);
void zx_raise_message(const char *message);
void zx_raise_runtime(ZxRuntime *);
void zx_report_error(const char *message);
size_t zx_location(ZxRuntime *, unsigned level, char *out, size_t size);
void zx_table_release(ZxHeap *);
void zx_table_mark(ZxHeap *, void (*mark)(ZxValue));
void zx_table_clear_weak(void);

/* Optional collector hook for frames held outside the running call chain,
   such as those of Lua coroutines. */
extern void (*zx_extra_mark)(ZxRuntime *, void (*mark)(ZxValue));
ZxValue zx_table_read(ZxRuntime *, ZxValue table, ZxValue key);
void zx_table_write(ZxRuntime *, ZxValue table, ZxValue key, ZxValue value);
#endif
