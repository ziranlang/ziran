#include "scene3d_math.h"

#include <math.h>
#include <string.h>

void mat4_identity(double m[16]) {
  memset(m, 0, 16 * sizeof *m);
  m[0] = m[5] = m[10] = m[15] = 1;
}

void mat4_multiply(double out[16], const double a[16], const double b[16]) {
  double result[16];
  for (int column = 0; column < 4; column++) {
    for (int row = 0; row < 4; row++) {
      double sum = 0;
      for (int k = 0; k < 4; k++) {
        sum += a[k * 4 + row] * b[column * 4 + k];
      }
      result[column * 4 + row] = sum;
    }
  }
  memcpy(out, result, sizeof result);
}

int mat4_invert(double out[16], const double m[16]) {
  double inverse[16];

  inverse[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] +
               m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
  inverse[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] -
               m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
  inverse[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] +
               m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
  inverse[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] -
                m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
  inverse[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] -
               m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
  inverse[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] +
               m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
  inverse[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] -
               m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
  inverse[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] +
                m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
  inverse[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] +
               m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
  inverse[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] -
               m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
  inverse[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] +
                m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
  inverse[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] -
                m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
  inverse[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
               m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
  inverse[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
               m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
  inverse[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
                m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
  inverse[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] +
                m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

  double determinant =
      m[0] * inverse[0] + m[1] * inverse[4] + m[2] * inverse[8] + m[3] * inverse[12];
  if (determinant == 0 || !isfinite(determinant)) {
    return 0;
  }

  for (int i = 0; i < 16; i++) {
    out[i] = inverse[i] / determinant;
  }
  return 1;
}

/* Euler angles in three.js's default XYZ order, as a rotation matrix basis. */
static void basis_from_euler(double basis[9], const double rotation[3]) {
  double a = cos(rotation[0]), b = sin(rotation[0]);
  double c = cos(rotation[1]), d = sin(rotation[1]);
  double e = cos(rotation[2]), f = sin(rotation[2]);
  double ae = a * e, af = a * f, be = b * e, bf = b * f;

  basis[0] = c * e;
  basis[3] = -c * f;
  basis[6] = d;
  basis[1] = af + be * d;
  basis[4] = ae - bf * d;
  basis[7] = -b * c;
  basis[2] = bf - ae * d;
  basis[5] = be + af * d;
  basis[8] = a * c;
}

void mat4_compose_basis(double out[16], const double position[3], const double basis[9],
                        const double scale[3]) {
  for (int column = 0; column < 3; column++) {
    for (int row = 0; row < 3; row++) {
      out[column * 4 + row] = basis[column * 3 + row] * scale[column];
    }
    out[column * 4 + 3] = 0;
  }
  out[12] = position[0];
  out[13] = position[1];
  out[14] = position[2];
  out[15] = 1;
}

void mat4_compose(double out[16], const double position[3], const double rotation[3],
                  const double scale[3]) {
  double basis[9];
  basis_from_euler(basis, rotation);
  mat4_compose_basis(out, position, basis, scale);
}

void mat4_perspective(double out[16], double fov_degrees, double aspect, double near,
                      double far, double zoom) {
  double top = near * tan(fov_degrees * M_PI / 360.0) / zoom;
  double height = 2 * top;
  double width = aspect * height;
  double left = -0.5 * width;
  mat4_frustum(out, left, left + width, top, top - height, near, far);
}

void mat4_frustum(double out[16], double left, double right, double top, double bottom,
                  double near, double far) {
  memset(out, 0, 16 * sizeof *out);
  out[0] = 2 * near / (right - left);
  out[5] = 2 * near / (top - bottom);
  out[8] = (right + left) / (right - left);
  out[9] = (top + bottom) / (top - bottom);
  out[10] = -(far + near) / (far - near);
  out[11] = -1;
  out[14] = -2 * far * near / (far - near);
}

void mat4_orthographic(double out[16], double left, double right, double top,
                       double bottom, double near, double far) {
  memset(out, 0, 16 * sizeof *out);
  out[0] = 2 / (right - left);
  out[5] = 2 / (top - bottom);
  out[10] = -2 / (far - near);
  out[12] = -(right + left) / (right - left);
  out[13] = -(top + bottom) / (top - bottom);
  out[14] = -(far + near) / (far - near);
  out[15] = 1;
}

void mat4_to_float(float out[16], const double m[16]) {
  for (int i = 0; i < 16; i++) {
    out[i] = (float)m[i];
  }
}

void vec3_transform_point(double out[3], const double m[16], const double v[3]) {
  double x = v[0], y = v[1], z = v[2];
  out[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
  out[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
  out[2] = m[2] * x + m[6] * y + m[10] * z + m[14];
}

void vec3_transform_direction(double out[3], const double m[16], const double v[3]) {
  double x = v[0], y = v[1], z = v[2];
  out[0] = m[0] * x + m[4] * y + m[8] * z;
  out[1] = m[1] * x + m[5] * y + m[9] * z;
  out[2] = m[2] * x + m[6] * y + m[10] * z;
}

void vec3_project(double out[3], const double m[16], const double v[3]) {
  double x = v[0], y = v[1], z = v[2];
  double w = m[3] * x + m[7] * y + m[11] * z + m[15];
  out[0] = (m[0] * x + m[4] * y + m[8] * z + m[12]) / w;
  out[1] = (m[1] * x + m[5] * y + m[9] * z + m[13]) / w;
  out[2] = (m[2] * x + m[6] * y + m[10] * z + m[14]) / w;
}

double vec3_length(const double v[3]) {
  return sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

int vec3_normalize(double v[3]) {
  double length = vec3_length(v);
  if (length == 0 || !isfinite(length)) {
    return 0;
  }
  v[0] /= length;
  v[1] /= length;
  v[2] /= length;
  return 1;
}

static void cross(double out[3], const double a[3], const double b[3]) {
  double x = a[1] * b[2] - a[2] * b[1];
  double y = a[2] * b[0] - a[0] * b[2];
  double z = a[0] * b[1] - a[1] * b[0];
  out[0] = x;
  out[1] = y;
  out[2] = z;
}

void basis_look_at(double basis[9], const double eye[3], const double target[3],
                   int camera) {
  static const double up[3] = {0, 1, 0};
  double z[3];
  for (int i = 0; i < 3; i++) {
    z[i] = camera ? eye[i] - target[i] : target[i] - eye[i];
  }
  if (!vec3_normalize(z)) {
    z[2] = 1;
  }

  double x[3];
  cross(x, up, z);
  if (vec3_length(x) == 0) {
    z[2] += fabs(up[2]) == 1 ? 0 : 0.0001;
    z[0] += fabs(up[2]) == 1 ? 0.0001 : 0;
    vec3_normalize(z);
    cross(x, up, z);
  }
  vec3_normalize(x);

  double y[3];
  cross(y, z, x);

  for (int i = 0; i < 3; i++) {
    basis[i] = x[i];
    basis[3 + i] = y[i];
    basis[6 + i] = z[i];
  }
}
