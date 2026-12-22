#define COBJMACROS
#include "text_stripes.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef HRESULT(WINAPI *CreateFactory)(DWRITE_FACTORY_TYPE, REFIID, IUnknown **);
static const IID factory_iid = {
    0x0439fc60, 0xca44, 0x4994, {0x8d, 0xee, 0x3a, 0x9a, 0xf7, 0xb7, 0x32, 0xec}};

static StripeSettings settings;
static IDWriteFactory2Vtbl original;

int running_on_wine(void) {
  return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
}

/* ---- coverage per stripe ---- */
typedef struct {
  IDWriteGlyphRunAnalysis base;
  LONG references;
  IDWriteGlyphRunAnalysis *wide;
} Stripes;

static HRESULT WINAPI stripes_query(IDWriteGlyphRunAnalysis *self, REFIID iid,
                                    void **out) {
  (void)self, (void)iid;
  *out = NULL;
  return E_NOINTERFACE;
}

static ULONG WINAPI stripes_add(IDWriteGlyphRunAnalysis *self) {
  return (ULONG)++((Stripes *)self)->references;
}

static ULONG WINAPI stripes_release(IDWriteGlyphRunAnalysis *self) {
  Stripes *s = (Stripes *)self;
  LONG left = --s->references;
  if (!left) {
    s->wide->lpVtbl->Release(s->wide);
    free(s);
  }
  return (ULONG)left;
}

static int floor_third(int value) {
  return (int)floor(value / 3.0);
}

static HRESULT WINAPI stripes_bounds(IDWriteGlyphRunAnalysis *self,
                                     DWRITE_TEXTURE_TYPE type, RECT *bounds) {
  Stripes *s = (Stripes *)self;
  if (type != DWRITE_TEXTURE_CLEARTYPE_3x1) {
    return E_INVALIDARG;
  }
  HRESULT result = s->wide->lpVtbl->GetAlphaTextureBounds(
      s->wide, DWRITE_TEXTURE_ALIASED_1x1, bounds);
  if (SUCCEEDED(result) && bounds->right > bounds->left) {
    bounds->left = floor_third(bounds->left - 2);
    bounds->right = floor_third(bounds->right + 1) + 1;
  }
  return result;
}

static HRESULT WINAPI stripes_texture(IDWriteGlyphRunAnalysis *self,
                                      DWRITE_TEXTURE_TYPE type, const RECT *bounds,
                                      BYTE *out, UINT32 size) {
  static const int weight[5] = {1, 2, 3, 2, 1};
  Stripes *s = (Stripes *)self;
  int width = bounds->right - bounds->left, height = bounds->bottom - bounds->top;
  RECT wide = {bounds->left * 3 - 2, bounds->top, bounds->right * 3 + 2,
               bounds->bottom};
  int span = wide.right - wide.left;
  if (type != DWRITE_TEXTURE_CLEARTYPE_3x1 || size < (UINT32)(width * height * 3)) {
    return E_INVALIDARG;
  }
  BYTE *samples = calloc((size_t)span * height, 1);
  assert(samples);
  HRESULT result = s->wide->lpVtbl->CreateAlphaTexture(
      s->wide, DWRITE_TEXTURE_ALIASED_1x1, &wide, samples, (UINT32)(span * height));
  for (int y = 0; SUCCEEDED(result) && y < height; y++) {
    for (int x = 0; x < width * 3; x++) {
      int sum = 0;
      for (int k = 0; k < 5; k++) {
        sum += samples[y * span + x + k] * weight[k];
      }
      out[y * width * 3 + x] = (BYTE)((sum + 4) / 9);
    }
  }
  free(samples);
  return result;
}

static HRESULT WINAPI stripes_blend(IDWriteGlyphRunAnalysis *self,
                                    IDWriteRenderingParams *params, FLOAT *gamma,
                                    FLOAT *contrast, FLOAT *level) {
  (void)self, (void)params, (void)gamma, (void)contrast, (void)level;
  return E_NOTIMPL;
}

