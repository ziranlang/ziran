#ifndef ZIRAN_ZX_DISTRIBUTION_H
#define ZIRAN_ZX_DISTRIBUTION_H
#include "runtime.h"
#include <string.h>

/* The same immutable image descriptor on every host. */
static inline ZxValue zx_distribution_state(ZxRuntime *r, ZxValue request) {
  if (request.type != ZX_STRING || request.heap->length != 5 ||
      request.heap->text[0] != 's' || request.heap->text[1] != 't' ||
      request.heap->text[2] != 'a' || request.heap->text[3] != 't' ||
      request.heap->text[4] != 'e') {
    return zx_void();
  }
  const ZxResource *found = NULL;
  for (uint32_t i = 0; i < r->program.resource_count; i++) {
    const ZxResource *resource = &r->program.resources[i];
    if (!strcmp(resource->mime, "application/vnd.ziran.distribution+json")) {
      if (found) {
        return zx_void();
      }
      found = resource;
    }
  }
  return found
             ? zx_utf8_bytes(r, (const char *)found->bytes, found->length)
             : zx_utf8(r, "{\"version\":1,\"edition\":\"unknown\",\"waltPay\":false}");
}
#endif
