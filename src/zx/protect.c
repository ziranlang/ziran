#include "heap.h"
#include "image.h"
#include "memory.h"
#include "opcodes.h"
#include "typed.h"
#ifdef ZIRAN_POSIX_RUNNER
#include "execution_profile.h"
#endif
#include "lua_ops.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

/* Protected calls catch runtime errors and thrown values. The runtime state
   that calls push (frames, depth, value stack and roots) is restored to the
   point of the protected call before the error is returned. */

typedef struct ZxProtection ZxProtection;

struct ZxProtection {
  ZxProtection *parent;
  jmp_buf jump;
  ZxValue handler;
};

typedef struct {
  ZxValue value;
  char *message;
  int has_value;
} ZxPendingError;

static _Thread_local ZxProtection *protection;
static _Thread_local ZxPendingError pending;
static _Thread_local ZxRuntime *current;

void zx_raise_runtime(ZxRuntime *r) {
  current = r;
}

/* Writes "module:line:" for the Lua frame LEVEL steps up the call chain. */
size_t zx_location(ZxRuntime *r, unsigned level, char *out, size_t size) {
  ZxFrame *frame = r ? r->frame : NULL;
  for (unsigned i = 0; frame && i < level; i++) {
    frame = frame->parent;
  }
  if (!frame || !frame->line || frame->closure.type != ZX_FUNCTION ||
      frame->closure.heap->builtin != ZX_HEAP_CLOSURE) {
    if (size) {
      *out = 0;
    }
    return 0;
  }
  ZxFunction *f = &r->program.functions[frame->closure.heap->function];
  char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
  int written = snprintf(out, size, "%s:%u:", module, frame->line);
  free(module);
  return written > 0 ? (size_t)written : 0;
}

static void locate(char *out, size_t size, const char *message) {
  char where[512];
  if (zx_location(current, 0, where, sizeof where)) {
    snprintf(out, size, "%s %s", where, message);
  } else {
    snprintf(out, size, "%s", message);
  }
}

/* xpcall's message handler runs where the error happened, before the stack
   unwinds, so it can still see the failing frames. */
static _Noreturn void handle(ZxValue error) {
  ZxProtection *target = protection;
  ZxValue handler = target->handler;
  target->handler = zx_void();
  ZxValue result = zx_lua_first(zx_lua_call(current, ZX_LUA_KEEP, handler, &error, 1));
  pending.value = result;
  pending.has_value = 1;
  longjmp(target->jump, 1);
}

void zx_raise_message(const char *message) {
  if (!protection) {
    return;
  }
  char located[2048];
  locate(located, sizeof located, message);
  if (protection->handler.type == ZX_FUNCTION && current) {
    handle(zx_lua_string(current, located, strlen(located)));
  }
  free(pending.message);
  size_t length = strlen(located) + 1;
  pending.message = malloc(length);
  if (pending.message) {
    memcpy(pending.message, located, length);
  }
  pending.has_value = 0;
  longjmp(protection->jump, 1);
}

static void report(const char *message, int with_location) {
  char located[2048];
  if (with_location) {
    locate(located, sizeof located, message);
  } else {
    snprintf(located, sizeof located, "%s", message);
  }
#ifdef __ANDROID__
  __android_log_write(ANDROID_LOG_ERROR, "Ziran", located);
#endif
  fprintf(stderr, "ziran: %s\n", located);
  if (!current || !current->frame) {
    return;
  }
  int header = 0;
  for (ZxFrame *frame = current->frame; frame; frame = frame->parent) {
    if (frame->closure.type != ZX_FUNCTION ||
        frame->closure.heap->builtin != ZX_HEAP_CLOSURE) {
      continue;
    }
    ZxFunction *f = &current->program.functions[frame->closure.heap->function];
    char *module = zx_to_utf8(
        current, current->program.strings[current->program.modules[f->module].id]);
    char *name = zx_to_utf8(current, current->program.strings[f->name]);
    if (!header) {
      fputs("stack traceback:\n", stderr);
      header = 1;
    }
    if (frame->line) {
      snprintf(located, sizeof located, "%s:%u: in %s", module, frame->line, name);
    } else {
      snprintf(located, sizeof located, "%s: in %s (ZX function %u)", module, name,
               frame->closure.heap->function);
    }
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_ERROR, "Ziran", located);
#endif
    fprintf(stderr, "\t%s\n", located);
    free(module);
    free(name);
  }
}

