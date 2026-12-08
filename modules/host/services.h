#ifndef ZIRAN_HOST_SERVICES_H
#define ZIRAN_HOST_SERVICES_H
#include "zx/runtime.h"
typedef ZxValue (*ZxServiceCall)(ZxRuntime *, void *, ZxValue);
void zx_register_service(ZxRuntime *, const char *, ZxServiceCall, void *,
                         void (*)(void *));
#endif
