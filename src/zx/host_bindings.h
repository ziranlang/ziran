#ifndef ZIRAN_HOST_BINDINGS_H
#define ZIRAN_HOST_BINDINGS_H
#include "heap.h"
#include <string.h>

/* Both the packager and standalone image loader must leave host operations
 * to zx_host_prepare. They never require a module provider library. */
static inline int zx_host_binding(const ZxHeap *name) {
  return (name->length == sizeof u"platform.tk" / 2 - 1 &&
          !memcmp(name->text, u"platform.tk", name->length * 2)) ||
         (name->length == sizeof u"platform.linux.syscall" / 2 - 1 &&
          !memcmp(name->text, u"platform.linux.syscall", name->length * 2)) ||
         (name->length == sizeof u"platform.linux.abi" / 2 - 1 &&
          !memcmp(name->text, u"platform.linux.abi", name->length * 2));
}

/* The native installed-app registry handles this string service directly,
 * without registering a provider library. */
static inline int zx_apps_binding(const ZxHeap *name) {
  return name->length == sizeof u"apps" / 2 - 1 &&
         !memcmp(name->text, u"apps", name->length * 2);
}
#endif
