#ifndef ZIRAN_UI_EVENTS_H
#define ZIRAN_UI_EVENTS_H
#include "runtime.h"
ZxValue zx_event_call(ZxRuntime *, ZxValue handler, ZxValue payload);
ZxValue zx_click_event(ZxRuntime *, int x, int y, int detail, unsigned modifiers);
ZxValue zx_pointer_event(ZxRuntime *, int x, int y, int button, unsigned modifiers,
                         const char *type);
ZxValue zx_wheel_event(ZxRuntime *r, int x, int y, int pixels, unsigned modifiers);
ZxValue zx_wheel_delta_event(ZxRuntime *, int x, int y, int dx, int dy,
                             unsigned modifiers);
ZxValue zx_scroll_event(ZxRuntime *, int x, int y, int width, int height, int max_x,
                        int max_y);
/* Where layout placed an element, from the edge of its parent. */
/* A details element that opened or closed. */
ZxValue zx_toggle_event(ZxRuntime *, int open);

ZxValue zx_layout_event(ZxRuntime *, int x, int y, int width, int height);
ZxValue zx_key_event(ZxRuntime *, unsigned long key, const char *text,
                     unsigned modifiers);
#endif
