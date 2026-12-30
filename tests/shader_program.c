/* Run with ./ziran run tests/shader_program.c on a private X display. */
#include "../modules/raylib/raylib.h"
#include <zx.h>

static const char *vertex =
    "#version 330\nin vec3 vertexPosition;\nout vec3 paint;\n"
    "void main(){paint=vertexPosition; gl_Position=vec4(vertexPosition,1.0);}";
static const char *fragment = "#version 330\nin vec3 paint;\nout vec4 result;\n"
                              "void main(){result=vec4(paint,1.0);}";
static const char *mismatch = "#version 330\nin vec2 paint;\nout vec4 result;\n"
                              "void main(){result=vec4(paint,0.0,1.0);}";

int main(void) {
  Value submit = zx_import("ziran/graphics/shader.c", "submitShaderProgram");
  Value drop = zx_import("ziran/graphics/shader.c", "dropShaderProgram");
  InitWindow(64, 64, "Shader link test");
  Value linked = zx_call(submit, 101, "glsl", vertex, fragment);
  Value rejected = zx_call(submit, 102, "glsl", vertex, mismatch);
  Value released = zx_call(drop, 101);
  CloseWindow();
  zxv_print(linked);
  zxv_print(rejected);
  zxv_print(released);
  return !zx_equal(linked, "") || !zx_length(rejected) || !zx_equal(released, "");
}
