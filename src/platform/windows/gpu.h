#ifndef ZIRAN_WINDOWS_GPU_H
#define ZIRAN_WINDOWS_GPU_H

#include <EGL/egl.h>
#include <windows.h>

typedef struct WindowsGpu WindowsGpu;
/* Whether ANGLE's DLL can be loaded: a program built to draw on the CPU may lack it. */
int windows_gpu_library(void);
WindowsGpu *windows_gpu_open(HWND window, char *error, unsigned error_size);
int windows_gpu_present(WindowsGpu *, char *error, unsigned error_size);
int windows_gpu_present_region(WindowsGpu *, const int *rect, char *error,
                               unsigned error_size);
int windows_gpu_buffer_age(WindowsGpu *);
void windows_gpu_close(WindowsGpu *);
EGLContext windows_gpu_context(const WindowsGpu *);
EGLDisplay windows_gpu_display(const WindowsGpu *);

#endif
