/* The six named API observations use the inputs and units of the pinned Windows
 * Direct2D recording. The additional checks exercise affine invariants. */
#include <d2d1.h>
#include <dwrite.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static long scaled(double value) {
  return (long)floor(value * 1000 + 0.5);
}

static void matrix(const char *name, const D2D1_MATRIX_3X2_F *m) {
  printf("%s %ld %ld %ld %ld %ld %ld\n", name, scaled(m->_11), scaled(m->_12),
         scaled(m->_21), scaled(m->_22), scaled(m->_31), scaled(m->_32));
}

static void factories(void) {
  ID2D1Factory *graphics = NULL;
  IDWriteFactory *text = NULL;
  HRESULT a = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                                NULL, (void **)&graphics);
  HRESULT b = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, &IID_IDWriteFactory,
                                  (IUnknown **)&text);
  printf("D2D1CreateFactory %08lx\n", (unsigned long)(uint32_t)a);
  printf("DWriteCreateFactory %08lx\n", (unsigned long)(uint32_t)b);
  printf("graphics_object %d\n", graphics != NULL);
  printf("text_object %d\n", text != NULL);
  if (graphics) {
    ID2D1Factory_Release(graphics);
  }
  if (text) {
    IDWriteFactory_Release(text);
  }
}

int main(void) {
  factories();
  D2D1_POINT_2F center = {10, 20};
  D2D1_MATRIX_3X2_F m;
  D2D1MakeRotateMatrix(30, center, &m);
  matrix("D2D1MakeRotateMatrix", &m);
  D2D1MakeSkewMatrix(10, 20, center, &m);
  matrix("D2D1MakeSkewMatrix", &m);
  D2D1_MATRIX_3X2_F singular = {1, 2, 2, 4, 0, 0};
  printf("D2D1IsMatrixInvertible %d %d\n", D2D1IsMatrixInvertible(&m) ? 1 : 0,
         D2D1IsMatrixInvertible(&singular) ? 1 : 0);
  D2D1_MATRIX_3X2_F scale = {2, 0, 0, 4, 10, 20};
  int inverted = D2D1InvertMatrix(&scale) ? 1 : 0;
  printf("D2D1InvertMatrix %d %d %ld %ld %ld %ld %ld %ld\n", inverted,
         D2D1InvertMatrix(&singular) ? 1 : 0, scaled(scale._11), scaled(scale._12),
         scaled(scale._21), scaled(scale._22), scaled(scale._31), scaled(scale._32));

  /* Negative angle, non-origin pivot and opposite shears. */
  D2D1_POINT_2F pivot = {-3, 7};
  D2D1MakeRotateMatrix(-90, pivot, &m);
  matrix("quarter_turn", &m);
  D2D1MakeSkewMatrix(45, -45, pivot, &m);
  matrix("opposite_shears", &m);
  D2D1_MATRIX_3X2_F reflection = {0, 2, 4, 0, 6, -8};
  printf("negative_determinant %d\n", D2D1IsMatrixInvertible(&reflection) ? 1 : 0);
  printf("reflection_success %d\n", D2D1InvertMatrix(&reflection) ? 1 : 0);
  matrix("reflection_inverse", &reflection);
  return 0;
}
