/* cc -std=c99 -O2 -Imodules/direct2d tests/coverage/direct2d/clear-bench.c -lm */
#include <d2d1.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { W = 640, H = 360 };

static BYTE pixels[H][W][4];

/* A second workload paints overlapping opaque UI rectangles. Compare the
 * final WIC surface against the last covering rectangle at each pixel. */
static void fills(ID2D1RenderTarget *t, IWICBitmap *bitmap) {
  D2D1_COLOR_F colors[2] = {{1, 0, 0, 1}, {0, 1, 0, 1}};
  ID2D1SolidColorBrush *brushes[2];
  for (int i = 0; i < 2; i++) {
    if (FAILED(ID2D1RenderTarget_CreateSolidColorBrush(t, &colors[i], NULL,
                                                       &brushes[i]))) {
      abort();
    }
  }
  D2D1_RECT_F boxes[96];
  for (int i = 0; i < 96; i++) {
    int x = i * 113 % W - 40, y = i * 43 % H - 25;
    boxes[i] = (D2D1_RECT_F){x, y, x + 160, y + 80};
  }
  D2D1_RECT_F clip = {7, 11, W - 10, H - 13};
  for (int trial = 0; trial < 6; trial++) {
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, NULL);
    ID2D1RenderTarget_PushAxisAlignedClip(t, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
    clock_t start = clock();
    for (int i = 0; i < 96; i++) {
      ID2D1RenderTarget_FillRectangle(t, &boxes[i], (ID2D1Brush *)brushes[i % 2]);
    }
    double ms = (clock() - start) * 1000.0 / CLOCKS_PER_SEC;
    ID2D1RenderTarget_PopAxisAlignedClip(t);
    if (FAILED(ID2D1RenderTarget_EndDraw(t, NULL, NULL)) ||
        FAILED(IWICBitmap_CopyPixels(bitmap, NULL, 4 * W, sizeof pixels,
                                     (BYTE *)pixels))) {
      abort();
    }
    for (int y = 0; y < H; y++) {
      for (int x = 0; x < W; x++) {
        int hit = -1;
        if (x >= clip.left && x < clip.right && y >= clip.top && y < clip.bottom) {
          for (int i = 95; i >= 0; i--) {
            D2D1_RECT_F r = boxes[i];
            if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) {
              hit = i % 2;
              break;
            }
          }
        }
        BYTE *p = pixels[y][x];
        if (p[0] || p[1] != 255 * (hit == 1) || p[2] != 255 * (hit == 0) ||
            p[3] != 255 * (hit >= 0)) {
          abort();
        }
      }
    }
    if (trial) {
      printf("2 %.3f\n", ms);
    }
  }
  for (int i = 0; i < 2; i++) {
    ID2D1SolidColorBrush_Release(brushes[i]);
  }
}

/* Repeated one-to-one, cropped sprite draws. The independent oracle walks
 * source pixels and composites into a fresh reference surface. */
static void sprites(ID2D1RenderTarget *t, IWICBitmap *bitmap, int mixed) {
  static BYTE expected[H][W][4], data[72][136][4];
  memset(expected, 0, sizeof expected);
  for (int j = 0; j < 72; j++) {
    for (int i = 0; i < 136; i++) {
      int alpha = mixed ? ((i + 7 * j) % 5 == 0 ? 255 : (i * 13 + j * 17) % 256) : 255;
      BYTE *p = data[j][i];
      p[0] = alpha * i / 136;
      p[1] = alpha * j / 72;
      p[2] = alpha / 2;
      p[3] = alpha;
    }
  }
  D2D1_SIZE_U size = {136, 72};
  D2D1_BITMAP_PROPERTIES props = {
      {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
  ID2D1Bitmap *sprite = NULL;
  if (FAILED(ID2D1RenderTarget_CreateBitmap(t, size, data, sizeof data[0], &props,
                                            &sprite))) {
    abort();
  }
  D2D1_RECT_F clip = {9, 5, W - 13, H - 11}, src = {3, 5, 131, 69}, dest[80];
  for (int k = 0; k < 80; k++) {
    int dx = k * 73 % W - 63, dy = k * 41 % H - 32;
    dest[k] = (D2D1_RECT_F){dx, dy, dx + 128, dy + 64};
    for (int j = 0; j < 64; j++) {
      for (int i = 0; i < 128; i++) {
        int x = dx + i, y = dy + j;
        if (x < clip.left || y < clip.top || x >= clip.right || y >= clip.bottom) {
          continue;
        }
        BYTE *from = data[j + 5][i + 3], *to = expected[y][x];
        for (int c = 0; c < 4; c++) {
          to[c] = from[c] + (int)round(to[c] * (1 - from[3] / 255.0));
        }
      }
    }
  }
  for (int trial = 0; trial < 6; trial++) {
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, NULL);
    ID2D1RenderTarget_PushAxisAlignedClip(t, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
    clock_t start = clock();
    for (int i = 0; i < 80; i++) {
      ID2D1RenderTarget_DrawBitmap(
          t, sprite, &dest[i], 1,
          i % 2 ? D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
                : D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
          &src);
    }
    double ms = (clock() - start) * 1000.0 / CLOCKS_PER_SEC;
    ID2D1RenderTarget_PopAxisAlignedClip(t);
    if (FAILED(ID2D1RenderTarget_EndDraw(t, NULL, NULL)) ||
        FAILED(IWICBitmap_CopyPixels(bitmap, NULL, 4 * W, sizeof pixels,
                                     (BYTE *)pixels)) ||
        memcmp(expected, pixels, sizeof pixels)) {
      abort();
    }
    if (trial) {
      printf("%d %.3f\n", 3 + mixed, ms);
    }
  }
  ID2D1Bitmap_Release(sprite);
}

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
  fills(t, bitmap);
  sprites(t, bitmap, 0);
  sprites(t, bitmap, 1);
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
  return 0;
}
