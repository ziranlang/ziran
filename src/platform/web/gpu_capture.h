#ifndef ZIRAN_WEB_GPU_CAPTURE_H
#define ZIRAN_WEB_GPU_CAPTURE_H
#include "../gpu/scene.h"

typedef struct {
  const char *(*family)(void *, int);
  void *user;
  float scale;
} WebGpuCapture;

void web_gpu_font(char *, size_t, const char *family, int size, int weight, int italic);
int web_gpu_capture_text(void *, GpuBuilder *, const AppText *);
int web_gpu_capture_box(void *, GpuBuilder *, const AppRect *);
int web_gpu_capture_button(void *, GpuBuilder *, const AppButton *);
#endif
