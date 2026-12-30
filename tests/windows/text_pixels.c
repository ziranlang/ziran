/* Text through the Windows host and the shared renderer, checked pixel by pixel.
 *
 * On Windows this uses the person's own text settings. Under Wine, whose
 * DirectWrite has no coverage per stripe, text_stripes.c supplies it and the
 * fixture goes through ClearType, reversed stripes, gray and no smoothing.
 * At 100, 125, 150 and 200 % it checks:
 *   - text on an opaque ground has its own coverage per stripe with ClearType,
 *     and equal channels without;
 *   - text in a half-transparent, rotated or moving layer always has equal ones;
 *   - a clip cuts the text without changing a pixel of the rest;
 *   - a line matches what DirectWrite lays out and draws by itself.
 * A second page shows one line for every kind of font list and checks the family
 * each of them gets. Then come kerning, letter-spacing, missing letters and the font
 * files of a page, which are in the current directory.
 * With a directory as argument it also writes the frames as PPM pictures. With
 * "every-setting" after it, a run on Windows switches ClearType on, off and all
 * smoothing off for the session, and then back.
 */
#define COBJMACROS
#include "platform.h"
#include "platform/windows/fonts.h"
#include "platform/windows/gpu_capture.h"
#include "text_stripes.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 340, HEIGHT = 197, SCALE_MAX = 2 };

enum { ROW = 32, ROWS = 6, LAST = ROWS - 1 };

static const float scales[] = {1, 1.25f, 1.5f, 2};
static const char line[] = "Hamburgefonstiv, 0123456789 quick brown fox";
static int failures;
static unsigned char frame[WIDTH * SCALE_MAX * HEIGHT * SCALE_MAX * 4];

/* The window provider's measuring, for the shared text layout. */
int platform_text_width(int font, float size, int weight, int italic, float spacing,
                        const char *text) {
  WindowsTextFont *f = windows_font(font, size, weight, italic);
  return f ? windows_text_width(f, text, strlen(text), spacing) : 0;
}

/* Only SVG text asks, and the fixtures draw none. */
PlatformFontMetrics platform_font_metrics(int font, float size, int weight,
                                          int italic) {
  (void)font;
  (void)size;
  (void)weight;
  (void)italic;
  return (PlatformFontMetrics){0};
}

static void check(int ok, const char *what, const char *mode, float scale) {
  printf("%s %s, %s, %.0f %%\n", ok ? "ok  " : "FAIL", what, mode, scale * 100);
  failures += !ok;
}

static void must(int ok, const char *what) {
  if (!ok) {
    printf("FAIL %s\n", what);
    exit(1);
  }
}

/* ---- the scene ---- */
static void text(App *a, int row, unsigned long color) {
  int n = a->ntext++;
  a->text[n] = (AppText){
      .text = (char *)line, .x = 9, .y = row * ROW + 7, .size = 13, .color = color};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText, .index = n};
}

static void open_gl(void) {
  EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  must(eglInitialize(display, NULL, NULL) && eglBindAPI(EGL_OPENGL_ES_API), "EGL");
  EGLint wanted[] = {EGL_SURFACE_TYPE,
                     EGL_PBUFFER_BIT,
                     EGL_RENDERABLE_TYPE,
                     EGL_OPENGL_ES3_BIT,
                     EGL_RED_SIZE,
                     8,
                     EGL_GREEN_SIZE,
                     8,
                     EGL_BLUE_SIZE,
                     8,
                     EGL_ALPHA_SIZE,
                     8,
                     EGL_NONE};
  EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  EGLint size[] = {EGL_WIDTH, WIDTH * SCALE_MAX, EGL_HEIGHT, HEIGHT * SCALE_MAX,
                   EGL_NONE};
  EGLConfig config;
  EGLint count = 0;
  must(eglChooseConfig(display, wanted, &config, 1, &count) && count, "EGL config");
  EGLSurface surface = eglCreatePbufferSurface(display, config, size);
  EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
  must(eglMakeCurrent(display, surface, surface, context), "EGL context");
  printf("GL renderer: %s\n", glGetString(GL_RENDERER));
}

/* Draws the scene and leaves its pixels in `frame`, top row first. */
static void draw(GpuRenderer *renderer, App *a, float scale) {
  static unsigned char bottom_up[sizeof frame];
  char error[512] = "";
  int w = (int)(WIDTH * scale), h = (int)(HEIGHT * scale);
  HMONITOR monitor = MonitorFromPoint((POINT){0, 0}, MONITOR_DEFAULTTOPRIMARY);
  must(windows_capture_window(scale, w, h, monitor) >= 0, "text settings");
  GpuScene *scene = gpu_scene_capture(a, windows_gpu_capture(), error, sizeof error);
  if (!scene) {
    printf("%s\n", error);
  }
  must(scene != NULL, "scene");
  gpu_renderer_viewport(renderer, w, h);
  if (gpu_renderer_draw(renderer, scene, 0, 1) != 1) {
    printf("%s\n", gpu_renderer_error(renderer));
    must(0, "draw");
  }
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, bottom_up);
  for (int y = 0; y < h; y++) {
    memcpy(frame + (size_t)y * w * 4, bottom_up + (size_t)(h - 1 - y) * w * 4,
           (size_t)w * 4);
  }
  gpu_scene_destroy(scene);
}

