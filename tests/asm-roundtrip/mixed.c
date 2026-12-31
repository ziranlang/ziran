#include <stdio.h>

typedef union {
  float value;
  unsigned bits;
  unsigned char bytes[4];
} Single;

typedef union {
  double value;
  unsigned char bytes[8];
} Wide;

float narrow(double a, float b, unsigned c) {
  if (c >= 254) {
    return b * (float)a;
  }
  float v = (float)((a + b) / (c + 3));
  if (c) {
    v += narrow(a, b, c >> 4) * 0.5f;
  }
  return v;
}

double combine(double a, float b, unsigned c, double d, float e, unsigned f, double g,
               float h, unsigned i, double j, float k, unsigned l, double m, float n,
               unsigned o, double p, float q, unsigned r, unsigned s, unsigned t,
               unsigned u) {
  float inner = narrow(p, q, r);
  if (r >= 254) {
    return inner * a;
  }
  double value = (a * b + c) - (d * e + f) + (g * h - i) + (j * k + l) - (m * n - o) +
                 inner + s - t + u;
  if (r) {
    value +=
        combine(a, b, c, d, e, f, g, h, i, j, k, l, m, n, o, p, q, r >> 4, s, t, u) *
        0.25;
  }
  return value;
}

int main(void) {
  unsigned x = getchar();
  unsigned offset = getchar();
  Single input, small;
  Wide result;
  input.value = (float)(x + 1) / 7.0f;
  if (x == 254) {
    input.bits = 0x80000000u;
  } else if (x == 255) {
    input.bits = 0x7fc12345u;
  }
  double y = x + 0.125;
  small.value = narrow(y + 5, input.value, x);
  result.value =
      combine(y, input.value + 1, x + 7, y + 1, input.value - 2, x * 3, y + 2,
              input.value + 3, x + 11, y + 3, input.value - 4, x * 5, y + 4,
              input.value + 5, x * 13, y + 5, input.value, x, x * 17, x + 31, x * x);
  if (x == 255) {
    return (small.value != small.value) * 17 + (result.value != result.value) * 61;
  }
  return offset < 4 ? small.bytes[offset] : result.bytes[offset - 4];
}
