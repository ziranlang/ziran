/* Read every BGRA byte back through WIC after each bitmap operation. */
#include <d2d1.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static void bitmap_ok(HRESULT h) {
  if (FAILED(h)) {
    printf("bitmap failure %08x\n", (unsigned)h);
    fflush(stdout);
    abort();
  }
}

static unsigned bitmap_pixels(ID2D1RenderTarget *t, IWICBitmap *surface, ID2D1Bitmap *b,
                              int mode) {
  BYTE buf[64 * 64 * 4];
  D2D1_RECT_F dst = {3, 5, 19, 13}, src = {1, 0, 3, 2}, clip = {5, 6, 16, 12};
  D2D1_COLOR_F bg = {0, 0, 1, 1};
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, &bg);
  if (mode == 1) {
    ID2D1RenderTarget_PushAxisAlignedClip(t, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
  }
  ID2D1RenderTarget_DrawBitmap(t, b, mode ? &dst : NULL, mode == 3 ? 0.5f : 1.0f,
                               mode == 2
                                   ? D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
                                   : D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                               mode == 1 ? &src : NULL);
  if (mode == 1) {
    ID2D1RenderTarget_PopAxisAlignedClip(t);
  }
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  bitmap_ok(IWICBitmap_CopyPixels(surface, NULL, 256, sizeof buf, buf));
  unsigned hash = 2166136261u;
  for (int i = 0; i < 64 * 64 * 4; i++) {
    hash = (hash ^ buf[i]) * 16777619u;
  }
  return hash;
}

static unsigned brush_pixels(ID2D1RenderTarget *t, IWICBitmap *surface,
                             ID2D1Brush *brush) {
  D2D1_RECT_F box = {0, 0, 19, 13};
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_FillRectangle(t, &box, brush);
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  BYTE bytes[64 * 64 * 4];
  bitmap_ok(IWICBitmap_CopyPixels(surface, NULL, 256, sizeof bytes, bytes));
  unsigned hash = 2166136261u;
  for (int i = 0; i < 64 * 64 * 4; i++) {
    hash = (hash ^ bytes[i]) * 16777619u;
  }
  return hash;
}

