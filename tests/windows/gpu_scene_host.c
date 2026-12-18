#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* The fixture is its own host: the shared scene code's fatal path prints
 * and aborts instead of reaching a window provider. */
void bundle_fatal(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  abort();
}
