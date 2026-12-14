#include "driver.h"
#include "../platform/environment.h"
#include <stdlib.h>
#include <errno.h>
#include <string.h>

const char *driver_environment(Driver *driver, const char *name) {
  errno = 0;
  char *value = host_environment(name);
  if (!value) {
    if (errno) {
      zx_error("cannot read environment variable %s: %s", name, strerror(errno));
    }
    return NULL;
  }
  const char *result = source_text(&driver->arena, value, strlen(value));
  free(value);
  return result;
}
