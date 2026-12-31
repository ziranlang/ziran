/* The Windows window at every display scale, without drawing.
 *
 * The real window provider (window.c) opens windows; the GPU view is replaced by
 * a counter. text.py runs this at a system scale of 100, 125, 150 and 200 %. Each
 * run checks that
 *   - a window's client area is its size in layout units times the scale;
 *   - every pixel of it, clicked, gives the layout unit drawn there;
 *   - after a move to a display with another scale the window keeps its size in
 *     layout units, takes the place Windows suggests and draws at the new scale;
 *   - a resize and platform_window_bounds use layout units;
 *   - a font the page names after the window opened is measured and used;
 *   - the view opens with the renderer that the window options bring from the image;
 *   - the theme and animation settings of the desktop reach platform_media, and a
 *     change of them that Windows announces reaches the UI as PlatformMedia;
 *   - while the frame is dragged, each size is laid out and drawn before Windows
 *     shows it, and the UI loop then hears only the last size.
 * All input is sent as window messages, so no real pointer moves.
 */
#include "platform.h"
#include "platform/windows/gpu_capture.h"
#include "platform/windows/gpu_view.h"
#include "platform/windows/host.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 400, HEIGHT = 301 };

static int failures, invalidated, display_changes, renderer_opened, last_exposed;
static HWND window;

/* ---- the GPU view, which only counts here ---- */
WindowsGpuView *windows_gpu_view_open(HWND handle, const GpuCapture *capture,
                                      const GpuRenderHost *host,
                                      void (*render_close)(void), int renderer,
                                      char *error, size_t capacity) {
  (void)capture, (void)host, (void)render_close, (void)error, (void)capacity;
  window = handle;
  renderer_opened = renderer;
  return (WindowsGpuView *)&window;
}

int windows_gpu_view_draw(WindowsGpuView *view, const App *app, int exposed,
                          char *error, size_t capacity) {
  (void)view, (void)app, (void)error, (void)capacity;
  last_exposed = exposed;
  return 1;
}

double windows_gpu_view_hold(WindowsGpuView *view, int owner) {
  (void)view, (void)owner;
  return 0;
}

void windows_gpu_view_present(WindowsGpuView *view) {
  (void)view;
}

void windows_gpu_view_invalidate(WindowsGpuView *view, int display_changed) {
  display_changes += display_changed;
  (void)view;
  invalidated++;
}

void windows_gpu_view_hover(WindowsGpuView *view, int inside) {
  (void)view, (void)inside;
}

void windows_gpu_view_close(WindowsGpuView *view) {
  (void)view;
}

double zx_executor_clock(void) {
  return 0;
}

/* ---- checks ---- */
static void check(int ok, const char *what, int dpi) {
  printf("%s %s, %d %%\n", ok ? "ok  " : "FAIL", what, dpi * 100 / 96);
  failures += !ok;
}

static SIZE client(void) {
  RECT area;
  GetClientRect(window, &area);
  return (SIZE){area.right, area.bottom};
}

/* Reads all waiting events: the last resize, and whether anything asks to draw. */
static int drain(int *width, int *height) {
  int x, y, draws = 0, mask;
  unsigned long key;
  char text[256];
  while ((mask = platform_poll(0, &x, &y, &key, text, sizeof text))) {
    if (mask & PlatformResize) {
      *width = x;
      *height = y;
    }
    draws |= mask & (PlatformExpose | PlatformResize);
  }
  return draws != 0;
}

/* Whether an event that asks for a new media answer is waiting. */
static int media_event(void) {
  int x, y, seen = 0, mask;
  unsigned long key;
  char text[256];
  while ((mask = platform_poll(0, &x, &y, &key, text, sizeof text))) {
    seen |= mask & PlatformMedia;
  }
  return seen != 0;
}

/* The window has not been asked for its media answers yet, so it knows light and
 * no-preference. A desktop that says dark or reduced motion differs from that, and its
 * announcement must wake the UI; one that says the same has nothing to report. Once
 * asked, an announcement of settings that did not change is silent. The settings
 * themselves are only read, never set. */
