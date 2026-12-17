#ifndef ZIRAN_X11_IMAGES_H
#define ZIRAN_X11_IMAGES_H
#include "../../app.h"
#include "../gpu/scene.h"
void x11_images_prepare(void);
int x11_image_capture(GpuBuilder *, const AppImage *);
void x11_images_close(void);
/* Decodes to top-down, unpremultiplied RGBA; the caller frees the result. */
unsigned char *x11_image_pixels(const AppImage *, int *width, int *height);
typedef unsigned char *(*X11ImageDecoder)(const AppImage *, int *width, int *height);
/* Adds a decoder for one MIME type, provided by an optional format module. */
void x11_image_decoder(const char *mime, X11ImageDecoder decode);
/* The X11 window host can link without any image decoder. */
void x11_image_host(int (*capture)(GpuBuilder *, const AppImage *),
                    void (*prune)(const App *), int (*prepare)(void),
                    void (*close)(void), int (*descriptor)(void), int (*collect)(void));
#endif
