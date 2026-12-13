#include <ziran_value.h>

#define THREE(name) zxv_import("../../modules/three/three", #name)
#define field(object, name) zxv_get(object, zxv_string(#name))

static int spinning = 1;
static double last, angle;

static zx_value toggle(zx_value context, zx_value args) {
  spinning = !spinning;
  return zxv_undefined();
}

static zx_value frame(zx_value stack, zx_value args) {
  double now = zxv_as_number(zxv_get(args, zxv_number(0)));
  if (spinning && last > 0) {
    angle += (now - last) / 1000;
    zxv_set(field(stack, rotation), zxv_string("y"), zxv_number(angle));
  }
  last = now;
  return zxv_undefined();
}

zx_value zx_view(void) {
  zx_value scene = zxv_call0(THREE(Scene));
  zx_value stack = zxv_call0(THREE(Group));
  zx_value light =
      zxv_call2(THREE(DirectionalLight), zxv_string("#fff6e6"), zxv_number(3));
  zxv_call3(field(field(light, position), set), zxv_number(3), zxv_number(5),
            zxv_number(4));
  zx_value ambient =
      zxv_call2(THREE(AmbientLight), zxv_string("#ffffff"), zxv_number(0.8));
  zxv_call3(field(scene, add), stack, light, ambient);

  zx_value colors = zxv_list(zxv_string("#167eaa"), zxv_string("#1fbaad"),
                             zxv_string("#ffae45"), zxv_string("#ff624d"));
  for (int i = 0; i < 4; i++) {
    zx_value box = zxv_call3(THREE(BoxGeometry), zxv_number(1.8), zxv_number(0.32),
                             zxv_number(1.8));
    zx_value options = zxv_record("color", zxv_get(colors, zxv_number(i)));
    zx_value tile =
        zxv_call2(THREE(Mesh), box, zxv_call1(THREE(MeshStandardMaterial), options));
    zxv_set(field(tile, position), zxv_string("y"), zxv_number((i - 1.5) * 0.48));
    zxv_set(field(tile, rotation), zxv_string("y"), zxv_number(i * 0.36));
    zxv_call1(field(stack, add), tile);
  }

  zx_value position = zxv_list(zxv_number(0), zxv_number(2.4), zxv_number(4.5));
  zx_value canvas =
      zxv_call1(zxv_import("../../modules/three/fiber", "Canvas"),
                zxv_record("style", zxv_string("height:320px;display:block"), "camera",
                           zxv_record("position", position, "fov", zxv_number(40)),
                           "onClick", zxv_bind(toggle, zxv_undefined()), "onFrame",
                           zxv_bind(frame, stack), "children", zxv_list(scene)));
  return zxv_record("tag", zxv_string("window"), "props",
                    zxv_record("title", zxv_string("Twisted stack"), "w",
                               zxv_number(720), "h", zxv_number(320)),
                    "children", zxv_list(canvas));
}
