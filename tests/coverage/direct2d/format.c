#include <dwrite.h>
#include <stdio.h>
#include <stdlib.h>

static void format_cases(void) {
  IDWriteFactory *dw = NULL;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                                 (IUnknown **)&dw))) {
    abort();
  }
  IDWriteTypography *ty = NULL;
  HRESULT hr = IDWriteFactory_CreateTypography(dw, &ty);
  if (FAILED(hr)) {
    abort();
  }
  printf("IDWriteFactory_CreateTypography %d %u\n", (int)hr,
         (unsigned)IDWriteTypography_GetFontFeatureCount(ty));
  DWRITE_FONT_FEATURE a = {DWRITE_FONT_FEATURE_TAG_KERNING, 1},
                      b = {DWRITE_FONT_FEATURE_TAG_SMALL_CAPITALS, 3}, got = {0};
  HRESULT aa = IDWriteTypography_AddFontFeature(ty, a),
          bb = IDWriteTypography_AddFontFeature(ty, b);
  a.parameter = 0;
  HRESULT cc = IDWriteTypography_AddFontFeature(ty, a);
  printf("IDWriteTypography_AddFontFeature %d %d %d\n", (int)aa, (int)bb, (int)cc);
  printf("IDWriteTypography_GetFontFeatureCount %u\n",
         (unsigned)IDWriteTypography_GetFontFeatureCount(ty));
  printf("IDWriteTypography_GetFontFeature");
  for (UINT32 i = 0; i < 4; i++) {
    got.parameter = 99;
    got.nameTag = DWRITE_FONT_FEATURE_TAG_KERNING;
    hr = IDWriteTypography_GetFontFeature(ty, i, &got);
    printf(" %08x %u %u", (unsigned)hr, (unsigned)got.nameTag, (unsigned)got.parameter);
  }
  printf("\n");
  IDWriteTypography_Release(ty);
  WCHAR family[] = {'A', 'r', 'i', 'a', 'l', 0},
        locale[] = {'e', 'n', '-', 'U', 'S', 0};
  IDWriteTextFormat *fmt = NULL;
  if (FAILED(IDWriteFactory_CreateTextFormat(
          dw, family, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
          DWRITE_FONT_STRETCH_NORMAL, 16, locale, &fmt))) {
    abort();
  }
  DWRITE_TRIMMING trim = {DWRITE_TRIMMING_GRANULARITY_WORD, '/', 2}, read = {0};
  IDWriteInlineObject *sign = NULL;
  hr = IDWriteTextFormat_GetTrimming(fmt, &read, &sign);
  if (FAILED(hr) || sign) {
    abort();
  }
  printf("IDWriteTextFormat_SetTrimming %d %d %u %u",
         (int)IDWriteTextFormat_SetTrimming(fmt, &trim, NULL), (int)read.granularity,
         (unsigned)read.delimiter, (unsigned)read.delimiterCount);
  trim.granularity = (DWRITE_TRIMMING_GRANULARITY)7;
  hr = IDWriteTextFormat_SetTrimming(fmt, &trim, NULL);
  printf(" %08x\n", (unsigned)hr);
  hr = IDWriteTextFormat_GetTrimming(fmt, &read, &sign);
  printf("IDWriteTextFormat_GetTrimming %d %d %u %u %d\n", (int)hr,
         (int)read.granularity, (unsigned)read.delimiter, (unsigned)read.delimiterCount,
         sign == NULL);
  IDWriteTextFormat_Release(fmt);
  IDWriteNumberSubstitution *sub = NULL;
  hr = IDWriteFactory_CreateNumberSubstitution(
      dw, DWRITE_NUMBER_SUBSTITUTION_METHOD_NATIONAL, locale, TRUE, &sub);
  printf("IDWriteFactory_CreateNumberSubstitution %08x %d", (unsigned)hr, sub != NULL);
  if (sub) {
    IDWriteNumberSubstitution_Release(sub);
  }
  sub = NULL;
  hr = IDWriteFactory_CreateNumberSubstitution(dw, (DWRITE_NUMBER_SUBSTITUTION_METHOD)7,
                                               locale, FALSE, &sub);
  printf(" %08x %d\n", (unsigned)hr, sub != NULL);
  if (sub) {
    IDWriteNumberSubstitution_Release(sub);
  }
  IDWriteRenderingParams *params = NULL;
  hr = IDWriteFactory_CreateRenderingParams(dw, &params);
  if (FAILED(hr)) {
    abort();
  }
  printf("IDWriteFactory_CreateRenderingParams %d %d %d %d %d %d\n", (int)hr,
         (int)(IDWriteRenderingParams_GetGamma(params) * 1000),
         (int)(IDWriteRenderingParams_GetEnhancedContrast(params) * 1000),
         (int)(IDWriteRenderingParams_GetClearTypeLevel(params) * 1000),
         IDWriteRenderingParams_GetPixelGeometry(params),
         IDWriteRenderingParams_GetRenderingMode(params));
  IDWriteRenderingParams_Release(params);
  params = NULL;
  hr = IDWriteFactory_CreateMonitorRenderingParams(dw, NULL, &params);
  printf("IDWriteFactory_CreateMonitorRenderingParams %08x %d", (unsigned)hr,
         params != NULL);
  if (params) {
    printf(" %d %d", (int)(IDWriteRenderingParams_GetGamma(params) * 1000),
           IDWriteRenderingParams_GetPixelGeometry(params));
    IDWriteRenderingParams_Release(params);
  }
  printf("\n");
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  format_cases();
  return 0;
}
#endif