void zx_report_error(const char *message) {
  report(message, 1);
}

/* A declared read met a value that violates its declaration. Name the read
   (its field or index, from the register the unbox consumed), the value's
   real type and the declared type, with the module, line and function. Zero
   cost until an unbox fails; a caught error leaks nothing here. */
void zx_report_unbox(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                     uint32_t pc, unsigned type, uint32_t source, ZxValue value) {
  current = r;
  static const char *const names[] = {"undefined", "number", "boolean", "string",
                                      "array",     "object", "function", "null",
                                      "cell",      "userdata", "table", "promise"};
  const char *actual =
      value.type == ZX_WORD
          ? "integer"
          : value.type >= 0 && value.type < (int)(sizeof names / sizeof *names)
                ? names[value.type]
                : "value";
  char field[112];
  field[0] = 0;
  if (code && frame) {
    for (uint32_t j = pc; j-- > 0 && pc - j <= 8;) {
      const ZxInstruction *op = &code[j];
      if (op->op == ZX_OP_GET && op->count >= 3 && op->args[0] == source) {
        ZxValue key = *zx_frame_register(frame, op->args[2]);
        if (key.type == ZX_STRING) {
          char *text = zx_to_utf8(r, key);
          snprintf(field, sizeof field, "%s", text);
          free(text);
        } else if (key.type == ZX_NUMBER) {
          snprintf(field, sizeof field, "[%g]", key.number);
        }
        break;
      }
    }
  }
  char head[256], where[128];
  head[0] = 0;
  if (frame && frame->closure.type == ZX_FUNCTION &&
      frame->closure.heap->builtin == ZX_HEAP_CLOSURE) {
    ZxFunction *f = &r->program.functions[frame->closure.heap->function];
    char *module =
        zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
    char *name = zx_to_utf8(r, r->program.strings[f->name]);
    /* Images do not carry per-function source lines yet; omit the line
       rather than print a meaningless zero. */
    if (f->source_line) {
      snprintf(head, sizeof head, "%s:%u: in %s: ", module, f->source_line, name);
    } else {
      snprintf(head, sizeof head, "%s: in %s: ", module, name);
    }
    free(module);
    free(name);
  }
  if (field[0]) {
    snprintf(where, sizeof where, "%s is a %s", field, actual);
  } else {
    snprintf(where, sizeof where, "%s value", actual);
  }
  zx_error("unbox type mismatch: %s%s, declared %s", head, where,
           type == V3_BOOL ? "boolean" : "number");
}

static const char *value_kind(ZxValue value) {
  switch (value.type) {
  case ZX_VOID:
    return "undefined";
  case ZX_NULL:
    return "null";
  case ZX_BOOLEAN:
    return "boolean";
  case ZX_ARRAY:
    return "array";
  case ZX_FUNCTION:
    return "function";
  default:
    return "object";
  }
}

static void report_uncaught(ZxRuntime *r, ZxValue error) {
  if (r->error_text) {
    error = r->error_text(r, error);
  } else if (error.type == ZX_NUMBER ||
             (error.type == ZX_OBJECT && ZX_ERROR_CONSTRUCTOR(error.heap->builtin))) {
    error = zx_text(r, error);
  }
  if (error.type == ZX_STRING) {
    char *text = zx_to_utf8(r, error);
    report(text, 0);
    free(text);
    return;
  }
  char text[64];
  snprintf(text, sizeof text, "uncaught %s value", value_kind(error));
  report(text, 0);
}

