#include <zx.h>

static zx_value love, canvas;
static int frames;

/* Prints three values with spaces between them. */
static void show(zx_value name, zx_value first, zx_value second) {
  zx_value line = zx_method(name, "concat", " ", zx_text(first));
  if (!zxv_equal(second, zxv_undefined())) {
    line = zx_method(line, "concat", " ", zx_text(second));
  }
  zxv_print(line);
}

#define LOVE(name) zx_import("ziran/love/love", name)

static zx_value keypressed(zx_value key, zx_value scancode, zx_value isrepeat) {
  (void)scancode;
  show(zx("key"), key, isrepeat);
  return zxv_undefined();
}

static zx_value update(zx_value dt) {
  (void)dt;
  frames++;
  if (frames == 2) {
    zx_value filesystem = LOVE("filesystem"), math = LOVE("math");
    zx_method(LOVE("window"), "setTitle", "Game");
    show(zx("title"), zx_method(LOVE("window"), "getTitle"), zxv_undefined());
    zx_method(filesystem, "setIdentity", "ziran-love-languages");
    zx_method(filesystem, "write", "note.txt", "saved");
    show(zx("file"), zx_get(zx_method(filesystem, "read", "note.txt"), 0),
         zxv_undefined());
    zx_method(math, "setRandomSeed", 7);
    double roll = zxv_as_number(zx_method(math, "random", 6));
    show(zx("random"), zx_bool(roll >= 1 && roll <= 6), zxv_undefined());
    zx_method(LOVE("event"), "push", "keypressed", "b", "b", zx_bool(0));
  }
  if (frames == 5) {
    zx_method(LOVE("event"), "quit");
  }
  return zxv_undefined();
}

static zx_value draw(void) {
  if (frames != 2) {
    return zxv_undefined();
  }
  zx_value graphics = LOVE("graphics");
  canvas = zx_method(graphics, "newCanvas", 32, 32);
  zx_method(graphics, "setCanvas", canvas);
  zx_method(graphics, "setColor", 1, 0, 0);
  const int square[] = {0, 0, 32, 0, 32, 32, 0, 32};
  zx_value points = zxv_array();
  for (int i = 0; i < 8; i++) {
    zx_method(points, "push", square[i]);
  }
  zx_method(graphics, "polygon", "fill", points);
  zx_method(graphics, "setColor", 0, 0, 1);
  zx_method(graphics, "ellipse", "fill", 16, 16, 8, 8);
  zx_method(graphics, "setCanvas");
  zx_value pixels = zx_method(canvas, "newImageData");
  zx_value corner = zx_method(pixels, "getPixel", 2, 2);
  show(zx("corner"), zx_get(corner, 0), zx_get(corner, 2));
  zx_value middle = zx_method(pixels, "getPixel", 16, 16);
  show(zx("middle"), zx_get(middle, 0), zx_get(middle, 2));
  return zxv_undefined();
}

int main(void) {
  /* Keep the UI provider reachable when startup is selected through a record. */
  zx_value callbacks = zx_object();
  zx_set(callbacks, "start", LOVE("open"));
  love = zxv_call0(zx_get(callbacks, "start"));
  zx_set(love, "keypressed", zxv_callback(keypressed));
  zx_set(love, "update", zxv_callback(update));
  zx_set(love, "draw", zxv_callback(draw));
  zxv_call0(LOVE("run"));
  return 0;
}
