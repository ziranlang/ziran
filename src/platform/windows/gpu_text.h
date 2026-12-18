#ifndef ZIRAN_WINDOWS_GPU_TEXT_H
#define ZIRAN_WINDOWS_GPU_TEXT_H
#include "../gpu/scene.h"
#include "fonts.h"

int windows_gpu_text(GpuBuilder *, WindowsTextFont *, const AppText *);
void windows_gpu_text_close(void);
#endif
