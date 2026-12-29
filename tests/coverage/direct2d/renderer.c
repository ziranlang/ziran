/* Reuse the repository TrueType fixture and its application collection loader. */
#ifndef D2D_SUITE
#define D2D_SUITE
#include "fonts.c"
#include "collection.c"
#undef D2D_SUITE
#endif
#include <math.h>

typedef struct {
  unsigned snap, transform, dpi, runs, glyphs, underline, strike, objects;
  FLOAT x, y, width, underWidth, strikeWidth;
  UINT16 glyph;
  BOOL valid;
  IUnknown *effect;
  IDWriteInlineObject *object;
} RenderLog;

static ULONG render_refs = 1;

static HRESULT STDMETHODCALLTYPE render_query(IDWriteTextRenderer *self, REFIID id,
                                              void **out) {
  *out = NULL;
  if (memcmp(id, &IID_IUnknown, sizeof(IID)) &&
      memcmp(id, &IID_IDWriteTextRenderer, sizeof(IID)) &&
      memcmp(id, &IID_IDWritePixelSnapping, sizeof(IID))) {
    return E_NOINTERFACE;
  }
  *out = self;
  render_refs++;
  return S_OK;
}

static ULONG STDMETHODCALLTYPE render_add(IDWriteTextRenderer *self) {
  (void)self;
  return ++render_refs;
}

static ULONG STDMETHODCALLTYPE render_release(IDWriteTextRenderer *self) {
  (void)self;
  return --render_refs;
}

