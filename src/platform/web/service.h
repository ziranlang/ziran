#ifndef ZIRAN_WEB_SERVICE_H
#define ZIRAN_WEB_SERVICE_H

#include <stddef.h>
#include <stdint.h>

typedef ptrdiff_t (*ZxWebService)(void *, const uint16_t *, ptrdiff_t,
                                  const uint16_t **);
typedef void (*ZxWebServiceDispose)(void *);

void zx_web_register_service(const char *name, ZxWebService call,
                             ZxWebServiceDispose dispose, void *state);

#endif