static void check_media(int dpi) {
  int differs = zx_windows_prefers_dark(NULL) || zx_windows_prefers_reduced_motion();
  SendMessageW(window, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
  if (differs) {
    check(media_event(), "a changed theme or animation setting reaches the UI", dpi);
  } else {
    printf(
        "skip a changed setting reaches the UI (the desktop is light, no reduction)\n");
    media_event();
  }
  const char *scheme = platform_media("prefers-color-scheme");
  const char *motion = platform_media("prefers-reduced-motion");
  check(scheme && !strcmp(scheme, zx_windows_prefers_dark(NULL) ? "dark" : "light"),
        "prefers-color-scheme follows the theme", dpi);
  check(motion &&
            !strcmp(motion,
                    zx_windows_prefers_reduced_motion() ? "reduce" : "no-preference"),
        "prefers-reduced-motion follows the animation setting", dpi);
  check(!platform_media("hover"), "other features keep their defaults", dpi);
  SendMessageW(window, WM_SETTINGCHANGE, 0, (LPARAM)L"ImmersiveColorSet");
  check(!media_event(), "an announcement without a change is silent", dpi);
}

static int next_pointer_event(int event, int *x, int *y) {
  unsigned long key;
  char text[256];
  int mask;
  while ((mask = platform_poll(0, x, y, &key, text, sizeof text))) {
    if (mask & event) {
      return 1;
    }
  }
  return 0;
}

static int click(int pixel_x, int pixel_y, int *x, int *y) {
  SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(pixel_x, pixel_y));
  return next_pointer_event(PlatformClick, x, y);
}

/* Whether a turn of DELTA moves X and Y pixels and GLIDES. */
static int wheel(UINT message, int delta, int x, int y, unsigned long glides) {
  int across, down, mask;
  unsigned long key;
  char text[256];
  SendMessageW(window, message, MAKEWPARAM(0, delta), 0);
  while ((mask = platform_poll(0, &across, &down, &key, text, sizeof text))) {
    if (mask & PlatformScroll) {
      return across == x && down == y && key == glides;
    }
  }
  return 0;
}

/* A notch moves 100/3 pixels for each line or character that Windows says, as in
 * Chromium, and glides unless animations are off. A touchpad's small step moves at
 * once. The settings are only read. */
static void check_wheel(int dpi) {
  UINT lines = 3, chars = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS, 0, &chars, 0);
  if (lines == WHEEL_PAGESCROLL || !lines || !chars || lines % 3 || chars % 3) {
    printf("skip the wheel (%u lines and %u characters a notch)\n", lines, chars);
    return;
  }
  int down = (int)lines * 100 / 3, across = (int)chars * 100 / 3;
  unsigned long glides = !zx_windows_prefers_reduced_motion();
  check(wheel(WM_MOUSEWHEEL, -WHEEL_DELTA, 0, down, glides),
        "a notch down moves as far as in Chromium", dpi);
  check(wheel(WM_MOUSEWHEEL, WHEEL_DELTA, 0, -down, glides),
        "a notch up returns toward the start", dpi);
  check(wheel(WM_MOUSEHWHEEL, WHEEL_DELTA, across, 0, glides),
        "a notch to the right moves across", dpi);
  check(wheel(WM_MOUSEWHEEL, -WHEEL_DELTA * 3 / 10, 0, (int)lines * 10, 0),
        "a touchpad's step moves at once", dpi);
}

/* An edge in the middle of a pixel is drawn after it, so the unit before owns it. */
static int drawn(int pixel, int dpi) {
  return (int)ceil((pixel + .5) * 96 / dpi) - 1;
}

static void check_pointer(int dpi) {
  SIZE size = client();
  int right = 1, x = 0, y = 0;
  for (int pixel = 0; pixel < size.cx; pixel++) {
    right &= click(pixel, 0, &x, &y) && x == drawn(pixel, dpi) && !y;
  }
  check(right && x == WIDTH - 1, "every pixel of a row gives its layout unit", dpi);
  right = 1;
  for (int pixel = 0; pixel < size.cy; pixel++) {
    right &= click(0, pixel, &x, &y) && y == drawn(pixel, dpi) && !x;
  }
  check(right && y == HEIGHT - 1, "every pixel of a column gives its layout unit", dpi);
}

static int size_is(int dpi, int width, int height) {
  SIZE size = client();
  const GpuCapture *capture = windows_gpu_capture();
  int right = size.cx == width * dpi / 96 && size.cy == height * dpi / 96 &&
              capture->scale == dpi / 96.f && capture->output_width == size.cx &&
              capture->output_height == size.cy;
  if (!right) {
    printf("     client %ldx%ld, drawn at %.2f as %dx%d\n", size.cx, size.cy,
           capture->scale, capture->output_width, capture->output_height);
  }
  return right;
}

