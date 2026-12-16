#include <ziran_value.h>
#include "../../modules/wasm4/wasm4.h"

/* A real, bounded cartridge. The frontend calls play and inspects its state. */
static unsigned frames;
static zx_value quit;

static void cart_start(void) {
  frames = 0;
  *DRAW_COLORS = 0x0002;
}

static void cart_update(void) {
  frames++;
  rect(3, 5, 6, 4);
  hline(20, 20, 4);
  if (frames == 2) {
    zxv_call0(quit);
  }
}

static double cart_frames(void) {
  return frames;
}

static double cart_pixel(double x, double y) {
  int column = (int)x, row = (int)y;
  if (column < 0 || column >= SCREEN_SIZE || row < 0 || row >= SCREEN_SIZE) {
    zxv_throw(zxv_string("Cartridge pixel is outside the framebuffer"));
    return 0;
  }
  return (FRAMEBUFFER[row * 40 + column / 4] >> ((column & 3) * 2)) & 3;
}

static zx_value cartridge(void) {
  return zxv_record("start", zxv_callback(cart_start), "update",
                    zxv_callback(cart_update), "frames", zxv_callback(cart_frames),
                    "pixel", zxv_callback(cart_pixel));
}

static void zx_module_init(void) {
  quit = zxv_get(zxv_import("../../modules/love/love.ts", "event"), zxv_string("quit"));
  zxv_export("cartridge", zxv_callback(cartridge), "() => any");
}
