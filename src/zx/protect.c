#include "heap.h"
#include "lua_ops.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Protected calls catch runtime errors and thrown values. The runtime state
   that calls push (frames, depth, value stack and roots) is restored to the
   point of the protected call before the error is returned. */

typedef struct ZxProtection ZxProtection;

struct ZxProtection {
  ZxProtection *parent;
  jmp_buf jump;
};

typedef struct {
  ZxValue value;
  char *message;
  int has_value;
} ZxPendingError;

static _Thread_local ZxProtection *protection;
static _Thread_local ZxPendingError pending;

void zx_raise_message(const char *message) {
  if (!protection) {
    return;
  }
  free(pending.message);
  pending.message = strdup(message);
  pending.has_value = 0;
  longjmp(protection->jump, 1);
}

_Noreturn void zx_throw(ZxRuntime *r, ZxValue error) {
  if (!protection) {
    if (error.type == ZX_STRING || error.type == ZX_NUMBER) {
      char *text = zx_to_utf8(r, zx_lua_tostring(r, error));
      zx_error("%s", text);
    }
    zx_error("(error object is a %s value)", zx_type_name(error));
  }
  pending.value = error;
  pending.has_value = 1;
  longjmp(protection->jump, 1);
}

void *zx_protection_swap(void *next) {
  ZxProtection *previous = protection;
  protection = next;
  return previous;
}

int zx_protected_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                      ZxValue *result) {
  ZxProtection frame = {.parent = protection};
  ZxFrame *saved_frame = r->frame;
  unsigned saved_depth = r->depth;
  ZxStackChunk *saved_stack = r->stack;
  size_t saved_used = saved_stack ? saved_stack->used : 0;
  ZxRoots *saved_roots = r->roots;
  protection = &frame;
  if (!setjmp(frame.jump)) {
    *result = zx_lua_call(r, ZX_LUA_KEEP, fn, args, count);
    protection = frame.parent;
    return 1;
  }
  protection = frame.parent;
  r->frame = saved_frame;
  r->depth = saved_depth;
  r->stack = saved_stack;
  if (saved_stack) {
    saved_stack->used = saved_used;
  }
  r->roots = saved_roots;
  if (pending.has_value) {
    *result = pending.value;
    pending.value = zx_void();
  } else {
    const char *message = pending.message ? pending.message : "error";
    *result = zx_lua_string(r, message, strlen(message));
    free(pending.message);
    pending.message = NULL;
  }
  return 0;
}
