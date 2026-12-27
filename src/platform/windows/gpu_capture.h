#ifndef ZIRAN_WINDOWS_GPU_CAPTURE_H
#define ZIRAN_WINDOWS_GPU_CAPTURE_H
#include "../gpu/renderer.h"
#include <windows.h>

int windows_capture_text(void *, GpuBuilder *, const AppText *);
const GpuCapture *windows_gpu_capture(void);
/* gpu_scene_capture, then the text cache's end of frame. */
GpuScene *windows_gpu_capture_scene(const App *, const GpuCapture *, char *, size_t);
/* Describes the window the next scenes are for: its device pixels per layout
 * unit, its client size in device pixels and the display it is on. Returns 1
 * when any of that changed what a scene would look like, -1 when the display's text
 * settings cannot be read. */
int windows_capture_window(float scale, int width, int height, HMONITOR monitor);
const GpuRenderHost *windows_gpu_render_host(void);
void windows_gpu_render_close(void);
void windows_capture_close(void);

#endif
