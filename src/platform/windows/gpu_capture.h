#ifndef ZIRAN_WINDOWS_GPU_CAPTURE_H
#define ZIRAN_WINDOWS_GPU_CAPTURE_H
#include "../gpu/renderer.h"

int windows_capture_text(void *, GpuBuilder *, const AppText *);
const GpuCapture *windows_gpu_capture(void);
const GpuRenderHost *windows_gpu_render_host(void);
void windows_gpu_render_close(void);
void windows_capture_close(void);

#endif
