#define COBJMACROS
#include "fonts.h"
#include "host.h"
#include <dwrite_3.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* A font list resolves to the first family that is installed, and to the font of
 * Windows' own controls when it names none. Metrics and
 * measurement are in layout units, which are DirectWrite's DIPs. Masks are
 * rasterized at the window's real pixel size: ClearType gives each pixel's
 * three stripes their own coverage, gray gives them the same one. The font
 * and the user's settings choose the rendering mode, as in Direct2D. The
 * shared renderer applies contrast and gamma while blending, because both
 * depend on the text color. dwrite.dll loads at runtime, so GUI builds carry
 * no import library. */

enum { FONT_SETS = 64, FAMILY_MAX = 64, FONT_STACKS = 64, NAMES = 8 };

/* Measured widths that are kept, and the longest text among them. */
enum { WIDTHS = 4096, WIDTH_BYTES = 48 };

typedef HRESULT(WINAPI *DWriteCreateFactoryFn)(DWRITE_FACTORY_TYPE, REFIID,
                                               IUnknown **);

static const IID windows_dwrite_factory_iid = {
    0x0439fc60, 0xca44, 0x4994, {0x8d, 0xee, 0x3a, 0x9a, 0xf7, 0xb7, 0x32, 0xec}};
static const IID windows_dwrite_face_iid = {
    0xd8b768ff, 0x64bc, 0x4e66, {0x98, 0x2b, 0xec, 0x8e, 0x87, 0xf6, 0x93, 0xf7}};
static const IID windows_dwrite_params_iid = {
    0x94413cf4, 0xa6fc, 0x4248, {0x8b, 0x50, 0x66, 0x74, 0x34, 0x8f, 0xca, 0xd3}};

typedef struct {
  float gamma[4], contrast, gray_contrast, level;
  int smooth, subpixel, bgr;
} TextSettings;

/* The files a page brings along for one CSS family. */
typedef struct PageFont {
  struct PageFont *next;
  char family[FAMILY_MAX];
  IDWriteFontSetBuilder1 *files;
  IDWriteFontCollection1 *collection;
  const unsigned char **bytes; /* the files that are loaded, by their address */
  size_t count;
} PageFont;

static struct {
  IDWriteFactory2 *factory;
  IDWriteRenderingParams *params;
  TextSettings settings;
  IDWriteFontCollection *collection;
  WCHAR controls[FAMILY_MAX]; /* the family of Windows' own controls */
  /* The page's font lists as last seen. */
  int length[FONT_STACKS];
  char names[FONT_STACKS][NAMES][FAMILY_MAX];
  WCHAR family[FONT_STACKS][FAMILY_MAX];
  PageFont *from[FONT_STACKS]; /* instead of an installed family */
  PageFont *page;
  IDWriteFactory5 *files;
  IDWriteInMemoryFontFileLoader *memory;
  WindowsTextFont table[FONT_SETS];
  size_t used;
  uint64_t clock, next_id;
  const char *failed;
} fonts;

static int installed(const WCHAR *family) {
  UINT32 index = 0;
  BOOL exists = FALSE;
  return *family &&
         SUCCEEDED(IDWriteFontCollection_FindFamilyName(fonts.collection, family,
                                                        &index, &exists)) &&
         exists;
}

/* The family Windows writes its messages and menus in: Segoe UI, or the one a language
 * like Japanese needs. DirectWrite finds it, because GDI names some styles, such as
 * Segoe UI Semibold, as families of their own. */
static int controls_family(WCHAR out[FAMILY_MAX]) {
  NONCLIENTMETRICSW metrics = {.cbSize = sizeof metrics};
  IDWriteGdiInterop *gdi = NULL;
  IDWriteFont *font = NULL;
  IDWriteFontFamily *family = NULL;
  IDWriteLocalizedStrings *names = NULL;
  int ok =
      SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0) &&
      SUCCEEDED(IDWriteFactory2_GetGdiInterop(fonts.factory, &gdi)) &&
      SUCCEEDED(IDWriteGdiInterop_CreateFontFromLOGFONT(gdi, &metrics.lfMessageFont,
                                                        &font)) &&
      SUCCEEDED(IDWriteFont_GetFontFamily(font, &family)) &&
      SUCCEEDED(IDWriteFontFamily_GetFamilyNames(family, &names)) &&
      SUCCEEDED(IDWriteLocalizedStrings_GetString(names, 0, out, FAMILY_MAX));
  if (names) {
    IDWriteLocalizedStrings_Release(names);
  }
  if (family) {
    IDWriteFontFamily_Release(family);
  }
  if (font) {
    IDWriteFont_Release(font);
  }
  if (gdi) {
    IDWriteGdiInterop_Release(gdi);
  }
  return ok && installed(out);
}

static int windows_fonts_init(void) {
  if (fonts.factory || fonts.failed) {
    return !fonts.failed;
  }
  HMODULE library = LoadLibraryW(L"dwrite.dll");
  DWriteCreateFactoryFn create =
      library ? (DWriteCreateFactoryFn)(void *)GetProcAddress(library,
                                                              "DWriteCreateFactory")
              : NULL;
  if (!create ||
      FAILED(create(DWRITE_FACTORY_TYPE_SHARED, &windows_dwrite_factory_iid,
                    (IUnknown **)&fonts.factory)) ||
      !fonts.factory) {
    fonts.failed = "dwrite.dll of Windows 10 or later is needed";
  } else if (FAILED(IDWriteFactory2_GetSystemFontCollection(
                 fonts.factory, &fonts.collection, FALSE)) ||
             !fonts.collection) {
    fonts.failed = "DirectWrite cannot list the installed fonts";
  } else if (!controls_family(fonts.controls)) {
    fonts.failed = "DirectWrite cannot open the font of Windows' own controls";
  }
  return !fonts.failed;
}

