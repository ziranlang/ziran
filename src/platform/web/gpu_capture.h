#ifndef ZIRAN_WEB_GPU_CAPTURE_H
#define ZIRAN_WEB_GPU_CAPTURE_H
#include "../gpu/scene.h"

typedef struct {
  const char *(*family)(void *, int);
  void *user;
  float scale;
} WebGpuCapture;

int web_gpu_capture_text(void *, GpuBuilder *, const AppText *);
#endif
