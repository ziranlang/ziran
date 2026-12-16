/* Exercise the synchronous string ABI alongside an asynchronous provider. */
#include "platform/web/service.h"

static uint16_t reply[128];

static ptrdiff_t echo(void *state, ptrdiff_t length, const uint16_t **output) {
  (void)state;
  if (length < 0 || (size_t)length > sizeof reply / sizeof *reply) {
    return -1;
  }
  zx_web_request_units(0, (size_t)length, reply);
  *output = reply;
  return length;
}

void zx_test_sync_register(ZxRuntime *r, void *host) {
  (void)r;
  (void)host;
  zx_web_register_service("test-sync", echo, NULL, NULL);
}
