/* Standalone Windows under Wine probe, also included by the ZX suite. */
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>

static void describe(const char *name, ID2D1DrawingStateBlock *block) {
  D2D1_DRAWING_STATE_DESCRIPTION d;
  ID2D1DrawingStateBlock_GetDescription(block, &d);
  printf("%s %d %d %u %u %d %d %d %d %d %d\n", name, d.antialiasMode,
         d.textAntialiasMode, (unsigned)d.tag1, (unsigned)d.tag2, (int)d.transform._11,
         (int)d.transform._12, (int)d.transform._21, (int)d.transform._22,
         (int)d.transform._31, (int)d.transform._32);
}

static void drawing_state(ID2D1Factory *f, ID2D1RenderTarget *t) {
  IDWriteFactory *dw = NULL;
  IDWriteRenderingParams *p = NULL, *got = NULL;
  ID2D1DrawingStateBlock *block = NULL, *other = NULL;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                                 (IUnknown **)&dw))) {
    abort();
  }
  HRESULT hr = IDWriteFactory_CreateCustomRenderingParams(
      dw, 1.75f, 0.5f, 0.25f, DWRITE_PIXEL_GEOMETRY_BGR, DWRITE_RENDERING_MODE_NATURAL,
      &p);
  if (FAILED(hr)) {
    abort();
  }
  IDWriteRenderingParams *bad = NULL;
  HRESULT invalid = IDWriteFactory_CreateCustomRenderingParams(
      dw, 0, 0, 1, DWRITE_PIXEL_GEOMETRY_RGB, DWRITE_RENDERING_MODE_DEFAULT, &bad);
  printf("IDWriteFactory_CreateCustomRenderingParams %d %d %d\n", (int)hr,
         invalid == E_INVALIDARG, bad == NULL);
  if (bad) {
    IDWriteRenderingParams_Release(bad);
  }
  printf("IDWriteRenderingParams_GetGamma %d\n",
         (int)(1000 * IDWriteRenderingParams_GetGamma(p)));
  printf("IDWriteRenderingParams_GetEnhancedContrast %d\n",
         (int)(1000 * IDWriteRenderingParams_GetEnhancedContrast(p)));
  printf("IDWriteRenderingParams_GetClearTypeLevel %d\n",
         (int)(1000 * IDWriteRenderingParams_GetClearTypeLevel(p)));
  printf("IDWriteRenderingParams_GetPixelGeometry %d\n",
         (int)IDWriteRenderingParams_GetPixelGeometry(p));
  printf("IDWriteRenderingParams_GetRenderingMode %d\n",
         (int)IDWriteRenderingParams_GetRenderingMode(p));
  hr = ID2D1Factory_CreateDrawingStateBlock(f, NULL, NULL, &block);
  if (FAILED(hr)) {
    abort();
  }
  ID2D1Factory *owner = NULL;
  ID2D1DrawingStateBlock_GetFactory(block, &owner);
  printf("ID2D1Factory_CreateDrawingStateBlock %d %d\n", (int)hr, owner == f);
  ID2D1Factory_Release(owner);
  describe("ID2D1DrawingStateBlock_GetDescription", block);
  D2D1_DRAWING_STATE_DESCRIPTION d = {D2D1_ANTIALIAS_MODE_ALIASED,
                                      D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE,
                                      123,
                                      456,
                                      {2, 1, -1, 3, 11, -7}};
  if (FAILED(ID2D1Factory_CreateDrawingStateBlock(f, &d, p, &other))) {
    abort();
  }
  ID2D1DrawingStateBlock_GetTextRenderingParams(other, &got);
  printf("ID2D1DrawingStateBlock_GetTextRenderingParams %d\n", got == p);
  IDWriteRenderingParams_Release(got);
  ID2D1DrawingStateBlock_SetDescription(block, &d);
  d.tag1 = 9;
  describe("ID2D1DrawingStateBlock_SetDescription", block);
  ID2D1DrawingStateBlock_SetTextRenderingParams(block, p);
  ID2D1DrawingStateBlock_GetTextRenderingParams(block, &got);
  printf("ID2D1DrawingStateBlock_SetTextRenderingParams %d\n", got == p);
  IDWriteRenderingParams_Release(got);
  ID2D1RenderTarget_SetDpi(t, 144, 120);
  ID2D1RenderTarget_RestoreDrawingState(t, other);
  ID2D1DrawingStateBlock_Release(other);
  D2D1_TAG a, b;
  FLOAT x, y;
  D2D1_MATRIX_3X2_F m;
  ID2D1RenderTarget_GetDpi(t, &x, &y);
  ID2D1RenderTarget_GetTags(t, &a, &b);
  ID2D1RenderTarget_GetTransform(t, &m);
  printf("ID2D1RenderTarget_RestoreDrawingState %d %d %u %u %d %d %d %d\n",
         ID2D1RenderTarget_GetAntialiasMode(t),
         ID2D1RenderTarget_GetTextAntialiasMode(t), (unsigned)a, (unsigned)b,
         (int)m._31, (int)m._32, (int)x, (int)y);
  ID2D1RenderTarget_GetTextRenderingParams(t, &got);
  printf("ID2D1RenderTarget_GetTextRenderingParams %d\n", got == p);
  IDWriteRenderingParams_Release(got);
  ID2D1RenderTarget_SetTextRenderingParams(t, NULL);
  ID2D1RenderTarget_GetTextRenderingParams(t, &got);
  printf("ID2D1RenderTarget_SetTextRenderingParams %d\n", got == NULL);
  if (got) {
    IDWriteRenderingParams_Release(got);
  }
  ID2D1RenderTarget_SetTags(t, 987, 654);
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  ID2D1RenderTarget_SaveDrawingState(t, block);
  ID2D1RenderTarget_SetTags(t, 0, 0);
  describe("ID2D1RenderTarget_SaveDrawingState", block);
  ID2D1DrawingStateBlock_GetTextRenderingParams(block, &got);
  if (got) {
    abort();
  }
  ID2D1DrawingStateBlock_Release(block);
  IDWriteRenderingParams_Release(p);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  ID2D1Factory *f = NULL;
  IWICImagingFactory *wic = NULL;
  IWICBitmap *bitmap = NULL;
  ID2D1RenderTarget *t = NULL;
  D2D1_RENDER_TARGET_PROPERTIES props = {0};
  CoInitializeEx(NULL, COINIT_MULTITHREADED);
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                               NULL, (void **)&f)) ||
      FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                              &IID_IWICImagingFactory, (void **)&wic)) ||
      FAILED(IWICImagingFactory_CreateBitmap(wic, 64, 64,
                                             &GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapCacheOnLoad, &bitmap)) ||
      FAILED(ID2D1Factory_CreateWicBitmapRenderTarget(f, bitmap, &props, &t))) {
    return 1;
  }
  drawing_state(f, t);
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
  return 0;
}
#endif
