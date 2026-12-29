#include <dwrite.h>
#include <stdio.h>
#include <stdlib.h>

static void layout_cases(void) {
  IDWriteFactory *factory = NULL;
  IDWriteTextFormat *fmt = NULL;
  IDWriteTextLayout *l = NULL;
  WCHAR family[] = {'A', 'r', 'i', 'a', 'l', 0},
        locale[] = {'e', 'n', '-', 'U', 'S', 0},
        text[] = {'a', 'b', ' ', 'c', 'd', '\n', 'e', 'f'};
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                                 (IUnknown **)&factory)) ||
      FAILED(IDWriteFactory_CreateTextFormat(
          factory, family, NULL, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
          DWRITE_FONT_STRETCH_NORMAL, 16, locale, &fmt))) {
    abort();
  }
  HRESULT hr = IDWriteFactory_CreateGdiCompatibleTextLayout(factory, text, 8, fmt, 160,
                                                            90, 1, NULL, FALSE, &l);
  if (FAILED(hr)) {
    abort();
  }
  DWRITE_TEXT_METRICS m = {0};
  HRESULT measured = IDWriteTextLayout_GetMetrics(l, &m);
  printf("IDWriteFactory_CreateGdiCompatibleTextLayout %d %d %u %d\n", (int)hr,
         (int)measured, (unsigned)m.lineCount, m.width > 0);
  IDWriteTextLayout_Release(l);
  hr = IDWriteFactory_CreateTextLayout(factory, text, 8, fmt, 160, 90, &l);
  if (FAILED(hr)) {
    abort();
  }
  printf("IDWriteFactory_CreateTextLayout %d %.0f %.0f\n", (int)hr,
         IDWriteTextLayout_GetMaxWidth(l), IDWriteTextLayout_GetMaxHeight(l));
  IDWriteTextFormat_Release(fmt);
  text[5] = 'x';
  printf("IDWriteTextLayout_"
         "SetMaxWidth"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetMaxWidth(l, 140));
  printf("IDWriteTextLayout_"
         "SetMaxHeight"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetMaxHeight(l, 80));
  printf("IDWriteTextLayout_GetMaxWidth %.0f\n", IDWriteTextLayout_GetMaxWidth(l));
  printf("IDWriteTextLayout_GetMaxHeight %.0f\n", IDWriteTextLayout_GetMaxHeight(l));
  if (FAILED(IDWriteTextLayout_SetLineSpacing(l, DWRITE_LINE_SPACING_METHOD_UNIFORM, 24,
                                              18))) {
    abort();
  }
  DWRITE_LINE_METRICS lines[2] = {{0}};
  UINT32 n = 0;
  HRESULT small = IDWriteTextLayout_GetLineMetrics(l, NULL, 0, &n);
  hr = IDWriteTextLayout_GetLineMetrics(l, lines, 2, &n);
  printf("IDWriteTextLayout_GetLineMetrics %08x %d %u %u %u %u %.0f %.0f\n",
         (unsigned)small, (int)hr, (unsigned)n, (unsigned)lines[0].length,
         (unsigned)lines[0].newlineLength, (unsigned)lines[1].length, lines[0].height,
         lines[0].baseline);
  hr = IDWriteTextLayout_GetMetrics(l, &m);
  printf("IDWriteTextLayout_GetMetrics %d %.0f %.0f %.0f %u %d\n", (int)hr,
         m.layoutWidth, m.layoutHeight, m.height, (unsigned)m.lineCount,
         m.width > 0 && m.width < 140);
  DWRITE_CLUSTER_METRICS clusters[8] = {{0}};
  hr = IDWriteTextLayout_GetClusterMetrics(l, clusters, 8, &n);
  printf("IDWriteTextLayout_GetClusterMetrics %d %u %u %d %d %d\n", (int)hr,
         (unsigned)n, (unsigned)clusters[1].length, clusters[2].isWhitespace,
         clusters[5].isNewline, clusters[0].width > 0);
  FLOAT w = 0, x = 0, y = 0;
  hr = IDWriteTextLayout_DetermineMinWidth(l, &w);
  printf("IDWriteTextLayout_DetermineMinWidth %d %d\n", (int)hr, w > 0 && w < m.width);
  DWRITE_HIT_TEST_METRICS hit[8] = {{0}};
  BOOL trailing = 0, inside = 0;
  hr = IDWriteTextLayout_HitTestTextPosition(l, 6, FALSE, &x, &y, hit);
  /* Wine 10 returns E_NOTIMPL. Exercise portable geometry independently
   * without counting it as a matching Windows observation. */
  if (hr != E_NOTIMPL && (hr != S_OK || x != 0 || y != 24 || hit->textPosition != 6 ||
                          hit->length != 1 || hit->width <= 0)) {
    abort();
  }
  hr = IDWriteTextLayout_HitTestPoint(l, x + hit->width * .75f, y + 2, &trailing,
                                      &inside, hit);
  if (hr != E_NOTIMPL &&
      (hr != S_OK || !inside || !trailing || hit->textPosition != 6)) {
    abort();
  }
  hr = IDWriteTextLayout_HitTestTextRange(l, 6, 2, 3, 4, hit, 8, &n);
  if (hr != E_NOTIMPL && (hr != S_OK || n != 1 || hit->textPosition != 6 ||
                          hit->length != 2 || hit->left != 3 || hit->top != 28)) {
    abort();
  }
