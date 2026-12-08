#include "../host/services.h"
#include "zx/json.h"
#include "zx/ui.h"
#include <math.h>
#include <limits.h>

static ZxValue scroll(ZxRuntime *r, void *state, ZxValue request) {
  (void)state;
  ZxValue number = zx_json_parse(r, request, 1);
  /* Safe parsing returns {ok,value,error}; malformed requests never scroll. */
  ZxValue ok = zx_get(r, number, zx_utf8(r, "ok"));
  ZxValue value = zx_get(r, number, zx_utf8(r, "value"));
  int valid = zx_truth(ok) && value.type == ZX_NUMBER && isfinite(value.number) &&
              value.number >= INT_MIN && value.number <= INT_MAX &&
              floor(value.number) == value.number;
  return zx_utf8(r, valid && zx_ui_scroll_by(r, (int)value.number) ? "true" : "false");
}

void zx_scroll_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_service(r, "scroll", scroll, NULL, NULL);
}
