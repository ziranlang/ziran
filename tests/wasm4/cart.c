#include "../../modules/wasm4/wasm4.h"
#include <zx.h>
#include <string.h>
static int checked;

void start(void) {
  unsigned char legacy[1024] = {0};
  int migrated = diskr(legacy, sizeof legacy) == sizeof legacy;
  for (unsigned i = 0; i < sizeof legacy; i++) {
    if (legacy[i] != (unsigned char)i) {
      migrated = 0;
    }
  }
  trace(migrated ? "W4_MIGRATION_OK" : "W4_MIGRATION_FAIL");
  unsigned char data[] = {0, 255, 128, 1, 65};
  unsigned char readback[5] = {0};
  if (diskw(data, sizeof data) != sizeof data ||
      diskr(readback, sizeof readback) != sizeof readback ||
      memcmp(data, readback, sizeof data)) {
    trace("W4_SAVE_FAIL");
  } else {
    trace("W4_SAVE_OK");
  }
  PALETTE[0] = 0x123456;
  PALETTE[1] = 0xabcdef;
}

void update(void) {
  *DRAW_COLORS = 2;
  rect(10, 10, 20, 20);
  if (!checked &&
      (*GAMEPAD1 & (BUTTON_1 | BUTTON_RIGHT)) == (BUTTON_1 | BUTTON_RIGHT) &&
      *MOUSE_X == 30 && *MOUSE_Y == 40 && (*MOUSE_BUTTONS & 2)) {
    tone(440, 2, 25, TONE_TRIANGLE);
    tone(220, 2, 25, TONE_TRIANGLE);
    checked = 1;
    trace("W4_INPUT_AUDIO_OK");
  }
  if (checked == 1 && !(*GAMEPAD1 & (BUTTON_1 | BUTTON_RIGHT)) &&
      !(*MOUSE_BUTTONS & 2)) {
    checked = 2;
    trace("W4_RELEASE_OK");
    zxv_call0(zxv_import("../../modules/wasm4/provider.c", "w4_close"));
  }
}
