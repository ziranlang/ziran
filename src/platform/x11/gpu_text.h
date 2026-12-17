#ifndef ZIRAN_X11_GPU_TEXT_H
#define ZIRAN_X11_GPU_TEXT_H
#include "../gpu/scene.h"
#include "text.h"

int x11_gpu_text(GpuBuilder *, X11TextFont *, const AppText *);
void x11_gpu_text_close(void);
#endif