const char *windows_fonts_error(void) {
  return fonts.failed;
}

/* The four factors of DirectWrite's gamma correction, for gammas 1.0 to 2.2.
 * From DWrite_GetGammaRatios in Windows Terminal's src/renderer/atlas/
 * dwrite_helpers.cpp, Copyright (c) Microsoft Corporation, MIT license. */
static void gamma_factors(float gamma, float out[4]) {
  static const float table[13][4] = {
      {0.0000f, 0.0000f, 0.0000f, 0.0000f},   {0.0166f, -0.0807f, 0.2227f, -0.0751f},
      {0.0350f, -0.1760f, 0.4325f, -0.1370f}, {0.0543f, -0.2821f, 0.6302f, -0.1876f},
      {0.0739f, -0.3963f, 0.8167f, -0.2287f}, {0.0933f, -0.5161f, 0.9926f, -0.2616f},
      {0.1121f, -0.6395f, 1.1588f, -0.2877f}, {0.1300f, -0.7649f, 1.3159f, -0.3080f},
      {0.1469f, -0.8911f, 1.4644f, -0.3234f}, {0.1627f, -1.0170f, 1.6051f, -0.3347f},
      {0.1773f, -1.1420f, 1.7385f, -0.3426f}, {0.1908f, -1.2652f, 1.8650f, -0.3476f},
      {0.2031f, -1.3864f, 1.9851f, -0.3501f}};
  int row = (int)(gamma * 10 + .5f) - 10;
  row = row < 0 ? 0 : row > 12 ? 12 : row;
  for (int i = 0; i < 4; i++) {
    out[i] = table[row][i] * (i % 2 ? 256.f / 255 : 65536.f / (255 * 255));
  }
}

int windows_text_settings(HMONITOR monitor) {
  if (!windows_fonts_init()) {
    return 0;
  }
  IDWriteRenderingParams *params = NULL;
  IDWriteRenderingParams1 *gray = NULL;
  if (FAILED(IDWriteFactory2_CreateMonitorRenderingParams(fonts.factory, monitor,
                                                          &params)) ||
      FAILED(IDWriteRenderingParams_QueryInterface(params, &windows_dwrite_params_iid,
                                                   (void **)&gray))) {
    if (params) {
      IDWriteRenderingParams_Release(params);
    }
    return -1;
  }
  BOOL smooth = FALSE;
  UINT type = 0;
  SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &smooth, 0);
  SystemParametersInfoW(SPI_GETFONTSMOOTHINGTYPE, 0, &type, 0);
  DWRITE_PIXEL_GEOMETRY stripes = IDWriteRenderingParams_GetPixelGeometry(params);
  TextSettings next;
  memset(&next, 0, sizeof next);
  gamma_factors(IDWriteRenderingParams_GetGamma(params), next.gamma);
  next.contrast = fminf(20, IDWriteRenderingParams_GetEnhancedContrast(params));
  next.gray_contrast =
      fminf(20, IDWriteRenderingParams1_GetGrayscaleEnhancedContrast(gray));
  next.level = IDWriteRenderingParams_GetClearTypeLevel(params);
  next.smooth = smooth != FALSE;
  next.subpixel = smooth && type == FE_FONTSMOOTHINGCLEARTYPE && next.level > 0 &&
                  stripes != DWRITE_PIXEL_GEOMETRY_FLAT;
  next.bgr = stripes == DWRITE_PIXEL_GEOMETRY_BGR;
  IDWriteRenderingParams1_Release(gray);
  int changed = !fonts.params || memcmp(&next, &fonts.settings, sizeof next) != 0;
  if (fonts.params) {
    IDWriteRenderingParams_Release(fonts.params);
  }
  fonts.params = params;
  fonts.settings = next;
  return changed;
}

const float *windows_text_gamma(void) {
  return fonts.settings.gamma;
}

/* CSS's generic families as browsers on Windows fill them. NULL is the family of
 * Windows' own controls. */
static const struct {
  const char *name;
  const WCHAR *family;
} generic[] = {{"system-ui", NULL},           {"ui-sans-serif", NULL},
               {"ui-rounded", NULL},          {"sans-serif", L"Arial"},
               {"serif", L"Times New Roman"}, {"ui-serif", L"Times New Roman"},
               {"monospace", L"Consolas"},    {"ui-monospace", L"Consolas"},
               {"cursive", L"Comic Sans MS"}, {"fantasy", L"Impact"},
               {"math", L"Cambria Math"}};

/* Finds the family behind one name of a font list: the page's own, or an installed
 * one. 0 when there is none. */
