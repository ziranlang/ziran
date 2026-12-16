/* Browser platform limits. Never use these results as successful hardware reads. */
#include <raylib.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  InitWindow(64, 48, "Browser permissions");
  if (!IsWindowReady()) {
    abort();
  }
  PollInputEvents();
  Image image = GetClipboardImage();
  const char *text = GetClipboardText();
  printf("denied %d %d %d\n", text == NULL, image.data == NULL, !IsImageValid(image));
  UnloadImage(image);
  printf("unavailable %d %d %d %d\n", GetWindowHandle() == NULL,
         GetMonitorPhysicalWidth(0), GetMonitorPhysicalHeight(0),
         GetMonitorRefreshRate(0));
  if (IsGamepadAvailable(0)) {
    abort();
  }
  SetGamepadVibration(0, 1, 1, .1f);
  printf("disconnected %d\n", IsGamepadAvailable(0));
  CloseWindow();
  return 0;
}
