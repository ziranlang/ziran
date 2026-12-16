#ifndef ZX_GUEST_H
#define ZX_GUEST_H
#include "runtime.h"

/* Instrumentation and adaptive execution are explicit development host modes.
   The provider owns this handle, never the downloaded program. */
typedef struct ZxGuest ZxGuest;
ZxGuest *zx_guest_open(ZxRuntime *, const char *digest);
ZxGuest *zx_guest_state(ZxRuntime *);
void zx_guest_hit(ZxGuest *, uint32_t id, int backedge);
void zx_guest_boundary(ZxGuest *, ZxRuntime *, int interacted);
void zx_guest_cancel(ZxGuest *, ZxRuntime *);
void zx_guest_release(ZxGuest *);
void zx_guest_pressure(void);

#ifdef ZIRAN_GUEST_LLVM
typedef struct {
  const char *name;
  void (*address)(void);
} ZxGuestSymbol;

extern const ZxGuestSymbol zx_guest_symbols[];
uintptr_t zx_guest_address(ZxGuest *, uint32_t id);
ZxValue zx_guest_enter(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* The compiler library is shipped with the host. Only its worker uses LLVM.
   The worker returns RX code and read-only data, with no engine or VM roots. */
typedef struct {
  uintptr_t entry;
  void *base;
  size_t mapped, used, text;
  char error[192];
} ZxGuestCode;

typedef void (*ZxGuestCompile)(ZxGuestCode *, const ZxGuestSymbol *, const char *,
                               size_t);
#endif
#endif