static int find_family(const char *name, int stack) {
  WCHAR *out = fonts.family[stack];
  fonts.from[stack] = fonts.page;
  while (fonts.from[stack] && _stricmp(fonts.from[stack]->family, name)) {
    fonts.from[stack] = fonts.from[stack]->next;
  }
  if (MultiByteToWideChar(CP_UTF8, 0, name, -1, out, FAMILY_MAX) <= 0) {
    return 0;
  }
  if (fonts.from[stack]) {
    return 1;
  }
  for (size_t i = 0; i < sizeof generic / sizeof *generic; i++) {
    if (!_stricmp(name, generic[i].name)) {
      lstrcpynW(out, generic[i].family ? generic[i].family : fonts.controls,
                FAMILY_MAX);
      break;
    }
  }
  return installed(out);
}

static void windows_font_release(WindowsTextFont *font) {
  if (font->face) {
    font->face->lpVtbl->Release(font->face);
  }
  if (font->font) {
    font->font->lpVtbl->Release(font->font);
  }
  if (font->format) {
    IDWriteTextFormat_Release(font->format);
  }
  memset(font, 0, sizeof *font);
}

int windows_fonts_set_stacks(const App *app) {
  if (!windows_fonts_init()) {
    return -1;
  }
  int changed = 0;
  for (int stack = 0; stack < app->nfontstacks && stack < FONT_STACKS; stack++) {
    int length = min(app->fontstack_len[stack], NAMES);
    if (fonts.family[stack][0] && fonts.length[stack] == length &&
        !memcmp(fonts.names[stack], app->fontstacks[stack],
                (size_t)length * sizeof *fonts.names[stack])) {
      continue;
    }
    changed = 1;
    fonts.length[stack] = length;
    memcpy(fonts.names[stack], app->fontstacks[stack], sizeof fonts.names[stack]);
    int found = 0;
    for (int i = 0; i < length && !found; i++) {
      found = find_family(fonts.names[stack][i], stack);
    }
    if (!found) {
      lstrcpynW(fonts.family[stack], fonts.controls, FAMILY_MAX);
    }
    for (size_t i = 0; i < fonts.used; i++) {
      if (fonts.table[i].stack == stack) {
        windows_font_release(fonts.table + i);
      }
    }
  }
  return changed;
}

static DWRITE_FONT_WEIGHT windows_font_weight(int weight) {
  int value = weight == 1 ? 700 : weight >= 10 ? weight * 10 : 400;
  return (DWRITE_FONT_WEIGHT)(value > 1000 ? 1000 : value);
}

/* Families DirectWrite draws stronger, from DWrite_IsThinFontFamily in the same
 * Windows Terminal source as gamma_factors. */
static float thin_boost(const WCHAR *family) {
  static const WCHAR *const thin[] = {L"Courier New",     L"Fixed Miriam Transparent",
                                      L"Miriam Fixed",    L"Rod",
                                      L"Rod Transparent", L"Simplified Arabic Fixed"};
  for (size_t i = 0; i < sizeof thin / sizeof *thin; i++) {
    if (!lstrcmpiW(family, thin[i])) {
      return .5f;
    }
  }
  return 0;
}

/* The font of a collection's families FIRST to END - 1 that is nearest to a weight
 * and style, and the name of its family. */
static IDWriteFont *nearest_font(IDWriteFontCollection *all, UINT32 first, UINT32 end,
                                 int weight, int italic, WCHAR name[FAMILY_MAX]) {
  DWRITE_FONT_WEIGHT wanted = windows_font_weight(weight);
  DWRITE_FONT_STYLE style =
      italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL;
  IDWriteFont *best = NULL;
  int distance = INT_MAX;
  for (UINT32 i = first; i < end; i++) {
    IDWriteFontFamily *family = NULL;
    IDWriteLocalizedStrings *names = NULL;
    IDWriteFont *font = NULL;
    if (SUCCEEDED(IDWriteFontCollection_GetFontFamily(all, i, &family)) &&
        SUCCEEDED(IDWriteFontFamily_GetFirstMatchingFont(
            family, wanted, DWRITE_FONT_STRETCH_NORMAL, style, &font))) {
      int off =
          abs((int)IDWriteFont_GetWeight(font) - (int)wanted) +
          1000 * (IDWriteFont_GetStyle(font) != style) +
          500 * (IDWriteFont_GetSimulations(font) != DWRITE_FONT_SIMULATIONS_NONE);
      if (off < distance &&
          SUCCEEDED(IDWriteFontFamily_GetFamilyNames(family, &names)) &&
          SUCCEEDED(IDWriteLocalizedStrings_GetString(names, 0, name, FAMILY_MAX))) {
        IDWriteFont *previous = best;
        best = font;
        font = previous;
        distance = off;
      }
    }
    if (font) {
      IDWriteFont_Release(font);
    }
    if (names) {
      IDWriteLocalizedStrings_Release(names);
    }
    if (family) {
      IDWriteFontFamily_Release(family);
    }
  }
  return best;
}