static void tiled_brush(ID2D1RenderTarget *t, IWICBitmap *surface, ID2D1Bitmap *b,
                        ID2D1Bitmap *other) {
  ID2D1BitmapBrush *tile = NULL;
  ID2D1Bitmap *got = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateBitmapBrush(t, b, NULL, NULL, &tile));
  ID2D1Brush *base = (ID2D1Brush *)tile;
  printf("ID2D1RenderTarget_CreateBitmapBrush %u\n", brush_pixels(t, surface, base));
  printf("ID2D1BitmapBrush_GetExtendModeX %d\n", ID2D1BitmapBrush_GetExtendModeX(tile));
  printf("ID2D1BitmapBrush_GetExtendModeY %d\n", ID2D1BitmapBrush_GetExtendModeY(tile));
  printf("ID2D1BitmapBrush_GetInterpolationMode %d\n",
         ID2D1BitmapBrush_GetInterpolationMode(tile));
  ID2D1BitmapBrush_GetBitmap(tile, &got);
  printf("ID2D1BitmapBrush_GetBitmap %d\n", got == b);
  ID2D1Bitmap_Release(got);
  D2D1_MATRIX_3X2_F transform = {2, 0, 0, 2, 3, 3};
  ID2D1Brush_SetTransform(base, &transform);
  ID2D1BitmapBrush_SetInterpolationMode(
      tile, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
  printf("ID2D1BitmapBrush_SetInterpolationMode %d %u\n",
         ID2D1BitmapBrush_GetInterpolationMode(tile), brush_pixels(t, surface, base));
  ID2D1BitmapBrush_SetExtendModeX(tile, D2D1_EXTEND_MODE_WRAP);
  printf("ID2D1BitmapBrush_SetExtendModeX %d %u\n",
         ID2D1BitmapBrush_GetExtendModeX(tile), brush_pixels(t, surface, base));
  ID2D1BitmapBrush_SetExtendModeY(tile, D2D1_EXTEND_MODE_MIRROR);
  printf("ID2D1BitmapBrush_SetExtendModeY %d %u\n",
         ID2D1BitmapBrush_GetExtendModeY(tile), brush_pixels(t, surface, base));
  ID2D1BitmapBrush_SetBitmap(tile, other);
  ID2D1BitmapBrush_GetBitmap(tile, &got);
  unsigned nearest = brush_pixels(t, surface, base);
  ID2D1BitmapBrush_SetInterpolationMode(tile, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
  printf("ID2D1BitmapBrush_SetBitmap %d %u %u\n", got == other, nearest,
         brush_pixels(t, surface, base));
  ID2D1Bitmap_Release(got);
  ID2D1BitmapBrush_Release(tile);
}

static void gradient_cases(ID2D1RenderTarget *t, IWICBitmap *surface) {
  D2D1_GRADIENT_STOP stops[3] = {{0, {1, 0, 0, 1}},
                                 {0.5f, {0, 1, 0, 1}},
                                 {1, {0, 0, 1, 1}}},
                     read[3] = {0};
  ID2D1GradientStopCollection *c = NULL, *got = NULL;
  HRESULT h = ID2D1RenderTarget_CreateGradientStopCollection(
      t, stops, 3, D2D1_GAMMA_1_0, D2D1_EXTEND_MODE_CLAMP, &c);
  bitmap_ok(h);
  printf("ID2D1RenderTarget_CreateGradientStopCollection %d %d\n", (int)h, c != NULL);
  stops[1].color.g = 0;
  ID2D1GradientStopCollection_GetGradientStops(c, read, 3);
  printf("ID2D1GradientStopCollection_GetGradientStops %d %d %d %d\n",
         (int)read[0].color.r, (int)(read[1].position * 1000), (int)read[1].color.g,
         (int)read[2].color.b);
  printf("ID2D1GradientStopCollection_GetGradientStopCount %u\n",
         (unsigned)ID2D1GradientStopCollection_GetGradientStopCount(c));
  printf("ID2D1GradientStopCollection_GetColorInterpolationGamma %d\n",
         ID2D1GradientStopCollection_GetColorInterpolationGamma(c));
  printf("ID2D1GradientStopCollection_GetExtendMode %d\n",
         ID2D1GradientStopCollection_GetExtendMode(c));
  D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props = {{2, 1}, {18, 1}};
  ID2D1LinearGradientBrush *line = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateLinearGradientBrush(t, &props, NULL, c, &line));
  ID2D1Brush *base = (ID2D1Brush *)line;
  printf("ID2D1RenderTarget_CreateLinearGradientBrush %u\n",
         brush_pixels(t, surface, base));
  D2D1_POINT_2F a = ID2D1LinearGradientBrush_GetStartPoint(line),
                b = ID2D1LinearGradientBrush_GetEndPoint(line);
  printf("ID2D1LinearGradientBrush_GetStartPoint %d %d\n", (int)a.x, (int)a.y);
  printf("ID2D1LinearGradientBrush_GetEndPoint %d %d\n", (int)b.x, (int)b.y);
  ID2D1LinearGradientBrush_GetGradientStopCollection(line, &got);
  printf("ID2D1LinearGradientBrush_GetGradientStopCollection %d\n", got == c);
  ID2D1GradientStopCollection_Release(got);
  D2D1_POINT_2F start = {10, 1}, end = {10, 9};
  ID2D1LinearGradientBrush_SetStartPoint(line, start);
  printf("ID2D1LinearGradientBrush_SetStartPoint %u\n", brush_pixels(t, surface, base));
  ID2D1LinearGradientBrush_SetEndPoint(line, end);
  printf("ID2D1LinearGradientBrush_SetEndPoint %u\n", brush_pixels(t, surface, base));
  ID2D1LinearGradientBrush_Release(line);
  D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rp = {{9, 6}, {0, 0}, 9, 6};
  ID2D1RadialGradientBrush *rad = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateRadialGradientBrush(t, &rp, NULL, c, &rad));
  base = (ID2D1Brush *)rad;
  printf("ID2D1RenderTarget_CreateRadialGradientBrush %u\n",
         brush_pixels(t, surface, base));
  ID2D1RadialGradientBrush_GetGradientStopCollection(rad, &got);
  printf("ID2D1RadialGradientBrush_GetGradientStopCollection %d\n", got == c);
  ID2D1GradientStopCollection_Release(got);
  D2D1_POINT_2F center = {7, 5}, offset = {1, -1};
  a = ID2D1RadialGradientBrush_GetCenter(rad);
  printf("ID2D1RadialGradientBrush_GetCenter %d %d\n", (int)a.x, (int)a.y);
  ID2D1RadialGradientBrush_SetCenter(rad, center);
  printf("ID2D1RadialGradientBrush_SetCenter %u\n", brush_pixels(t, surface, base));
  a = ID2D1RadialGradientBrush_GetGradientOriginOffset(rad);
  printf("ID2D1RadialGradientBrush_GetGradientOriginOffset %d %d\n", (int)a.x,
         (int)a.y);
  ID2D1RadialGradientBrush_SetGradientOriginOffset(rad, offset);
  printf("ID2D1RadialGradientBrush_SetGradientOriginOffset %u\n",
         brush_pixels(t, surface, base));
  printf("ID2D1RadialGradientBrush_GetRadiusX %d\n",
         (int)ID2D1RadialGradientBrush_GetRadiusX(rad));
  ID2D1RadialGradientBrush_SetRadiusX(rad, 7);
  printf("ID2D1RadialGradientBrush_SetRadiusX %u\n", brush_pixels(t, surface, base));
  printf("ID2D1RadialGradientBrush_GetRadiusY %d\n",
         (int)ID2D1RadialGradientBrush_GetRadiusY(rad));
  ID2D1RadialGradientBrush_SetRadiusY(rad, 4);
  printf("ID2D1RadialGradientBrush_SetRadiusY %u\n", brush_pixels(t, surface, base));
  ID2D1RadialGradientBrush_Release(rad);
  ID2D1GradientStopCollection_Release(c);
}

