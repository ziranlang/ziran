/* Install the repository font in the isolated test environment. */
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#undef D2D_SUITE
#endif

static void installed_cases(void) {
#ifndef _WIN32
  WCHAR path[512];
  font_path(path);
  if (!AddFontResourceW(path)) {
    abort();
  }
#endif
  IDWriteFactory *factory = NULL;
  IDWriteFontCollection *collection = NULL;
  IDWriteGdiInterop *interop = NULL;
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&factory));
  font_ok(IDWriteFactory_GetGdiInterop(factory, &interop));
  HRESULT hr = IDWriteFactory_GetSystemFontCollection(factory, &collection, TRUE);
  font_ok(hr);
  WCHAR name[] = {'Z', 'i', 'r', 'a', 'n', ' ', 'T', 'e',
                  's', 't', ' ', 'P', 'a', 'g', 'e', 0};
  UINT32 index;
  BOOL found;
  font_ok(IDWriteFontCollection_FindFamilyName(collection, name, &index, &found));
  printf("IDWriteFactory_GetSystemFontCollection %d %d %d\n", (int)hr, found,
         index < IDWriteFontCollection_GetFontFamilyCount(collection));
  fflush(stdout);
  if (!found) {
    abort();
  }
  LOGFONTW lf = {0};
  lf.lfHeight = -20;
  lf.lfCharSet = 1; /* DEFAULT_CHARSET */
  lf.lfWeight = 400;
  memcpy(lf.lfFaceName, name, sizeof name);
  IDWriteFont *font = NULL;
  hr = IDWriteGdiInterop_CreateFontFromLOGFONT(interop, &lf, &font);
  font_ok(hr);
  BOOL system = FALSE;
  LOGFONTW result = {0};
  font_ok(IDWriteGdiInterop_ConvertFontToLOGFONT(interop, font, &result, &system));
  IDWriteFont_Release(font);
  font = NULL;
  LOGFONTW missing = lf;
  missing.lfFaceName[0] = 'X';
  HRESULT unknown = IDWriteGdiInterop_CreateFontFromLOGFONT(interop, &missing, &font);
  printf("IDWriteGdiInterop_CreateFontFromLOGFONT %d %d %d %d %08x %d\n", (int)hr,
         system, (int)result.lfWeight, !memcmp(result.lfFaceName, name, sizeof name),
         (unsigned)unknown, font == NULL);
  if (font) {
    IDWriteFont_Release(font);
  }
  IDWriteBitmapRenderTarget *target = NULL;
  font_ok(IDWriteGdiInterop_CreateBitmapRenderTarget(interop, NULL, 40, 32, &target));
  HDC dc = IDWriteBitmapRenderTarget_GetMemoryDC(target);
  HFONT selected = CreateFontIndirectW(&lf);
  if (!selected) {
    abort();
  }
  HGDIOBJ old = SelectObject(dc, selected);
#ifndef _WIN32
  /* Removing a registered resource must not invalidate a selected face
   * or an earlier snapshot. A fresh collection must observe removal. */
  if (DeleteObject(selected) || !RemoveFontResourceW(path)) {
    abort();
  }
  IDWriteFontCollection *fresh = NULL;
  font_ok(IDWriteFactory_GetSystemFontCollection(factory, &fresh, TRUE));
  font_ok(IDWriteFontCollection_FindFamilyName(fresh, name, &index, &found));
  if (found) {
    abort();
  }
  IDWriteFontCollection_Release(fresh);
  font_ok(IDWriteFontCollection_FindFamilyName(collection, name, &index, &found));
  if (!found) {
    abort();
  }
#endif
  IDWriteFontFace *face = NULL;
  hr = IDWriteGdiInterop_CreateFontFaceFromHdc(interop, dc, &face);
  font_ok(hr);
  SelectObject(dc, old);
  if (!DeleteObject(selected)) {
    abort();
  }
  IDWriteBitmapRenderTarget_Release(target);
  DWRITE_FONT_METRICS metrics;
  IDWriteFontFace_GetMetrics(face, &metrics);
  UINT32 chars[] = {65, 66};
  UINT16 glyphs[2];
  font_ok(IDWriteFontFace_GetGlyphIndices(face, chars, 2, glyphs));
  printf("IDWriteGdiInterop_CreateFontFaceFromHdc %d %d %d %d %d\n", (int)hr,
         metrics.designUnitsPerEm, metrics.ascent, glyphs[0], glyphs[1]);
  IDWriteFontFace_Release(face);
  IDWriteFontCollection_Release(collection);
  IDWriteGdiInterop_Release(interop);
  IDWriteFactory_Release(factory);
}
#ifndef D2D_SUITE
int main(void) {
  installed_cases();
  return 0;
}
#endif
