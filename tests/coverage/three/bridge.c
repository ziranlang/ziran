#include <ziran_value.h>
#include <assert.h>
#define THREE(name) zxv_import("./build/three.zx", #name)
#define FIELD(x, k) zxv_get(x, zxv_string(#k))
#define NUM(x) zxv_number(x)

int main(void) {
  assert(zxv_equal(THREE(REVISION), zxv_string("180")) &&
         zxv_equal(THREE(DoubleSide), NUM(2)));
  zx_value points =
      zxv_list(NUM(0), NUM(0), NUM(0), NUM(1), NUM(1), NUM(0), NUM(-1), NUM(1), NUM(0));
  zx_value a = zxv_call2(THREE(Float32BufferAttribute), points, NUM(3));
  zxv_invoke(FIELD(a, setXYZ), NUM(1), NUM(4), NUM(2), NUM(0));
  zx_value shape = zxv_call0(THREE(BufferGeometry));
  zxv_call2(FIELD(shape, setAttribute), zxv_string("position"), a);
  zxv_call1(FIELD(shape, setIndex), zxv_list(NUM(0), NUM(1), NUM(2)));
  zxv_call3(FIELD(shape, scale), NUM(2), NUM(2), NUM(1));
  zx_value m = zxv_call2(
      THREE(Mesh), shape,
      zxv_call1(THREE(MeshBasicMaterial),
                zxv_record("color", zxv_string("#3388ff"), "side", THREE(DoubleSide))));
  zx_value scene = zxv_call0(THREE(Scene));
  zxv_call1(FIELD(scene, add), m);
  zx_value geometry = FIELD(zxv_get(FIELD(scene, children), NUM(0)), geometry);
  zx_value position = zxv_call1(FIELD(geometry, getAttribute), zxv_string("position"));
  zx_value ix = zxv_call0(FIELD(shape, getIndex));
  zx_value renderer = zxv_call0(THREE(WebGLRenderer));
  zx_value camera = zxv_call0(THREE(PerspectiveCamera));
  zxv_call3(FIELD(FIELD(camera, position), set), NUM(0), NUM(0), NUM(4));
  zxv_call2(FIELD(renderer, render), scene, camera);
  zx_value stats = FIELD(FIELD(renderer, info), render);
  zxv_print(zxv_json_stringify(zxv_list(zxv_call1(FIELD(position, getX), NUM(1)),
                                        zxv_call1(FIELD(ix, getX), NUM(2)),
                                        FIELD(stats, calls), FIELD(stats, triangles))));
  zxv_call0(FIELD(renderer, dispose));
  return 0;
}
