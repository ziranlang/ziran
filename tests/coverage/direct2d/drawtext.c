#include <d2d1.h>
#include <wincodec.h>
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#include "collection.c"
#undef D2D_SUITE
#endif
static void drawtext_cases(void) {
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

  IDWriteFactory *factory = NULL;
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&factory));
  WCHAR path[512];
  font_path(path);
  enumeration_position = 0;
  font_ok(
      IDWriteFactory_CreateFontFileReference(factory, path, NULL, &enumerated_file));
  font_ok(IDWriteFactory_RegisterFontCollectionLoader(factory, &test_collection));
  BYTE key = 7;
  IDWriteFontCollection *fonts = NULL;
  font_ok(IDWriteFactory_CreateCustomFontCollection(factory, &test_collection, &key, 1,
                                                    &fonts));
  WCHAR name[] = {'Z', 'i', 'r', 'a', 'n', ' ', 'T', 'e',
                  's', 't', ' ', 'P', 'a', 'g', 'e', 0},
        locale[] = {'e', 'n', '-', 'U', 'S', 0}, text[] = {'A', 'A'};
  IDWriteTextFormat *fmt = NULL;
  font_ok(IDWriteFactory_CreateTextFormat(
      factory, name, fonts, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
      DWRITE_FONT_STRETCH_NORMAL, 20, locale, &fmt));
  IDWriteTextLayout *layout = NULL;
  font_ok(IDWriteFactory_CreateTextLayout(factory, text, 2, fmt, 120, 80, &layout));

  ID2D1SolidColorBrush *solid = NULL;
  D2D1_COLOR_F red = {1, 0, 0, 1}, clear = {0};
  font_ok(ID2D1RenderTarget_CreateSolidColorBrush(t, &red, NULL, &solid));
  ID2D1Brush *brush = (ID2D1Brush *)solid;
  ID2D1RenderTarget_SetTextAntialiasMode(t, D2D1_TEXT_ANTIALIAS_MODE_ALIASED);
  IDWriteFontFamily *family = NULL;
  IDWriteFont *font = NULL;
  IDWriteFontFace *face = NULL;
  font_ok(IDWriteFontCollection_GetFontFamily(fonts, 0, &family));
  font_ok(IDWriteFontFamily_GetFont(family, 0, &font));
  font_ok(IDWriteFont_CreateFontFace(font, &face));
  UINT16 ids[] = {2, 2};
  FLOAT adv[] = {20, 20};
  DWRITE_GLYPH_RUN run = {face, 20, 2, ids, adv, NULL, FALSE, 0};
  D2D1_RECT_F box = {4, 4, 64, 64};
  D2D1_POINT_2F start = {4, 4}, baseline = {4, 24};
  for (int i = 0; i < 3; i++) {
    ID2D1RenderTarget_BeginDraw(t);
    ID2D1RenderTarget_Clear(t, &clear);
    if (!i) {
      ID2D1RenderTarget_DrawGlyphRun(t, baseline, &run, brush,
                                     DWRITE_MEASURING_MODE_NATURAL);
    } else if (i == 1) {
      ID2D1RenderTarget_DrawTextLayout(t, start, layout, brush,
                                       D2D1_DRAW_TEXT_OPTIONS_NONE);
    } else {
      ID2D1RenderTarget_DrawText(t, text, 2, fmt, &box, brush,
                                 D2D1_DRAW_TEXT_OPTIONS_CLIP,
                                 DWRITE_MEASURING_MODE_NATURAL);
    }
    HRESULT hr = ID2D1RenderTarget_EndDraw(t, NULL, NULL);
    BYTE px[64 * 64 * 4];
    font_ok(IWICBitmap_CopyPixels(bitmap, NULL, 256, sizeof px, px));
    unsigned hash = 0, total = 0;
    for (unsigned j = 0; j < sizeof px; j++) {
      hash = hash * 31 + px[j];
      total += px[j];
    }
    printf("ID2D1RenderTarget_%s %08x %u %u\n",
           !i       ? "DrawGlyphRun"
           : i == 1 ? "DrawTextLayout"
                    : "DrawText",
           (unsigned)hr, total, hash);
    fflush(stdout);
  }
  ID2D1PathGeometry *pathgeo = NULL;
  ID2D1GeometrySink *sink = NULL;
  font_ok(ID2D1Factory_CreatePathGeometry(f, &pathgeo));
  font_ok(ID2D1PathGeometry_Open(pathgeo, &sink));
  HRESULT outline = IDWriteFontFace_GetGlyphRunOutline(
      face, 20, ids, adv, NULL, 2, FALSE, FALSE, (IDWriteGeometrySink *)sink);
  font_ok(ID2D1GeometrySink_Close(sink));
  D2D1_RECT_F bounds = {0};
  font_ok(ID2D1PathGeometry_GetBounds(pathgeo, NULL, &bounds));
  printf("IDWriteFontFace_GetGlyphRunOutline %08x %.1f %.1f %.1f %.1f\n",
         (unsigned)outline, bounds.left, bounds.top, bounds.right, bounds.bottom);
  ID2D1GeometrySink_Release(sink);
  ID2D1PathGeometry_Release(pathgeo);
  IDWriteFontFace_Release(face);
  IDWriteFont_Release(font);
  IDWriteFontFamily_Release(family);
  ID2D1SolidColorBrush_Release(solid);
  IDWriteTextLayout_Release(layout);
  IDWriteTextFormat_Release(fmt);
  IDWriteFontCollection_Release(fonts);
  font_ok(IDWriteFactory_UnregisterFontCollectionLoader(factory, &test_collection));
  IDWriteFontFile_Release(enumerated_file);
  IDWriteFactory_Release(factory);
  ID2D1RenderTarget_Release(t);
  IWICBitmap_Release(bitmap);
  IWICImagingFactory_Release(wic);
  ID2D1Factory_Release(f);
  CoUninitialize();
}
#ifndef D2D_SUITE
int main(void) {
  drawtext_cases();
  return 0;
}
#endif
