/* Feed fragmented UTF-16 text to the analyzer and inspect the resulting runs. */
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#include "collection.c"
#undef D2D_SUITE
#endif
TEST_UNKNOWN(IDWriteTextAnalysisSource, asrc)
TEST_UNKNOWN(IDWriteTextAnalysisSink, asink)
static const WCHAR sample_text[] = {'A', ' ', 0x5d0, 0x5d1, ' ', 'A', '\n', '1', '2'};
static const WCHAR sample_locale[] = {'a', 'r', '-', 'S', 'A', 0};
static IDWriteNumberSubstitution *digits;
static DWRITE_SCRIPT_ANALYSIS latin;
static int script_runs, bidi_runs, line_count, num_count;

static HRESULT STDMETHODCALLTYPE da_GetTextAtPosition(IDWriteTextAnalysisSource *This,
                                                      UINT32 position,
                                                      const WCHAR **text,
                                                      UINT32 *text_len) {
  (void)This;
  *text_len = position >= 9 ? 0 : position < 3 ? 3 - position : 9 - position;
  *text = *text_len ? sample_text + position : NULL;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE
da_GetTextBeforePosition(IDWriteTextAnalysisSource *This, UINT32 position,
                         const WCHAR **text, UINT32 *text_len) {
  (void)This;
  *text_len = position <= 9 ? position : 0;
  *text = *text_len ? sample_text : NULL;
  return S_OK;
}

static DWRITE_READING_DIRECTION STDMETHODCALLTYPE
da_GetParagraphReadingDirection(IDWriteTextAnalysisSource *This) {
  (void)This;
  return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
}

static HRESULT STDMETHODCALLTYPE da_GetLocaleName(IDWriteTextAnalysisSource *This,
                                                  UINT32 position, UINT32 *text_len,
                                                  const WCHAR **locale) {
  (void)This;
  *locale = sample_locale;
  *text_len = 9 - position;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE
da_GetNumberSubstitution(IDWriteTextAnalysisSource *This, UINT32 position,
                         UINT32 *text_len, IDWriteNumberSubstitution **substitution) {
  (void)This;
  *text_len = 9 - position;
  *substitution = digits;
  IDWriteNumberSubstitution_AddRef(digits);
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE
da_SetScriptAnalysis(IDWriteTextAnalysisSink *This, UINT32 position, UINT32 length,
                     const DWRITE_SCRIPT_ANALYSIS *scriptanalysis) {
  (void)This;
  if (!position) {
    latin = *scriptanalysis;
  }
  printf(" %u/%u/%d/%d", (unsigned)position, (unsigned)length,
         latin.script == scriptanalysis->script, (int)scriptanalysis->shapes);
  ++script_runs;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE
da_SetLineBreakpoints(IDWriteTextAnalysisSink *This, UINT32 position, UINT32 length,
                      const DWRITE_LINE_BREAKPOINT *breakpoints) {
  (void)This;
  if (position != (UINT32)line_count) {
    abort();
  }
  for (UINT32 i = 0; i < length; ++i) {
    DWRITE_LINE_BREAKPOINT b = breakpoints[i];
    printf(" %d%d%d%d", b.breakConditionBefore, b.breakConditionAfter, b.isWhitespace,
           b.isSoftHyphen);
  }
  line_count += length;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE da_SetBidiLevel(IDWriteTextAnalysisSink *This,
                                                 UINT32 position, UINT32 length,
                                                 UINT8 explicitLevel,
                                                 UINT8 resolvedLevel) {
  (void)This;
  printf(" %u/%u/%u/%u", (unsigned)position, (unsigned)length, (unsigned)explicitLevel,
         (unsigned)resolvedLevel);
  ++bidi_runs;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE
da_SetNumberSubstitution(IDWriteTextAnalysisSink *This, UINT32 position, UINT32 length,
                         IDWriteNumberSubstitution *substitution) {
  (void)This;
  if (!num_count) {
    printf(" %u/%u/%d", (unsigned)position, (unsigned)length, substitution == digits);
  } else if (position != 7 || length != 2 || substitution != digits) {
    abort();
  }
  num_count += length;
  return S_OK;
}

static IDWriteTextAnalysisSourceVtbl src_methods = {asrc_query,
                                                    asrc_add,
                                                    asrc_release,
                                                    da_GetTextAtPosition,
                                                    da_GetTextBeforePosition,
                                                    da_GetParagraphReadingDirection,
                                                    da_GetLocaleName,
                                                    da_GetNumberSubstitution};
static IDWriteTextAnalysisSinkVtbl sink_methods = {asink_query,
                                                   asink_add,
                                                   asink_release,
                                                   da_SetScriptAnalysis,
                                                   da_SetLineBreakpoints,
                                                   da_SetBidiLevel,
                                                   da_SetNumberSubstitution};

static void analysis_cases(void) {
  IDWriteFactory *dw = NULL;
  IDWriteTextAnalyzer *a = NULL;
  IDWriteTextAnalysisSource src = {&src_methods};
  IDWriteTextAnalysisSink sink = {&sink_methods};
  font_ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, &IID_IDWriteFactory,
                              (IUnknown **)&dw));
  font_ok(IDWriteFactory_CreateNumberSubstitution(
      dw, DWRITE_NUMBER_SUBSTITUTION_METHOD_NATIONAL, sample_locale, TRUE, &digits));
  HRESULT hr = IDWriteFactory_CreateTextAnalyzer(dw, &a);
  font_ok(hr);
  printf("IDWriteFactory_CreateTextAnalyzer %d %d\n", (int)hr, a != NULL);
  UINT32 n = 0;
  const WCHAR *s = NULL;
  IDWriteNumberSubstitution *num = NULL;
  font_ok(IDWriteTextAnalysisSource_GetTextAtPosition((&src), 1, &s, &n));
  printf("IDWriteTextAnalysisSource_GetTextAtPosition %u %u\n", (unsigned)n, s[0]);
  font_ok(IDWriteTextAnalysisSource_GetTextBeforePosition((&src), 4, &s, &n));
  printf("IDWriteTextAnalysisSource_GetTextBeforePosition %u %u\n", (unsigned)n,
         s[n - 1]);
  font_ok(IDWriteTextAnalysisSource_GetLocaleName((&src), 2, &n, &s));
  printf("IDWriteTextAnalysisSource_GetLocaleName %u %u\n", (unsigned)n, s[0]);
  font_ok(IDWriteTextAnalysisSource_GetNumberSubstitution((&src), 7, &n, &num));
  printf("IDWriteTextAnalysisSource_GetNumberSubstitution %u %d\n", (unsigned)n,
         num == digits);
  IDWriteNumberSubstitution_Release(num);
  printf("IDWriteTextAnalysisSource_GetParagraphReadingDirection %d\n",
         IDWriteTextAnalysisSource_GetParagraphReadingDirection((&src)));
  printf("IDWriteTextAnalysisSink_SetScriptAnalysis");
  hr = IDWriteTextAnalyzer_AnalyzeScript(a, &src, 0, 6, &sink);
  font_ok(IDWriteTextAnalysisSink_SetScriptAnalysis((&sink), 7, 2, &latin));
  printf("\nIDWriteTextAnalyzer_AnalyzeScript %08x %d\n", (unsigned)hr, script_runs);
  printf("IDWriteTextAnalysisSink_SetBidiLevel");
  hr = IDWriteTextAnalyzer_AnalyzeBidi(a, &src, 0, 6, &sink);
  font_ok(IDWriteTextAnalysisSink_SetBidiLevel((&sink), 7, 2, 0, 0));
  printf("\nIDWriteTextAnalyzer_AnalyzeBidi %08x %d\n", (unsigned)hr, bidi_runs);
  printf("IDWriteTextAnalysisSink_SetLineBreakpoints");
  hr = IDWriteTextAnalyzer_AnalyzeLineBreakpoints(a, &src, 0, 9, &sink);
  DWRITE_LINE_BREAKPOINT end = {0};
  end.breakConditionAfter = DWRITE_BREAK_CONDITION_MUST_BREAK;
  font_ok(IDWriteTextAnalysisSink_SetLineBreakpoints((&sink), 9, 1, &end));
  printf("\nIDWriteTextAnalyzer_AnalyzeLineBreakpoints %08x %d\n", (unsigned)hr,
         line_count);
  /* Wine reports no spans for AnalyzeNumberSubstitution. */
  printf("IDWriteTextAnalysisSink_SetNumberSubstitution");
  font_ok(IDWriteTextAnalysisSink_SetNumberSubstitution((&sink), 7, 2, digits));
  puts("");

#ifndef _WIN32
  font_ok(IDWriteTextAnalyzer_AnalyzeNumberSubstitution(a, &src, 7, 2, &sink));
  if (num_count != 4) {
    abort();
  }
#endif
  WCHAR path[512];
  font_path(path);
  IDWriteFontFile *file = NULL;
  IDWriteFontFace *face = NULL;
  font_ok(IDWriteFactory_CreateFontFileReference(dw, path, NULL, &file));
  font_ok(IDWriteFactory_CreateFontFace(dw, DWRITE_FONT_FACE_TYPE_TRUETYPE, 1, &file, 0,
                                        DWRITE_FONT_SIMULATIONS_NONE, &face));
  UINT16 clusters[3] = {0}, glyphs[3] = {0};
  DWRITE_SHAPING_TEXT_PROPERTIES tp[3] = {0};
  DWRITE_SHAPING_GLYPH_PROPERTIES gp[3] = {0};
  WCHAR text[] = {'A', ' ', 'A'};
  FLOAT adv[3] = {0};
  DWRITE_GLYPH_OFFSET off[3] = {0};
  hr = IDWriteTextAnalyzer_GetGlyphs(a, text, 3, face, FALSE, FALSE, &latin, NULL, NULL,
                                     NULL, NULL, 0, 3, clusters, tp, glyphs, gp, &n);
  font_ok(hr);
  printf("IDWriteTextAnalyzer_GetGlyphs %u", (unsigned)n);
  for (int i = 0; i < 3; ++i) {
    printf(" %d/%d/%d/%d", clusters[i], glyphs[i], gp[i].isClusterStart,
           gp[i].justification);
  }
  puts("");
  hr = IDWriteTextAnalyzer_GetGlyphPlacements(a, text, clusters, tp, 3, glyphs, gp, n,
                                              face, 17.25f, FALSE, FALSE, &latin, NULL,
                                              NULL, NULL, 0, adv, off);
  printf("IDWriteTextAnalyzer_GetGlyphPlacements %08x %.2f %.2f %.2f %.2f\n",
         (unsigned)hr, adv[0], adv[1], adv[2], off[1].advanceOffset);
  hr = IDWriteTextAnalyzer_GetGdiCompatibleGlyphPlacements(
      a, text, clusters, tp, 3, glyphs, gp, n, face, 17.25f, 1, NULL, FALSE, FALSE,
      FALSE, &latin, NULL, NULL, NULL, 0, adv, off);
  printf(
      "IDWriteTextAnalyzer_GetGdiCompatibleGlyphPlacements %08x %.2f %.2f %.2f %.2f\n",
      (unsigned)hr, adv[0], adv[1], adv[2], off[1].advanceOffset);
  IDWriteFontFace_Release(face);
  IDWriteFontFile_Release(file);
  IDWriteNumberSubstitution_Release(digits);
  IDWriteTextAnalyzer_Release(a);
  IDWriteFactory_Release(dw);
}
#ifndef D2D_SUITE
int main(void) {
  analysis_cases();
  return 0;
}
#endif
