#include <ziran_value.h>
#include "../../modules/wasm4/wasm4.h"

/* A real, bounded cartridge. The frontend calls play and inspects its state. */
static unsigned frames;
static zx_value close_player, pending;

static void cart_start(void) {
  frames = 0;
  pending = zxv_promise_with_resolvers();
  *DRAW_COLORS = 0x0002;
}

static zx_value snapshot(void);

static void cart_update(void) {
  frames++;
  rect(3, 5, 6, 4);
  hline(20, 20, 4);
  if (frames == 2) {
    zxv_call0(close_player);
    zxv_call1(zxv_get(pending, zxv_string("resolve")), snapshot());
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

/* Return observations only; each frontend owns the expected frame/pixel values. */
static zx_value snapshot(void) {
  const int coordinates[][2] = {{3, 5},   {8, 8},   {9, 8}, {20, 20},
                                {23, 20}, {24, 20}, {0, 0}};
  zx_value text = zxv_to_string(zxv_number(cart_frames()));
  for (unsigned i = 0; i < sizeof coordinates / sizeof coordinates[0]; i++) {
    text = zxv_concat(text, zxv_string(","));
    text = zxv_concat(text, zxv_to_string(zxv_number(
                                cart_pixel(coordinates[i][0], coordinates[i][1]))));
  }
  return text;
}

static zx_value completed(void) {
  return zxv_get(pending, zxv_string("promise"));
}

static zx_value cartridge(void) {
  return zxv_record("start", zxv_callback(cart_start), "update",
                    zxv_callback(cart_update), "frames", zxv_callback(cart_frames),
                    "pixel", zxv_callback(cart_pixel), "completed",
                    zxv_callback(completed));
}

static void zx_module_init(void) {
  close_player = zxv_import("../../modules/wasm4/provider.c", "w4_close");
  zxv_type_source("export declare function cartridge(): { start(): void; update(): "
                  "void; frames(): number; pixel(x: number, y: number): number; "
                  "completed(): Promise<string> };\n");
  zxv_export("cartridge", zxv_callback(cartridge));
}