static HRESULT WINAPI create_analysis(IDWriteFactory2 *factory,
                                      const DWRITE_GLYPH_RUN *run,
                                      const DWRITE_MATRIX *transform,
                                      DWRITE_RENDERING_MODE mode,
                                      DWRITE_MEASURING_MODE measuring,
                                      DWRITE_GRID_FIT_MODE fit,
                                      DWRITE_TEXT_ANTIALIAS_MODE antialias, FLOAT x,
                                      FLOAT y, IDWriteGlyphRunAnalysis **out) {
  static IDWriteGlyphRunAnalysisVtbl table;
  if (antialias != DWRITE_TEXT_ANTIALIAS_MODE_CLEARTYPE) {
    return (original.IDWriteFactory2_CreateGlyphRunAnalysis)(
        factory, run, transform, mode, measuring, fit, antialias, x, y, out);
  }
  assert(!transform);
  table.QueryInterface = stripes_query;
  table.AddRef = stripes_add;
  table.Release = stripes_release;
  table.GetAlphaTextureBounds = stripes_bounds;
  table.CreateAlphaTexture = stripes_texture;
  table.GetAlphaBlendParams = stripes_blend;
  Stripes *s = calloc(1, sizeof *s);
  assert(s);
  DWRITE_MATRIX wide = {3, 0, 0, 1, 0, 0};
  HRESULT result = (original.IDWriteFactory2_CreateGlyphRunAnalysis)(
      factory, run, &wide, mode, measuring, fit, DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE,
      x * 3, y, &s->wide);
  if (FAILED(result)) {
    free(s);
    return result;
  }
  s->base.lpVtbl = &table;
  s->references = 1;
  *out = &s->base;
  return S_OK;
}

/* ---- the user's settings ---- */
static HRESULT WINAPI params_query(IDWriteRenderingParams1 *self, REFIID iid,
                                   void **out) {
  static const IID known = {
      0x94413cf4, 0xa6fc, 0x4248, {0x8b, 0x50, 0x66, 0x74, 0x34, 0x8f, 0xca, 0xd3}};
  *out = IsEqualGUID(iid, &known) ? self : NULL;
  return *out ? S_OK : E_NOINTERFACE;
}

static ULONG WINAPI params_count(IDWriteRenderingParams1 *self) {
  (void)self;
  return 1;
}

static FLOAT WINAPI params_gamma(IDWriteRenderingParams1 *self) {
  (void)self;
  return settings.gamma;
}

static FLOAT WINAPI params_contrast(IDWriteRenderingParams1 *self) {
  (void)self;
  return settings.contrast;
}

static FLOAT WINAPI params_level(IDWriteRenderingParams1 *self) {
  (void)self;
  return settings.level;
}

static DWRITE_PIXEL_GEOMETRY WINAPI params_geometry(IDWriteRenderingParams1 *self) {
  (void)self;
  return settings.geometry;
}

static DWRITE_RENDERING_MODE WINAPI params_mode(IDWriteRenderingParams1 *self) {
  (void)self;
  return DWRITE_RENDERING_MODE_DEFAULT;
}

static FLOAT WINAPI params_gray_contrast(IDWriteRenderingParams1 *self) {
  (void)self;
  return settings.gray_contrast;
}

static HRESULT WINAPI create_params(IDWriteFactory2 *factory, HMONITOR monitor,
                                    IDWriteRenderingParams **out) {
  static IDWriteRenderingParams1Vtbl table = {
      params_query, params_count,    params_count, params_gamma,        params_contrast,
      params_level, params_geometry, params_mode,  params_gray_contrast};
  static IDWriteRenderingParams1 params = {&table};
  (void)factory, (void)monitor;
  *out = (IDWriteRenderingParams *)&params;
  return S_OK;
}

int stripes_install(void) {
  if (!running_on_wine()) {
    return 0; /* never change a person's own Windows settings */
  }
  CreateFactory create = (CreateFactory)(void *)GetProcAddress(
      LoadLibraryW(L"dwrite.dll"), "DWriteCreateFactory");
  IDWriteFactory2 *factory = NULL;
  DWORD before;
  if (!create ||
      FAILED(create(DWRITE_FACTORY_TYPE_SHARED, &factory_iid, (IUnknown **)&factory))) {
    return 0;
  }
  IDWriteFactory2Vtbl *table = (IDWriteFactory2Vtbl *)factory->lpVtbl;
  original = *table;
  if (!VirtualProtect(table, sizeof *table, PAGE_READWRITE, &before)) {
    return 0;
  }
  table->IDWriteFactory2_CreateGlyphRunAnalysis = create_analysis;
  table->CreateMonitorRenderingParams = create_params;
  return 1;
}

int smoothing_set(int smoothing) {
  BOOL on = FALSE;
  UINT type = 0;
  SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &on, 0);
  SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0);
  UINT next = smoothing > 1 ? FE_FONTSMOOTHINGCLEARTYPE : FE_FONTSMOOTHINGSTANDARD;
  SystemParametersInfoW(SPI_SETFONTSMOOTHING, smoothing > 0, NULL, 0);
  SystemParametersInfoW(SPI_SETFONTSMOOTHINGTYPE, 0, (void *)(ULONG_PTR)next, 0);
  return !on ? 0 : type == FE_FONTSMOOTHINGCLEARTYPE ? 2 : 1;
}

void stripes_set(const StripeSettings *next) {
  settings = *next;
  smoothing_set(next->smoothing);
}