/* ---- questions about a row ---- */
typedef struct {
  int ink, unequal, between, opaque;
} Row;

static Row inspect(int row, float scale) {
  int w = (int)(WIDTH * scale), top = (int)(row * ROW * scale) + 1;
  int bottom = (int)((row + 1) * ROW * scale) - 1;
  Row found = {0, 0, 0, 1};
  const unsigned char *ground = frame + (size_t)top * w * 4 + 4;
  for (int y = top; y < bottom; y++) {
    for (int x = 1; x < w - 1; x++) {
      const unsigned char *p = frame + ((size_t)y * w + x) * 4;
      int low = min(p[0], min(p[1], p[2])), high = max(p[0], max(p[1], p[2]));
      found.ink += abs(p[1] - ground[1]) > 40;
      found.unequal += high - low > 2;
      found.between += low > 2 && high < 253;
      found.opaque &= p[3] == 255;
    }
  }
  return found;
}

/* ---- what DirectWrite draws by itself ---- */
typedef struct {
  IDWriteTextRenderer base;
  IDWriteBitmapRenderTarget *target;
  IDWriteRenderingParams *params;
} Reference;

static HRESULT WINAPI reference_query(IDWriteTextRenderer *self, REFIID iid,
                                      void **out) {
  /* DirectWrite also asks for newer interfaces, whose methods are missing here. */
  static const IID known[] = {
      {0x00000000, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}}, /* IUnknown */
      {0xeaf3a2da, 0xecf4, 0x4d24, {0xb6, 0x44, 0xb3, 0x4f, 0x68, 0x42, 0x02, 0x4b}},
      {0xef8a8135, 0x5cc6, 0x45fe, {0x88, 0x25, 0xc5, 0xa0, 0x72, 0x4e, 0xb8, 0x19}}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    if (IsEqualGUID(iid, &known[i])) {
      *out = self;
      return S_OK;
    }
  }
  *out = NULL;
  return E_NOINTERFACE;
}

static ULONG WINAPI reference_count(IDWriteTextRenderer *self) {
  (void)self;
  return 1;
}

static HRESULT WINAPI reference_snap(IDWriteTextRenderer *self, void *context,
                                     BOOL *off) {
  (void)self, (void)context;
  *off = FALSE;
  return S_OK;
}

static HRESULT WINAPI reference_transform(IDWriteTextRenderer *self, void *context,
                                          DWRITE_MATRIX *matrix) {
  (void)self, (void)context;
  *matrix = (DWRITE_MATRIX){1, 0, 0, 1, 0, 0};
  return S_OK;
}

static HRESULT WINAPI reference_dip(IDWriteTextRenderer *self, void *context,
                                    FLOAT *pixels) {
  (void)self, (void)context;
  *pixels = 1;
  return S_OK;
}

static HRESULT WINAPI reference_run(IDWriteTextRenderer *self, void *context, FLOAT x,
                                    FLOAT y, DWRITE_MEASURING_MODE mode,
                                    const DWRITE_GLYPH_RUN *run,
                                    const DWRITE_GLYPH_RUN_DESCRIPTION *description,
                                    IUnknown *effect) {
  Reference *r = (Reference *)self;
  (void)context, (void)description, (void)effect;
  return IDWriteBitmapRenderTarget_DrawGlyphRun(r->target, x, y, mode, run, r->params,
                                                RGB(0, 0, 0), NULL);
}

static HRESULT WINAPI reference_line(IDWriteTextRenderer *self, void *context, FLOAT x,
                                     FLOAT y, const DWRITE_UNDERLINE *under,
                                     IUnknown *effect) {
  (void)self, (void)context, (void)x, (void)y, (void)under, (void)effect;
  return S_OK;
}

static HRESULT WINAPI reference_strike(IDWriteTextRenderer *self, void *context,
                                       FLOAT x, FLOAT y,
                                       const DWRITE_STRIKETHROUGH *strike,
                                       IUnknown *effect) {
  (void)self, (void)context, (void)x, (void)y, (void)strike, (void)effect;
  return S_OK;
}

static HRESULT WINAPI reference_object(IDWriteTextRenderer *self, void *context,
                                       FLOAT x, FLOAT y, IDWriteInlineObject *object,
                                       BOOL sideways, BOOL rtl, IUnknown *effect) {
  (void)self, (void)context, (void)x, (void)y, (void)object, (void)sideways, (void)rtl;
  (void)effect;
  return E_NOTIMPL;
}

static IDWriteFactory *open_directwrite(void) {
  static const IID factory_iid = {
      0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};
  typedef HRESULT(WINAPI * Create)(DWRITE_FACTORY_TYPE, REFIID, IUnknown **);
  IDWriteFactory *factory = NULL;
  Create create = (Create)(void *)GetProcAddress(GetModuleHandleW(L"dwrite.dll"),
                                                 "DWriteCreateFactory");
  must(create && SUCCEEDED(create(DWRITE_FACTORY_TYPE_SHARED, &factory_iid,
                                  (IUnknown **)&factory)),
       "DirectWrite factory");
  return factory;
}

