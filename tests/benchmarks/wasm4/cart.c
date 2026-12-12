#include "wasm4.h"

static const uint8_t tiles[] = {0x1b, 0xe4, 0x6c, 0x39, 0xb1, 0x4e, 0xc6, 0x93,
                                0x93, 0xc6, 0x4e, 0xb1, 0x39, 0x6c, 0xe4, 0x1b};

void update(void) {
  *SYSTEM_FLAGS = SYSTEM_PRESERVE_FRAMEBUFFER;
}

void reset(void) {
  for (int i = 0; i < 6400; i++) {
    FRAMEBUFFER[i] = 0;
  }
}

void draw(int task, int seed) {
  for (int i = 0; i < 96; i++) {
    int x = (i * 37 + seed * 3) % 168 - 8;
    int y = (i * 19 + seed * 5) % 168 - 8;
    *DRAW_COLORS = 0x40 | (2 + i % 2);
    switch (task) {
    case 0:
      hline(x, y, 48);
      break;
    case 1:
      vline(x, y, 48);
      break;
    case 2:
      line(x, y, 80, 80);
      break;
    case 3:
      rect(x, y, 13, 9);
      break;
    case 4:
      oval(x, y, 13, 9);
      break;
    case 5:
      blit(tiles, x, y, 8, 8, (i % 8) * 2);
      break;
    case 6:
      *DRAW_COLORS = 0x4321;
      blit(tiles, x, y, 8, 8, BLIT_2BPP | ((i % 8) * 2));
      break;
    case 7:
      blitSub(tiles, x, y, 5, 4, 1, 2, 8, BLIT_2BPP | ((i % 8) * 2));
      break;
    case 8:
      text("ZX", x, y);
      break;
    }
  }
}

unsigned checksum(void) {
  unsigned sum = 5381;
  for (int i = 0; i < 6400; i++) {
    sum = (sum * 33) ^ FRAMEBUFFER[i];
  }
  return sum;
}