static void shared_cases(ID2D1RenderTarget *t, IWICBitmap *surface, ID2D1Bitmap *b) {
  ID2D1Bitmap *shared = NULL;
  D2D1_BITMAP_PROPERTIES props = {
      {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96};
  HRESULT hr =
      ID2D1RenderTarget_CreateSharedBitmap(t, &IID_ID2D1Bitmap, b, &props, &shared);
  bitmap_ok(hr);
  FLOAT x, y;
  ID2D1Bitmap_GetDpi(shared, &x, &y);
  D2D1_SIZE_U extent = ID2D1Bitmap_GetPixelSize(shared);
  printf("ID2D1RenderTarget_CreateSharedBitmap %d %d %u %u\n", (int)x, (int)y,
         (unsigned)extent.width, (unsigned)extent.height);
  D2D1_COLOR_F green = {0, 1, 0, 1};
  ID2D1SolidColorBrush *brush = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateSolidColorBrush(t, &green, NULL, &brush));
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  // Wine reports the labels of the failed mask even after SetTags changes them.
  D2D1_TAG first = ((D2D1_TAG)1 << 40) + 71, second = ((D2D1_TAG)3 << 40) + 83;
  D2D1_TAG a = 0, z = 0;
  ID2D1RenderTarget_SetTags(t, first, second);
  ID2D1RenderTarget_FillOpacityMask(t, b, (ID2D1Brush *)brush,
                                    D2D1_OPACITY_MASK_CONTENT_GRAPHICS, NULL, NULL);
  ID2D1RenderTarget_SetTags(t, 111, 222);
  HRESULT invalid = ID2D1RenderTarget_EndDraw(t, &a, &z);
  if (invalid != (HRESULT)0x88990001 || a != first || z != second) {
    abort();
  }
#ifndef _WIN32
  // Flush has the same tag contract but keeps the current draw session open.
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_SetTags(t, second, first);
  ID2D1RenderTarget_FillOpacityMask(t, b, (ID2D1Brush *)brush,
                                    D2D1_OPACITY_MASK_CONTENT_GRAPHICS, NULL, NULL);
  ID2D1RenderTarget_SetTags(t, 333, 444);
  ID2D1RenderTarget_PopLayer(t);
  if (ID2D1RenderTarget_Flush(t, &a, &z) != invalid || a != second || z != first) {
    abort();
  }
  bitmap_ok(ID2D1RenderTarget_Flush(t, &a, &z));
  if (a || z) {
    abort();
  }
  ID2D1RenderTarget_GetTags(t, &a, &z);
  if (a != 333 || z != 444) {
    abort();
  }
  ID2D1RenderTarget_Clear(t, &green);
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, &a, &z));
  if (a || z) {
    abort();
  }
