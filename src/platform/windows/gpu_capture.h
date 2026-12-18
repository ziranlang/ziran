#ifndef ZIRAN_WINDOWS_GPU_CAPTURE_H
#define ZIRAN_WINDOWS_GPU_CAPTURE_H
#include "../gpu/renderer.h"

typedef struct WindowsTextFont WindowsTextFont;
WindowsTextFont *windows_font(int family, int size, int weight, int italic);
int windows_text_width(WindowsTextFont *, const char *, size_t, float spacing);
int windows_text_height(WindowsTextFont *);
int windows_capture_text(void *, GpuBuilder *, const AppText *);
const GpuCapture *windows_gpu_capture(void);
const GpuRenderHost *windows_gpu_render_host(void);
void windows_gpu_render_close(void);
void windows_capture_close(void);

#endif