/* Lays out and draws the line with DirectWrite alone, its baseline on the same
 * device pixel as row 0, and returns the average difference per ink pixel for the
 * reference shifted by SHIFT pixels, with or without the font's kerning. The font has
 * its size in device pixels: Wine drops the hinting when the drawing is enlarged by a
 * factor instead. */
static double reference_difference(float scale, int shift, int kerning, float *width) {
  static IDWriteTextRendererVtbl table = {
      reference_query,     reference_count, reference_count, reference_snap,
      reference_transform, reference_dip,   reference_run,   reference_line,
      reference_strike,    reference_object};
  IDWriteFactory *factory = open_directwrite();
  IDWriteGdiInterop *gdi = NULL;
  IDWriteTextFormat *format = NULL;
  IDWriteTextLayout *layout = NULL;
  Reference r = {{&table}, NULL, NULL};
  int w = (int)(WIDTH * scale), h = (int)(ROW * scale);
  WCHAR wide[sizeof line];
  for (size_t i = 0; i < sizeof line; i++) {
    wide[i] = (WCHAR)line[i];
  }
  must(SUCCEEDED(IDWriteFactory_GetGdiInterop(factory, &gdi)) &&
           SUCCEEDED(IDWriteGdiInterop_CreateBitmapRenderTarget(
               gdi, NULL, (UINT32)w, (UINT32)h, &r.target)) &&
           SUCCEEDED(IDWriteFactory_CreateRenderingParams(factory, &r.params)) &&
           SUCCEEDED(IDWriteFactory_CreateTextFormat(
               factory, L"Arial", NULL, DWRITE_FONT_WEIGHT_NORMAL,
               DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13 * scale,
               L"en-us", &format)) &&
           SUCCEEDED(IDWriteFactory_CreateTextLayout(factory, wide, sizeof line - 1,
                                                     format, 4000, 200, &layout)),
       "DirectWrite layout");
  if (!kerning) {
    const DWRITE_FONT_FEATURE off = {DWRITE_FONT_FEATURE_TAG_KERNING, 0};
    const DWRITE_TEXT_RANGE every = {0, sizeof line - 1};
    IDWriteTypography *features = NULL;
    must(SUCCEEDED(IDWriteFactory_CreateTypography(factory, &features)) &&
             SUCCEEDED(IDWriteTypography_AddFontFeature(features, off)) &&
             SUCCEEDED(IDWriteTextLayout_SetTypography(layout, features, every)),
         "DirectWrite without kerning");
    IDWriteTypography_Release(features);
  }
  HDC dc = IDWriteBitmapRenderTarget_GetMemoryDC(r.target);
  RECT all = {0, 0, w, h};
  FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
  DWRITE_LINE_METRICS lines;
  DWRITE_TEXT_METRICS metrics;
  UINT32 count = 0;
  must(SUCCEEDED(IDWriteTextLayout_GetLineMetrics(layout, &lines, 1, &count)) &&
           SUCCEEDED(IDWriteTextLayout_GetMetrics(layout, &metrics)),
       "DirectWrite metrics");
  *width = metrics.widthIncludingTrailingWhitespace / scale;
  WindowsTextFont *font = windows_font(0, 13, 0, 0);
  float x = roundf(9 * scale);
  float y = roundf((7 + font->ascent) * scale) - lines.baseline;
  must(SUCCEEDED(IDWriteTextLayout_Draw(layout, NULL, &r.base, x, y)),
       "DirectWrite drawing");
  GdiFlush();
  DIBSECTION dib;
  must(GetObject(GetCurrentObject(dc, OBJ_BITMAP), sizeof dib, &dib) == sizeof dib,
       "DirectWrite bitmap");
  long long sum = 0, ink = 0;
  for (int py = 0; py < h - 1; py++) {
    const unsigned char *row =
        (const unsigned char *)dib.dsBm.bmBits + (size_t)py * dib.dsBm.bmWidthBytes;
    for (int px = 2; px < w - 2; px++) {
      const unsigned char *theirs = row + (px - shift) * 4;
      const unsigned char *ours = frame + ((size_t)py * w + px) * 4;
      int marked = 0;
      for (int c = 0; c < 3; c++) {
        sum += abs(ours[c] - theirs[2 - c]); /* a DIB stores blue first */
        marked |= ours[c] < 250 || theirs[2 - c] < 250;
      }
      ink += marked;
    }
  }
  IDWriteTextLayout_Release(layout);
  IDWriteTextFormat_Release(format);
  IDWriteRenderingParams_Release(r.params);
  IDWriteBitmapRenderTarget_Release(r.target);
  IDWriteGdiInterop_Release(gdi);
  IDWriteFactory_Release(factory);
  return ink ? sum / 3.0 / ink : 255;
}

static void write_picture(const char *directory, const char *mode, float scale) {
  char path[1024];
  int w = (int)(WIDTH * scale), h = (int)(HEIGHT * scale);
  snprintf(path, sizeof path, "%s/text-%s-%.0f.ppm", directory, mode, scale * 100);
  FILE *file = fopen(path, "wb");
  must(file != NULL, path);
  fprintf(file, "P6\n%d %d\n255\n", w, h);
  for (int i = 0; i < w * h; i++) {
    fwrite(frame + (size_t)i * 4, 1, 3, file);
  }
  fclose(file);
}