#endif
  ID2D1RenderTarget_SetTags(t, 0, 0);
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_ALIASED);
#ifdef D2D_CHECK_TRANSFER
  // Wine produces blank shared/mask draws and ignores layer opacity. Compare
  // these pixels with known source bytes instead of recording empty output.
  unsigned before = bitmap_pixels(t, surface, shared, 0);
  if (before != bitmap_pixels(t, surface, b, 0)) {
    abort();
  }
#endif
#if defined(D2D_CHECK_TRANSFER) || defined(_WIN32)
  BYTE patch[16] = {0, 0, 0, 0, 0, 0, 48, 64, 0, 64, 0, 128, 0, 0, 240, 255};
#ifndef _WIN32
  D2D1_RECT_U r = {0, 0, 2, 2};
  bitmap_ok(ID2D1Bitmap_CopyFromMemory(b, &r, patch, 8));
  unsigned changed = bitmap_pixels(t, surface, shared, 0);
  if (changed == before || changed != bitmap_pixels(t, surface, b, 0)) {
    abort();
  }
#endif
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
#ifdef _WIN32
  // Independent reference for the four mask texels using solid brush opacity.
  for (int i = 0; i < 4; i++) {
    FLOAT u = 4 + i % 2, v = 6 + i / 2;
    D2D1_RECT_F cell = {u, v, u + 1, v + 1};
    ID2D1Brush_SetOpacity((ID2D1Brush *)brush, patch[4 * i + 3] / 255.0f);
    ID2D1RenderTarget_FillRectangle(t, &cell, (ID2D1Brush *)brush);
  }
  ID2D1Brush_SetOpacity((ID2D1Brush *)brush, 1);
#else
  D2D1_RECT_F src = {0, 0, 2, 2}, dst = {4, 6, 6, 8};
  ID2D1RenderTarget_FillOpacityMask(t, b, (ID2D1Brush *)brush,
                                    D2D1_OPACITY_MASK_CONTENT_GRAPHICS, &dst, &src);
#endif
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  WICRect rect = {4, 6, 2, 2};
  BYTE px[16];
  bitmap_ok(IWICBitmap_CopyPixels(surface, &rect, 8, 16, px));
  for (int i = 0; i < 16; i += 4) {
    if (px[i] || px[i + 2] || px[i + 1] != patch[i + 3] || px[i + 3] != patch[i + 3]) {
      abort();
    }
  }
#endif
  ID2D1Bitmap_Release(shared);
  ID2D1Layer *layer = NULL;
  D2D1_SIZE_F size = {12, 10};
  HRESULT made = ID2D1RenderTarget_CreateLayer(t, &size, &layer);
  printf("ID2D1RenderTarget_CreateLayer %08x %d\n", (unsigned)made, layer != NULL);
  if (layer) {
    D2D1_SIZE_F got = ID2D1Layer_GetSize(layer);
    printf("ID2D1Layer_GetSize %d %d\n", (int)got.width, (int)got.height);
#ifdef D2D_CHECK_TRANSFER
    D2D1_LAYER_PARAMETERS params = {
        {2, 2, 10, 10}, NULL, D2D1_ANTIALIAS_MODE_ALIASED, {1, 0, 0, 1, 0, 0},
        0.5f,           NULL, D2D1_LAYER_OPTIONS_NONE};
    D2D1_COLOR_F blue = {0, 0, 1, 1};
    D2D1_RECT_F box = {0, 0, 7, 7};
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, &blue);
    ID2D1RenderTarget_PushLayer(t, &params, layer);
    ID2D1RenderTarget_FillRectangle(t, &box, (ID2D1Brush *)brush);
    ID2D1RenderTarget_PopLayer(t);
    hr = ID2D1RenderTarget_EndDraw(t, NULL, NULL);
    WICRect edge = {1, 3, 2, 1};
    bitmap_ok(IWICBitmap_CopyPixels(surface, &edge, 8, 8, px));
    bitmap_ok(hr);
    if (px[0] != 255 || px[1] || px[2] || px[3] != 255 || px[4] != 128 ||
        px[5] != 128 || px[6] || px[7] != 255) {
      abort();
    }
    // An unbalanced draw must discard its buffer and release the layer for reuse.
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_PushLayer(t, &params, layer);
    if (SUCCEEDED(ID2D1RenderTarget_EndDraw(t, NULL, NULL))) {
      abort();
    }
    ID2D1Factory *factory = NULL;
    ID2D1RectangleGeometry *mask = NULL;
    ID2D1Layer_GetFactory(layer, &factory);
    D2D1_RECT_F strip = {0, 0, 1, 6};
    bitmap_ok(ID2D1Factory_CreateRectangleGeometry(factory, &strip, &mask));
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, NULL);
    ID2D1RenderTarget_PushLayer(t, &params, layer);
    params.geometricMask = (ID2D1Geometry *)mask;
    params.maskTransform._31 = 2;
    params.opacityBrush = (ID2D1Brush *)brush;
    ID2D1RenderTarget_PushLayer(t, &params, NULL);
    ID2D1RenderTarget_FillRectangle(t, &box, (ID2D1Brush *)brush);
    ID2D1RenderTarget_PopLayer(t);
    ID2D1RenderTarget_PopLayer(t);
    bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
