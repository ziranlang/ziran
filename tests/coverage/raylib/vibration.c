/* Exercise the same calls against the SDL backend and the portable adapter. */
#ifndef RAYLIB_REFERENCE
#include <raylib.h>
#include <stdio.h>
#include <string.h>

static void advance(int milliseconds) {
  WaitTime(milliseconds / 1000.0);
  PollInputEvents();
}
#endif

static void exercise(void) {
  SetGamepadVibration(0, 0.4f, 0.7f, -1.0f);
  SetGamepadVibration(0, 0.4f, 0.7f, 0.0f);
  SetGamepadVibration(1, 0.4f, 0.7f, 0.5f);
  SetGamepadVibration(0, 0.5f, 0.25f, 0.4f);
  SetGamepadVibration(0, -0.25f, 1.2f, 0.4f);
  SetGamepadVibration(0, 1.0f, 0.0f, 0.03f);
  advance(100);
  puts("after short effect");
  fflush(stdout);
  SetGamepadVibration(0, 0.125f, 0.875f, 4.5f);
  advance(500);
  puts("during capped effect");
  fflush(stdout);
  advance(1650);
  puts("after capped effect");
  fflush(stdout);
}

#ifndef RAYLIB_REFERENCE
int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetGamepadVibration(0, 1, 1, 1);
  InitWindow(80, 80, "Haptics");
  PollInputEvents();
  if (!IsGamepadAvailable(0) || strcmp(GetGamepadName(0), "Private haptics") ||
      IsGamepadAvailable(1)) {
    return 1;
  }
  SetGamepadVibration(-1, 1, 1, 1);
  SetGamepadVibration(4, 1, 1, 1);
  exercise();
  CloseWindow();
  SetGamepadVibration(0, 1, 1, 1);
  return 0;
}
#endif
