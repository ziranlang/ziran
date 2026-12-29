#include <d2d1.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>

static void strokes_cases(void) {
  ID2D1Factory *factory = NULL;
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &IID_ID2D1Factory,
                               NULL, (void **)&factory))) {
    abort();
  }
  FLOAT x = 0, y = 0;
  printf("ID2D1Factory_ReloadSystemMetrics %d\n",
         (int)ID2D1Factory_ReloadSystemMetrics(factory));
  ID2D1Factory_GetDesktopDpi(factory, &x, &y);
  printf("ID2D1Factory_GetDesktopDpi %d %d\n", x > 0, y == x);
  ID2D1StrokeStyle *style = NULL;
  D2D1_STROKE_STYLE_PROPERTIES p = {D2D1_CAP_STYLE_SQUARE,
                                    D2D1_CAP_STYLE_TRIANGLE,
                                    D2D1_CAP_STYLE_ROUND,
                                    D2D1_LINE_JOIN_BEVEL,
                                    3.25f,
                                    D2D1_DASH_STYLE_CUSTOM,
                                    -1.5f};
  FLOAT pattern[] = {2.25f, 1, 0, 4};
  HRESULT missing = ID2D1Factory_CreateStrokeStyle(factory, &p, NULL, 0, &style);
  if (style) {
    ID2D1StrokeStyle_Release(style);
  }
  HRESULT hr = ID2D1Factory_CreateStrokeStyle(factory, &p, pattern, 4, &style);
  if (FAILED(hr)) {
    abort();
  }
  ID2D1Factory *owner = NULL;
  ID2D1StrokeStyle_GetFactory(style, &owner);
  printf("ID2D1Factory_CreateStrokeStyle %08x %d %d\n", (unsigned)missing, (int)hr,
         owner == factory);
  ID2D1Factory_Release(owner);
  pattern[0] = 100;
  p.startCap = D2D1_CAP_STYLE_FLAT;
  printf("ID2D1StrokeStyle_"
         "GetStartCap"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetStartCap(style)));
  printf("ID2D1StrokeStyle_"
         "GetEndCap"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetEndCap(style)));
  printf("ID2D1StrokeStyle_"
         "GetDashCap"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetDashCap(style)));
  printf("ID2D1StrokeStyle_"
         "GetMiterLimit"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetMiterLimit(style)));
  printf("ID2D1StrokeStyle_"
         "GetLineJoin"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetLineJoin(style)));
  printf("ID2D1StrokeStyle_"
         "GetDashOffset"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetDashOffset(style)));
  printf("ID2D1StrokeStyle_"
         "GetDashStyle"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetDashStyle(style)));
  printf("ID2D1StrokeStyle_"
         "GetDashesCount"
         " %d\n",
         (int)(4 * ID2D1StrokeStyle_GetDashesCount(style)));
  printf("ID2D1StrokeStyle_GetDashes");
  for (int i = 5; i >= 0; --i) {
    if (i != 5) {
      p.dashStyle = (D2D1_DASH_STYLE)i;
      if (FAILED(ID2D1Factory_CreateStrokeStyle(factory, &p, NULL, 0, &style))) {
        abort();
      }
    }
    FLOAT actual[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
    ID2D1StrokeStyle_GetDashes(style, actual, 7);
    printf(" %u", (unsigned)ID2D1StrokeStyle_GetDashesCount(style));
    for (int j = 0; j < 8; ++j) {
      printf(" %d", (int)(actual[j] * 4));
    }
    ID2D1StrokeStyle_Release(style);
  }
  puts("");
  ID2D1Factory_Release(factory);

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
    abort();
  }
  UINT32 max = ID2D1RenderTarget_GetMaximumBitmapSize(t);
  printf("ID2D1RenderTarget_GetMaximumBitmapSize %u\n", (unsigned)max);
  /* Wine 10 reports false for IsSupported even on the target it just
   * created. Test WIC creation for the same formats as an unscored check. */
  for (int i = 0; i < 4; i++) {
    if (i == 1) {
      props.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
      props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
    } else if (i == 2) {
      props.pixelFormat.alphaMode = D2D1_ALPHA_MODE_STRAIGHT;
    } else if (i == 3) {
      props.pixelFormat.format = (DXGI_FORMAT)999;
    }
#ifdef _WIN32
    ID2D1RenderTarget *candidate = NULL;
    HRESULT made =
        ID2D1Factory_CreateWicBitmapRenderTarget(f, bitmap, &props, &candidate);
    // Wine accepts straight alpha on PBGRA storage, so creation cannot
    // establish the portable straight-alpha support policy.
    if (i == 3) {
      if ((unsigned)made != 0x88982f80u || candidate) {
        abort();
      }
    } else {
      if (made != S_OK || !candidate) {
        abort();
      }
      D2D1_PIXEL_FORMAT actual = ID2D1RenderTarget_GetPixelFormat(candidate);
      if (actual.format != DXGI_FORMAT_B8G8R8A8_UNORM ||
          actual.alphaMode != props.pixelFormat.alphaMode) {
        abort();
      }
      ID2D1RenderTarget_Release(candidate);
    }
#else
    if (!!ID2D1RenderTarget_IsSupported(t, &props) != (i < 2)) {
      abort();
    }
#endif
  }
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
}

#ifndef D2D_SUITE
int main(void) {
  strokes_cases();
  return 0;
}
#endif
