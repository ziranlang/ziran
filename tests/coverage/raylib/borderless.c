/* Borderless desktop mode preserves the monitor resolution. Run this in its
 * own document so the browser starts with fresh user activation. */
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>

static int desktop(void) {
  Vector2 pos = GetWindowPosition();
  return IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) && !IsWindowFullscreen() &&
         pos.x == 0 && pos.y == 0 && GetScreenWidth() == GetMonitorWidth(0) &&
         GetScreenHeight() == GetMonitorHeight(0);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_ALWAYS_RUN);
  InitWindow(192, 124, "Borderless window");
  if (!IsWindowReady()) {
    return 1;
  }
  PollInputEvents();
  int width = GetMonitorWidth(0), height = GetMonitorHeight(0);
  Vector2 origin = GetWindowPosition();
  int prior = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
  ToggleBorderlessWindowed();
#ifndef RAYLIB_REFERENCE
  if (zx_truth(zr_window_query("fullscreenPending", 0, 0))) {
    printf("ToggleBorderlessWindowed %d %d %d pending\n", prior, width, height);
    return 0;
  }
#endif
  double deadline = GetTime() + 4;
  do {
    PollInputEvents();
    if (desktop()) {
      break;
    }
    WaitTime(0.005);
  } while (GetTime() < deadline);
#ifdef RAYLIB_REFERENCE
  if (prior || !desktop() || width != GetMonitorWidth(0) ||
      height != GetMonitorHeight(0)) {
    abort();
  }
#endif
  printf("ToggleBorderlessWindowed %d %d %d %d %d %d\n", prior, width, height,
         desktop(), GetScreenWidth(), GetScreenHeight());
  ToggleBorderlessWindowed();
  deadline = GetTime() + 4;
  do {
    PollInputEvents();
    Vector2 pos = GetWindowPosition();
    if (!IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) && !IsWindowFullscreen() &&
        GetScreenWidth() == 192 && GetScreenHeight() == 124 && origin.x == pos.x &&
        origin.y == pos.y) {
      CloseWindow();
      return 0;
    }
    WaitTime(0.005);
  } while (GetTime() < deadline);
  CloseWindow();
  return 1;
}
