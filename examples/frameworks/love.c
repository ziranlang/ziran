#include <math.h>
#include <ziran_value.h>

#define LOVE(name) zxv_import("../../modules/love/love", #name)
#define GRAPHICS(name) zxv_get(LOVE(graphics), zxv_string(#name))

static double angle;
static double speed = 1;

static void load(void) {
  zxv_call2(zxv_get(LOVE(window), zxv_string("setMode")), zxv_number(720),
            zxv_number(360));
  zxv_call3(GRAPHICS(setBackgroundColor), zxv_number(0.05), zxv_number(0.08),
            zxv_number(0.18));
}

static void reverse(void) {
  speed = -speed;
}

static void update(double dt) {
  angle += dt * speed;
}

static void color(double r, double g, double b) {
  zxv_call3(GRAPHICS(setColor), zxv_number(r), zxv_number(g), zxv_number(b));
}

static void circle(const char *mode, double x, double y, double radius) {
  zxv_invoke(GRAPHICS(circle), zxv_string(mode), zxv_number(x), zxv_number(y),
             zxv_number(radius));
}

static void draw(void) {
  color(1, 0.75, 0.26);
  circle("fill", 360, 180, 32);
  for (int i = 1; i <= 3; i++) {
    double radius = 30 + i * 40;
    double phase = angle * 2 / i + i * 2;
    color(0.2, 0.31, 0.47);
    circle("line", 360, 180, radius);
    color(0.2 * i, 0.95, 1);
    circle("fill", 360 + radius * cos(phase), 180 + radius * sin(phase), 5 + i * 3);
  }
}

int main(void) {
  zx_value love = zxv_call0(LOVE(open));
  zxv_set(love, zxv_string("load"), zxv_callback(load));
  zxv_set(love, zxv_string("mousepressed"), zxv_callback(reverse));
  zxv_set(love, zxv_string("update"), zxv_callback(update));
  zxv_set(love, zxv_string("draw"), zxv_callback(draw));
  zxv_call0(LOVE(run));
  return 0;
}
