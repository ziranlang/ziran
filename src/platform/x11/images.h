#ifndef ZIRAN_X11_IMAGES_H
#define ZIRAN_X11_IMAGES_H
#include <X11/Xlib.h>
#include <cairo/cairo.h>
#include "../../app.h"
void x11_image_draw(Display *, Drawable, const AppImage *, const AppClip *, cairo_t *);
void x11_images_close(Display *);
void x11_images_prepare(void);
/* Decodes to top-down, unpremultiplied RGBA; the caller frees the result. */
unsigned char *x11_image_pixels(const AppImage *, int *width, int *height);
typedef unsigned char *(*X11ImageDecoder)(const AppImage *, int *width, int *height);
/* Adds a decoder for one MIME type, provided by an optional format module. */
void x11_image_decoder(const char *mime, X11ImageDecoder decode);
/* The X11 window host can link without any image decoder. */
void x11_image_host(void (*draw)(Display *, Drawable, const AppImage *, const AppClip *,
                                 cairo_t *),
                    void (*prune)(Display *, const App *),
                    int (*prepare)(Display *, Window), void (*close)(Display *));
#endif
