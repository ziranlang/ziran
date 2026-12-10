#ifndef ZIRAN_WEB_SERVICE_H
#define ZIRAN_WEB_SERVICE_H

#include "zx/runtime.h"

typedef ZxValue (*ZxWebService)(ZxRuntime *, void *, ZxValue);

void zx_web_register_service(const char *name, ZxWebService call, void *state);

#endif
