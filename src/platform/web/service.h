#ifndef ZIRAN_WEB_SERVICE_H
#define ZIRAN_WEB_SERVICE_H

#include "zx/runtime.h"
#include <stddef.h>
#include <stdint.h>

typedef ptrdiff_t (*ZxWebService)(void *, ptrdiff_t, const uint16_t **);
/* The provider starts once and completes the ticket exactly once. Reply units
   are copied by the host before zx_web_service_complete returns. */
typedef void (*ZxWebAsyncService)(void *, ptrdiff_t, int);
typedef void (*ZxWebServiceDispose)(void *);
typedef ZxValue (*ZxWebValueService)(ZxRuntime *, void *, ZxValue);

void zx_web_register_service(const char *name, ZxWebService call,
                             ZxWebServiceDispose dispose, void *state);
void zx_web_register_async_service(const char *name, ZxWebAsyncService call,
                                   ZxWebServiceDispose dispose, void *state);
void zx_web_service_complete(int ticket, const uint16_t *reply, ptrdiff_t length);
void zx_web_register_value_service(const char *name, ZxWebValueService call,
                                   void *state, ZxWebServiceDispose dispose);
/* Delegate a request to the browser half of a Wasm value provider. */
ZxValue zx_web_forward_value_service(ZxValue name, ZxValue request);
/* Translate an ID in a portable service request to the local Wasm table. */
int zx_web_service_resource(int index);
void zx_web_request_units(size_t start, size_t end, uint16_t *units);
ptrdiff_t zx_web_request_string(size_t quote);
int zx_web_text_slice(size_t start, size_t end);
int zx_web_text_parse(size_t start, size_t end);
int zx_web_text_new(const uint16_t *units, size_t length);
int zx_web_text_copy(int text);
void zx_web_text_release(int text);
int zx_web_text_equal(int a, int b);
size_t zx_web_text_length(int text);
void zx_web_text_units(int text, uint16_t *units);
void zx_web_reply_texts(const int *parts, size_t count);

#endif
