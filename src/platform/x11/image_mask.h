#ifndef ZIRAN_X11_IMAGE_MASK_H
#define ZIRAN_X11_IMAGE_MASK_H
#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>
Picture x11_image_mask(Display *, Window, int width, int height, int radius);
void x11_image_masks_close(Display *);
#endif
