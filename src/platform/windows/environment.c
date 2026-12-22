#include "../environment.h"
#include "host.h"
#include <errno.h>
#include <stdlib.h>

char *host_environment(const char *name) {
  WCHAR *wide = zx_windows_wide(name);
  if (!wide) {
    errno = EINVAL;
    return NULL;
  }
  SetLastError(ERROR_SUCCESS);
  DWORD size = GetEnvironmentVariableW(wide, NULL, 0);
  DWORD error = GetLastError();
  /* An empty value has the size of its terminator and then reads as length 0. */
  if (size == 1) {
    free(wide);
    return calloc(1, 1);
  }
  if (!size) {
    free(wide);
    if (error == ERROR_ENVVAR_NOT_FOUND) {
      return NULL;
    }
    if (error == ERROR_SUCCESS) {
      char *empty = malloc(1);
      if (empty) {
        *empty = 0;
      }
      return empty;
    }
    errno = EINVAL;
    return NULL;
  }
  WCHAR *value = malloc((size_t)size * sizeof *value);
  DWORD n = value ? GetEnvironmentVariableW(wide, value, size) : 0;
  free(wide);
  if (!value) {
    return NULL;
  }
  if (!n || n >= size) {
    free(value);
    errno = EIO;
    return NULL;
  }
  char *result = zx_windows_utf8(value);
  free(value);
  return result;
}
