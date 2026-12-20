#include "heap.h"
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

/* Dispatch from the neutral core into the registered language frontend.
   Fallbacks run when no frontend is loaded, which is the plain ziran
   regime; the frontend-only entries are unreachable then, because every
   caller reaches them through frontend-provided code. */

static const ZxFrontend *frontend;

void zx_frontend_register(const ZxFrontend *table) {
  frontend = table;
}

static ZxFunction *closure_function(ZxRuntime *r, ZxFrame *frame) {
  if (frame->closure.type == ZX_FUNCTION &&
      frame->closure.heap->builtin == ZX_HEAP_CLOSURE) {
    return &r->program.functions[frame->closure.heap->function];
  }
  return NULL;
}

/* Plain ziran images report their own frames directly: walk the raw chain
   for the position; frames without closure code carry none. */
static size_t neutral_locate(ZxRuntime *r, unsigned level, char *out, size_t size) {
  ZxFrame *frame = r ? r->frame : NULL;
  for (unsigned i = 0; frame && i < level; i++) {
    frame = frame->parent;
  }
  if (!frame || !frame->line || !closure_function(r, frame)) {
    if (size) {
      *out = 0;
    }
    return 0;
  }
  ZxFunction *f = closure_function(r, frame);
  char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
  int written = snprintf(out, size, "%s:%u:", module, frame->line);
  free(module);
  return written > 0 ? (size_t)written : 0;
}

/* Plain ziran images list every closure frame. */
static void neutral_traceback(ZxRuntime *r) {
  if (!r || !r->frame) {
    return;
  }
  int header = 0;
  char located[2048];
  for (ZxFrame *frame = r->frame; frame; frame = frame->parent) {
    ZxFunction *f = closure_function(r, frame);
    if (!f) {
      continue;
    }
    char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
    char *name = zx_to_utf8(r, r->program.strings[f->name]);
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

size_t zx_location(ZxRuntime *r, unsigned level, char *out, size_t size) {
  return frontend && frontend->locate ? frontend->locate(r, level, out, size)
                                      : neutral_locate(r, level, out, size);
}

void zx_report_traceback(ZxRuntime *r) {
  if (frontend && frontend->traceback) {
    frontend->traceback(r);
    return;
  }
  neutral_traceback(r);
}

/* Plain ziran callables dispatch through the neutral call: builtins,
   closures, natives and services all carry their own conventions.
   Frontend-source functions cannot occur without a frontend. */
ZxValue zx_bridge_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (frontend && frontend->call) {
    return frontend->call(r, fn, args, count);
  }
  return zx_call_values(r, fn, args, count);
}

ZxValue zx_bridge_string(ZxRuntime *r, const char *bytes, size_t length) {
  if (frontend && frontend->error_string) {
    return frontend->error_string(r, bytes, length);
  }
  /* Plain ziran catches hold neutral text: both call sites pass
     NUL-terminated messages. */
  (void)length;
  return zx_utf8(r, bytes);
}

ZxValue zx_protect_dispatch(ZxRuntime *r, ZxValue handler, ZxValue *error) {
  return frontend && frontend->dispatch_handler
             ? frontend->dispatch_handler(r, handler, error)
             : *error;
}

/* Without a frontend the THROW instruction throws the plain value: no
   source frame runs here, so no position prefix applies. */
void zx_bridge_throw(ZxRuntime *r, ZxValue value) {
  if (frontend && frontend->throw_value) {
    frontend->throw_value(r, value);
    return;
  }
  zx_throw(r, value);
}
