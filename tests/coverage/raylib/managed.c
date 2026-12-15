/* Compare mapped state and client area on a private managed display. */
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef RAYLIB_REFERENCE
#include <string.h>
#define Font X11Font
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#undef Font
static Display *display;

static int mapped(void) {
  Atom type;
  int format;
  unsigned long count, after;
  unsigned char *data = NULL;
  int visible = -1;
  XGetWindowProperty(display, DefaultRootWindow(display),
                     XInternAtom(display, "_NET_CLIENT_LIST", False), 0, 128, False,
                     XA_WINDOW, &type, &format, &count, &after, &data);
  if (data && format == 32 && type == XA_WINDOW) {
    for (unsigned long i = 0; i < count; ++i) {
      Window client = ((Window *)data)[i];
      char *title = NULL;
      if (XFetchName(display, client, &title) && title) {
        XWindowAttributes attr;
        if (!strcmp(title, "Managed window") &&
            XGetWindowAttributes(display, client, &attr)) {
          visible = attr.map_state == IsViewable;
        }
        XFree(title);
      }
    }
  }
  if (data) {
    XFree(data);
  }
  return visible;
}
#else
static int mapped(void) {
  zx_value state = zr_window_query("mapped", 0, 0);
  return zxv_is_number(state) ? (int)zx_number(state) : -1;
}
#endif

static int normal(void) {
  return !IsWindowFullscreen() && !IsWindowMaximized() && !IsWindowMinimized() &&
         GetScreenWidth() == 192 && GetScreenHeight() == 124 && mapped() == 1;
}

static int enlarged(void) {
  /* Native window decorations can reserve part of the available height. */
  return GetScreenWidth() == GetMonitorWidth(0) &&
         GetScreenHeight() > GetMonitorHeight(0) * 3 / 4 &&
         GetScreenHeight() <= GetMonitorHeight(0);
}

enum { NORMAL, MAXIMIZED, MINIMIZED };

static int reached(int mode) {
  if (mode == MAXIMIZED) {
    return IsWindowMaximized() && enlarged() && mapped() == 1;
  }
  if (mode == MINIMIZED) {
    return IsWindowMinimized() && mapped() == 0;
  }
  return normal();
}

static void settle(int mode) {
  double deadline = GetTime() + 3;
  do {
    PollInputEvents();
    if (reached(mode)) {
      return;
    }
    WaitTime(0.005);
  } while (GetTime() < deadline);
#ifdef RAYLIB_REFERENCE
  abort();
#endif
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_ALWAYS_RUN);
  InitWindow(192, 124, "Managed window");
  if (!IsWindowReady()) {
    return 1;
  }
#ifdef RAYLIB_REFERENCE
  display = XOpenDisplay(NULL);
  if (!display) {
    return 1;
  }
#endif
  settle(NORMAL);
  int initial = normal();
  MaximizeWindow();
  settle(MAXIMIZED);
  printf("MaximizeWindow %d %d %d %d %d\n", initial, IsWindowMaximized(),
         IsWindowMinimized(), enlarged(), mapped());
  RestoreWindow();
  settle(NORMAL);
  int restored = normal();
  MinimizeWindow();
  settle(MINIMIZED);
  printf("MinimizeWindow %d %d %d %d %d\n", restored, IsWindowMaximized(),
         IsWindowMinimized(), IsWindowHidden(), mapped());
  RestoreWindow();
  settle(NORMAL);
  printf("RestoreWindow %d %d %d %d\n", restored, normal(), GetScreenWidth(),
         GetScreenHeight());
  int prior = IsWindowFullscreen();
  ToggleFullscreen();
#ifndef RAYLIB_REFERENCE
  /* Chromium completes the request after the synchronous C entry yields.
   * The browser driver observes the actual fullscreen element and its buffer. */
  if (zx_truth(zr_window_query("fullscreenPending", 0, 0))) {
    printf("ToggleFullscreen %d pending\n", prior);
    return 0;
  }
#endif
  double deadline = GetTime() + 4;
  while (GetTime() < deadline) {
    PollInputEvents();
    if (IsWindowFullscreen() && GetScreenWidth() == GetMonitorWidth(0) &&
        GetScreenHeight() == GetMonitorHeight(0)) {
      break;
    }
    WaitTime(.005);
  }
#ifdef RAYLIB_REFERENCE
  if (prior || !IsWindowFullscreen() || GetScreenWidth() != GetMonitorWidth(0) ||
      GetScreenHeight() != GetMonitorHeight(0)) {
    abort();
  }
#endif
  printf("ToggleFullscreen %d %d %d %d\n", prior, IsWindowFullscreen(),
         GetScreenWidth(), GetScreenHeight());
  ToggleFullscreen();
  settle(NORMAL);
#ifdef RAYLIB_REFERENCE
  XCloseDisplay(display);
#endif
  CloseWindow();
  return 0;
}
