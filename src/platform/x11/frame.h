#ifndef ZIRAN_X11_FRAME_H
#define ZIRAN_X11_FRAME_H
#include <X11/Xft/Xft.h>
#include "../../ui/damage.h"

typedef struct {
  Pixmap pixels;
  XftDraw *draw;
  int width, height, exposed;
  unsigned unmapped;
  UiDamage damage;
  AppClip clip;
  int scroll_dx, scroll_dy;
  int pan_index, pan_x, pan_y;
  AppClip scroll_area, scroll_repair;
} X11Frame;

void x11_frame_size(X11Frame *, Display *, Window, int width, int height);
int x11_round_moves(int x, int y, int w, int h, int radius, int line, int dy);
int x11_scroll_text_strip(const App *, AppClip port, int dy, AppClip *strip,
                          AppClip *repair);
int x11_frame_begin(X11Frame *, const App *);
void x11_frame_present(X11Frame *, Display *, Window, GC, int changed);
void x11_frame_close(X11Frame *, Display *);
#endif
