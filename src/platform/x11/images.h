#ifndef ZIRAN_X11_IMAGES_H
#define ZIRAN_X11_IMAGES_H
#include <X11/Xlib.h>
#include "../../app.h"
void x11_image_draw(Display *, Drawable, const AppImage *, const AppClip *);
void x11_images_close(Display *);
void x11_images_prepare(void);
/* Decodes to top-down, unpremultiplied RGBA; the caller frees the result. */
unsigned char *x11_image_pixels(const AppImage *, int *width, int *height);
/* The X11 window host can link without any image decoder. */
void x11_image_host(void (*draw)(Display *, Drawable, const AppImage *,
                                 const AppClip *),
                    void (*prune)(Display *, const App *), void (*close)(Display *));
#endif
