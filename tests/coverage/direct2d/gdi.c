/* Reuse the repository TrueType fixture and its application collection loader. */
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#include "collection.c"
#undef D2D_SUITE
#endif
static void gdi_cases(void) {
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
  IDWriteFontFamily *family = NULL;
  IDWriteFont *font = NULL;
  IDWriteFontFace *face = NULL;
  font_ok(IDWriteFontCollection_GetFontFamily(fonts, 0, &family));
  font_ok(IDWriteFontFamily_GetFont(family, 0, &font));
  font_ok(IDWriteFont_CreateFontFace(font, &face));
  IDWriteGdiInterop *g = NULL;
  HRESULT hr = IDWriteFactory_GetGdiInterop(factory, &g);
  font_ok(hr);
  printf("IDWriteFactory_GetGdiInterop %d %d\n", (int)hr, g != NULL);
  LOGFONTW lf = {0};
  BOOL system = TRUE;
  hr = IDWriteGdiInterop_ConvertFontToLOGFONT(g, font, &lf, &system);
  printf("IDWriteGdiInterop_ConvertFontToLOGFONT %08x %d %d %d %d %d %d %d %d %d\n",
         (unsigned)hr, system, (int)lf.lfWeight, lf.lfItalic, lf.lfCharSet,
         lf.lfOutPrecision, lf.lfQuality, lf.lfPitchAndFamily, lf.lfFaceName[0],
         lf.lfFaceName[14]);
  memset(&lf, 0, sizeof lf);
  hr = IDWriteGdiInterop_ConvertFontFaceToLOGFONT(g, face, &lf);
  printf("IDWriteGdiInterop_ConvertFontFaceToLOGFONT %08x %d %d %d %d %d %d %d %d\n",
         (unsigned)hr, (int)lf.lfWeight, lf.lfItalic, lf.lfCharSet, lf.lfOutPrecision,
         lf.lfQuality, lf.lfPitchAndFamily, lf.lfFaceName[0], lf.lfFaceName[14]);
  IDWriteBitmapRenderTarget *t = NULL;
  hr = IDWriteGdiInterop_CreateBitmapRenderTarget(g, NULL, 43, 29, &t);
  font_ok(hr);
  printf("IDWriteGdiInterop_CreateBitmapRenderTarget %d %d\n", (int)hr, t != NULL);
  SIZE sz = {0};
  font_ok(IDWriteBitmapRenderTarget_GetSize(t, &sz));
  printf("IDWriteBitmapRenderTarget_GetSize %d %d\n", (int)sz.cx, (int)sz.cy);
  FLOAT old = IDWriteBitmapRenderTarget_GetPixelsPerDip(t);
  hr = IDWriteBitmapRenderTarget_SetPixelsPerDip(t, 0);
  font_ok(IDWriteBitmapRenderTarget_SetPixelsPerDip(t, 1.5f));
  printf("IDWriteBitmapRenderTarget_SetPixelsPerDip %08x %.1f\n", (unsigned)hr,
         IDWriteBitmapRenderTarget_GetPixelsPerDip(t));
  printf("IDWriteBitmapRenderTarget_GetPixelsPerDip %.1f\n", old);
  DWRITE_MATRIX m = {1, 2, 3, 4, 5, 6}, read = {0};
  font_ok(IDWriteBitmapRenderTarget_SetCurrentTransform(t, &m));
  font_ok(IDWriteBitmapRenderTarget_GetCurrentTransform(t, &read));
  printf("IDWriteBitmapRenderTarget_SetCurrentTransform %d\n",
         !memcmp(&read, &m, sizeof m));
  font_ok(IDWriteBitmapRenderTarget_SetCurrentTransform(t, NULL));
  font_ok(IDWriteBitmapRenderTarget_GetCurrentTransform(t, &read));
  printf(
      "IDWriteBitmapRenderTarget_GetCurrentTransform %.1f %.1f %.1f %.1f %.1f %.1f\n",
      read.m11, read.m12, read.m21, read.m22, read.dx, read.dy);
  font_ok(IDWriteBitmapRenderTarget_Resize(t, 64, 32));
  font_ok(IDWriteBitmapRenderTarget_GetSize(t, &sz));
  printf("IDWriteBitmapRenderTarget_Resize %d %d %.1f\n", (int)sz.cx, (int)sz.cy,
         IDWriteBitmapRenderTarget_GetPixelsPerDip(t));
  HDC dc = IDWriteBitmapRenderTarget_GetMemoryDC(t);
  if (!dc) {
    abort();
  }
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 64; ++x) {
      if (SetPixel(dc, x, y, 0x00ff0000) != 0x00ff0000) {
        abort();
      }
    }
  }
  font_ok(IDWriteBitmapRenderTarget_SetPixelsPerDip(t, 1));
  IDWriteRenderingParams *rp = NULL;
  font_ok(IDWriteFactory_CreateCustomRenderingParams(
      factory, 1, 0, 0, DWRITE_PIXEL_GEOMETRY_FLAT, DWRITE_RENDERING_MODE_ALIASED,
      &rp));
  UINT16 ids[] = {2, 2};
  FLOAT adv[] = {20, 20};
  DWRITE_GLYPH_RUN run = {face, 20, 2, ids, adv, NULL, FALSE, 0};
  RECT bounds = {0};
  hr = IDWriteBitmapRenderTarget_DrawGlyphRun(t, 4, 24, DWRITE_MEASURING_MODE_NATURAL,
                                              &run, rp, 255, &bounds);
  printf("IDWriteBitmapRenderTarget_DrawGlyphRun %08x %d %d %d %d\n", (unsigned)hr,
         (int)bounds.left, (int)bounds.top, (int)bounds.right, (int)bounds.bottom);
  unsigned hash = 0, nred = 0;
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 64; x++) {
      COLORREF pixel = GetPixel(dc, x, y);
      if (pixel == 255) {
        ++nred;
      }
      hash = hash * 31 + (unsigned)pixel;
    }
  }
  printf("IDWriteBitmapRenderTarget_GetMemoryDC %u %u\n", nred, hash);
  IDWriteRenderingParams_Release(rp);
  IDWriteBitmapRenderTarget_Release(t);
  IDWriteGdiInterop_Release(g);
  IDWriteFontFace_Release(face);
  IDWriteFont_Release(font);
  IDWriteFontFamily_Release(family);
  IDWriteFontCollection_Release(fonts);
  font_ok(IDWriteFactory_UnregisterFontCollectionLoader(factory, &test_collection));
  IDWriteFontFile_Release(enumerated_file);
  IDWriteFactory_Release(factory);
}
#ifndef D2D_SUITE
int main(void) {
  gdi_cases();
  return 0;
}
#endif
