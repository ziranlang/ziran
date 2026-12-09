#ifndef ZIRAN_X11_SCENE3D_H
#define ZIRAN_X11_SCENE3D_H
#include <X11/Xlib.h>
#include "../../app.h"

/* The optional 3D renderer registers here; the window host links without it. */
void x11_scene3d_host(void (*draw)(Display *, Drawable, const AppImage *,
                                   const AppClip *));
void x11_scene3d_prepare(void);
#endif
