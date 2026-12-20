#include "zx/runtime.h"
#include <assert.h>
#include <stdio.h>

void zx_lua_register(ZxRuntime *, void *);

static void open_lua(ZxRuntime *r) {
  assert(!r->frontend && !r->error_text);
  ZxValue fn = zx_native(r, zx_utf8(r, "lua.open"));
  ZxValue globals = zx_call(r, fn, NULL, 0);
  assert(globals.type == ZX_TABLE && r->frontend && r->error_text);
}

int main(void) {
  static ZxRuntime host, guest, plain;
  zx_lua_register(&host, NULL);
  zx_lua_register(&plain, NULL);
  /* Merely linking the provider must leave the caller's conventions intact. */
  int linked = zx_link_guest_grant(&guest, &host, "lua");
  assert(linked && !host.frontend && !plain.frontend);
  open_lua(&guest);
  assert(!host.frontend && !plain.frontend);
  open_lua(&host);
  assert(!plain.frontend && !plain.error_text);
  zx_dispose(&host);
  assert(guest.frontend && !plain.frontend);
  zx_dispose(&guest);
  zx_dispose(&plain);
  puts("PASS host and guest lua.open isolation");
}
