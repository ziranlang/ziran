/* A package that makes a dictionary itself. */
#include <zx.h>

Value make(void) {
  Value map = zxv_new_map(zx_array());
  zxv_method2(map, "set", zx("a"), zx(1));
  return map;
}
