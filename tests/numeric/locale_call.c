#include <ziran_value.h>

/** Read and print native numbers the way a system with this locale does. */
zx_value set_number_locale(zx_value locale) {
  return zxv_call2(zxv_native("host.setlocale"), zxv_string("numeric"), locale);
}
