/* Supplemental Linux checks for X11 handle and selection ownership. */
#include <raylib.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  InitWindow(64, 40, "Checking X11");
  if (!IsWindowReady()) {
    return 1;
  }
  unsigned long *handle = GetWindowHandle();
  if (!handle || !*handle) {
    return 2;
  }
  unsigned long original = *handle;
  printf("monitor %d %d %d %d %d\n", GetMonitorWidth(0), GetMonitorHeight(0),
         GetMonitorPhysicalWidth(0), GetMonitorPhysicalHeight(0),
         GetMonitorRefreshRate(0));
  fflush(stdout);
  int missing = GetMonitorCount();
  if (GetMonitorPhysicalWidth(missing) || GetMonitorPhysicalHeight(missing) ||
      GetMonitorRefreshRate(missing)) {
    return 9;
  }
  SetWindowSize(92, 44);
  BeginDrawing();
  ClearBackground(BLUE);
  EndDrawing();
  if (GetWindowHandle() != handle || *handle != original) {
    return 3;
  }
  Image first = GetClipboardImage();
  Image second = GetClipboardImage();
  if (!IsImageValid(first) || !IsImageValid(second) || first.data == second.data) {
    return 4;
  }
  Color a = GetImageColor(first, 0, 0);
  UnloadImage(first);
  Color b = GetImageColor(second, 1, 0);
  printf("GetClipboardImage %d %d %d %d %d %d %d %d %d %d\n", second.width,
         second.height, a.r, a.g, a.b, a.a, b.r, b.g, b.b, b.a);
  UnloadImage(second);
  for (int i = 0; i < 8; i++) {
    PollInputEvents();
    WaitTime(.005);
  }
  EnableEventWaiting();
  SetWindowTitle(TextFormat("Waiting %u", (unsigned)original));
  double longest = 0;
  for (int i = 0; i < 1000; i++) {
    BeginDrawing();
    double start = GetTime();
    EndDrawing();
    double elapsed = GetTime() - start;
    if (elapsed > longest) {
      longest = elapsed;
    }
    if (IsKeyPressed(KEY_A)) {
      break;
    }
  }
  if (!IsKeyPressed(KEY_A) || longest < 0.15) {
    return 5;
  }
  DisableEventWaiting();
  for (int i = 0; i < 8; i++) {
    BeginDrawing();
    EndDrawing();
  }
  if (GetWindowHandle() != handle || *handle != original) {
    return 6;
  }
  const char *text = GetClipboardText();
  if (!text || strcmp(text, "External ▲ 😀\nline two")) {
    return 7;
  }
  SetClipboardText("Replacement");
  text = GetClipboardText();
  if (!text || strcmp(text, "Replacement")) {
    return 8;
  }
  CloseWindow();
#ifndef RAYLIB_REFERENCE
  if (*handle || GetWindowHandle()) {
    return 10;
  }
#endif
  return 0;
}