#elif defined(_WIN32)
    // The nested half-opacity layers above leave one quarter-opacity strip.
    D2D1_RECT_F clipped = {2, 2, 3, 6};
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, NULL);
    ID2D1Brush_SetOpacity((ID2D1Brush *)brush, .25f);
    ID2D1RenderTarget_FillRectangle(t, &clipped, (ID2D1Brush *)brush);
    bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
#endif
#if defined(D2D_CHECK_TRANSFER) || defined(_WIN32)
    BYTE strip_pixels[64 * 64 * 4];
    bitmap_ok(
        IWICBitmap_CopyPixels(surface, NULL, 256, sizeof strip_pixels, strip_pixels));
    for (int i = 0; i < 4096; i++) {
      BYTE alpha = i % 64 == 2 && i / 64 >= 2 && i / 64 < 6 ? 64 : 0;
      BYTE *pixel = strip_pixels + 4 * i;
      if (pixel[0] || pixel[1] != alpha || pixel[2] || pixel[3] != alpha) {
        abort();
      }
    }
#endif
#ifdef D2D_CHECK_TRANSFER
    ID2D1RectangleGeometry_Release(mask);
    ID2D1Factory_Release(factory);
#endif
    ID2D1Layer_Release(layer);
  }
  ID2D1SolidColorBrush_Release(brush);
}