WindowsTextFont *windows_font(int stack, float size, int weight, int italic) {
  if (size < 1 || !windows_fonts_init()) {
    return NULL;
  }
  for (size_t i = 0; i < fonts.used; i++) {
    WindowsTextFont *entry = fonts.table + i;
    if (entry->face && entry->stack == stack && entry->size == size &&
        entry->weight == weight && entry->italic == italic) {
      entry->used = ++fonts.clock;
      return entry;
    }
  }
  WindowsTextFont *slot = fonts.table;
  if (fonts.used < FONT_SETS) {
    slot = fonts.table + fonts.used++;
  } else {
    for (size_t i = 1; i < FONT_SETS; i++) {
      if (fonts.table[i].used < slot->used) {
        slot = fonts.table + i;
      }
    }
    windows_font_release(slot);
  }
  int known = stack >= 0 && stack < FONT_STACKS && fonts.family[stack][0];
  PageFont *page = known ? fonts.from[stack] : NULL;
  IDWriteFontCollection *collection = fonts.collection;
  WCHAR name[FAMILY_MAX];
  UINT32 first = 0, end = 0;
  if (page) {
    /* CSS gives these files one family, whatever names they carry themselves. */
    collection = (IDWriteFontCollection *)page->collection;
    end = IDWriteFontCollection_GetFontFamilyCount(collection);
  } else {
    BOOL exists = FALSE;
    if (SUCCEEDED(IDWriteFontCollection_FindFamilyName(
            collection, known ? fonts.family[stack] : fonts.controls, &first,
            &exists)) &&
        exists) {
      end = first + 1;
    }
  }
  IDWriteFont *match = nearest_font(collection, first, end, weight, italic, name);
  if (!match) {
    return NULL;
  }
  DWRITE_FONT_METRICS metrics;
  match->lpVtbl->GetMetrics(match, &metrics);
  IDWriteFontFace *plain = NULL;
  IDWriteFontFace2 *face = NULL;
  if (SUCCEEDED(match->lpVtbl->CreateFontFace(match, &plain)) && plain) {
    IDWriteFontFace_QueryInterface(plain, &windows_dwrite_face_iid, (void **)&face);
    IDWriteFontFace_Release(plain);
  }
  if (!face) {
    match->lpVtbl->Release(match);
    return NULL;
  }
  IDWriteTextFormat *format = NULL;
  WCHAR locale[LOCALE_NAME_MAX_LENGTH] = L"";
  GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH);
  if (FAILED(IDWriteFactory2_CreateTextFormat(
          fonts.factory, name, collection, windows_font_weight(weight),
          italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
          DWRITE_FONT_STRETCH_NORMAL, (float)size, locale, &format)) ||
      FAILED(IDWriteTextFormat_SetWordWrapping(format, DWRITE_WORD_WRAPPING_NO_WRAP))) {
    if (format) {
      IDWriteTextFormat_Release(format);
    }
    face->lpVtbl->Release(face);
    match->lpVtbl->Release(match);
    return NULL;
  }
  float em = (float)size / metrics.designUnitsPerEm;
  *slot = (WindowsTextFont){
      .font = match,
      .face = face,
      .format = format,
      .stack = stack,
      .size = size,
      .weight = weight,
      .italic = italic,
      .boost = thin_boost(name),
      .ascent = metrics.ascent * em > 1 ? (int)(metrics.ascent * em + 0.5f) : 1,
      .descent = metrics.descent * em > 1 ? (int)(metrics.descent * em + 0.5f) : 1,
      .gap = metrics.lineGap > 0 ? (int)(metrics.lineGap * em + 0.5f) : 0,
      .cache_id = ++fonts.next_id,
      .used = ++fonts.clock};
  return slot;
}

/* CSS lets letter-spacing also take ligatures apart. */
static int space_letters(IDWriteTextLayout *line, float spacing,
                         DWRITE_TEXT_RANGE all) {
  static const IID iid = {
      0x9064d822, 0x80a7, 0x465c, {0xa9, 0x86, 0xdf, 0x65, 0xf7, 0x8b, 0x8f, 0xeb}};
  const DWRITE_FONT_FEATURE standard = {DWRITE_FONT_FEATURE_TAG_STANDARD_LIGATURES, 0};
  const DWRITE_FONT_FEATURE context = {DWRITE_FONT_FEATURE_TAG_CONTEXTUAL_LIGATURES, 0};
  IDWriteTextLayout1 *spaced = NULL;
  IDWriteTypography *features = NULL;
  int ok =
      SUCCEEDED(IDWriteTextLayout_QueryInterface(line, &iid, (void **)&spaced)) &&
      SUCCEEDED(IDWriteTextLayout1_SetCharacterSpacing(spaced, 0, spacing, 0, all)) &&
      SUCCEEDED(IDWriteFactory2_CreateTypography(fonts.factory, &features)) &&
      SUCCEEDED(IDWriteTypography_AddFontFeature(features, standard)) &&
      SUCCEEDED(IDWriteTypography_AddFontFeature(features, context)) &&
      SUCCEEDED(IDWriteTextLayout_SetTypography(line, features, all));
  if (features) {
    IDWriteTypography_Release(features);
  }
  if (spaced) {
    IDWriteTextLayout1_Release(spaced);
  }
  return ok;
}

/* A line as DirectWrite shapes it: with the font's kerning and ligatures, and with
 * letters the font lacks from another one. SCALE is device pixels per layout unit.
 * The caller releases it. */
