#ifndef ZIRAN_HOST_BINDINGS_H
#define ZIRAN_HOST_BINDINGS_H
#include "heap.h"
#include "opcodes.h"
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
          !memcmp(name->text, u"window.keepScreenOn", name->length * 2)) ||
         (name->length == sizeof u"window.detachPopover" / 2 - 1 &&
          !memcmp(name->text, u"window.detachPopover", name->length * 2)) ||
         (name->length == sizeof u"window.textSize" / 2 - 1 &&
          !memcmp(name->text, u"window.textSize", name->length * 2));
}

/* Both the packager and standalone image loader must leave host operations
 * to the platform host. They never require a module provider library. */
/* The HTML document of a page. A runner with a document platform serves it;
 * the POSIX runner loads it from zx-html.so beside itself. */
static inline int zx_html_binding(const ZxHeap *name) {
  return name->length == sizeof u"html.document" / 2 - 1 &&
         !memcmp(name->text, u"html.document", name->length * 2);
}

/* Whether the first of LENGTH instructions only asks if the program shows a page:
 * html.document, called at once with an operand. That uses nothing of a document. */
static inline int zx_page_question(const ZxProgram *p, const ZxInstruction *code,
                                   uint32_t length) {
  return length > 1 && code->op == ZX_OP_NATIVE && code[1].op == ZX_OP_CALL &&
         code[1].count == 3 && code[1].args[1] == code->args[0] &&
         zx_html_binding(p->strings[code->args[1]].heap);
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
