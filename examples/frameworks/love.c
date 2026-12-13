#include <math.h>
#include <zx.h>

#define LOVE(name) zx_import("../../modules/love/love", #name)
#define graphics(name, ...) zx_call(zx_get(LOVE(graphics), #name), __VA_ARGS__)

static double angle;
static double speed = 1;

static void load(void) {
  zx_call(zx_get(LOVE(window), "setMode"), 720, 360);
  graphics(setBackgroundColor, 0.05, 0.08, 0.18);
}

static void reverse(void) {
  speed = -speed;
}

static void update(double dt) {
  angle += dt * speed;
}

static void draw(void) {
  graphics(setColor, 1, 0.75, 0.26);
  graphics(circle, "fill", 360, 180, 32);
  for (int i = 1; i <= 3; i++) {
    double radius = 30 + i * 40;
    double phase = angle * 2 / i + i * 2;
    graphics(setColor, 0.2, 0.31, 0.47);
    graphics(circle, "line", 360, 180, radius);
    graphics(setColor, 0.2 * i, 0.95, 1);
    graphics(circle, "fill", 360 + radius * cos(phase), 180 + radius * sin(phase),
             5 + i * 3);
  }
}

int main(void) {
  Value love = zx_call(LOVE(open));
  zx_set(love, "load", load);
  zx_set(love, "mousepressed", reverse);
  zx_set(love, "update", update);
  zx_set(love, "draw", draw);
  zx_call(LOVE(run));
  return 0;
}