typedef struct {
  const char *name;
  StripeSettings settings;
  int unequal, compare;
} Mode;

static void run_mode(GpuRenderer *renderer, App *a, const Mode *mode,
                     const char *pictures) {
  static unsigned char whole[sizeof frame], forward[4][sizeof frame];
  for (int s = 0; s < 4; s++) {
    float scale = scales[s];
    int w = (int)(WIDTH * scale), h = (int)(HEIGHT * scale);
    a->text[LAST].clip_w = 0;
    draw(renderer, a, scale);
    memcpy(whole, frame, sizeof frame);
    if (pictures) {
      write_picture(pictures, mode->name, scale);
    }
    Row rows[ROWS];
    int ink = 1, opaque = 1;
    for (int i = 0; i < ROWS; i++) {
      rows[i] = inspect(i, scale);
      ink &= rows[i].ink > 100;
      opaque &= rows[i].opaque;
    }
    check(ink && opaque, "every line is drawn and the window stays opaque", mode->name,
          scale);
    check(mode->unequal ? rows[0].unequal > 100 && rows[1].unequal > 100
                        : !rows[0].unequal && !rows[1].unequal,
          mode->unequal ? "stripes have their own coverage on an opaque ground"
                        : "stripes are equal on an opaque ground",
          mode->name, scale);
    check(!rows[2].unequal && !rows[3].unequal && !rows[4].unequal,
          "stripes are equal on transparent, rotated and moving layers", mode->name,
          scale);
    if (!mode->settings.smoothing) {
      check(!rows[0].between, "edges are hard without smoothing", mode->name, scale);
    }

    /* The same frame with reversed stripes has red and blue exchanged. */
    if (!strcmp(mode->name, "cleartype")) {
      memcpy(forward[s], frame, sizeof frame);
    } else if (!strcmp(mode->name, "reversed")) {
      int same = 1;
      for (int i = 0; i < w * h; i++) {
        same &= abs(frame[i * 4] - forward[s][i * 4 + 2]) <= 1 &&
                abs(frame[i * 4 + 2] - forward[s][i * 4]) <= 1;
      }
      check(same, "reversed stripes exchange red and blue", mode->name, scale);
    }
    if (mode->compare) {
      float width = 0, loose = 0;
      double unkerned = reference_difference(scale, 0, 0, &loose);
      double best = reference_difference(scale, 0, 1, &width);
      double left = reference_difference(scale, -1, 1, &width);
      double right = reference_difference(scale, 1, 1, &width);
      int ours = windows_text_width(windows_font(0, 13, 0, 0), line, strlen(line), 0);
      printf("     against DirectWrite's own line: average difference %.1f of 255 per "
             "ink pixel (one pixel off: %.1f and %.1f), width %d and %.2f\n"
             "     without kerning: average difference %.1f, width %.2f\n",
             best, left, right, ours, width, unkerned, loose);
      check(best < 24 && best < left / 2 && best < right / 2,
            "the line lies where DirectWrite draws it", mode->name, scale);
      check(fabsf(ours - width) <= 1, "the line is as wide as DirectWrite's",
            mode->name, scale);
    }

    /* Cut the last line in the middle of its letters. */
    AppText *cut = &a->text[LAST];
    cut->clip_x = 31;
    cut->clip_y = LAST * ROW + 11;
    cut->clip_w = 77;
    cut->clip_h = 9;
    draw(renderer, a, scale);
    int x0 = (int)roundf(cut->clip_x * scale), y0 = (int)roundf(cut->clip_y * scale);
    int x1 = (int)roundf((cut->clip_x + cut->clip_w) * scale);
    int y1 = (int)roundf((cut->clip_y + cut->clip_h) * scale);
    int changed = 0, most = 0, outside = 0;
    for (int y = (int)(LAST * ROW * scale) + 1; y < h; y++) {
      for (int x = 0; x < w; x++) {
        size_t i = ((size_t)y * w + x) * 4;
        if (x >= x0 && x < x1 && y >= y0 && y < y1) {
          int off = 0;
          for (int c = 0; c < 4; c++) {
            off = max(off, abs(frame[i + c] - whole[i + c]));
          }
          changed += off > 0;
          most = max(most, off);
        } else {
          outside += frame[i] < 255 || frame[i + 1] < 255 || frame[i + 2] < 255;
        }
      }
    }
    check(!changed && !outside, "a clip keeps the pixels inside and none outside",
          mode->name, scale);
    if (changed || outside) {
      printf("     %d pixels inside changed, by up to %d of 255; %d outside have ink\n",
             changed, most, outside);
    }
  }
}

/* ---- font lists ---- */
static int installed(const WCHAR *family) {
  IDWriteFactory *factory = open_directwrite();
  IDWriteFontCollection *all = NULL;
  UINT32 index = 0;
  BOOL exists = FALSE;
  must(SUCCEEDED(IDWriteFactory_GetSystemFontCollection(factory, &all, FALSE)),
       "the installed fonts");
  IDWriteFontCollection_FindFamilyName(all, family, &index, &exists);
  IDWriteFontCollection_Release(all);
  IDWriteFactory_Release(factory);
  return exists;
}

