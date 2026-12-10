#ifndef ZIRAN_WEB_SERVICE_H
#define ZIRAN_WEB_SERVICE_H

#include "zx/runtime.h"

typedef ZxValue (*ZxWebService)(ZxRuntime *, void *, ZxValue);
typedef void (*ZxWebServiceDispose)(void *);

void zx_web_register_service(const char *name, ZxWebService call,
                             ZxWebServiceDispose dispose, void *state);

#endif
