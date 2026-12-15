/* Use SDL's real joystick and game controller paths with a virtual endpoint. */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>

static int SDLCALL rumble(void *state, Uint16 low, Uint16 high) {
  (void)state;
  printf("motors %u %u\n", (unsigned)low, (unsigned)high);
  fflush(stdout);
  return 0;
}

static void attach(void) {
  if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) || SDL_NumJoysticks() != 0) {
    fprintf(stderr, "The vibration test requires an empty SDL device list\n");
    exit(1);
  }
  SDL_VirtualJoystickDesc desc = {0};
  desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
  desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
  desc.naxes = SDL_CONTROLLER_AXIS_MAX;
  desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
  desc.name = "Private haptics";
  desc.Rumble = rumble;
  if (SDL_JoystickAttachVirtualEx(&desc) != 0 || !SDL_JoystickIsVirtual(0) ||
      !SDL_IsGameController(0)) {
    fprintf(stderr, "Could not attach the virtual gamepad: %s\n", SDL_GetError());
    exit(1);
  }
}

static void detach(void) {
  SDL_JoystickDetachVirtual(0);
  SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

#ifdef RAYLIB_REFERENCE
/* Only the fields accessed by SetGamepadVibration in raylib 6.2. */
#define MAX_GAMEPADS 4
#define MAX_GAMEPAD_VIBRATION_TIME 2.0f

static struct {
  struct {
    struct {
      int ready[MAX_GAMEPADS];
    } Gamepad;
  } Input;
} CORE;

static struct {
  SDL_GameController *gamepad[MAX_GAMEPADS];
} platform;

#include "vibration-reference.h"

static void advance(int milliseconds) {
  SDL_Delay(milliseconds);
  SDL_JoystickUpdate();
}

#include "vibration.c"

int main(void) {
  attach();
  platform.gamepad[0] = SDL_GameControllerOpen(0);
  if (!platform.gamepad[0]) {
    return 1;
  }
  CORE.Input.Gamepad.ready[0] = 1;
  exercise();
  SDL_GameControllerClose(platform.gamepad[0]);
  detach();
  return 0;
}
#else
#include "services.h"
void zx_window_prepare(ZxRuntime *, void *);

void vibration_prepare(ZxRuntime *runtime, void *platform) {
  attach();
  zx_window_prepare(runtime, platform);
}

__attribute__((destructor)) static void cleanup(void) {
  detach();
}
#endif