static void family_of(int stack, WCHAR out[64]) {
  WindowsTextFont *font = windows_font(stack, 13, 0, 0);
  IDWriteFontFamily *family = NULL;
  IDWriteLocalizedStrings *names = NULL;
  must(font && SUCCEEDED(IDWriteFont_GetFontFamily(font->font, &family)) &&
           SUCCEEDED(IDWriteFontFamily_GetFamilyNames(family, &names)) &&
           SUCCEEDED(IDWriteLocalizedStrings_GetString(names, 0, out, 64)),
       "a font for every list");
  IDWriteLocalizedStrings_Release(names);
  IDWriteFontFamily_Release(family);
}

static void check_fonts(GpuRenderer *renderer, const char *pictures) {
  /* NULL stands for the font of Windows' own controls. */
  static const struct {
    const char *names[4];
    const WCHAR *family;
  } lists[] = {{{NULL}, NULL},
               {{"system-ui"}, NULL},
               {{"No Such Font"}, NULL},
               {{"Arial"}, L"Arial"},
               {{"No Such Font", "Courier New", "Arial"}, L"Courier New"},
               {{"No Such Font", "Sans-Serif"}, L"Arial"},
               {{"serif", "Arial"}, L"Times New Roman"},
               {{"ui-sans-serif"}, NULL},
               {{"monospace"}, L"Consolas"},
               {{"cursive"}, L"Comic Sans MS"},
               {{"fantasy"}, L"Impact"},
               {{"math"}, L"Cambria Math"}};

  enum { LISTS = sizeof lists / sizeof *lists };

  static char labels[LISTS][128];
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  a->w = WIDTH;
  a->h = HEIGHT;
  a->bg = 0xffffff;
  a->nfontstacks = LISTS;
  for (int i = 0; i < LISTS; i++) {
    int n = 0;
    for (; n < 4 && lists[i].names[n]; n++) {
      strcpy(a->fontstacks[i][n], lists[i].names[n]);
      strcat(strcat(labels[i], n ? ", " : ""), lists[i].names[n]);
    }
    a->fontstack_len[i] = n;
    strcat(labels[i], n ? ": Hamburgefonstiv 0123" : "no name: Hamburgefonstiv 0123");
    a->text[i] =
        (AppText){.text = labels[i], .x = 9, .y = i * 16 + 1, .size = 13, .font = i};
    a->paint[a->npaint++] = (AppPaint){.kind = PaintText, .index = a->ntext++};
  }
  check(windows_fonts_set_stacks(a) == 1 && windows_fonts_set_stacks(a) == 0,
        "new font lists are noticed once", "fonts", 1);
  WCHAR controls[64], family[64];
  family_of(0, controls);
  NONCLIENTMETRICSW metrics = {.cbSize = sizeof metrics};
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
  printf("Windows' own controls use %ls\n", controls);
  check(!installed(metrics.lfMessageFont.lfFaceName) ||
            !lstrcmpiW(controls, metrics.lfMessageFont.lfFaceName),
        "text without a font name looks like Windows' own controls", "fonts", 1);
  for (int i = 0; i < LISTS; i++) {
    /* Windows has all of these; Wine only what the computer has. */
    int there = !lists[i].family || installed(lists[i].family);
    const WCHAR *wanted = lists[i].family && there ? lists[i].family : controls;
    family_of(i, family);
    printf("%s %.*s -> %ls\n",
           !lstrcmpiW(family, wanted) && (there || running_on_wine()) ? "ok  " : "FAIL",
           (int)(strrchr(labels[i], ':') - labels[i]), labels[i], family);
    failures += lstrcmpiW(family, wanted) || !(there || running_on_wine());
  }
  for (int i = 0; i < 4; i++) {
    draw(renderer, a, scales[i]);
    if (pictures) {
      write_picture(pictures, "fonts", scales[i]);
    }
  }
  /* The page now names another font in the same place. */
  strcpy(a->fontstacks[3][0], "Courier New");
  windows_fonts_set_stacks(a);
  family_of(3, family);
  check(!lstrcmpiW(family, installed(L"Courier New") ? L"Courier New" : controls),
        "a changed font list is used at once", "fonts", 1);
  free(a);
}

/* ---- kerning, letter-spacing and missing letters ---- */
static int ink_differs(WindowsTextFont *font, const char *one, const char *other) {
  GpuPixels a, b, colors;
  int left, top;
  must(windows_text_mask(font, one, strlen(one), 0, 1, GPU_TEXT_GRAY, &a, &colors,
                         &left, &top) &&
           windows_text_mask(font, other, strlen(other), 0, 1, GPU_TEXT_GRAY, &b,
                             &colors, &left, &top) &&
           a.pixels && b.pixels,
       "two masks");
  int differs = a.width != b.width || a.height != b.height ||
                memcmp(a.pixels, b.pixels, a.stride * (size_t)a.height);
  free((void *)a.pixels);
  free((void *)b.pixels);
  return differs;
}

