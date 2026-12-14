#include "../environment.h"
#include <stdlib.h>
#include <string.h>

char *host_environment(const char *name) {
  const char *value = getenv(name);
  if (!value) {
    return NULL;
  }
  size_t size = strlen(value) + 1;
  char *copy = malloc(size);
  if (copy) {
    memcpy(copy, value, size);
  }
  return copy;
}
