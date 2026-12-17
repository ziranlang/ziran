#ifndef ZX_GUEST_H
#define ZX_GUEST_H
#include "runtime.h"

/* Instrumentation and adaptive execution are explicit development host modes.
   The provider owns this handle, never the downloaded program. */
typedef struct ZxGuest ZxGuest;
ZxGuest *zx_guest_open(ZxRuntime *, const char *digest);
ZxGuest *zx_guest_state(ZxRuntime *);
void zx_guest_hit(ZxGuest *, uint32_t id, int backedge);
/* One successful typed entry, including calls in retained cancelled mappings. */
void zx_guest_compiled_hit(ZxGuest *, uint32_t owner_root_id, uint32_t callee_id);
void zx_guest_boundary(ZxGuest *, ZxRuntime *, int interacted);
void zx_guest_cancel(ZxGuest *, ZxRuntime *);
void zx_guest_release(ZxGuest *);
void zx_guest_pressure(void);

#ifdef ZIRAN_GUEST_LLVM
#include "llvm_code.h"

extern const ZxGuestSymbol zx_guest_symbols[];
uintptr_t zx_guest_address(ZxGuest *, uint32_t id);
ZxValue zx_guest_enter(ZxRuntime *, ZxValue, const ZxValue *, size_t);

#endif
#endif
