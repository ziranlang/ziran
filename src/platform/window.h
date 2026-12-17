#ifndef ZIRAN_PLATFORM_WINDOW_H
#define ZIRAN_PLATFORM_WINDOW_H
#include "../zx/runtime.h"

/* Graphical hosts without Android's window and playback integration decline
 * boolean requests. A sensor sample, OS state or void configuration has no
 * such result channel, so fail explicitly on use. */
static ZxValue picture_unavailable(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                   size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(0);
}

static ZxValue decline_playback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  (void)r;
  (void)self;
  if (n != 3 || args[0].type != ZX_BOOLEAN || args[1].type != ZX_STRING ||
      args[2].type != ZX_FUNCTION) {
    zx_error("window.backgroundPlayback requires an enabled flag, status and listener");
  }
  return zx_boolean(0);
}

static ZxValue decline_screen_on(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                 size_t n) {
  (void)r;
  (void)self;
  if (n != 1 || args[0].type != ZX_BOOLEAN) {
    zx_error("window.keepScreenOn requires an enabled flag");
  }
  return zx_boolean(0);
}

static ZxValue unsupported_tilt(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  zx_error("window.tilt is unavailable on this host");
}

static ZxValue unsupported_accessibility(ZxRuntime *r, ZxValue self,
                                         const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  zx_error("window.accessibilityEnabled is unavailable on this host");
}

static ZxValue unsupported_picture(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                   size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  zx_error("window.pictureInPicture is unavailable on this host");
}

static inline void zx_register_unsupported_window(ZxRuntime *r) {
  zx_register_native(r, "window.pictureInPictureAvailable", picture_unavailable);
  zx_register_native(r, "window.enterPictureInPicture", picture_unavailable);
  zx_register_native(r, "window.backgroundPlayback", decline_playback);
  zx_register_native(r, "window.keepScreenOn", decline_screen_on);
  zx_register_native(r, "window.tilt", unsupported_tilt);
  zx_register_native(r, "window.accessibilityEnabled", unsupported_accessibility);
  zx_register_native(r, "window.pictureInPicture", unsupported_picture);
}
#endif
