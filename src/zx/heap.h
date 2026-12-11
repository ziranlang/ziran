#ifndef ZIRAN_ZX_HEAP_H
#define ZIRAN_ZX_HEAP_H
#include "runtime.h"

/* Values of ZxHeap.builtin that are not builtin function numbers. */
enum { ZX_HEAP_CLOSURE = -1, ZX_HEAP_NATIVE = -2 };

/* A boxed local is stored only in the frame; captures receive a normal cell. */
enum { ZX_BOXED_LOCAL = -1 };

static inline ZxValue *zx_frame_register(ZxFrame *frame, uint32_t index) {
  if (index >= frame->nregisters) {
    zx_error("bad register");
  }
  return &frame->registers[index];
}

static inline ZxValue *zx_frame_local_slot(ZxFrame *frame, uint32_t index) {
  if (index >= frame->nlocals) {
    zx_error("bad local");
  }
  return &frame->locals[index];
}

static inline ZxValue *zx_frame_local(ZxFrame *frame, uint32_t index) {
  ZxValue *slot = zx_frame_local_slot(frame, index);
  return slot->type == ZX_BOXED_LOCAL ? slot->heap->items : slot;
}

static inline void zx_heap_safepoint(ZxRuntime *r) {
  if (r->heap_count > r->next_collection ||
      (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes)) {
    zx_collect(r);
  }
}

static inline uint64_t zx_string_hash(const ZxHeap *string) {
  uint64_t hash = 1469598103934665603ull;
  for (size_t i = 0; i < string->length; i++) {
    hash = (hash ^ string->text[i]) * 1099511628211ull;
  }
  return hash;
}

void zx_object_clear_index(ZxHeap *);
ZxValue zx_heap_value(ZxRuntime *, int type, size_t length);
ZxValue zx_native_call(ZxRuntime *, ZxValue function, const ZxValue *args,
                       size_t count);
ZxValue zx_native_method_call(ZxRuntime *, ZxValue function, const ZxValue *args,
                              size_t count);
int zx_native_has_receiver(void);
void zx_native_set_receiver(int);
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
size_t zx_encode_utf8(const ZxHeap *string, char *out);
#endif
