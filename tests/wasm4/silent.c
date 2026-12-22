#include "../../modules/wasm4/wasm4.h"
#include <zx.h>

static int checked;

void start(void) {
  PALETTE[0] = 0x123456;
  PALETTE[1] = 0xabcdef;
}

void update(void) {
  *DRAW_COLORS = 2;
  rect(10, 10, 20, 20);
  if (!checked &&
      (*GAMEPAD1 & (BUTTON_1 | BUTTON_RIGHT)) == (BUTTON_1 | BUTTON_RIGHT) &&
      *MOUSE_X == 30 && *MOUSE_Y == 40 && (*MOUSE_BUTTONS & MOUSE_RIGHT)) {
    checked = 1;
    trace("W4_SILENT_INPUT_OK");
  }
  if (checked == 1 && !(*GAMEPAD1 & (BUTTON_1 | BUTTON_RIGHT)) &&
      !(*MOUSE_BUTTONS & MOUSE_RIGHT)) {
    checked = 2;
    trace("W4_RELEASE_OK");
    zxv_call0(zxv_import("../../modules/wasm4/provider.c", "w4_close"));
  }
}
