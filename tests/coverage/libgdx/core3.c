#include "../../../modules/math/ziran_vector3.h"
#include <zx.h>

int main(void) {
  ZxMathVec3 a = zx_vec3(1, 2, 3), b = zx_vec3(-2, 4, 1);
  ZxMathVec3 sum = zx_vec3_add(a, b), difference = zx_vec3_sub(a, b);
  ZxMathVec3 cross = zx_vec3_cross(a, b), scaled = zx_vec3_scale(a, -2);
  ZxMathVec3 unit = zx_vec3_unit(zx_vec3(0, 3, 4));
  ZxMathVec3 zero = zx_vec3_unit(zx_vec3(0, 0, 0));
  int ok = sum.x == -1 && sum.y == 6 && sum.z == 4 && difference.x == 3 &&
           difference.y == -2 && difference.z == 2 && cross.x == -10 && cross.y == -7 &&
           cross.z == 8 && zx_vec3_dot(a, b) == 9 && zx_vec3_dot(a, cross) == 0 &&
           zx_vec3_dot(b, cross) == 0 && scaled.x == -2 && scaled.z == -6 &&
           fabs(unit.y - 0.6) < 1e-12 && fabs(unit.z - 0.8) < 1e-12 &&
           fabs(zx_vec3_length(unit) - 1) < 1e-12 && zero.x == 0 && zero.y == 0 &&
           zero.z == 0;
  zxv_print(zxv_number(ok));
  return ok ? 0 : 1;
}
