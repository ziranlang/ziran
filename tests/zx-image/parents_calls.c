/* What parents_calls.js needs of the engine: an instance, and the parent of a class. */
#include <zx.h>

Value instance(Value kind) {
  return zxv_instance(kind, zxv_object());
}

Value parentOf(Value kind) {
  return zxv_kind_parent(kind);
}
