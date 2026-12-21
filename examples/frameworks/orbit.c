#include <zx.h>

#define LOVE(name) zx_import("ziran/love/love", #name)

static void load(Value app) {
  zx_method(app, "load");
}

static void reverse(Value app) {
  zx_method(app, "mousepressed");
}

static void update(Value app, double dt) {
  zx_method(app, "update", dt);
}

static void draw(Value app) {
  zx_method(app, "draw");
}

static void launch(Value app) {
  Value game = zx_call(LOVE(open));
  zx_set(game, "load", zx_bind(load, app));
  zx_set(game, "mousepressed", zx_bind(reverse, app));
  zx_set(game, "update", zx_bind(update, app));
  zx_set(game, "draw", zx_bind(draw, app));
  zx_call(LOVE(run));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "launch", zxv_callback(launch));
  zx_set(api, "open", LOVE(open));
  zx_set(api, "run", LOVE(run));
  zx_set(api, "graphics", LOVE(graphics));
  zx_set(api, "window", LOVE(window));
  zxv_export("Love", api);
}
