#ifndef ZIRAN_HOST_BINDINGS_H
#define ZIRAN_HOST_BINDINGS_H
#include "heap.h"
#include <string.h>

/* A graphical application can refer to these host operations behind a
 * platform check. Keep the list exact, including for cold imports. */
static inline int zx_window_binding(const ZxHeap *name) {
  return (name->length == sizeof u"window.tilt" / 2 - 1 &&
          !memcmp(name->text, u"window.tilt", name->length * 2)) ||
         (name->length == sizeof u"window.accessibilityEnabled" / 2 - 1 &&
          !memcmp(name->text, u"window.accessibilityEnabled", name->length * 2)) ||
         (name->length == sizeof u"window.pictureInPictureAvailable" / 2 - 1 &&
          !memcmp(name->text, u"window.pictureInPictureAvailable", name->length * 2)) ||
         (name->length == sizeof u"window.pictureInPicture" / 2 - 1 &&
          !memcmp(name->text, u"window.pictureInPicture", name->length * 2)) ||
         (name->length == sizeof u"window.enterPictureInPicture" / 2 - 1 &&
          !memcmp(name->text, u"window.enterPictureInPicture", name->length * 2)) ||
         (name->length == sizeof u"window.backgroundPlayback" / 2 - 1 &&
          !memcmp(name->text, u"window.backgroundPlayback", name->length * 2)) ||
         (name->length == sizeof u"window.keepScreenOn" / 2 - 1 &&
          !memcmp(name->text, u"window.keepScreenOn", name->length * 2));
}

/* Both the packager and standalone image loader must leave host operations
 * to the platform host. They never require a module provider library. */
/* The HTML document of a page. A runner with a document platform serves it;
 * the POSIX runner loads it from zx-html.so beside itself. */
static inline int zx_html_binding(const ZxHeap *name) {
  return name->length == sizeof u"html.document" / 2 - 1 &&
         !memcmp(name->text, u"html.document", name->length * 2);
}

static inline int zx_host_binding(const ZxHeap *name) {
  return zx_window_binding(name) || zx_html_binding(name) ||
         (name->length == sizeof u"platform.tk" / 2 - 1 &&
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