static IDWriteTextLayout *shape_line(const WindowsTextFont *font, const char *text,
                                     size_t length, float spacing, float scale) {
  const float unlimited = 1 << 24;
  WCHAR stack[256], *wide = stack;
  if (!length || length > INT_MAX) {
    return NULL;
  }
  if (length > sizeof stack / sizeof *stack) {
    wide = malloc(length * sizeof *wide);
    if (!wide) {
      return NULL;
    }
  }
  int count = MultiByteToWideChar(CP_UTF8, 0, text, (int)length, wide, (int)length);
  for (int i = 0; i < count; i++) {
    if (wide[i] < ' ') {
      wide[i] = ' '; /* a line break would start a second line */
    }
  }
  DWRITE_TEXT_RANGE all = {0, (UINT32)count};
  IDWriteTextLayout *line = NULL;
  int ok =
      count > 0 &&
      SUCCEEDED(IDWriteFactory2_CreateTextLayout(fonts.factory, wide, (UINT32)count,
                                                 font->format, unlimited, unlimited,
                                                 &line)) &&
      SUCCEEDED(IDWriteTextLayout_SetFontSize(line, (float)font->size * scale, all)) &&
      (!spacing || space_letters(line, spacing * scale, all));
  if (wide != stack) {
    free(wide);
  }
  if (!ok && line) {
    IDWriteTextLayout_Release(line);
    line = NULL;
  }
  return line;
}

int windows_text_width(WindowsTextFont *font, const char *text, size_t length,
                       float spacing) {
  /* Wrapping measures the same words and their beginnings again and again. */
  static struct {
    uint64_t font;
    size_t length;
    float spacing;
    int width;
    char text[WIDTH_BYTES];
  } known[WIDTHS];

  if (!font || !font->face || !length) {
    return 0;
  }
  uint64_t hash = (font->cache_id ^ (uint64_t)(int64_t)(spacing * 64)) * 1099511628211u;
  for (size_t i = 0; i < length && length <= WIDTH_BYTES; i++) {
    hash = (hash ^ (unsigned char)text[i]) * 1099511628211u;
  }
  size_t slot = (hash ^ hash >> 32) % WIDTHS;
  if (length <= WIDTH_BYTES && known[slot].font == font->cache_id &&
      known[slot].length == length && known[slot].spacing == spacing &&
      !memcmp(known[slot].text, text, length)) {
    return known[slot].width;
  }
  IDWriteTextLayout *line = shape_line(font, text, length, spacing, 1);
  DWRITE_TEXT_METRICS metrics;
  int ok = line && SUCCEEDED(IDWriteTextLayout_GetMetrics(line, &metrics));
  if (line) {
    IDWriteTextLayout_Release(line);
  }
  if (!ok) {
    return 0;
  }
  /* DirectWrite also puts spacing behind the last letter. */
  int width = (int)(metrics.widthIncludingTrailingWhitespace - spacing + .5f);
  if (length <= WIDTH_BYTES) {
    known[slot].font = font->cache_id;
    known[slot].length = length;
    known[slot].spacing = spacing;
    known[slot].width = width;
    memcpy(known[slot].text, text, length);
  }
  return width;
}

int windows_text_height(WindowsTextFont *font) {
  return font ? font->ascent + font->descent : 0;
}

static int rendering_mode(WindowsTextFont *font, float scale,
                          DWRITE_RENDERING_MODE *mode, DWRITE_GRID_FIT_MODE *fit) {
  if (!fonts.settings.smooth) {
    *mode = DWRITE_RENDERING_MODE_ALIASED;
    *fit = DWRITE_GRID_FIT_MODE_ENABLED;
    return 1;
  }
  return SUCCEEDED(IDWriteFontFace2_GetRecommendedRenderingMode(
      font->face, (float)font->size, 96 * scale, 96 * scale, NULL, FALSE,
      DWRITE_OUTLINE_THRESHOLD_ANTIALIASED, DWRITE_MEASURING_MODE_NATURAL, fonts.params,
      mode, fit));
}

int windows_text_kind(WindowsTextFont *font, float scale, int allowed) {
  DWRITE_RENDERING_MODE mode;
  DWRITE_GRID_FIT_MODE fit;
  return allowed == GPU_TEXT_SUBPIXEL && fonts.settings.subpixel &&
                 rendering_mode(font, scale, &mode, &fit) &&
                 mode != DWRITE_RENDERING_MODE_OUTLINE &&
                 mode != DWRITE_RENDERING_MODE_ALIASED
             ? GPU_TEXT_SUBPIXEL
             : GPU_TEXT_GRAY;
}

float windows_text_contrast(const WindowsTextFont *font, int kind,
                            unsigned long color) {
  /* Light text needs no strengthening; DirectWrite fades it out above half
   * brightness. */
  float light = (.30f * ((color >> 16) & 255) + .59f * ((color >> 8) & 255) +
                 .11f * (color & 255)) /
                255;
  float fade = fmaxf(0, fminf(1, 3 - 4 * light));
  return font->boost + fade * (kind == GPU_TEXT_SUBPIXEL
                                   ? fonts.settings.contrast
                                   : fonts.settings.gray_contrast);
}

/* Coverage of one pixel as the shared text kinds store it. ClearType's texture lists
 * the stripes from left to right; the panel decides which color is leftmost. */
static void text_pixel(unsigned char *out, const unsigned char *in, int kind) {
  if (kind == GPU_TEXT_GRAY) {
    out[0] = out[1] = out[2] = out[3] = in[0];
    return;
  }
  float even = (in[0] + in[1] + in[2]) / 3.f;
  for (int i = 0; i < 3; i++) {
    int stripe = fonts.settings.bgr ? 2 - i : i;
    out[i] = (unsigned char)(even + (in[stripe] - even) * fonts.settings.level + .5f);
  }
  out[3] = out[1];
}

/* Glyphs in the color of the text or, as the layers of an emoji, in their own. */
typedef struct {
  IDWriteGlyphRunAnalysis *analysis;
  DWRITE_COLOR_F color;
  int colored;
} GlyphRun;