static void check_shaping(void) {
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  a->nfontstacks = a->fontstack_len[0] = 1;
  /* Wine takes Arial from a font without kerning. */
  strcpy(a->fontstacks[0][0], running_on_wine() ? "Liberation Sans" : "Arial");
  windows_fonts_set_stacks(a);
  WindowsTextFont *font = windows_font(0, 32, 0, 0);
  must(font != NULL, "a font with kerning");
  int pairs = windows_text_width(font, "AVAVAV", 6, 0);
  int letters =
      3 * (windows_text_width(font, "A", 1, 0) + windows_text_width(font, "V", 1, 0));
  if (running_on_wine() && !installed(L"Liberation Sans")) {
    printf("no font with kerning is installed\n");
  } else {
    check(pairs < letters - 3, "A and V move together", "shaping", 1);
  }
  /* With spacing every letter stands alone, so "ffi" is no ligature. */
  int spaced = windows_text_width(font, "Hamburg office", 14, 3);
  int plain = windows_text_width(font, "Hamburg o", 9, 0) +
              2 * windows_text_width(font, "f", 1, 0) +
              windows_text_width(font, "ice", 3, 0);
  check(abs(spaced - plain - 13 * 3) <= 2, "letter-spacing separates every letter",
        "shaping", 1);
  if (!running_on_wine()) {
    check(ink_differs(font, "\xe6\xbc\xa2", "\xee\x80\x80"),
          "a letter the font lacks comes from another font", "shaping", 1);
  }
  free(a);
}

/* ---- emoji ---- */
/* Emoji keep the colors of their font, alone and combined, and the letters around them
 * the color of the text. */
static void check_emoji(void) {
  static const char mixed[] = "A \360\237\230\200 " /* a face and a skin tone */
                              "\360\237\221\215\360\237\217\275 B";
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  windows_fonts_set_stacks(a);
  WindowsTextFont *font = windows_font(0, 20, 0, 0);
  must(font != NULL, "the font of the controls");
  for (int i = 0; i < 4; i++) {
    static const int kinds[] = {GPU_TEXT_GRAY, GPU_TEXT_SUBPIXEL};
    for (int k = 0; k < 2; k++) {
      GpuPixels mask, colors;
      int left, top, vivid = 0, letters = 0, both = 0;
      must(windows_text_mask(font, "AB", 2, 0, scales[i], kinds[k], &mask, &colors,
                             &left, &top),
           "a line of letters");
      check(mask.pixels && !colors.pixels, "letters have no colors", "emoji",
            scales[i]);
      free((void *)mask.pixels);
      must(windows_text_mask(font, mixed, sizeof mixed - 1, 0, scales[i], kinds[k],
                             &mask, &colors, &left, &top) &&
               mask.pixels,
           "a line with emoji");
      for (int at = 0; colors.pixels && at < colors.width * colors.height; at++) {
        const unsigned char *p = colors.pixels + at * 4, *m = mask.pixels + at * 4;
        vivid += p[3] == 255 && abs(p[0] - p[2]) > 60;
        letters += m[1] > 127;
        both += m[1] > 127 && p[3] > 127;
      }
      /* Wine's DirectWrite reads no colors from a font. */
      check(running_on_wine() ||
                (vivid > 100 * scales[i] * scales[i] && letters && !both),
            "emoji keep their colors beside letters", "emoji", scales[i]);
      free((void *)mask.pixels);
      free((void *)colors.pixels);
    }
  }
  free(a);
}

/* ---- font files of a page ---- */
static int add_file(const char *family, const char *path) {
  static unsigned char bytes[4][4096]; /* the host keeps a page's resources */
  static int files;
  must(files < 4, "room for a font file");
  FILE *file = fopen(path, "rb");
  must(file != NULL, path);
  size_t length = fread(bytes[files], 1, sizeof *bytes, file);
  fclose(file);
  int added = windows_fonts_add(family, bytes[files], length);
  must(windows_fonts_add(family, bytes[files], length) == added, "the same file twice");
  files++;
  return added;
}

/* The width of the ink of one A at 100 units, which tells the test's fonts apart. */
static int square(int stack, int weight) {
  WindowsTextFont *font = windows_font(stack, 100, weight, 0);
  GpuPixels pixels = {0}, colors;
  int left, top;
  must(font && windows_text_mask(font, "A", 1, 0, 1, GPU_TEXT_GRAY, &pixels, &colors,
                                 &left, &top),
       "a letter of a page's font");
  int ink = 0;
  const unsigned char *row = (const unsigned char *)pixels.pixels +
                             (size_t)(pixels.height / 2) * pixels.stride;
  for (int x = 0; pixels.pixels && x < pixels.width; x++) {
    ink += row[x * 4] > 127;
  }
  free((void *)pixels.pixels);
  return ink;
}

