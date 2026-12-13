#include <zx.h>

#define THREE(name) zx_import("../../modules/three/three", #name)

static int spinning = 1;
static double last, angle;

static void toggle(void) {
  spinning = !spinning;
}

static void frame(Value stack, double now) {
  if (spinning && last > 0) {
    angle += (now - last) / 1000;
    zx_set(zx_get(stack, "rotation"), "y", angle);
  }
  last = now;
}

Value zx_view(void) {
  Value scene = zx_call(THREE(Scene));
  Value stack = zx_call(THREE(Group));
  Value light = zx_call(THREE(DirectionalLight), "#fff6e6", 3);
  zx_call(zx_get(zx_get(light, "position"), "set"), 3, 5, 4);
  Value ambient = zx_call(THREE(AmbientLight), "#ffffff", 0.8);
  zx_call(zx_get(scene, "add"), stack, light, ambient);

  const char *colors[] = {"#167eaa", "#1fbaad", "#ffae45", "#ff624d"};
  for (int i = 0; i < 4; i++) {
    Value box = zx_call(THREE(BoxGeometry), 1.8, 0.32, 1.8);
    Value material = zx_call(THREE(MeshStandardMaterial), zx_props("color", colors[i]));
    Value tile = zx_call(THREE(Mesh), box, material);
    zx_set(zx_get(tile, "position"), "y", (i - 1.5) * 0.48);
    zx_set(zx_get(tile, "rotation"), "y", i * 0.36);
    zx_call(zx_get(stack, "add"), tile);
  }

  Value camera = zx_props("position", zx_list(0, 2.4, 4.5), "fov", 40);
  Value canvas = zx_call(zx_import("../../modules/three/fiber", "Canvas"),
                         zx_props("style", "height:320px;display:block", "camera",
                                  camera, "onClick", toggle, "onFrame",
                                  zx_bind(frame, stack), "children", zx_list(scene)));
  return zx_props("tag", "window", "props",
                  zx_props("title", "Twisted stack", "w", 720, "h", 320), "children",
                  zx_list(canvas));
}
