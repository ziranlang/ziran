#ifndef ZIRAN_WINDOWS_GPU_TEXT_H
#define ZIRAN_WINDOWS_GPU_TEXT_H
#include "../gpu/scene.h"
#include "fonts.h"

/* SCALE is the window's device pixels per layout unit. */
int windows_gpu_text(GpuBuilder *, WindowsTextFont *, const AppText *, float scale);
/* After each completed capture: retires masks no recent scene used. */
void windows_gpu_text_end_frame(void);
void windows_gpu_text_close(void);
#endif