static void check_files(void) {
  static const char *const lists[][2] = {{"Page Sans", "Arial"},
                                         {"Packed", "Arial"},
                                         {"Packed 2", "Arial"},
                                         {"Broken", "Arial"},
                                         {"Arial"}};
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  a->nfontstacks = sizeof lists / sizeof *lists;
  for (int i = 0; i < a->nfontstacks; i++) {
    for (int n = 0; n < 2 && lists[i][n]; n++) {
      strcpy(a->fontstacks[i][n], lists[i][n]);
      a->fontstack_len[i] = n + 1;
    }
  }
  windows_fonts_set_stacks(a);
  int arial = square(4, 0);
  check(square(0, 0) == arial, "a page's font is missing before its file is there",
        "font files", 1);
  must(add_file("Page Sans", "regular.ttf") && add_file("page sans", "heavy.ttf"),
       "a page's font files");
  check(windows_fonts_set_stacks(a) == 1 && windows_fonts_set_stacks(a) == 0,
        "a page's font is noticed once", "font files", 1);
  check(abs(square(0, 0) - 80) <= 1 && abs(square(0, 1) - 100) <= 1,
        "two files make one family with two weights", "font files", 1);
  check(windows_text_width(windows_font(0, 20, 0, 0), "AAA", 3, 0) == 60 &&
            windows_font(0, 20, 0, 0)->ascent == 20,
        "a page's font gives the size of its text", "font files", 1);
  check(square(4, 0) == arial, "other text keeps its font", "font files", 1);
  if (!running_on_wine()) {
    /* Wine cannot unpack these. */
    must(add_file("Packed", "regular.woff") && add_file("Packed 2", "regular.woff2"),
         "a page's packed font files");
    windows_fonts_set_stacks(a);
    check(abs(square(1, 0) - 80) <= 1, "WOFF is unpacked", "font files", 1);
    check(abs(square(2, 0) - 80) <= 1, "WOFF2 is unpacked", "font files", 1);
  }
  static const unsigned char broken[64] = "not a font";
  check(!windows_fonts_add("Broken", broken, sizeof broken), "a broken file is refused",
        "font files", 1);
  windows_fonts_remove();
  windows_fonts_set_stacks(a);
  check(square(0, 0) == arial, "a closed page takes its fonts along", "font files", 1);
  free(a);
}

/* ---- the editor of a focused field ---- */
static unsigned long pixel_at(int x, int y) {
  const unsigned char *p = frame + ((size_t)y * WIDTH + x) * 4;
  return (unsigned long)p[0] << 16 | (unsigned long)p[1] << 8 | p[2];
}

static int close_to(unsigned long have, unsigned long want) {
  for (int shift = 0; shift < 24; shift += 8) {
    if (abs((int)((have >> shift) & 255) - (int)((want >> shift) & 255)) > 8) {
      return 0;
    }
  }
  return 1;
}

/* The editor of a focused field draws no frame of its own: the field's rounded border
 * stays as its rectangle drew it, and a field without a border shows none. */
static void check_editor(GpuRenderer *renderer) {
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  a->w = WIDTH;
  a->h = HEIGHT;
  a->bg = 0xffffff;
  a->rect[0] = (AppRect){.x = 20,
                         .y = 20,
                         .w = 120,
                         .h = 30,
                         .color = 0xffffff,
                         .radius = 6,
                         .border = 1,
                         .border_color = 0xd1d5db};
  a->rect[1] = (AppRect){.x = 20, .y = 80, .w = 120, .h = 30, .color = 0xffffff};
  a->paint[0] = (AppPaint){.kind = PaintRect, .index = 0};
  a->paint[1] = (AppPaint){.kind = PaintRect, .index = 1};
  a->nrect = a->npaint = 2;
  a->editor = (AppEditor){.visible = 1,
                          .x = 20,
                          .y = 20,
                          .w = 120,
                          .h = 30,
                          .border = {1, 1, 1, 1},
                          .radius = 6,
                          .bg = 0xffffff,
                          .paint_after = 2};
  draw(renderer, a, 1);
  check(close_to(pixel_at(20, 35), 0xd1d5db) && close_to(pixel_at(80, 20), 0xd1d5db) &&
            close_to(pixel_at(20, 20), 0xffffff),
        "a focused field keeps its own border", "editor", 1);
  a->editor = (AppEditor){.visible = 1,
                          .x = 20,
                          .y = 80,
                          .w = 120,
                          .h = 30,
                          .bg = 0xffffff,
                          .paint_after = 2};
  draw(renderer, a, 1);
  check(close_to(pixel_at(20, 95), 0xffffff) && close_to(pixel_at(80, 80), 0xffffff) &&
            close_to(pixel_at(139, 109), 0xffffff),
        "a focused field without a border has no frame", "editor", 1);
  free(a);
}