static HRESULT STDMETHODCALLTYPE render_snap(IDWriteTextRenderer *self, void *ctx,
                                             BOOL *disabled) {
  (void)self;
  ((RenderLog *)ctx)->snap++;
  *disabled = FALSE;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_matrix(IDWriteTextRenderer *self, void *ctx,
                                               DWRITE_MATRIX *m) {
  (void)self;
  ((RenderLog *)ctx)->transform++;
  *m = (DWRITE_MATRIX){1, 0, 0, 1, 0, 0};
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_dpi(IDWriteTextRenderer *self, void *ctx,
                                            FLOAT *scale) {
  (void)self;
  ((RenderLog *)ctx)->dpi++;
  *scale = 1;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_glyphs(IDWriteTextRenderer *self, void *ctx,
                                               FLOAT x, FLOAT y,
                                               DWRITE_MEASURING_MODE mode,
                                               const DWRITE_GLYPH_RUN *run,
                                               const DWRITE_GLYPH_RUN_DESCRIPTION *desc,
                                               IUnknown *effect) {
  (void)self;
  RenderLog *log = ctx;
  log->runs++;
  log->glyphs += run->glyphCount;
  log->x = x;
  log->y = y;
  log->glyph = run->glyphIndices[0];
  log->valid = run->fontFace && run->fontEmSize == 20 &&
               mode == DWRITE_MEASURING_MODE_NATURAL && desc &&
               desc->stringLength == 2 && desc->string[0] == 'A' &&
               desc->clusterMap[1] == 1 && effect == log->effect;
  for (UINT32 i = 0; i < run->glyphCount; i++) {
    log->width += run->glyphAdvances[i];
  }
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_under(IDWriteTextRenderer *self, void *ctx,
                                              FLOAT x, FLOAT y,
                                              const DWRITE_UNDERLINE *u,
                                              IUnknown *effect) {
  (void)self;
  (void)x;
  (void)y;
  RenderLog *log = ctx;
  log->underline += effect == log->effect;
  log->underWidth = u->width;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_strike(IDWriteTextRenderer *self, void *ctx,
                                               FLOAT x, FLOAT y,
                                               const DWRITE_STRIKETHROUGH *s,
                                               IUnknown *effect) {
  (void)self;
  (void)x;
  (void)y;
  RenderLog *log = ctx;
  log->strike += effect == log->effect;
  log->strikeWidth = s->width;
  return S_OK;
}

static HRESULT STDMETHODCALLTYPE render_inline(IDWriteTextRenderer *self, void *ctx,
                                               FLOAT x, FLOAT y,
                                               IDWriteInlineObject *obj, BOOL side,
                                               BOOL rtl, IUnknown *effect) {
  (void)self;
  (void)x;
  (void)y;
  (void)effect;
  RenderLog *log = ctx;
  log->objects += obj == log->object && !side && !rtl;
  return S_OK;
}

static IDWriteTextRendererVtbl render_methods = {
    render_query, render_add,    render_release, render_snap,   render_matrix,
    render_dpi,   render_glyphs, render_under,   render_strike, render_inline};

/* Exercise the public C bindings separately from layout-driven callbacks. */
static void direct_renderer_calls(IDWriteTextRenderer *renderer,
                                  IDWriteFontCollection *fonts,
                                  IDWriteInlineObject *sign, IUnknown *effect) {
  RenderLog direct = {0};
  direct.object = sign;
  direct.effect = effect;
  IDWritePixelSnapping *snap = NULL;
  BOOL disabled = TRUE;
  DWRITE_MATRIX matrix = {0};
  FLOAT dpi = 0;
  font_ok(IDWriteTextRenderer_QueryInterface(renderer, &IID_IDWritePixelSnapping,
                                             (void **)&snap));
  font_ok(IDWritePixelSnapping_IsPixelSnappingDisabled(snap, &direct, &disabled));
  font_ok(IDWritePixelSnapping_GetCurrentTransform(snap, &direct, &matrix));
  font_ok(IDWritePixelSnapping_GetPixelsPerDip(snap, &direct, &dpi));
  IDWritePixelSnapping_Release(snap);
  if (disabled || matrix.m11 != 1 || matrix.m22 != 1 || dpi != 1 || direct.snap != 1 ||
      direct.transform != 1 || direct.dpi != 1) {
    abort();
  }
  IDWriteFontFamily *family = NULL;
  IDWriteFont *font = NULL;
  IDWriteFontFace *face = NULL;
  font_ok(IDWriteFontCollection_GetFontFamily(fonts, 0, &family));
  font_ok(IDWriteFontFamily_GetFont(family, 0, &font));
  font_ok(IDWriteFont_CreateFontFace(font, &face));
  UINT32 chars[] = {'A', 'A'};
  UINT16 ids[2], map[] = {0, 1};
  WCHAR txt[] = {'A', 'A'}, lang[] = {'e', 'n', 0};
  font_ok(IDWriteFontFace_GetGlyphIndices(face, chars, 2, ids));
  DWRITE_GLYPH_METRICS gm[2];
  DWRITE_FONT_METRICS fm;
  IDWriteFontFace_GetMetrics(face, &fm);
  font_ok(IDWriteFontFace_GetDesignGlyphMetrics(face, ids, 2, gm, FALSE));
  FLOAT unit = 20.f / fm.designUnitsPerEm;
  FLOAT advances[] = {gm[0].advanceWidth * unit, gm[1].advanceWidth * unit};
  DWRITE_GLYPH_OFFSET offsets[2] = {{0}};
  DWRITE_GLYPH_RUN run = {face, 20, 2, ids, advances, offsets, FALSE, 0};
  DWRITE_GLYPH_RUN_DESCRIPTION desc = {lang, txt, 2, map, 0};
  font_ok(IDWriteTextRenderer_DrawGlyphRun(
      renderer, &direct, 8, 17, DWRITE_MEASURING_MODE_NATURAL, &run, &desc, effect));
  DWRITE_UNDERLINE u = {0};
  u.width = direct.width;
  u.thickness = fm.underlineThickness * unit;
  u.offset = -fm.underlinePosition * unit;
  u.localeName = lang;
  DWRITE_STRIKETHROUGH strike = {0};
  strike.width = direct.width;
  strike.thickness = fm.strikethroughThickness * unit;
  strike.offset = -fm.strikethroughPosition * unit;
  strike.localeName = lang;
  font_ok(IDWriteTextRenderer_DrawUnderline(renderer, &direct, 8, 17, &u, effect));
  font_ok(
      IDWriteTextRenderer_DrawStrikethrough(renderer, &direct, 8, 17, &strike, effect));
  font_ok(IDWriteTextRenderer_DrawInlineObject(renderer, &direct, 48, 17, sign, FALSE,
                                               FALSE, effect));
  if (!direct.valid || direct.runs != 1 || direct.glyphs != 2 || direct.glyph != 2 ||
      direct.x != 8 || direct.y != 17 || direct.width != 40 || direct.underline != 1 ||
      direct.underWidth != 40 || direct.strike != 1 || direct.strikeWidth != 40 ||
      direct.objects != 1) {
    abort();
  }
  IDWriteFontFace_Release(face);
  IDWriteFont_Release(font);
  IDWriteFontFamily_Release(family);
}

/* Wine 10 supplies real cluster widths and line height for this fixture.
 * Check hit results against those measurements outside the API score. */
static void renderer_hits(IDWriteTextLayout *layout, RenderLog *log) {
  DWRITE_CLUSTER_METRICS clusters[2];
  DWRITE_LINE_METRICS line;
  UINT32 count = 0;
  font_ok(IDWriteTextLayout_GetClusterMetrics(layout, clusters, 2, &count));
  if (count != 2 || clusters[0].width != 20 || clusters[1].width != 20 ||
      clusters[0].length != 1 || clusters[1].length != 1 || log->width != 40) {
    abort();
  }
  font_ok(IDWriteTextLayout_GetLineMetrics(layout, &line, 1, &count));
  if (count != 1 || line.height != 30 || line.baseline != 22) {
    abort();
  }
#ifndef _WIN32
  DWRITE_HIT_TEST_METRICS hit;
  for (UINT32 i = 0; i < 2; i++) {
    FLOAT left = i * clusters[0].width;
    for (int side = 0; side < 2; side++) {
      FLOAT x, y;
      BOOL trailing, inside;
      font_ok(IDWriteTextLayout_HitTestTextPosition(layout, i, side, &x, &y, &hit));
      if (x != left + side * clusters[i].width || y != 0 || hit.left != left ||
          hit.width != clusters[i].width || hit.height != line.height ||
          hit.textPosition != i) {
        abort();
      }
      font_ok(IDWriteTextLayout_HitTestPoint(
          layout, left + (side ? .75f : .25f) * clusters[i].width, line.baseline,
          &trailing, &inside, &hit));
      if (!inside || trailing != side || hit.textPosition != i || hit.length != 1) {
        abort();
      }
    }
    font_ok(IDWriteTextLayout_HitTestTextRange(layout, i, 2 - i, 5, 7.25f, &hit, 1,
                                               &count));
    if (count != 1 || hit.left != log->x + left || hit.top != 7.25f ||
        hit.width != log->width - left || hit.height != line.height ||
        hit.textPosition != i || hit.length != 2 - i) {
      abort();
    }
  }
#endif
}

static void renderer_cases(void) {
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
  DWRITE_TEXT_RANGE range = {0, 2};
  HRESULT hr = IDWriteTextLayout_SetFontCollection(layout, fonts, range);
  printf("IDWriteTextLayout_SetFontCollection %08x\n", (unsigned)hr);
  IDWriteFontCollection *got = NULL;
  hr = IDWriteTextLayout_GetFontCollection(layout, 1, &got, NULL);
  printf("IDWriteTextLayout_GetFontCollection %08x %d\n", (unsigned)hr, got == fonts);
  if (got) {
    IDWriteFontCollection_Release(got);
  }
  font_ok(IDWriteTextLayout_SetLineSpacing(layout, DWRITE_LINE_SPACING_METHOD_UNIFORM,
                                           30, 22));
  font_ok(IDWriteTextLayout_SetUnderline(layout, TRUE, range));
  font_ok(IDWriteTextLayout_SetStrikethrough(layout, TRUE, range));
  font_ok(IDWriteTextLayout_SetDrawingEffect(layout, (IUnknown *)factory, range));
  IDWriteTextRenderer renderer = {&render_methods};
  RenderLog log = {0};
  log.effect = (IUnknown *)factory;
  hr = IDWriteTextLayout_Draw(layout, &log, &renderer, 5, 7.25f);
  renderer_hits(layout, &log);
  printf("IDWriteTextLayout_Draw %08x %u %u\n", (unsigned)hr, log.runs, log.glyphs);
  printf("IDWritePixelSnapping_IsPixelSnappingDisabled %u\n", log.snap);
  printf("IDWritePixelSnapping_GetCurrentTransform %u\n", log.transform);
  printf("IDWritePixelSnapping_GetPixelsPerDip %u\n", log.dpi);
  printf("IDWriteTextRenderer_DrawGlyphRun %d %u %.2f %.2f %.2f\n", log.valid,
         (unsigned)log.glyph, log.x, log.y, log.width);
  printf("IDWriteTextRenderer_DrawUnderline %u %.2f\n", log.underline, log.underWidth);
  printf("IDWriteTextRenderer_DrawStrikethrough %u %.2f\n", log.strike,
         log.strikeWidth);
  DWRITE_OVERHANG_METRICS o = {0};
  hr = IDWriteTextLayout_GetOverhangMetrics(layout, &o);
  printf("IDWriteTextLayout_GetOverhangMetrics %08x %.2f %.2f %.2f %.2f\n",
         (unsigned)hr, o.left, o.top, o.right, o.bottom);
  IDWriteInlineObject *sign = NULL;
  hr = IDWriteFactory_CreateEllipsisTrimmingSign(factory, fmt, &sign);
  printf("IDWriteFactory_CreateEllipsisTrimmingSign %08x %d\n", (unsigned)hr,
         sign != NULL);
  if (sign) {
    DWRITE_INLINE_OBJECT_METRICS im = {0};
    hr = IDWriteInlineObject_GetMetrics(sign, &im);
    printf("IDWriteInlineObject_GetMetrics %08x %d %d %d %d\n", (unsigned)hr,
           im.width > 0, im.height > 0, im.baseline > 0, im.supportsSideways);
    DWRITE_BREAK_CONDITION a = 0, b = 0;
    hr = IDWriteInlineObject_GetBreakConditions(sign, &a, &b);
    printf("IDWriteInlineObject_GetBreakConditions %08x %d %d\n", (unsigned)hr, a, b);
    hr = IDWriteInlineObject_GetOverhangMetrics(sign, &o);
    printf("IDWriteInlineObject_GetOverhangMetrics %08x %d\n", (unsigned)hr,
           isfinite(o.left) && isfinite(o.right));
    log.object = sign;
    unsigned prev = log.runs;
    hr = IDWriteInlineObject_Draw(sign, &log, &renderer, 0, 0, FALSE, FALSE, NULL);
    printf("IDWriteInlineObject_Draw %08x %u\n", (unsigned)hr, log.runs - prev);
    font_ok(IDWriteTextLayout_SetInlineObject(layout, sign, range));
    hr = IDWriteTextLayout_Draw(layout, &log, &renderer, 0, 0);
    printf("IDWriteTextRenderer_DrawInlineObject %08x %u\n", (unsigned)hr, log.objects);
    direct_renderer_calls(&renderer, fonts, sign, (IUnknown *)factory);
    IDWriteInlineObject_Release(sign);
  }
  IDWriteTextLayout_Release(layout);
  IDWriteTextFormat_Release(fmt);
  IDWriteFontCollection_Release(fonts);
  font_ok(IDWriteFactory_UnregisterFontCollectionLoader(factory, &test_collection));
  IDWriteFontFile_Release(enumerated_file);
  IDWriteFactory_Release(factory);
}
#ifndef D2D_SUITE
int main(void) {
  renderer_cases();
  return 0;
}
#endif
