#ifndef ZIRAN_WEB_GPU_CAPTURE_H
#define ZIRAN_WEB_GPU_CAPTURE_H
#include "../gpu/scene.h"

typedef struct {
  const char *(*family)(void *, int);
  void (*changed)(void *, int measured);
  void *user;
  float scale;
} WebGpuCapture;

void web_gpu_font(char *, size_t, const char *family, float size, int weight,
                  int italic);
void web_gpu_forget_text(void);
int web_gpu_capture_text(void *, GpuBuilder *, const AppText *);
unsigned long web_gpu_control_text(AppAppearance, unsigned long);
int web_gpu_capture_box(void *, GpuBuilder *, const AppRect *);
int web_gpu_capture_button(void *, GpuBuilder *, const AppButton *);
void web_gpu_images_open(WebGpuCapture *);
int web_gpu_capture_image(void *, GpuBuilder *, const AppImage *);
int web_gpu_capture_editor(void *, GpuBuilder *, const AppEditor *);
#endif
