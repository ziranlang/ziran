#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#undef D2D_SUITE
#endif
static void glyphs_cases(void) {
  IDWriteFactory *dw = NULL;
  IDWriteFontFile *file = NULL;
  IDWriteFontFace *face = NULL;
  WCHAR path[512];
  font_path(path);
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&dw));
  font_ok(IDWriteFactory_CreateFontFileReference(dw, path, NULL, &file));
  font_ok(IDWriteFactory_CreateFontFace(dw, DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, &file, 0,
                                        DWRITE_FONT_SIMULATIONS_NONE, &face));
  UINT16 ids[] = {2, 1, 2};
  FLOAT adv[] = {20, 10, 20};
  DWRITE_GLYPH_OFFSET off[] = {{0, 0}, {0, 0}, {2, 3}};
  DWRITE_GLYPH_RUN run = {face, 20, 3, ids, adv, off, FALSE, 0};
  IDWriteGlyphRunAnalysis *a = NULL;
  HRESULT hr = IDWriteFactory_CreateGlyphRunAnalysis(
      dw, &run, 1, NULL, DWRITE_RENDERING_MODE_ALIASED, DWRITE_MEASURING_MODE_NATURAL,
      4, 24, &a);
  font_ok(hr);
  printf("IDWriteFactory_CreateGlyphRunAnalysis %d %d\n", (int)hr, a != NULL);
  RECT r = {0}, other = {0};
  font_ok(
      IDWriteGlyphRunAnalysis_GetAlphaTextureBounds(a, DWRITE_TEXTURE_ALIASED_1x1, &r));
  font_ok(IDWriteGlyphRunAnalysis_GetAlphaTextureBounds(a, DWRITE_TEXTURE_CLEARTYPE_3x1,
                                                        &other));
  printf("IDWriteGlyphRunAnalysis_GetAlphaTextureBounds %d %d %d %d %d\n", (int)r.left,
         (int)r.top, (int)r.right, (int)r.bottom, (int)(other.right - other.left));
  BYTE px[64 * 32];
  memset(px, 17, sizeof px);
  RECT area = {0, 0, 64, 32};
  hr = IDWriteGlyphRunAnalysis_CreateAlphaTexture(a, DWRITE_TEXTURE_ALIASED_1x1, &area,
                                                  px, 10);
  font_ok(IDWriteGlyphRunAnalysis_CreateAlphaTexture(a, DWRITE_TEXTURE_ALIASED_1x1,
                                                     &area, px, sizeof px));
  unsigned hash = 0, total = 0;
  for (unsigned i = 0; i < sizeof px; i++) {
    hash = hash * 31 + px[i];
    total += px[i];
  }
  printf("IDWriteGlyphRunAnalysis_CreateAlphaTexture %08x %u %u\n", (unsigned)hr, total,
         hash);
  IDWriteRenderingParams *rp = NULL;
  font_ok(IDWriteFactory_CreateCustomRenderingParams(
      dw, 1.75f, 0.5f, 0.75f, DWRITE_PIXEL_GEOMETRY_RGB, DWRITE_RENDERING_MODE_ALIASED,
      &rp));
  FLOAT gamma = 0, contrast = 0, level = 0;
  font_ok(
      IDWriteGlyphRunAnalysis_GetAlphaBlendParams(a, rp, &gamma, &contrast, &level));
  printf("IDWriteGlyphRunAnalysis_GetAlphaBlendParams %.2f %.2f %.2f\n", gamma,
         contrast, level);
  IDWriteRenderingParams_Release(rp);
  IDWriteGlyphRunAnalysis_Release(a);
  IDWriteFontFace_Release(face);
  IDWriteFontFile_Release(file);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  glyphs_cases();
  return 0;
}
#endif