static void transformed_cases(ID2D1RenderTarget *t, IWICBitmap *surface) {
  ID2D1Factory *f = NULL;
  ID2D1RenderTarget_GetFactory(t, &f);
  ID2D1RectangleGeometry *rect = NULL;
  D2D1_RECT_F box = {1, 2, 9, 8};
  bitmap_ok(ID2D1Factory_CreateRectangleGeometry(f, &box, &rect));
  D2D1_MATRIX_3X2_F scale = {2, 0, 0, 3, 4, 1}, turn = {0, 1, -1, 0, 39, 3};
  ID2D1TransformedGeometry *a = NULL, *b = NULL;
  bitmap_ok(
      ID2D1Factory_CreateTransformedGeometry(f, (ID2D1Geometry *)rect, &scale, &a));
  bitmap_ok(ID2D1Factory_CreateTransformedGeometry(f, (ID2D1Geometry *)a, &turn, &b));
  ID2D1Geometry *source = NULL;
  ID2D1TransformedGeometry_GetSourceGeometry(b, &source);
  ID2D1RectangleGeometry_Release(rect);
  ID2D1TransformedGeometry_Release(a);
  D2D1_RECT_F first;
  bitmap_ok(ID2D1Geometry_GetBounds(source, NULL, &first));
  printf("ID2D1TransformedGeometry_GetSourceGeometry %d %d %d %d %d\n",
         source == (ID2D1Geometry *)a, (int)first.left, (int)first.top,
         (int)first.right, (int)first.bottom);
  ID2D1Geometry_Release(source);
  D2D1_MATRIX_3X2_F got;
  ID2D1TransformedGeometry_GetTransform(b, &got);
  printf("ID2D1TransformedGeometry_GetTransform %d %d %d %d %d %d\n", (int)got._11,
         (int)got._12, (int)got._21, (int)got._22, (int)got._31, (int)got._32);
  ID2D1Geometry *g = (ID2D1Geometry *)b;
  D2D1_MATRIX_3X2_F world = {1, 0, 0, 1, 3, 5};
#ifdef D2D_CHECK_TRANSFER
  // Wine 10 applies the inner scale twice to nested bounds. Verify the four
  // transformed corners independently against the rendered rectangle.
  D2D1_RECT_F bounds;
  bitmap_ok(ID2D1Geometry_GetBounds(g, &world, &bounds));
  if (bounds.left != 17 || bounds.top != 14 || bounds.right != 35 ||
      bounds.bottom != 30) {
    abort();
  }
  FLOAT area, length;
  bitmap_ok(ID2D1Geometry_ComputeArea(g, &world, 0.25f, &area));
  bitmap_ok(ID2D1Geometry_ComputeLength(g, &world, 0.25f, &length));
  if (area != 288 || length != 68) {
    abort();
  }
#endif
  D2D1_COLOR_F red = {1, 0, 0, 1}, green = {0, 1, 0, 1};
  ID2D1SolidColorBrush *fill = NULL, *edge = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateSolidColorBrush(t, &red, NULL, &fill));
  bitmap_ok(ID2D1RenderTarget_CreateSolidColorBrush(t, &green, NULL, &edge));
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_SetTransform(t, &world);
  ID2D1RenderTarget_FillGeometry(t, g, (ID2D1Brush *)fill, NULL);
  ID2D1RenderTarget_DrawGeometry(t, g, (ID2D1Brush *)edge, 2, NULL);
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  BYTE buf[64 * 64 * 4];
  bitmap_ok(IWICBitmap_CopyPixels(surface, NULL, 256, sizeof buf, buf));
  unsigned hash = 2166136261u;
  int reds = 0, greens = 0;
  for (int i = 0; i < 64 * 64 * 4; i++) {
    hash = (hash ^ buf[i]) * 16777619u;
    if (i % 4 == 2 && buf[i]) {
      reds++;
    }
    if (i % 4 == 1 && buf[i]) {
      greens++;
    }
  }
  // Reflect a narrow shape and clip its left edge.
  ID2D1TransformedGeometry *mirror = NULL;
  D2D1_MATRIX_3X2_F reflect = {-0.5f, 0, 0, 1, 18.5f, 8};
  ID2D1RectangleGeometry *small = NULL;
  bitmap_ok(ID2D1Factory_CreateRectangleGeometry(f, &box, &small));
  bitmap_ok(ID2D1Factory_CreateTransformedGeometry(f, (ID2D1Geometry *)small, &reflect,
                                                   &mirror));
  ID2D1RectangleGeometry_Release(small);
  D2D1_RECT_F clip = {15, 4, 24, 23};
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_PushAxisAlignedClip(t, &clip, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1RenderTarget_DrawGeometry(t, (ID2D1Geometry *)mirror, (ID2D1Brush *)edge, 2,
                                 NULL);
  ID2D1RenderTarget_PopAxisAlignedClip(t);
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  bitmap_ok(IWICBitmap_CopyPixels(surface, NULL, 256, sizeof buf, buf));
  unsigned wide = 2166136261u;
  int painted = 0;
  for (int i = 0; i < 64 * 64 * 4; i++) {
    wide = (wide ^ buf[i]) * 16777619u;
    if (i % 4 == 1 && buf[i]) {
      painted++;
    }
  }
  printf("ID2D1Factory_CreateTransformedGeometry %d %d %u %d %u\n", reds, greens, hash,
         painted, wide);
#ifdef D2D_CHECK_TRANSFER
  // Wine 10 leaves gaps at the corners for very wide strokes. Check the
  // complete expanded rectangle independently, including its interior.
  ID2D1RenderTarget_BeginDraw(t);
  ID2D1RenderTarget_Clear(t, NULL);
  ID2D1RenderTarget_DrawGeometry(t, (ID2D1Geometry *)mirror, (ID2D1Brush *)edge, 10,
                                 NULL);
  bitmap_ok(ID2D1RenderTarget_EndDraw(t, NULL, NULL));
  bitmap_ok(IWICBitmap_CopyPixels(surface, NULL, 256, sizeof buf, buf));
  for (int y = 0; y < 64; y++) {
    for (int x = 0; x < 64; x++) {
      BYTE expected = x >= 12 && x < 26 && y >= 10 && y < 26 ? 255 : 0;
      BYTE *pixel = buf + 256 * y + 4 * x;
      if (pixel[0] || pixel[1] != expected || pixel[2] || pixel[3] != expected) {
        abort();
      }
    }
  }
#endif
  ID2D1TransformedGeometry_Release(mirror);
  ID2D1SolidColorBrush_Release(fill);
  ID2D1SolidColorBrush_Release(edge);
  ID2D1TransformedGeometry_Release(b);
  ID2D1Factory_Release(f);
}