/* ---- the drag of a window's frame ---- */
static App *live_app;
static volatile LONG live_calls, live_waited, live_width, live_height;
static volatile LONG drag_steps, drag_drawn, drag_done;
static int drag_outer_w, drag_outer_h, drag_pixels;

/* As the UI loop: lay out and draw the size at once. */
static void live_resize(int width, int height) {
  live_width = width;
  live_height = height;
  platform_redraw(live_app);
  live_waited += last_exposed == 2;
  live_calls++;
}

/* Windows' size loop, from another thread: each size arrives as a sent WM_SIZE while
 * the UI thread is in platform_poll, and SetWindowPos returns once it is handled. */
static DWORD WINAPI drag(void *unused) {
  (void)unused;
  SendMessageW(window, WM_ENTERSIZEMOVE, 0, 0);
  for (int i = 1; i <= 3; i++) {
    LONG before = live_calls;
    SetWindowPos(window, NULL, 0, 0, drag_outer_w + i * drag_pixels,
                 drag_outer_h + i * drag_pixels,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    drag_drawn += live_calls == before + 1;
    drag_steps++;
  }
  SendMessageW(window, WM_EXITSIZEMOVE, 0, 0);
  /* A size after the drag waits for the UI loop as before. */
  LONG before = live_calls;
  SetWindowPos(window, NULL, 0, 0, drag_outer_w, drag_outer_h,
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  drag_drawn += live_calls == before;
  drag_done = 1;
  return 0;
}

static void check_live_resize(App *app, int dpi) {
  int width = 0, height = 0;
  drain(&width, &height);
  RECT outer;
  GetWindowRect(window, &outer);
  drag_outer_w = outer.right - outer.left;
  drag_outer_h = outer.bottom - outer.top;
  drag_pixels = 40 * dpi / 96;
  live_app = app;
  live_calls = live_waited = drag_steps = drag_drawn = drag_done = 0;
  platform_live_resize = live_resize;
  HANDLE helper = CreateThread(NULL, 0, drag, NULL, 0, NULL);
  int x, y, mask;
  unsigned long key;
  char text[256];
  DWORD start = GetTickCount();
  while (!drag_done && GetTickCount() - start < 10000) {
    while ((mask = platform_poll(20, &x, &y, &key, text, sizeof text))) {
    }
  }
  WaitForSingleObject(helper, 10000);
  CloseHandle(helper);
  check(drag_steps == 3 && drag_drawn == 4 && live_calls == 3,
        "each size of a frame drag is drawn before Windows shows it, and only then",
        dpi);
  check(live_waited == 3, "and the drawing waits until the frame is on the window",
        dpi);
  check(live_width == 300 + 3 * 40 && live_height == 200 + 3 * 40,
        "the last drawn size is the size the frame was dragged to", dpi);
  drain(&width, &height);

  /* Sizes that pile up while the UI loop is busy reach it as the last one. */
  platform_live_resize = NULL;
  for (int i = 1; i <= 3; i++) {
    SetWindowPos(window, NULL, 0, 0, drag_outer_w + i * drag_pixels,
                 drag_outer_h + i * drag_pixels,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  }
  int resizes = 0;
  while ((mask = platform_poll(0, &x, &y, &key, text, sizeof text))) {
    if (mask & PlatformResize) {
      resizes++;
      width = x;
      height = y;
    }
  }
  check(resizes == 1 && width == 300 + 3 * 40 && height == 200 + 3 * 40,
        "queued sizes reach the UI as the last one", dpi);
  SetWindowPos(window, NULL, 0, 0, drag_outer_w, drag_outer_h,
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  drain(&width, &height);
}

/* RENDERER stands for the [app] renderer that the runtime reads from the image. */
static void open_window(App *app, int decorated, int renderer) {
  platform_window_options(
      &(PlatformWindowOptions){.decorated = decorated, .renderer = renderer});
  if (!platform_open(app)) {
    printf("FAIL the window did not open\n");
    exit(1);
  }
  check(renderer_opened == renderer, "the view opens with the image's renderer",
        (int)GetDpiForWindow(window));
}

/* What Windows does when a window reaches a display with another scale. */
static void move_to_scale(int dpi) {
  SIZE size = {0, 0};
  int asked =
      (int)SendMessageW(window, WM_GETDPISCALEDSIZE, (WPARAM)dpi, (LPARAM)&size);
  check(asked == 1 && size.cx == WIDTH * dpi / 96 && size.cy == HEIGHT * dpi / 96,
        "the window asks for its layout size on the new display", dpi);
  RECT place = {30, 40, 30 + size.cx, 40 + size.cy}, now;
  int width = WIDTH, height = HEIGHT, before = invalidated;
  SendMessageW(window, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), (LPARAM)&place);
  int draws = drain(&width, &height);
  GetWindowRect(window, &now);
  check(EqualRect(&now, &place), "the window takes the suggested place", dpi);
  check(size_is(dpi, WIDTH, HEIGHT) && width == WIDTH && height == HEIGHT,
        "the layout keeps its size and the pixels follow the scale", dpi);
  check(draws && invalidated > before, "the whole window is drawn again", dpi);
}

static int width_of(const char *text) {
  return platform_text_width(1, 40, 0, 0, 0, text);
}

/* As in the runtime: the window opens before the first layout, which finds the
 * page's fonts, measures with them and then applies the scene. */
static void check_late_font(App *app, int dpi) {
  app->nfontstacks = 2;
  app->fontstack_len[1] = 3;
  strcpy(app->fontstacks[1][0], "Courier New");
  strcpy(app->fontstacks[1][1], "Liberation Mono");
  strcpy(app->fontstacks[1][2], "DejaVu Sans Mono");
  int fixed = width_of("iiiiiiii");
  check(fixed && fixed == width_of("MMMMMMMM"),
        "a font named after the window opened is measured at once", dpi);
  platform_apply(app);
  check(width_of("iiiiiiii") == fixed, "and stays the same once applied", dpi);
  app->fontstack_len[1] = 1;
  strcpy(app->fontstacks[1][0], "sans-serif");
  platform_apply(app);
  check(width_of("iiiiiiii") < width_of("MMMMMMMM"), "a changed font list is used",
        dpi);
}

int main(int argc, char **argv) {
  int dpi = argc > 1 ? atoi(argv[1]) : 0;
  App *app = calloc(1, sizeof *app);
  setvbuf(stdout, NULL, _IONBF, 0);
  app->w = WIDTH;
  app->h = HEIGHT;
  app->title = "Ziran scale test";
  app->nfontstacks = app->fontstack_len[0] = 1;
  strcpy(app->fontstacks[0][0], "Arial");

  open_window(app, 1, PlatformRendererCpu);
  int width = WIDTH, height = HEIGHT;
  drain(&width, &height);
  int own = (int)GetDpiForWindow(window);
  if (!dpi) {
    dpi = own;
  }
  check(own == dpi && size_is(dpi, WIDTH, HEIGHT) && width == WIDTH && height == HEIGHT,
        "a new framed window has its layout size", dpi);
  check(!(GetWindowLongW(window, GWL_STYLE) & WS_MAXIMIZEBOX),
        "the default window has no maximize button", dpi);
  int before = display_changes;
  SendMessageW(window, WM_DISPLAYCHANGE, 32, MAKELPARAM(1280, 1024));
  check(display_changes == before + 1, "display change rechecks the refresh rate", dpi);
  check_pointer(dpi);
  check_media(dpi);
  check_wheel(dpi);
  check_late_font(app, dpi);
  check(platform_window_bounds(10, 20, 300, 200) && size_is(dpi, 300, 200),
        "platform_window_bounds takes layout units", dpi);
  platform_apply(app);
  check(size_is(dpi, 300, 200), "a stale frame preserves the pending resize", dpi);
  drain(&width, &height);
  app->w = 320;
  app->h = 240;
  platform_apply(app);
  check(size_is(dpi, 320, 240), "a new scene size resizes a normal window", dpi);
  check(platform_window_bounds(10, 20, 300, 200) && size_is(dpi, 300, 200),
        "the window is back at 300 by 200", dpi);
  check_live_resize(app, dpi);
  app->w = WIDTH;
  app->h = HEIGHT;
  platform_close();

  open_window(app, 0, 0);
  drain(&width, &height);
  static const int others[] = {120, 144, 192, 96, 144};
  for (int i = 0; i < 5; i++) {
    /* The same scale again changes nothing, so there is nothing to see. */
    if (others[i] != (int)lroundf(windows_gpu_capture()->scale * 96)) {
      move_to_scale(others[i]);
      check_pointer(others[i]);
    }
  }
  SetWindowPos(window, NULL, 0, 0, 500, 333, SWP_NOMOVE | SWP_NOZORDER);
  drain(&width, &height);
  check(width == 334 && height == 222, "a resize reports layout units, rounded up",
        144);
  platform_close();
  free(app);
  printf(failures ? "%d checks failed\n" : "all scale checks passed\n", failures);
  return failures != 0;
}
