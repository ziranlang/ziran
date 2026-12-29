/* Use the same repository font in Wine, native C and the ZX image filesystem. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dwrite.h>

static void font_ok(HRESULT hr) {
  if (FAILED(hr)) {
    printf("font failure %08x\n", (unsigned)hr);
    fflush(stdout);
    abort();
  }
}

static void font_path(WCHAR *path) {
#ifdef _WIN32
  if (!GetFullPathNameW(L"tests\\windows\\fonts\\regular.ttf", 512, path, NULL)) {
    abort();
  }
#else
#ifdef ZIRAN_STDIO_H
#include "font_fixture.h"
  const char *name = "regular.ttf";
  FILE *fp = fopen(name, "wb");
  if (!fp || fwrite(font_fixture, 1, sizeof font_fixture, fp) != sizeof font_fixture ||
      fclose(fp)) {
    abort();
  }
#else
  const char *name = "tests/windows/fonts/regular.ttf";
#endif
  do {
    *path++ = (WCHAR)*name;
  } while (*name++);
#endif
}

static void fonts_cases(void) {
  IDWriteFactory *dw = NULL;
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&dw));
  WCHAR path[512], read[512];
  font_path(path);
  UINT32 length = 0;
  while (path[length]) {
    length++;
  }
  IDWriteFontFile *file = NULL;
  FILETIME stamp = {123456, 123000000}, got = {0};
  HRESULT hr = IDWriteFactory_CreateFontFileReference(dw, path, &stamp, &file);
  font_ok(hr);
  printf("IDWriteFactory_CreateFontFileReference %d %d\n", (int)hr, file != NULL);
  const void *key = NULL;
  UINT32 n = 0;
  font_ok(IDWriteFontFile_GetReferenceKey(file, &key, &n));
  printf("IDWriteFontFile_GetReferenceKey %d %d\n", key != NULL,
         n > length * sizeof(WCHAR));
  IDWriteFontFileLoader *loader = NULL;
  font_ok(IDWriteFontFile_GetLoader(file, &loader));
  IDWriteLocalFontFileLoader *local = NULL;
  hr = IDWriteFontFileLoader_QueryInterface(loader, &IID_IDWriteLocalFontFileLoader,
                                            (void **)&local);
  font_ok(hr);
  printf("IDWriteFontFile_GetLoader %d %d\n", (int)hr, local != NULL);
  UINT32 len = 0;
  font_ok(IDWriteLocalFontFileLoader_GetFilePathLengthFromKey(local, key, n, &len));
  printf("IDWriteLocalFontFileLoader_GetFilePathLengthFromKey %d\n", len == length);
  font_ok(IDWriteLocalFontFileLoader_GetFilePathFromKey(local, key, n, read, 512));
  printf("IDWriteLocalFontFileLoader_GetFilePathFromKey %d\n",
         !memcmp(path, read, (length + 1) * sizeof(WCHAR)));
  font_ok(IDWriteLocalFontFileLoader_GetLastWriteTimeFromKey(local, key, n, &got));
  printf("IDWriteLocalFontFileLoader_GetLastWriteTimeFromKey %u %u\n",
         (unsigned)got.dwLowDateTime, (unsigned)got.dwHighDateTime);
  IDWriteFontFileStream *stream = NULL;
  hr = IDWriteFontFileLoader_CreateStreamFromKey(loader, key, n, &stream);
  font_ok(hr);
  printf("IDWriteFontFileLoader_CreateStreamFromKey %d %d\n", (int)hr, stream != NULL);
  UINT64 size = 0, time = 0;
  font_ok(IDWriteFontFileStream_GetFileSize(stream, &size));
  printf("IDWriteFontFileStream_GetFileSize %u\n", (unsigned)size);
  hr = IDWriteFontFileStream_GetLastWriteTime(stream, &time);
  printf("IDWriteFontFileStream_GetLastWriteTime %08x %d\n", (unsigned)hr, time > 0);
  const void *data = NULL;
  void *ctx = NULL;
  font_ok(IDWriteFontFileStream_ReadFileFragment(stream, &data, 4, 4, &ctx));
  const BYTE *bytes = (const BYTE *)data;
  printf("IDWriteFontFileStream_ReadFileFragment %u %u %u %u\n", bytes[0], bytes[1],
         bytes[2], bytes[3]);
  IDWriteFontFileStream_ReleaseFileFragment(stream, ctx);
  font_ok(IDWriteFontFileStream_ReadFileFragment(stream, &data, size - 2, 2, &ctx));
  bytes = (const BYTE *)data;
  printf("IDWriteFontFileStream_ReleaseFileFragment %u %u\n", bytes[0], bytes[1]);
  IDWriteFontFileStream_ReleaseFileFragment(stream, ctx);
  IDWriteFontFileStream_Release(stream);
  BOOL supported = 0;
  DWRITE_FONT_FILE_TYPE ft;
  DWRITE_FONT_FACE_TYPE type;
  UINT32 count = 0;
  font_ok(IDWriteFontFile_Analyze(file, &supported, &ft, &type, &count));
  printf("IDWriteFontFile_Analyze %d %d %d %u\n", supported, ft, type, (unsigned)count);
  IDWriteFontFace *face = NULL;
  hr = IDWriteFactory_CreateFontFace(dw, type, 1, &file, 0,
                                     DWRITE_FONT_SIMULATIONS_NONE, &face);
  font_ok(hr);
  printf("IDWriteFactory_CreateFontFace %d %d\n", (int)hr, face != NULL);
  printf("IDWriteFontFace_GetType %d\n", IDWriteFontFace_GetType(face));
  UINT32 files = 0;
  font_ok(IDWriteFontFace_GetFiles(face, &files, NULL));
  IDWriteFontFile *saved = NULL;
  font_ok(IDWriteFontFace_GetFiles(face, &files, &saved));
  printf("IDWriteFontFace_GetFiles %u %d\n", (unsigned)files, saved == file);
  IDWriteFontFile_Release(saved);
  printf("IDWriteFontFace_GetIndex %u\n", (unsigned)IDWriteFontFace_GetIndex(face));
  printf("IDWriteFontFace_GetSimulations %d\n", IDWriteFontFace_GetSimulations(face));
  printf("IDWriteFontFace_IsSymbolFont %d\n", IDWriteFontFace_IsSymbolFont(face));
  DWRITE_FONT_METRICS fm;
  IDWriteFontFace_GetMetrics(face, &fm);
  printf("IDWriteFontFace_GetMetrics %d %d %d %d %d %d %d %d %d %d\n",
         fm.designUnitsPerEm, fm.ascent, fm.descent, fm.lineGap, fm.capHeight,
         fm.xHeight, fm.underlinePosition, fm.underlineThickness,
         fm.strikethroughPosition, fm.strikethroughThickness);
  printf("IDWriteFontFace_GetGlyphCount %u\n",
         (unsigned)IDWriteFontFace_GetGlyphCount(face));
  UINT32 cps[] = {65, 32, 66, 0x1f600};
  UINT16 ids[4];
  font_ok(IDWriteFontFace_GetGlyphIndices(face, cps, 4, ids));
  printf("IDWriteFontFace_GetGlyphIndices %d %d %d %d\n", ids[0], ids[1], ids[2],
         ids[3]);
  DWRITE_GLYPH_METRICS gm[2];
  font_ok(IDWriteFontFace_GetDesignGlyphMetrics(face, ids, 2, gm, FALSE));
  printf("IDWriteFontFace_GetDesignGlyphMetrics");
  for (int i = 0; i < 2; i++) {
    printf(" %d %u %d %d %u %d %d", (int)gm[i].leftSideBearing,
           (unsigned)gm[i].advanceWidth, (int)gm[i].rightSideBearing,
           (int)gm[i].topSideBearing, (unsigned)gm[i].advanceHeight,
           (int)gm[i].bottomSideBearing, (int)gm[i].verticalOriginY);
  }
  printf("\n");
  BOOL exists = FALSE;
  UINT32 sz = 0;
  UINT32 tag = DWRITE_MAKE_OPENTYPE_TAG('h', 'e', 'a', 'd');
  font_ok(IDWriteFontFace_TryGetFontTable(face, tag, &data, &sz, &ctx, &exists));
  bytes = (const BYTE *)data;
  printf("IDWriteFontFace_TryGetFontTable %d %u %d %d\n", exists, (unsigned)sz,
         bytes[18], bytes[19]);
  IDWriteFontFace_ReleaseFontTable(face, ctx);
  font_ok(IDWriteFontFace_TryGetFontTable(
      face, DWRITE_MAKE_OPENTYPE_TAG('m', 'a', 'x', 'p'), &data, &sz, &ctx, &exists));
  bytes = (const BYTE *)data;
  printf("IDWriteFontFace_ReleaseFontTable %d %u %d\n", exists, (unsigned)sz, bytes[5]);
  IDWriteFontFace_ReleaseFontTable(face, ctx);
  hr = IDWriteFontFace_GetGdiCompatibleMetrics(face, 20, 1, NULL, &fm);
  printf("IDWriteFontFace_GetGdiCompatibleMetrics %08x %d %d %d\n", (unsigned)hr,
         fm.designUnitsPerEm, fm.ascent, fm.descent);
  hr = IDWriteFontFace_GetGdiCompatibleGlyphMetrics(face, 20, 1, NULL, FALSE, ids, 1,
                                                    gm, FALSE);
  printf("IDWriteFontFace_GetGdiCompatibleGlyphMetrics %08x %d %u %d\n", (unsigned)hr,
         (int)gm[0].leftSideBearing, (unsigned)gm[0].advanceWidth,
         (int)gm[0].rightSideBearing);
  IDWriteRenderingParams *params = NULL;
  font_ok(IDWriteFactory_CreateRenderingParams(dw, &params));
  DWRITE_RENDERING_MODE mode;
  hr = IDWriteFontFace_GetRecommendedRenderingMode(
      face, 20, 1, DWRITE_MEASURING_MODE_GDI_CLASSIC, params, &mode);
  printf("IDWriteFontFace_GetRecommendedRenderingMode %08x %d\n", (unsigned)hr, mode);
  IDWriteRenderingParams_Release(params);
  IDWriteFontFace_Release(face);
  IDWriteLocalFontFileLoader_Release(local);
  IDWriteFontFileLoader_Release(loader);
  IDWriteFontFile_Release(file);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  fonts_cases();
  return 0;
}
#endif
