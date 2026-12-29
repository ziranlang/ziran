/* The six named API observations use the inputs and units of the pinned Windows
 * Direct2D recording. The additional checks exercise affine invariants. */
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static long scaled(double value) {
  return (long)floor(value * 1000 + 0.5);
}

static void matrix(const char *name, const D2D1_MATRIX_3X2_F *m) {
  printf("%s %ld %ld %ld %ld %ld %ld\n", name, scaled(m->_11), scaled(m->_12),
         scaled(m->_21), scaled(m->_22), scaled(m->_31), scaled(m->_32));
}

/* Check activation by using the factory and requesting an unrelated interface.
 * COM initialization and teardown are setup only. */
static void activation(void) {
  if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) {
    return;
  }
  IWICImagingFactory *factory = NULL;
  IWICBitmap *bitmap = NULL;
  UINT width = 0, height = 0;
  HRESULT created =
      CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                       &IID_IWICImagingFactory, (void **)&factory);
  if (factory) {
    if (SUCCEEDED(IWICImagingFactory_CreateBitmap(factory, 7, 3,
                                                  &GUID_WICPixelFormat32bppPBGRA,
                                                  WICBitmapCacheOnLoad, &bitmap)) &&
        bitmap) {
      IWICBitmap_GetSize(bitmap, &width, &height);
      IWICBitmap_Release(bitmap);
    }
    IWICImagingFactory_Release(factory);
  }
  IDWriteFactory *other = NULL;
  HRESULT unsupported =
      CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                       &IID_IDWriteFactory, (void **)&other);
  printf("CoCreateInstance %08lx %u %u %08lx %d\n", (unsigned long)(uint32_t)created,
         width, height, (unsigned long)(uint32_t)unsupported, other == NULL);
  if (other) {
    IDWriteFactory_Release(other);
  }
  CoUninitialize();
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

/* Compare signs, not implementation-specific differences. */
static int sign_of(int value) {
  return (value > 0) - (value < 0);
}

static int position(const char *base, const char *hit) {
  return hit ? (int)(hit - base) : -1;
}

static void searches(void) {
  char text[] = "ababa:42\0x";
  printf("strlen %d %d\n", (int)strlen(text), (int)strlen(""));
  printf("strchr %d %d %d\n", position(text, strchr(text, 'b')),
         position(text, strchr(text, 0)), position(text, strchr(text, 'x')));
  printf("strrchr %d %d %d\n", position(text, strrchr(text, 'b')),
         position(text, strrchr(text, 0)), position(text, strrchr(text, 'x')));
  printf("strstr %d %d %d\n", position(text, strstr(text, "aba:")),
         position(text, strstr(text, "")), position(text, strstr(text, "abb")));
  printf("strpbrk %d %d\n", position(text, strpbrk(text, "24:")),
         position(text, strpbrk(text, "xy")));
  printf("strspn %d %d\n", (int)strspn(text, "ba"), (int)strspn(text, ""));
  printf("strcspn %d %d\n", (int)strcspn(text, "24"), (int)strcspn(text, "x"));
  printf("memchr %d %d\n", position(text, memchr(text, 'x', 10)),
         position(text, memchr(text, 'x', 9)));
  printf("strcmp %d %d %d\n", sign_of(strcmp(text, "ababa")),
         sign_of(strcmp(text, "ababa:42")), sign_of(strcmp("a", "b")));
  printf("strncmp %d %d %d\n", sign_of(strncmp(text, "abb", 2)),
         sign_of(strncmp(text, "abb", 3)), sign_of(strncmp(text, "", 0)));
  printf("memcmp %d %d %d\n", sign_of(memcmp("a\0x", "a\0y", 2)),
         sign_of(memcmp("a\0x", "a\0y", 3)), sign_of(memcmp("\377", "a", 1)));
}

/* Include the return pointer, terminators, padding and untouched bytes. */
static void bytes(const char *name, char *d, char *result) {
  printf("%s %d %d %d %d %d %d %d %d %d\n", name, position(d, result), d[0], d[1], d[2],
         d[3], d[4], d[5], d[6], d[7]);
}

static void writes(void) {
  char a[] = "ABCDEFG";
  char b[] = "ABCDEFG";
  char c[] = "ABCDEFG";
  char d[] = "ABCDEFG";
  char e[] = "ABCDEFG";
  char f[] = "AB\0DEFG";
  char g[] = "AB\0DEFG";
  bytes("memcpy", a, memcpy(a + 1, "x\0z", 3));
  bytes("memmove", b, memmove(b + 2, b, 5));
  bytes("memset", c, memset(c + 1, 376, 4));
  bytes("strcpy", d, strcpy(d + 2, "xy"));
  bytes("strncpy", e, strncpy(e + 1, "xy", 5));
  bytes("strcat", f, strcat(f, "xyz"));
  bytes("strncat", g, strncat(g, "xyz", 2));
}

#include "windows-crt.h"

int main(void) {
  searches();
  writes();
  characters();
  wide_strings();
  conversions();
  arithmetic();
  ordering();
  collation();
  activation();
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