/* The glyph runs of one line. DirectWrite hands them over as to any text renderer. */
typedef struct {
  IDWriteTextRenderer base;
  DWRITE_RENDERING_MODE mode;
  DWRITE_GRID_FIT_MODE fit;
  DWRITE_TEXT_ANTIALIAS_MODE antialias;
  DWRITE_TEXTURE_TYPE texture;
  GlyphRun *runs;
  size_t count;
  int colored;
  RECT bounds;
} GlyphRuns;

static HRESULT WINAPI runs_query(IDWriteTextRenderer *self, REFIID iid, void **out) {
  static const IID known[] = {
      {0x00000000, 0x0000, 0x0000, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}}, /* IUnknown */
      {0xeaf3a2da, /* IDWritePixelSnapping */
       0xecf4,
       0x4d24,
       {0xb6, 0x44, 0xb3, 0x4f, 0x68, 0x42, 0x02, 0x4b}},
      {0xef8a8135, /* IDWriteTextRenderer */
       0x5cc6,
       0x45fe,
       {0x88, 0x25, 0xc5, 0xa0, 0x72, 0x4e, 0xb8, 0x19}}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
    if (IsEqualGUID(iid, &known[i])) {
      *out = self;
      return S_OK;
    }
  }
  *out = NULL;
  return E_NOINTERFACE;
}

/* It lives on windows_text_mask's stack for as long as DirectWrite draws. */
static ULONG WINAPI runs_count(IDWriteTextRenderer *self) {
  (void)self;
  return 1;
}

static HRESULT WINAPI runs_snapping(IDWriteTextRenderer *self, void *context,
                                    BOOL *disabled) {
  (void)self, (void)context;
  *disabled = TRUE; /* the line's baseline is a whole pixel already */
  return S_OK;
}

static HRESULT WINAPI runs_transform(IDWriteTextRenderer *self, void *context,
                                     DWRITE_MATRIX *matrix) {
  (void)self, (void)context;
  *matrix = (DWRITE_MATRIX){1, 0, 0, 1, 0, 0};
  return S_OK;
}

static HRESULT WINAPI runs_pixels(IDWriteTextRenderer *self, void *context,
                                  FLOAT *pixels) {
  (void)self, (void)context;
  *pixels = 1;
  return S_OK;
}

static HRESULT runs_add(GlyphRuns *line, const DWRITE_GLYPH_RUN *run, FLOAT x,
                        DWRITE_MEASURING_MODE measuring, const DWRITE_COLOR_F *color) {
  void *runs = realloc(line->runs, (line->count + 1) * sizeof *line->runs);
  if (!runs) {
    return E_OUTOFMEMORY;
  }
  line->runs = runs;
  IDWriteGlyphRunAnalysis *analysis = NULL;
  HRESULT result = IDWriteFactory2_CreateGlyphRunAnalysis(
      fonts.factory, run, NULL, line->mode, measuring, line->fit, line->antialias, x, 0,
      &analysis);
  if (FAILED(result)) {
    return result;
  }
  GlyphRun *added = &line->runs[line->count++];
  *added = (GlyphRun){.analysis = analysis, .colored = color != NULL};
  if (color) {
    added->color = *color;
    line->colored = 1;
  }
  RECT bounds = {0, 0, 0, 0};
  result = analysis->lpVtbl->GetAlphaTextureBounds(analysis, line->texture, &bounds);
  UnionRect(&line->bounds, &line->bounds, &bounds);
  return result;
}

static HRESULT WINAPI runs_draw(IDWriteTextRenderer *self, void *context, FLOAT x,
                                FLOAT y, DWRITE_MEASURING_MODE measuring,
                                const DWRITE_GLYPH_RUN *run,
                                const DWRITE_GLYPH_RUN_DESCRIPTION *description,
                                IUnknown *effect) {
  enum { TEXT_COLOR = 0xffff }; /* a layer that takes the color of the text */

  GlyphRuns *line = (GlyphRuns *)self;
  (void)context, (void)y, (void)effect;
  IDWriteColorGlyphRunEnumerator *layers = NULL;
  HRESULT result = IDWriteFactory2_TranslateColorGlyphRun(
      fonts.factory, x, 0, run, description, measuring, NULL, 0, &layers);
  if (result == DWRITE_E_NOCOLOR) {
    return runs_add(line, run, x, measuring, NULL);
  }
  while (SUCCEEDED(result)) {
    const DWRITE_COLOR_GLYPH_RUN *layer = NULL;
    WINBOOL more = FALSE;
    result = IDWriteColorGlyphRunEnumerator_MoveNext(layers, &more);
    if (FAILED(result) || !more) {
      break;
    }
    result = IDWriteColorGlyphRunEnumerator_GetCurrentRun(layers, &layer);
    if (SUCCEEDED(result)) {
      result = runs_add(line, &layer->glyphRun, layer->baselineOriginX, measuring,
                        layer->paletteIndex == TEXT_COLOR ? NULL : &layer->runColor);
    }
  }
  if (layers) {
    IDWriteColorGlyphRunEnumerator_Release(layers);
  }
  return result;
}