int main(int argc, char **argv) {
  static const Mode wine[] = {
      {"cleartype", {1.8f, .5f, 1, 1, 2, DWRITE_PIXEL_GEOMETRY_RGB}, 1, 0},
      {"reversed", {1.8f, .5f, 1, 1, 2, DWRITE_PIXEL_GEOMETRY_BGR}, 1, 0},
      {"flat-panel", {1.8f, .5f, 1, 1, 2, DWRITE_PIXEL_GEOMETRY_FLAT}, 0, 0},
      {"gray", {1.8f, .5f, 1, 1, 1, DWRITE_PIXEL_GEOMETRY_RGB}, 0, 0},
      {"hard", {1.8f, .5f, 1, 1, 0, DWRITE_PIXEL_GEOMETRY_RGB}, 0, 0},
      /* Wine's own drawing corrects neither gamma nor contrast. */
      {"plain", {1, 0, 0, 1, 1, DWRITE_PIXEL_GEOMETRY_RGB}, 0, 1},
  };
  setvbuf(stdout, NULL, _IONBF, 0);
  App *a = calloc(1, sizeof *a);
  must(a != NULL, "memory");
  a->w = WIDTH;
  a->h = HEIGHT;
  a->bg = 0xffffff;
  a->nfontstacks = a->fontstack_len[0] = 1;
  strcpy(a->fontstacks[0][0], "Arial");
  if (running_on_wine()) {
    must(stripes_install(), "the stand-in for ClearType");
  }
  must(windows_fonts_set_stacks(a) >= 0, "fonts");
  open_gl();

  text(a, 0, 0x000000);
  a->rect[a->nrect] = (AppRect){.y = ROW, .w = WIDTH, .h = ROW, .color = 0x202020};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintRect, .index = a->nrect++};
  text(a, 1, 0xffffff);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityBegin, .index = 45000};
  text(a, 2, 0x000000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintOpacityEnd};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformBegin,
                                     .index = 1,
                                     .transform = {.9998f, .02f, -.02f, .9998f, 2, -2}};
  text(a, 3, 0x000000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  /* The renderer moves this view on by itself while the program is busy. */
  static const AppPose path[] = {{0, {1, 0, 0, 1, 0, 0}, 1},
                                 {100, {1, 0, 0, 1, 40, 0}, 1}};
  static const AppMotion motion = {.index = 2, .count = 2, .pose = path, .owners = 1};
  static const AppAhead ahead = {.count = 1, .motion = &motion};
  a->ahead = &ahead;
  a->paint[a->npaint++] = (AppPaint){
      .kind = PaintTransformBegin, .index = 2, .transform = {1, 0, 0, 1, 0, 0}};
  text(a, 4, 0x000000);
  a->paint[a->npaint++] = (AppPaint){.kind = PaintTransformEnd};
  text(a, LAST, 0x000000);

  char error[512] = "";
  GpuRenderer *renderer =
      gpu_renderer_create(windows_gpu_render_host(), error, sizeof error);
  if (!renderer) {
    printf("%s\n", error);
  }
  must(renderer != NULL, "renderer");
  const char *pictures = argc > 1 ? argv[1] : NULL;
  if (running_on_wine()) {
    for (size_t i = 0; i < sizeof wine / sizeof *wine; i++) {
      stripes_set(&wine[i].settings);
      /* Wine's font cache confuses smooth and hard glyphs of one size. */
      windows_capture_close();
      must(windows_fonts_set_stacks(a) >= 0, "fonts");
      run_mode(renderer, a, &wine[i], pictures);
    }
  } else if (argc > 2 && !strcmp(argv[2], "every-setting")) {
    static const Mode each[] = {{"cleartype", {.smoothing = 2}, 1, 1},
                                {"gray", {.smoothing = 1}, 0, 0},
                                {"hard", {.smoothing = 0}, 0, 0}};
    int before = smoothing_set(2);
    for (size_t i = 0; i < sizeof each / sizeof *each; i++) {
      smoothing_set(each[i].settings.smoothing);
      run_mode(renderer, a, &each[i], pictures);
    }
    smoothing_set(before);
  } else {
    BOOL on = FALSE;
    UINT type = 0;
    SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &on, 0);
    SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0);
    int cleartype = on && type == FE_FONTSMOOTHINGCLEARTYPE;
    Mode own = {
        "this-computer", {.smoothing = on ? 1 + cleartype : 0}, cleartype, cleartype};
    printf("ClearType is %s on this computer\n", cleartype ? "on" : "off");
    run_mode(renderer, a, &own, pictures);
  }
  windows_capture_close();
  check_fonts(renderer, pictures);
  check_shaping();
  check_emoji();
  check_files();
  check_editor(renderer);
  must(windows_fonts_set_stacks(a) >= 0, "fonts");
  /* At 200 % this line is wider than an image can be. */
  char *letters = calloc(3000, 1);
  must(letters != NULL, "memory");
  for (int i = 0; i < 2999; i++) {
    letters[i] = line[i % (sizeof line - 1)];
  }
  static unsigned char once[sizeof frame];
  draw(renderer, a, 2);
  memcpy(once, frame, sizeof frame);
  a->text[0].text = letters;
  draw(renderer, a, 2);
  size_t row = WIDTH * 2 * 4, same = 0;
  for (int y = 0; y < ROW * 2; y++) {
    same += !memcmp(frame + y * row, once + y * row, (9 + 260) * 2 * 4);
  }
  check(same == ROW * 2 && inspect(0, 2).ink > inspect(LAST, 2).ink,
        "a very long line starts like a short one", "long line", 2);
  free(letters);
  gpu_renderer_destroy(renderer);
  windows_capture_close();
  free(a);
  printf(failures ? "%d checks failed\n" : "all text checks passed\n", failures);
  return failures != 0;
}
