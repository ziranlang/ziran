/* cc -std=c99 -O2 -Imodules/direct2d tests/coverage/direct2d/clear-bench.c -lm */
#include <d2d1.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { W = 640, H = 360 };

static BYTE pixels[H][W][4];

static void verify(D2D1_RECT_F clip) {
  for (int y = 0; y < H; y++) {
    for (int x = 0; x < W; x++) {
      double w = fmax(0, fmin(x + 1, clip.right) - fmax(x, clip.left));
      double h = fmax(0, fmin(y + 1, clip.bottom) - fmax(y, clip.top));
      double bgra[] = {0, 0, 127.5, 127.5};
      for (int c = 0; c < 4; c++) {
        if (pixels[y][x][c] != floor(bgra[c] * w * h + 0.5)) {
          abort();
        }
      }
    }
  }
}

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
      FAILED(IWICImagingFactory_CreateBitmap(wic, W, H, &GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapCacheOnLoad, &bitmap)) ||
      FAILED(ID2D1Factory_CreateWicBitmapRenderTarget(f, bitmap, &props, &t))) {
    return 1;
  }
  D2D1_COLOR_F red = {1, 0, 0, 0.5f};
  D2D1_RECT_F clips[] = {{0, 0, W, H},
                         {81, 41, 401, 221},
                         {81.25f, 41.5f, 401.75f, 221.5f},
                         {800, 0, 900, 10}};
  for (int i = 0; i < 4; i++) {
    for (int trial = 0; trial < 6; trial++) {
      ID2D1RenderTarget_BeginDraw(t);
      ID2D1RenderTarget_Clear(t, NULL);
      if (i) {
        ID2D1RenderTarget_PushAxisAlignedClip(t, &clips[i],
                                              D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
      }
      clock_t start = clock();
      int count = i < 2 ? 24 : 1;
      for (int j = 0; j < count; j++) {
        ID2D1RenderTarget_Clear(t, &red);
      }
      double ms = (clock() - start) * 1000.0 / CLOCKS_PER_SEC;
      if (i) {
        ID2D1RenderTarget_PopAxisAlignedClip(t);
      }
      if (FAILED(ID2D1RenderTarget_EndDraw(t, NULL, NULL)) ||
          FAILED(IWICBitmap_CopyPixels(bitmap, NULL, 4 * W, sizeof pixels,
                                       (BYTE *)pixels))) {
        abort();
      }
      verify(clips[i]);
      if (trial && i < 2) {
        printf("%d %.3f\n", i, ms);
      }
    }
  }
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
  return 0;
}
