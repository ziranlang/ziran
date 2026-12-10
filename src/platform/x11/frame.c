#include "frame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void x11_frame_size(X11Frame *frame, Display *display, Window window, int width,
                    int height) {
  if (frame->pixels && frame->width == width && frame->height == height) {
    return;
  }
  int screen = DefaultScreen(display);
  Pixmap next = XCreatePixmap(display, window, (unsigned)width, (unsigned)height,
                              DefaultDepth(display, screen));
  if (!next) {
    fputs("x11: cannot allocate frame buffer\n", stderr);
    exit(1);
  }
  if (frame->draw) {
    XftDrawChange(frame->draw, next);
  } else {
    frame->draw = XftDrawCreate(display, next, DefaultVisual(display, screen),
                                DefaultColormap(display, screen));
  }
  if (frame->pixels) {
    XFreePixmap(display, frame->pixels);
  }
  frame->pixels = next;
  frame->width = width;
  frame->height = height;
  frame->damage.valid = 0;
}

int x11_frame_begin(X11Frame *frame, const App *app) {
  return ui_damage_update(&frame->damage, app, &frame->clip);
}

void x11_frame_present(X11Frame *frame, Display *display, Window window, GC gc,
                       int changed) {
  if (!changed && !frame->exposed) {
    return;
  }
  AppClip clip =
      frame->exposed ? (AppClip){0, 0, frame->width, frame->height} : frame->clip;
  frame->exposed = 0;
  XSetClipMask(display, gc, None);
  XCopyArea(display, frame->pixels, window, gc, clip.x, clip.y, (unsigned)clip.w,
            (unsigned)clip.h, clip.x, clip.y);
  XFlush(display);
}

void x11_frame_close(X11Frame *frame, Display *display) {
  if (frame->draw) {
    XftDrawDestroy(frame->draw);
  }
  if (frame->pixels) {
    XFreePixmap(display, frame->pixels);
  }
  memset(frame, 0, sizeof *frame);
}
