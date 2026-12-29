#include "cui/cui_render.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef CUI_WAYLAND
#include <wayland-client.h>

static void bind_global(void *user, struct wl_registry *registry, uint32_t name,
                        const char *iface, uint32_t version) {
  if (!strcmp(iface, "wl_compositor")) {
    *(struct wl_compositor **)user =
        wl_registry_bind(registry, name, &wl_compositor_interface, 1);
  }
}

static void removed(void *user, struct wl_registry *registry, uint32_t name) {
}
#else
#include <GL/glx.h>
#include <unistd.h>

static void *resolve(const char *name) {
  return (void *)glXGetProcAddress((const GLubyte *)name);
}
#endif

enum { W = 96, H = 64 };

static unsigned char pixels[H][W][4];

static void check(const char *background) {
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      const char *expected =
          x >= 7 && x < 29 && y >= 9 && y < 24 ? "\x18\xc3\x72\xff" : background;
      assert(!memcmp(pixels[y][x], expected, 4));
    }
  }
}

static void scene(cui_renderer_iface api, cui_gpu_renderer *gpu, cui_x11_window *win) {
  cui_ctx *ui = cui_create(&(cui_ctx_desc){.renderer = api});
  assert(ui);
  cui_set_viewport(ui, W, H, 1);
  cui_begin_frame(ui, 0.016f);
  cui_end_frame(ui);
  cui_vertex v[4] = {0};
  for (int i = 0; i < 4; i++) {
    v[i].x = i & 1 ? W : 0;
    v[i].y = i & 2 ? H : 0;
    v[i].mode = CUI_SHADE_SOLID;
    v[i].color = CUI_RGB(0x18c372);
  }
  uint32_t indices[] = {0, 1, 2, 2, 1, 3};
  cui_draw_cmd cmd = {.clip = {7, 9, 22, 15}, .index_count = 6};
  cui_draw_data data = *cui_get_draw_data(ui);
  data.vertices = v;
  data.vertex_count = 4;
  data.indices = indices;
  data.index_count = 6;
  data.commands = &cmd;
  data.command_count = 1;
  data.clear_color = CUI_RGB(0x963154);
  if (gpu) {
#ifndef CUI_WAYLAND
    data.clear_color = CUI_RGB(0x352481);
    cui_gpu_render(gpu, &data);
    /* Inspect the presented window independently of the capture path. */
    bool presented = false;
    for (int i = 0; i < 100 && !presented; i++) {
      XImage *image =
          XGetImage(win->display, win->window, 0, 0, W, H, AllPlanes, ZPixmap);
      assert(image);
      presented = (XGetPixel(image, 0, 0) & 0xffffff) == 0x352481 &&
                  (XGetPixel(image, 7, 9) & 0xffffff) == 0x18c372;
      XDestroyImage(image);
      if (!presented) {
        usleep(10000);
      }
    }
    assert(presented);
    data.clear_color = CUI_RGB(0x963154);
    assert(cui_gpu_render_capture(gpu, &data, pixels));
    check("\x96\x31\x54\xff");
#endif
    data.clear_color = CUI_RGB(0x143246);
    assert(cui_gpu_render_capture(gpu, &data, pixels));
    check("\x14\x32\x46\xff");
  }
#ifndef CUI_WAYLAND
  else {
    cui_gl_renderer *gl = api.user;
    cui_gl_render(gl, &data, true);
    cui_gl_read_pixels(gl, W, H, pixels);
    check("\x96\x31\x54\xff");
    data.clear_color = CUI_RGB(0x143246);
    cui_gl_render(gl, &data, false);
    cui_gl_read_pixels(gl, W, H, pixels);
    check("\x96\x31\x54\xff");
  }
#endif
  cui_destroy(ui);
}

int main(void) {
#ifdef CUI_WAYLAND
  struct wl_display *display = wl_display_connect(NULL);
  assert(display);
  struct wl_registry *registry = wl_display_get_registry(display);
  struct wl_compositor *compositor = NULL;
  const struct wl_registry_listener listener = {bind_global, removed};
  wl_registry_add_listener(registry, &listener, &compositor);
  assert(wl_display_roundtrip(display) >= 0 && compositor);
  cui_x11_window win = {display, 0, W, H, wl_compositor_create_surface(compositor)};
  assert(win.wl_surface);
#else
  Display *display = XOpenDisplay(NULL);
  assert(display);
  int attrs[] = {GLX_RGBA, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None};
  XVisualInfo *visual = glXChooseVisual(display, DefaultScreen(display), attrs);
  assert(visual);
  Window root = DefaultRootWindow(display);
  XSetWindowAttributes values = {
      .colormap = XCreateColormap(display, root, visual->visual, AllocNone)};
  Window window = XCreateWindow(display, root, 0, 0, W, H, 0, visual->depth,
                                InputOutput, visual->visual, CWColormap, &values);
  XMapWindow(display, window);
  GLXContext context = glXCreateContext(display, visual, NULL, True);
  assert(context && glXMakeCurrent(display, window, context));
  cui_gl_loader loader = resolve;
  cui_gl_renderer *gl = cui_gl_create(loader);
  assert(gl && strstr((const char *)glGetString(GL_RENDERER), "llvmpipe") &&
         cui_gl_is_software(gl));
  cui_renderer_iface api = cui_gl_iface(gl);
  assert(api.user == gl);
  scene(api, NULL, NULL);
  cui_gl_destroy(gl);
  glXMakeCurrent(display, None, NULL);
  glXDestroyContext(display, context);
  XFree(visual);
  puts("gl-scissor cui_gl_loader cui_gl_renderer cui_gl_create cui_gl_destroy "
       "cui_gl_iface cui_gl_render cui_gl_read_pixels cui_gl_is_software");
  cui_x11_window win = {display, window, W, H, NULL};
#endif
  cui_gpu_renderer *gpu = cui_gpu_create(&win, true);
  assert(gpu);
  scene(cui_gpu_iface(gpu), gpu, &win);
  cui_gpu_destroy(gpu);
#ifdef CUI_WAYLAND
  wl_surface_destroy(win.wl_surface);
  wl_compositor_destroy(compositor);
  wl_registry_destroy(registry);
  wl_display_disconnect(display);
  puts("wayland cui_x11_window.wl_surface");
#else
  XDestroyWindow(display, window);
  XFreeColormap(display, values.colormap);
  XCloseDisplay(display);
  puts("vulkan cui_gpu_renderer cui_gpu_create cui_gpu_destroy cui_gpu_iface "
       "cui_gpu_render cui_gpu_render_capture cui_x11_window cui_x11_window.display "
       "cui_x11_window.window cui_x11_window.width cui_x11_window.height");
#endif
}
