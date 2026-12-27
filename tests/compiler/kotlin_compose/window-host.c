#include "services.h"

void zx_activity_lifecycle_prepare(ZxRuntime *, void *);
void zx_react_prepare(ZxRuntime *, void *);
void zx_scroll_prepare(ZxRuntime *, void *);

static ZxValue send_event(ZxRuntime *r, void *unused, ZxValue name) {
  (void)unused;
  char state[16] = {0};
  if (name.type != ZX_STRING || name.heap->length >= sizeof(state)) {
    zx_error("missing window state");
  }
  for (size_t i = 0; i < name.heap->length; i++) {
    state[i] = (char)name.heap->text[i];
  }
  r->window_state(r, state);
  return zx_void();
}

void zx_native_bind(ZxRuntime *r) {
  zx_react_prepare(r, NULL);
  zx_scroll_prepare(r, NULL);
  zx_activity_lifecycle_prepare(r, NULL);
  zx_register_value_service(r, "test-window-event", send_event, NULL, NULL);
}
