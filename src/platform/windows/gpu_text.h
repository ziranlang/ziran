#ifndef ZIRAN_WINDOWS_GPU_TEXT_H
#define ZIRAN_WINDOWS_GPU_TEXT_H
#include "../gpu/scene.h"
#include "fonts.h"

/* SCALE is the window's device pixels per layout unit. */
int windows_gpu_text(GpuBuilder *, WindowsTextFont *, const AppText *, float scale);
/* A thin rectangle, such as an underline, caret or hairline border: it starts
 * on a whole device pixel and is a whole number of them thick, at least one. */
int windows_gpu_line(GpuBuilder *, float x, float y, float w, float h,
                     unsigned long color, float scale);
void windows_gpu_text_close(void);
#endif
