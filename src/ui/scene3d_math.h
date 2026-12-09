#ifndef ZIRAN_UI_SCENE3D_MATH_H
#define ZIRAN_UI_SCENE3D_MATH_H

/* Column-major 4x4 matrices, matching OpenGL and three.js Matrix4.elements. */

void mat4_identity(double m[16]);
void mat4_multiply(double out[16], const double a[16], const double b[16]);
int mat4_invert(double out[16], const double m[16]);
void mat4_compose(double out[16], const double position[3], const double rotation[3],
                  const double scale[3]);
void mat4_compose_basis(double out[16], const double position[3], const double basis[9],
                        const double scale[3]);
void mat4_perspective(double out[16], double fov_degrees, double aspect, double near,
                      double far, double zoom);
void mat4_frustum(double out[16], double left, double right, double top, double bottom,
                  double near, double far);
void mat4_orthographic(double out[16], double left, double right, double top,
                       double bottom, double near, double far);
void mat4_to_float(float out[16], const double m[16]);

void vec3_transform_point(double out[3], const double m[16], const double v[3]);
void vec3_transform_direction(double out[3], const double m[16], const double v[3]);
void vec3_project(double out[3], const double m[16], const double v[3]);
double vec3_length(const double v[3]);
int vec3_normalize(double v[3]);

/*
 * Orientation that turns the local forward axis toward target: cameras and
 * lights look down -Z, other objects point +Z at the target (Object3D.lookAt).
 */
void basis_look_at(double basis[9], const double eye[3], const double target[3],
                   int camera);

#endif
