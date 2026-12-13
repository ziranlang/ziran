#include <math.h>
#include <ziran_value.h>

#define LOVE(name) zxv_import("../../modules/love/love", #name)
#define GRAPHICS(name) zxv_get(LOVE(graphics), zxv_string(#name))

static double angle;
static double speed = 1;

static zx_value load(zx_value context, zx_value args) {
  zxv_call2(zxv_get(LOVE(window), zxv_string("setMode")), zxv_number(720),
            zxv_number(360));
  zxv_call3(GRAPHICS(setBackgroundColor), zxv_number(0.05), zxv_number(0.08),
            zxv_number(0.18));
  return zxv_undefined();
}

static zx_value reverse(zx_value context, zx_value args) {
  speed = -speed;
  return zxv_undefined();
}

static zx_value update(zx_value context, zx_value args) {
  double dt = zxv_as_number(zxv_get(args, zxv_number(0)));
  angle += dt * speed;
  return zxv_undefined();
}

static void color(double r, double g, double b) {
  zxv_call3(GRAPHICS(setColor), zxv_number(r), zxv_number(g), zxv_number(b));
}

static void circle(zx_value mode, double x, double y, double radius) {
  zxv_invoke(GRAPHICS(circle), mode, zxv_number(x), zxv_number(y), zxv_number(radius));
}

static zx_value draw(zx_value context, zx_value args) {
  color(1, 0.75, 0.26);
  circle(zxv_string("fill"), 360, 180, 32);
  for (int i = 1; i <= 3; i++) {
    double radius = 30 + i * 40;
    double phase = angle * 2 / i + i * 2;
    color(0.2, 0.31, 0.47);
    circle(zxv_string("line"), 360, 180, radius);
    color(0.2 * i, 0.95, 1);
    circle(zxv_string("fill"), 360 + radius * cos(phase), 180 + radius * sin(phase),
           5 + i * 3);
  }
  return zxv_undefined();
}

int main(void) {
  zx_value love = zxv_call0(LOVE(open));
  zxv_set(love, zxv_string("load"), zxv_bind(load, zxv_undefined()));
  zxv_set(love, zxv_string("mousepressed"), zxv_bind(reverse, zxv_undefined()));
  zxv_set(love, zxv_string("update"), zxv_bind(update, zxv_undefined()));
  zxv_set(love, zxv_string("draw"), zxv_bind(draw, zxv_undefined()));
  zxv_call0(LOVE(run));
  return 0;
}