#ifndef _WIN32
  if (hr != S_OK || !inside || !trailing || y != 24) {
    abort();
  }
#endif
  DWRITE_TEXT_RANGE r = {1, 4}, sub = {2, 2}, got = {0};
  printf("IDWriteTextLayout_"
         "SetFontSize"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetFontSize(l, 22, r));
  if (FAILED(IDWriteTextLayout_SetFontSize(l, 26, sub))) {
    abort();
  }
  printf("IDWriteTextLayout_GetFontSize");
  for (UINT32 i = 0; i < 6; i++) {
    FLOAT size = 0;
    hr = IDWriteTextLayout_GetFontSize(l, i, &size, &got);
    printf(" %d %.0f %u %u", (int)hr, size, (unsigned)got.startPosition,
           (unsigned)got.length);
  }
  puts("");
  {
    DWRITE_FONT_WEIGHT result = 0;
    printf("IDWriteTextLayout_"
           "SetFontWeight"
           " %08x\n",
           (unsigned)IDWriteTextLayout_SetFontWeight(l, DWRITE_FONT_WEIGHT_BOLD, r));
    hr = IDWriteTextLayout_GetFontWeight(l, 1, &result, &got);
    printf("IDWriteTextLayout_Get"
           "FontWeight"
           " %d %d %u %u\n",
           (int)hr, (int)result, (unsigned)got.startPosition, (unsigned)got.length);
  }
  {
    DWRITE_FONT_STYLE result = 0;
    printf("IDWriteTextLayout_"
           "SetFontStyle"
           " %08x\n",
           (unsigned)IDWriteTextLayout_SetFontStyle(l, DWRITE_FONT_STYLE_ITALIC, r));
    hr = IDWriteTextLayout_GetFontStyle(l, 1, &result, &got);
    printf("IDWriteTextLayout_Get"
           "FontStyle"
           " %d %d %u %u\n",
           (int)hr, (int)result, (unsigned)got.startPosition, (unsigned)got.length);
  }
  {
    DWRITE_FONT_STRETCH result = 0;
    printf(
        "IDWriteTextLayout_"
        "SetFontStretch"
        " %08x\n",
        (unsigned)IDWriteTextLayout_SetFontStretch(l, DWRITE_FONT_STRETCH_EXPANDED, r));
    hr = IDWriteTextLayout_GetFontStretch(l, 1, &result, &got);
    printf("IDWriteTextLayout_Get"
           "FontStretch"
           " %d %d %u %u\n",
           (int)hr, (int)result, (unsigned)got.startPosition, (unsigned)got.length);
  }
  {
    BOOL result = 0;
    printf("IDWriteTextLayout_"
           "SetUnderline"
           " %08x\n",
           (unsigned)IDWriteTextLayout_SetUnderline(l, TRUE, r));
    hr = IDWriteTextLayout_GetUnderline(l, 1, &result, &got);
    printf("IDWriteTextLayout_Get"
           "Underline"
           " %d %d %u %u\n",
           (int)hr, (int)result, (unsigned)got.startPosition, (unsigned)got.length);
  }
  {
    BOOL result = 0;
    printf("IDWriteTextLayout_"
           "SetStrikethrough"
           " %08x\n",
           (unsigned)IDWriteTextLayout_SetStrikethrough(l, TRUE, r));
    hr = IDWriteTextLayout_GetStrikethrough(l, 1, &result, &got);
    printf("IDWriteTextLayout_Get"
           "Strikethrough"
           " %d %d %u %u\n",
           (int)hr, (int)result, (unsigned)got.startPosition, (unsigned)got.length);
  }
  WCHAR name[] = {'T', 'e', 's', 't', 0}, lang[] = {'f', 'r', 0}, buf[16] = {0};
  printf("IDWriteTextLayout_"
         "SetFontFamilyName"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetFontFamilyName(l, name, r));
  name[0] = 'X';
  hr = IDWriteTextLayout_GetFontFamilyNameLength(l, 1, &n, NULL);
  printf("IDWriteTextLayout_Get"
         "FontFamilyName"
         "Length %d %u\n",
         (int)hr, (unsigned)n);
  hr = IDWriteTextLayout_GetFontFamilyName(l, 1, buf, 16, NULL);
  printf("IDWriteTextLayout_Get"
         "FontFamilyName"
         " %d %u %u\n",
         (int)hr, (unsigned)buf[0], (unsigned)buf[1]);
  printf("IDWriteTextLayout_"
         "SetLocaleName"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetLocaleName(l, lang, r));
  lang[0] = 'X';
  hr = IDWriteTextLayout_GetLocaleNameLength(l, 1, &n, NULL);
  printf("IDWriteTextLayout_Get"
         "LocaleName"
         "Length %d %u\n",
         (int)hr, (unsigned)n);
  hr = IDWriteTextLayout_GetLocaleName(l, 1, buf, 16, NULL);
  printf("IDWriteTextLayout_Get"
         "LocaleName"
         " %d %u %u\n",
         (int)hr, (unsigned)buf[0], (unsigned)buf[1]);
  IDWriteTypography *ty = NULL, *read = NULL;
  if (FAILED(IDWriteFactory_CreateTypography(factory, &ty))) {
    abort();
  }
  printf("IDWriteTextLayout_"
         "SetTypography"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetTypography(l, ty, r));
  IDWriteTypography_Release(ty);
  hr = IDWriteTextLayout_GetTypography(l, 2, &read, NULL);
  printf("IDWriteTextLayout_GetTypography %d %d\n", (int)hr, read == ty);
  if (read) {
    IDWriteTypography_Release(read);
  }
  IUnknown *effect = NULL;
  printf("IDWriteTextLayout_"
         "SetDrawingEffect"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetDrawingEffect(l, (IUnknown *)factory, r));
  hr = IDWriteTextLayout_GetDrawingEffect(l, 2, &effect, NULL);
  printf("IDWriteTextLayout_GetDrawingEffect %d %d\n", (int)hr,
         effect == (IUnknown *)factory);
  if (effect) {
    IUnknown_Release(effect);
  }
  IDWriteInlineObject *obj = NULL;
  printf("IDWriteTextLayout_"
         "SetInlineObject"
         " %08x\n",
         (unsigned)IDWriteTextLayout_SetInlineObject(l, NULL, r));
  hr = IDWriteTextLayout_GetInlineObject(l, 2, &obj, NULL);
  printf("IDWriteTextLayout_GetInlineObject %d %d\n", (int)hr, obj == NULL);
  IDWriteTextLayout_Release(l);
  IDWriteFactory_Release(factory);
}
#ifndef D2D_SUITE
int main(void) {
  layout_cases();
  return 0;
}
#endif