_Noreturn void zx_throw(ZxRuntime *r, ZxValue error) {
  if (!protection) {
    current = r;
    report_uncaught(r, error);
    exit(1);
  }
  if (protection->handler.type == ZX_FUNCTION) {
    current = r;
    handle(error);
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
  return zx_protected_call_handler(r, fn, args, count, zx_void(), result);
}

static int protected_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                          ZxValue handler, int body, ZxValue *result) {
  ZxProtection frame = {.parent = protection, .handler = handler};
  ZxFrame *saved_frame = r->frame;
  unsigned saved_depth = r->depth;
  uint32_t saved_stack_pointer = r->memory.stack;
  ZxStackChunk *saved_stack = r->stack;
  size_t saved_used = saved_stack ? saved_stack->used : 0;
  ZxRoots *saved_roots = r->roots;
  int saved_receiver = zx_native_has_receiver();
  current = r;
  protection = &frame;
#ifdef ZIRAN_POSIX_RUNNER
  uint32_t saved_span = zx_module_trace(r) ? zx_module_trace(r)->active : 0;
#endif
  if (!setjmp(frame.jump)) {
    *result = body ? zx_closure_body_call(r, fn, args, count)
                   : zx_lua_call(r, ZX_LUA_KEEP, fn, args, count);
    protection = frame.parent;
    return 1;
  }
  protection = frame.parent;
#ifdef ZIRAN_POSIX_RUNNER
  zx_module_unwind(zx_module_trace(r), saved_span);
#endif
  r->frame = saved_frame;
  r->depth = saved_depth;
  zx_memory_stack_restore(&r->memory, saved_stack_pointer);
  r->stack = saved_stack;
  if (saved_stack) {
    saved_stack->used = saved_used;
  }
  r->roots = saved_roots;
  zx_native_set_receiver(saved_receiver);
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

int zx_protected_call_handler(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count, ZxValue handler, ZxValue *result) {
  return protected_call(r, fn, args, count, handler, 0, result);
}

/* Protects a raw closure-body call; async task bodies start here so their
   result byte does not route the call back through the promise gate. */
int zx_protected_body_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count,
                           ZxValue *result) {
  return protected_call(r, fn, args, count, zx_void(), 1, result);
}

static int protected_load(ZxRuntime *r, const unsigned char *bytes, size_t size,
                          char *message, size_t message_size, int trusted) {
  ZxProtection frame = {.parent = protection, .handler = zx_void()};
  ZxRuntime *saved_current = current;
  current = r;
  protection = &frame;
#ifdef ZIRAN_POSIX_RUNNER
  uint32_t saved_span = zx_module_trace(r) ? zx_module_trace(r)->active : 0;
#endif
  if (!setjmp(frame.jump)) {
    if (trusted) {
      /* An installed application whose artifact digest matched install.json:
         the checks were paid at install, never at every launch. */
      zx_load_resident_trusted(r, bytes, size, NULL);
    } else {
      zx_load(r, bytes, size);
    }
    protection = frame.parent;
    current = saved_current;
    return 1;
  }
  protection = frame.parent;
#ifdef ZIRAN_POSIX_RUNNER
  zx_module_unwind(zx_module_trace(r), saved_span);
#endif
  current = saved_current;
  if (message_size) {
    snprintf(message, message_size, "%s", pending.message ? pending.message : "error");
  }
  free(pending.message);
  pending.message = NULL;
  pending.has_value = 0;
  pending.value = zx_void();
  return 0;
}

int zx_protected_load(ZxRuntime *r, const unsigned char *bytes, size_t size,
                      char *message, size_t message_size) {
  return protected_load(r, bytes, size, message, message_size, 0);
}

/* Trusted resident load: BYTES must stay valid for the runtime's lifetime
   (see zx_load_resident_trusted). */
int zx_protected_load_trusted(ZxRuntime *r, const unsigned char *bytes, size_t size,
                              char *message, size_t message_size) {
  return protected_load(r, bytes, size, message, message_size, 1);
}

/* Decodes one lazy resident-image function under a fresh protection frame so
   a failed decode releases its gate instead of unwinding past it. Returns 1
   on success, 0 on failure (the pending message stays for zx_reraise). */
int zx_protected_lazy_decode(ZxRuntime *r, uint32_t index) {
  ZxProtection frame = {.parent = protection, .handler = zx_void()};
  ZxRuntime *saved_current = current;
  current = r;
  protection = &frame;
  if (!setjmp(frame.jump)) {
    zx_decode_function(r, index);
    protection = frame.parent;
    current = saved_current;
    return 1;
  }
  protection = frame.parent;
  current = saved_current;
  return 0;
}

/* Re-raises the message of the most recent caught error through the caller's
   own protection, or reports and exits when none is armed. */
void zx_reraise(void) {
  const char *message = pending.message ? pending.message : "error";
  if (!protection) {
    zx_report_error(message);
    exit(1);
  }
  zx_raise_message(message);
}
