#ifndef ZIRAN_X11_FRAME_H
#define ZIRAN_X11_FRAME_H
#include <X11/Xft/Xft.h>
#include "../../ui/damage.h"

typedef struct {
  Pixmap pixels;
  XftDraw *draw;
  int width, height, exposed;
  UiDamage damage;
  AppClip clip;
} X11Frame;

void x11_frame_size(X11Frame *, Display *, Window, int width, int height);
int x11_frame_begin(X11Frame *, const App *);
void x11_frame_present(X11Frame *, Display *, Window, GC, int changed);
void x11_frame_close(X11Frame *, Display *);
#endif
