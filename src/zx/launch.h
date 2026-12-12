#ifndef ZIRAN_ZX_LAUNCH_H
#define ZIRAN_ZX_LAUNCH_H

#include "runtime.h"

/* A library is initialized only when called. Listing its public interface
 * never executes guest code. The host owns the runtime and event loop. */
ZxValue zx_launch_exports(ZxRuntime *);
void zx_launch_call(ZxRuntime *, ZxValue name, ZxValue arguments);
ZxValue zx_launch_result(ZxRuntime *);

#endif
