#include "wasm4.h"

static const uint8_t star[] = {0x18, 0x18, 0x3c, 0xff, 0xff, 0x3c, 0x18, 0x18};
static int x = 76, y = 78, frame;
static uint8_t previous;

void start(void) {
  PALETTE[0] = 0x101930;
  PALETTE[1] = 0x394577;
  PALETTE[2] = 0x75dbc6;
  PALETTE[3] = 0xffdf88;
}

void update(void) {
  uint8_t pad = *GAMEPAD1;
  if ((pad & BUTTON_1) && !(previous & BUTTON_1)) {
    tone(440 | (880 << 16), 4 | (6 << 8), 35, TONE_TRIANGLE);
  }
  previous = pad;
  if ((pad & BUTTON_LEFT) && x > 0) {
    x--;
  }
  if ((pad & BUTTON_RIGHT) && x < 152) {
    x++;
  }
  if ((pad & BUTTON_UP) && y > 0) {
    y--;
  }
  if ((pad & BUTTON_DOWN) && y < 152) {
    y++;
  }
  *DRAW_COLORS = 2;
  for (int i = 0; i < 35; ++i) {
    hline((i * 31 + frame / 2) % 160, (i * 47) % 160, 2);
  }
  *DRAW_COLORS = 3;
  text("STAR DRIFT", 40, 16);
  text("ARROWS + X", 40, 136);
  *DRAW_COLORS = 0x32;
  oval(53, 55, 54, 54);
  *DRAW_COLORS = pad & BUTTON_1 ? 0x30 : 0x40;
  blit(star, x, y, 8, 8, BLIT_1BPP);
  frame++;
}
