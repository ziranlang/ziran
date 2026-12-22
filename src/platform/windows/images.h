#ifndef ZIRAN_WINDOWS_IMAGES_H
#define ZIRAN_WINDOWS_IMAGES_H
#include "../../app.h"
#include "../gpu/scene.h"
/* Decodes rasters through WIC and rasters SVG through a Direct2D software
 * render target, both into premultiplied RGBA for the shared GPU scene. */
int windows_images_prepare(void);
void windows_images_close(void);
int windows_capture_image(void *user, GpuBuilder *builder, const AppImage *image,
                          float scale);
#endif
