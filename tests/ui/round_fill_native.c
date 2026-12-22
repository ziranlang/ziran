/* Draws the round-fill fixture and writes the window's pixels as a PPM. */
#include "../../src/zx/ui/internal.h"
#include "../../src/runtime/threading.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

void zx_view_prepare(ZxRuntime *);
/* The window draws on its own thread. Keep that thread's queue so a pixel read
   can wait for the frames submitted before it. */
static ZxExecutor *render_thread;
ZxExecutor *__real_zx_executor_create(const ZxExecutorConfig *);

ZxExecutor *__wrap_zx_executor_create(const ZxExecutorConfig *config) {
  ZxExecutor *executor = __real_zx_executor_create(config);
  if (config->name && !strcmp(config->name, "zx-render")) {
    render_thread = executor;
  }
  return executor;
}

static void frames_presented(void *payload) {
  *(int *)payload = 1;
}

static const char *window_title = "Round fills";

static void dump(const char *path) {
  int presented = 0;
  assert(render_thread);
  assert(!zx_executor_call(render_thread, frames_presented, &presented) && presented);
  Display *display = XOpenDisplay(NULL);
  assert(display);
  Window root, parent, *children = NULL, target = 0;
  unsigned count;
  assert(XQueryTree(display, DefaultRootWindow(display), &root, &parent, &children,
                    &count));
  for (unsigned i = 0; i < count; i++) {
    char *title = NULL;
    if (XFetchName(display, children[i], &title) && title) {
      if (!strcmp(title, window_title)) {
        target = children[i];
      }
      XFree(title);
    }
  }
  XFree(children);
  assert(target);
  XWindowAttributes attrs;
  assert(XGetWindowAttributes(display, target, &attrs));
  XImage *image =
      XGetImage(display, target, 0, 0, attrs.width, attrs.height, AllPlanes, ZPixmap);
  assert(image);
  FILE *out = fopen(path, "wb");
  assert(out);
  fprintf(out, "P6\n%d %d\n255\n", attrs.width, attrs.height);
  for (int y = 0; y < attrs.height; y++) {
    for (int x = 0; x < attrs.width; x++) {
      unsigned long p = XGetPixel(image, x, y);
      unsigned char rgb[3] = {(p >> 16) & 255, (p >> 8) & 255, p & 255};
      fwrite(rgb, 1, 3, out);
    }
  }
  assert(!fclose(out));
  XDestroyImage(image);
  XCloseDisplay(display);
}

int main(int argc, char **argv) {
  assert(argc == 3);
  FILE *file = fopen(argv[1], "rb");
  assert(file);
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  rewind(file);
  unsigned char *bytes = malloc((size_t)size);
  assert(bytes && fread(bytes, 1, (size_t)size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, (size_t)size);
  zx_view_prepare(&runtime);
  zx_start(&runtime);
  zx_ui_open(&runtime);
  dump(argv[2]);
  return 0;
}
