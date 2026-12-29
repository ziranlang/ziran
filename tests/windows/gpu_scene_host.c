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

/* The scenes here have no element tree. */
struct Node;
const char *ui_node_id(const struct Node *node) {
  (void)node;
  return "";
}
