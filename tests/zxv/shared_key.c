#include <ziran_value.h>

/* The key that every module and language gets for a name. */
zx_value key_for(zx_value name) {
  return zxv_shared_key(name);
}
