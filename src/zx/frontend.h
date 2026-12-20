#ifndef ZIRAN_ZX_FRONTEND_H
#define ZIRAN_ZX_FRONTEND_H
#include "runtime.h"

/* Language policy lives in frontends, not in the neutral core. A frontend
   (today the Lua compatibility module) registers implementations for the
   operations below when it loads; the neutral fallbacks keep plain ziran
   images running without any frontend. */
typedef struct {
  /* Call a frontend callable and keep every result of its result pack. */
  ZxValue (*call)(ZxRuntime *, ZxValue fn, const ZxValue *args, size_t count);
  /* The frontend string for raw bytes: identity and encoding are policy. */
  ZxValue (*error_string)(ZxRuntime *, const char *bytes, size_t length);
  /* Run a protected-call message handler where the error happened. */
  ZxValue (*dispatch_handler)(ZxRuntime *, ZxValue handler, ZxValue *error);
  /* Throw a value across the protected boundary. */
  void (*throw_value)(ZxRuntime *, ZxValue);
  /* Write "module:line:" for the source level above the failure. */
  size_t (*locate)(ZxRuntime *, unsigned level, char *out, size_t size);
  /* The stderr traceback after a report's message line. */
  void (*traceback)(ZxRuntime *);
} ZxFrontend;

/* The compatibility module calls this once while registering its library. */
void zx_frontend_register(const ZxFrontend *frontend);

/* The neutral entry points the core names; frontend.c dispatches them. */
size_t zx_location(ZxRuntime *, unsigned level, char *out, size_t size);
/* The stderr traceback after a report's message line. */
void zx_report_traceback(ZxRuntime *);
ZxValue zx_bridge_call(ZxRuntime *, ZxValue fn, const ZxValue *, size_t);
ZxValue zx_bridge_string(ZxRuntime *, const char *, size_t);
ZxValue zx_protect_dispatch(ZxRuntime *, ZxValue handler, ZxValue *error);
/* The THROW instruction crosses the protected boundary through here. */
void zx_bridge_throw(ZxRuntime *, ZxValue);
#endif
