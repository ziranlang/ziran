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
#define LAYOUT_SET(method, ...)                                                        \
  printf("IDWriteTextLayout_" #method " %08x\n",                                       \
         (unsigned)IDWriteTextLayout_##method(l, __VA_ARGS__))
  LAYOUT_SET(SetMaxWidth, 140);
  LAYOUT_SET(SetMaxHeight, 80);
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
  LAYOUT_SET(SetFontSize, 22, r);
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
#define LAYOUT_PAIR(name, type, value)                                                 \
  {                                                                                    \
    type result = 0;                                                                   \
    LAYOUT_SET(Set##name, value, r);                                                   \
    hr = IDWriteTextLayout_Get##name(l, 1, &result, &got);                             \
    printf("IDWriteTextLayout_Get" #name " %d %d %u %u\n", (int)hr, (int)result,       \
           (unsigned)got.startPosition, (unsigned)got.length);                         \
  }
  LAYOUT_PAIR(FontWeight, DWRITE_FONT_WEIGHT, DWRITE_FONT_WEIGHT_BOLD)
  LAYOUT_PAIR(FontStyle, DWRITE_FONT_STYLE, DWRITE_FONT_STYLE_ITALIC)
  LAYOUT_PAIR(FontStretch, DWRITE_FONT_STRETCH, DWRITE_FONT_STRETCH_EXPANDED)
  LAYOUT_PAIR(Underline, BOOL, TRUE)
  LAYOUT_PAIR(Strikethrough, BOOL, TRUE)
  WCHAR name[] = {'T', 'e', 's', 't', 0}, lang[] = {'f', 'r', 0}, buf[16] = {0};
#define LAYOUT_NAME(prop, input)                                                       \
  LAYOUT_SET(Set##prop, input, r);                                                     \
  input[0] = 'X';                                                                      \
  hr = IDWriteTextLayout_Get##prop##Length(l, 1, &n, NULL);                            \
  printf("IDWriteTextLayout_Get" #prop "Length %d %u\n", (int)hr, (unsigned)n);        \
  hr = IDWriteTextLayout_Get##prop(l, 1, buf, 16, NULL);                               \
  printf("IDWriteTextLayout_Get" #prop " %d %u %u\n", (int)hr, (unsigned)buf[0],       \
         (unsigned)buf[1]);
  LAYOUT_NAME(FontFamilyName, name)
  LAYOUT_NAME(LocaleName, lang)
  IDWriteTypography *ty = NULL, *read = NULL;
  if (FAILED(IDWriteFactory_CreateTypography(factory, &ty))) {
    abort();
  }
  LAYOUT_SET(SetTypography, ty, r);
  IDWriteTypography_Release(ty);
  hr = IDWriteTextLayout_GetTypography(l, 2, &read, NULL);
  printf("IDWriteTextLayout_GetTypography %d %d\n", (int)hr, read == ty);
  if (read) {
    IDWriteTypography_Release(read);
  }
  IUnknown *effect = NULL;
  LAYOUT_SET(SetDrawingEffect, (IUnknown *)factory, r);
  hr = IDWriteTextLayout_GetDrawingEffect(l, 2, &effect, NULL);
  printf("IDWriteTextLayout_GetDrawingEffect %d %d\n", (int)hr,
         effect == (IUnknown *)factory);
  if (effect) {
    IUnknown_Release(effect);
  }
  IDWriteInlineObject *obj = NULL;
  LAYOUT_SET(SetInlineObject, NULL, r);
  hr = IDWriteTextLayout_GetInlineObject(l, 2, &obj, NULL);
  printf("IDWriteTextLayout_GetInlineObject %d %d\n", (int)hr, obj == NULL);
#undef LAYOUT_PAIR
#undef LAYOUT_NAME
#undef LAYOUT_SET
  IDWriteTextLayout_Release(l);
  IDWriteFactory_Release(factory);
}
#ifndef D2D_SUITE
int main(void) {
  layout_cases();
  return 0;
}
#endif
