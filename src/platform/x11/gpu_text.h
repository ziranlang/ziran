#ifndef ZIRAN_X11_GPU_TEXT_H
#define ZIRAN_X11_GPU_TEXT_H
#include "../gpu/scene.h"
#include "text.h"

/* SCALE is the window's device pixels per layout unit. */
int x11_gpu_text(GpuBuilder *, X11TextFont *, const AppText *, float scale);
void x11_gpu_text_end_frame(void);
void x11_gpu_text_close(void);
#endif