/* Puts one layer of COVERAGE over the premultiplied COLORS. */
static void layer_over(unsigned char *colors, const unsigned char *coverage,
                       size_t area, int samples, const DWRITE_COLOR_F *color) {
  const float parts[] = {color->r, color->g, color->b, 1};
  for (size_t i = 0; i < area; i++) {
    int covered = 0;
    for (int s = 0; s < samples; s++) {
      covered += coverage[i * samples + s];
    }
    float alpha = covered * color->a / (255.f * samples);
    for (int c = 0; covered && c < 4; c++) {
      unsigned char *out = &colors[i * 4 + c];
      *out = (unsigned char)(255 * parts[c] * alpha + *out * (1 - alpha) + .5f);
    }
  }
}

/* The coverage of all runs in one mask, with an empty pixel around it, and the layers
 * with colors of their own in a picture of the same size. */
static int runs_mask(GlyphRuns *line, int kind, GpuPixels *pixels, GpuPixels *colors) {
  InflateRect(&line->bounds, 1, 1);
  int w = line->bounds.right - line->bounds.left;
  int h = line->bounds.bottom - line->bounds.top;
  int samples = kind == GPU_TEXT_SUBPIXEL ? 3 : 1;
  size_t area = (size_t)w * h, size = area * samples;
  unsigned char *mask = malloc(area * 4);
  unsigned char *all = calloc(size, 1), *one = malloc(size);
  unsigned char *picture = line->colored ? calloc(area, 4) : NULL;
  int ok = mask && all && one && (picture || !line->colored);
  for (size_t i = 0; ok && i < line->count; i++) {
    GlyphRun *run = &line->runs[i];
    ok = SUCCEEDED(run->analysis->lpVtbl->CreateAlphaTexture(
        run->analysis, line->texture, &line->bounds, one, (UINT32)size));
    if (ok && run->colored) {
      layer_over(picture, one, area, samples, &run->color);
      continue;
    }
    for (size_t j = 0; ok && j < size; j++) {
      all[j] = max(all[j], one[j]);
    }
  }
  for (size_t i = 0; ok && i < area; i++) {
    text_pixel(mask + i * 4, all + i * samples, kind);
  }
  free(all);
  free(one);
  if (!ok) {
    free(mask);
    free(picture);
    return 0;
  }
  *pixels = (GpuPixels){mask, w, h, (size_t)w * 4, kind};
  if (picture) {
    *colors = (GpuPixels){picture, w, h, (size_t)w * 4, GPU_COLOR};
  }
  return 1;
}

int windows_text_mask(WindowsTextFont *font, const char *text, size_t length,
                      float spacing, float scale, int kind, GpuPixels *pixels,
                      GpuPixels *colors, int *left, int *top) {
  /* The lines have no underlines and no objects, so nothing calls the last three. */
  static IDWriteTextRendererVtbl table = {
      runs_query,  runs_count, runs_count, runs_snapping, runs_transform,
      runs_pixels, runs_draw,  NULL,       NULL,          NULL};
  *pixels = *colors = (GpuPixels){0};
  *left = 0;
  *top = 0;
  if (!font || !font->face || !length) {
    return 1;
  }
  int subpixel = kind == GPU_TEXT_SUBPIXEL;
  GlyphRuns line = {.base = {&table},
                    .antialias = subpixel ? DWRITE_TEXT_ANTIALIAS_MODE_CLEARTYPE
                                          : DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE,
                    .texture = subpixel ? DWRITE_TEXTURE_CLEARTYPE_3x1
                                        : DWRITE_TEXTURE_ALIASED_1x1};
  IDWriteTextLayout *layout = shape_line(font, text, length, spacing, scale);
  int ok = layout && rendering_mode(font, scale, &line.mode, &line.fit);
  if (ok && line.mode == DWRITE_RENDERING_MODE_OUTLINE) {
    /* The analysis draws no outlines; its smoothest mode matches them. */
    line.mode = DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC;
    line.fit = DWRITE_GRID_FIT_MODE_DISABLED;
  }
  ok = ok && SUCCEEDED(IDWriteTextLayout_Draw(layout, NULL, &line.base, 0, 0));
  if (layout) {
    IDWriteTextLayout_Release(layout);
  }
  if (ok && !IsRectEmpty(&line.bounds)) {
    ok = runs_mask(&line, kind, pixels, colors);
    *left = line.bounds.left;
    *top = line.bounds.top;
  }
  for (size_t i = 0; i < line.count; i++) {
    line.runs[i].analysis->lpVtbl->Release(line.runs[i].analysis);
  }
  free(line.runs);
  return ok;
}

/* ---- font files from @font-face ---- */
static int files_init(void) {
  static const IID iid = {
      0x958db99a, 0xbe2a, 0x4f09, {0xaf, 0x7d, 0x65, 0x18, 0x98, 0x03, 0xd1, 0xd3}};
  if (fonts.memory) {
    return 1;
  }
  if (!windows_fonts_init() ||
      (!fonts.files && FAILED(IDWriteFactory2_QueryInterface(fonts.factory, &iid,
                                                             (void **)&fonts.files))) ||
      FAILED(
          IDWriteFactory5_CreateInMemoryFontFileLoader(fonts.files, &fonts.memory))) {
    return 0;
  }
  if (FAILED(IDWriteFactory5_RegisterFontFileLoader(
          fonts.files, (IDWriteFontFileLoader *)fonts.memory))) {
    IDWriteInMemoryFontFileLoader_Release(fonts.memory);
    fonts.memory = NULL;
    return 0;
  }
  return 1;
}