static void bitmap_cases(ID2D1RenderTarget *t, IWICBitmap *surface) {
  D2D1_MATRIX_3X2_F identity = {1, 0, 0, 1, 0, 0};
  ID2D1RenderTarget_SetTransform(t, &identity);
  ID2D1RenderTarget_SetDpi(t, 96, 96);
  ID2D1RenderTarget_SetAntialiasMode(t, D2D1_ANTIALIAS_MODE_ALIASED);
  D2D1_BITMAP_PROPERTIES props = {
      {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 192, 96};
  D2D1_SIZE_U size = {4, 2};
  BYTE pixels[40] = {0, 0, 240, 255, 0,  160, 0,  255, 80, 0,   0,  255, 0,  0,
                     0, 0, 1,   2,   3,  4,   0,  0,   0,  255, 32, 64,  96, 128,
                     0, 0, 128, 128, 96, 96,  96, 255, 1,  2,   3,  4};
  ID2D1Bitmap *b = NULL, *dest = NULL, *wic = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateBitmap(t, size, pixels, 20, &props, &b));
  D2D1_SIZE_F dips = ID2D1Bitmap_GetSize(b);
  D2D1_SIZE_U px = ID2D1Bitmap_GetPixelSize(b);
  D2D1_PIXEL_FORMAT fmt = ID2D1Bitmap_GetPixelFormat(b);
  FLOAT x, y;
  ID2D1Bitmap_GetDpi(b, &x, &y);
  printf("ID2D1Bitmap_GetSize %d %d\n", (int)dips.width, (int)dips.height);
  printf("ID2D1Bitmap_GetPixelSize %u %u\n", (unsigned)px.width, (unsigned)px.height);
  printf("ID2D1Bitmap_GetPixelFormat %d %d\n", fmt.format, fmt.alphaMode);
  printf("ID2D1Bitmap_GetDpi %d %d\n", (int)x, (int)y);
  ID2D1Bitmap_Release(b);
  props.dpiX = 96;
  bitmap_ok(ID2D1RenderTarget_CreateBitmap(t, size, pixels, 20, &props, &b));
  pixels[2] = 0;
  printf("ID2D1RenderTarget_CreateBitmap %u\n", bitmap_pixels(t, surface, b, 0));
  unsigned nearest = bitmap_pixels(t, surface, b, 1),
           linear = bitmap_pixels(t, surface, b, 2),
           half = bitmap_pixels(t, surface, b, 3);
  printf("ID2D1RenderTarget_DrawBitmap %u %u %u\n", nearest, linear, half);
  D2D1_RECT_U rect = {1, 0, 3, 2};
  BYTE patch[20] = {16, 32, 48, 255, 64, 80,  96, 255, 0,  0,
                    0,  0,  0,  48,  96, 128, 16, 32,  48, 64};
  bitmap_ok(ID2D1Bitmap_CopyFromMemory(b, &rect, patch, 12));
  printf("ID2D1Bitmap_CopyFromMemory %u\n", bitmap_pixels(t, surface, b, 0));
  bitmap_ok(ID2D1RenderTarget_CreateBitmap(t, size, pixels, 20, &props, &dest));
  D2D1_POINT_2U pt = {2, 0};
  bitmap_ok(ID2D1Bitmap_CopyFromBitmap(dest, &pt, b, &rect));
  printf("ID2D1Bitmap_CopyFromBitmap %u\n", bitmap_pixels(t, surface, dest, 0));
  bitmap_ok(ID2D1RenderTarget_CreateBitmapFromWicBitmap(t, (IWICBitmapSource *)surface,
                                                        NULL, &wic));
  printf("ID2D1RenderTarget_CreateBitmapFromWicBitmap %u\n",
         bitmap_pixels(t, surface, wic, 1));
  ID2D1BitmapRenderTarget *off = NULL;
  D2D1_SIZE_F desired = {4, 2};
  D2D1_SIZE_U physical = {8, 4};
  bitmap_ok(ID2D1RenderTarget_CreateCompatibleRenderTarget(
      t, &desired, &physical, NULL, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &off));
  ID2D1RenderTarget *rt = (ID2D1RenderTarget *)off;
  ID2D1RenderTarget_GetDpi(rt, &x, &y);
  D2D1_SIZE_U actual = ID2D1RenderTarget_GetPixelSize(rt);
  printf("ID2D1RenderTarget_CreateCompatibleRenderTarget %u %u %d %d\n",
         (unsigned)actual.width, (unsigned)actual.height, (int)x, (int)y);
  ID2D1Bitmap *live = NULL;
  bitmap_ok(ID2D1BitmapRenderTarget_GetBitmap(off, &live));
  D2D1_COLOR_F green = {0, 1, 0, 1}, red = {1, 0, 0, 1};
  ID2D1RenderTarget_BeginDraw(rt);
  ID2D1RenderTarget_Clear(rt, &green);
  D2D1_RECT_F band = {1, 0, 3, 1};
  ID2D1RenderTarget_PushAxisAlignedClip(rt, &band, D2D1_ANTIALIAS_MODE_ALIASED);
  ID2D1RenderTarget_Clear(rt, &red);
  ID2D1RenderTarget_PopAxisAlignedClip(rt);
#ifdef D2D_CHECK_TRANSFER
  // Wine 10 reports E_NOTIMPL for both calls. Check the portable surface
  // independently, without adding these methods to the Wine recording.
  D2D1_TAG first = 22, second = 33;
  bitmap_ok(ID2D1RenderTarget_Flush(rt, &first, &second));
  if (first || second) {
    abort();
  }
#elif defined(_WIN32)
  // Read the same device pixels via the completed compatible bitmap on Wine.
  bitmap_ok(ID2D1RenderTarget_EndDraw(rt, NULL, NULL));
#endif
#if defined(D2D_CHECK_TRANSFER) || defined(_WIN32)
  D2D1_RECT_U crop = {1, 1, 4, 3};
  D2D1_POINT_2U offset = {1, 0};
  ID2D1Bitmap *transfer = NULL;
  bitmap_ok(ID2D1RenderTarget_CreateBitmap(t, size, pixels, 20, &props, &transfer));
#ifdef _WIN32
  bitmap_ok(ID2D1Bitmap_CopyFromBitmap(transfer, &offset, live, &crop));
#else
  bitmap_ok(ID2D1Bitmap_CopyFromRenderTarget(transfer, &offset, rt, &crop));
#endif
  bitmap_pixels(t, surface, transfer, 0);
  ID2D1Bitmap_Release(transfer);
  WICRect check = {1, 0, 3, 2};
  BYTE area[24];
  bitmap_ok(IWICBitmap_CopyPixels(surface, &check, 12, sizeof area, area));
  for (int i = 0; i < 6; i++) {
    int is_red = i == 1 || i == 2;
    if (area[4 * i] || area[4 * i + 1] != 255 * !is_red ||
        area[4 * i + 2] != 255 * is_red || area[4 * i + 3] != 255) {
      abort();
    }
  }
#endif
#ifndef _WIN32
  bitmap_ok(ID2D1RenderTarget_EndDraw(rt, NULL, NULL));
#endif
  ID2D1BitmapRenderTarget_Release(off);
  printf("ID2D1BitmapRenderTarget_GetBitmap %u\n", bitmap_pixels(t, surface, live, 1));
  ID2D1Bitmap_Release(live);
  tiled_brush(t, surface, b, dest);
  gradient_cases(t, surface);
  shared_cases(t, surface, b);
  transformed_cases(t, surface);
  ID2D1Bitmap_Release(wic);
  ID2D1Bitmap_Release(dest);
  ID2D1Bitmap_Release(b);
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
  bitmap_cases(t, bitmap);
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
  return 0;
}
#endif