/* Copies a font file for DirectWrite, which unpacks WOFF and WOFF2 itself. */
static IDWriteFontFile *open_file(const unsigned char *bytes, UINT32 length) {
  DWRITE_CONTAINER_TYPE container =
      IDWriteFactory5_AnalyzeContainerType(fonts.files, bytes, length);
  IDWriteFontFileStream *stream = NULL;
  IDWriteFontFile *file = NULL;
  const void *data = bytes;
  void *fragment = NULL;
  UINT64 size = length;
  int unpacked = 0;
  if (container != DWRITE_CONTAINER_TYPE_UNKNOWN) {
    unpacked = SUCCEEDED(IDWriteFactory5_UnpackFontFile(fonts.files, container, bytes,
                                                        length, &stream)) &&
               SUCCEEDED(IDWriteFontFileStream_GetFileSize(stream, &size)) &&
               size <= UINT32_MAX &&
               SUCCEEDED(IDWriteFontFileStream_ReadFileFragment(stream, &data, 0, size,
                                                                &fragment));
  }
  if ((container == DWRITE_CONTAINER_TYPE_UNKNOWN || unpacked) &&
      FAILED(IDWriteInMemoryFontFileLoader_CreateInMemoryFontFileReference(
          fonts.memory, (IDWriteFactory *)fonts.files, data, (UINT32)size, NULL,
          &file))) {
    file = NULL;
  }
  if (unpacked) {
    IDWriteFontFileStream_ReleaseFileFragment(stream, fragment);
  }
  if (stream) {
    IDWriteFontFileStream_Release(stream);
  }
  return file;
}

int windows_fonts_add(const char *family, const unsigned char *bytes, size_t length) {
  if (!length || length > UINT32_MAX || !files_init()) {
    return 0;
  }
  PageFont *font = fonts.page;
  while (font && _stricmp(font->family, family)) {
    font = font->next;
  }
  for (size_t i = 0; font && i < font->count; i++) {
    if (font->bytes[i] == bytes) {
      return 1; /* the page's styles were read again */
    }
  }
  IDWriteFontSetBuilder1 *files = font ? font->files : NULL;
  IDWriteFontFile *file = open_file(bytes, (UINT32)length);
  IDWriteFontSet *set = NULL;
  IDWriteFontCollection1 *collection = NULL;
  int ok =
      file &&
      (files || SUCCEEDED(IDWriteFactory5_CreateFontSetBuilder(fonts.files, &files))) &&
      SUCCEEDED(IDWriteFontSetBuilder1_AddFontFile(files, file)) &&
      SUCCEEDED(IDWriteFontSetBuilder1_CreateFontSet(files, &set)) &&
      SUCCEEDED(IDWriteFactory5_CreateFontCollectionFromFontSet(fonts.files, set,
                                                                &collection));
  if (set) {
    IDWriteFontSet_Release(set);
  }
  if (file) {
    IDWriteFontFile_Release(file);
  }
  if (ok && !font) {
    font = calloc(1, sizeof *font);
    if (font) {
      lstrcpynA(font->family, family, FAMILY_MAX);
      font->files = files;
      font->next = fonts.page;
      fonts.page = font;
    }
  }
  const unsigned char **list =
      ok && font ? realloc(font->bytes, (font->count + 1) * sizeof *list) : NULL;
  if (!list) {
    if (collection) {
      IDWriteFontCollection1_Release(collection);
    }
    if (files && !font) {
      IDWriteFontSetBuilder1_Release(files);
    }
    return 0;
  }
  list[font->count++] = bytes;
  font->bytes = list;
  if (font->collection) {
    IDWriteFontCollection1_Release(font->collection);
  }
  font->collection = collection;
  memset(fonts.length, -1, sizeof fonts.length); /* look every font list up again */
  return 1;
}

void windows_fonts_remove(void) {
  for (size_t i = 0; i < fonts.used; i++) {
    windows_font_release(fonts.table + i);
  }
  fonts.used = 0;
  while (fonts.page) {
    PageFont *next = fonts.page->next;
    if (fonts.page->collection) {
      IDWriteFontCollection1_Release(fonts.page->collection);
    }
    IDWriteFontSetBuilder1_Release(fonts.page->files);
    free(fonts.page->bytes);
    free(fonts.page);
    fonts.page = next;
  }
  memset(fonts.from, 0, sizeof fonts.from);
  memset(fonts.length, -1, sizeof fonts.length);
  if (fonts.memory) {
    IDWriteFactory5_UnregisterFontFileLoader(fonts.files,
                                             (IDWriteFontFileLoader *)fonts.memory);
    IDWriteInMemoryFontFileLoader_Release(fonts.memory);
    fonts.memory = NULL;
  }
  if (fonts.files) {
    IDWriteFactory5_Release(fonts.files);
    fonts.files = NULL;
  }
}

void windows_fonts_close(void) {
  windows_fonts_remove();
  fonts.clock = 0;
  if (fonts.collection) {
    fonts.collection->lpVtbl->Release(fonts.collection);
    fonts.collection = NULL;
  }
  if (fonts.params) {
    IDWriteRenderingParams_Release(fonts.params);
    fonts.params = NULL;
  }
  if (fonts.factory) {
    fonts.factory->lpVtbl->Release(fonts.factory);
    fonts.factory = NULL;
  }
  memset(fonts.family, 0, sizeof fonts.family);
  fonts.failed = NULL;
}
