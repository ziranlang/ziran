/* Shape the same FreeType face that Cairo selected. Use unhinted OpenType
 * advances so layout, intrinsic widths and caret stops agree at subpixel sizes. */
#include <harfbuzz/hb.h>
#include <harfbuzz/hb-ot.h>

// clang-format off
#define DOM_SHAPE(X) \
 X(face_destroy) X(font_create) X(font_destroy) X(font_set_scale) \
 X(ot_font_set_funcs) X(buffer_create) X(buffer_destroy) X(buffer_add_utf16) \
 X(buffer_guess_segment_properties) X(buffer_get_glyph_infos) \
 X(buffer_get_glyph_positions) X(buffer_get_direction) X(shape) \
 X(unicode_funcs_get_default) X(unicode_general_category)
// clang-format on

static _Thread_local struct {
  void *library;
  void *(*lock_face)(cairo_scaled_font_t *);
  void (*unlock_face)(cairo_scaled_font_t *);
  hb_face_t *(*face_from_ft)(void *);
#define SHAPE_MEMBER(name) __typeof__(hb_##name) *name;
  DOM_SHAPE(SHAPE_MEMBER)
#undef SHAPE_MEMBER
} shaper;

static hb_font_t *shape_font(cairo_t *cr, double px) {
  if (!shaper.library) {
    void *lib = dlopen("libharfbuzz.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
      page_error("DOM text shaping requires HarfBuzz");
    }
#define LOAD_SHAPE(name)                                                               \
  if (!(shaper.name = dlsym(lib, "hb_" #name))) {                                      \
    page_error("missing HarfBuzz operation: " #name);                                  \
  }
    DOM_SHAPE(LOAD_SHAPE)
#undef LOAD_SHAPE
    shaper.lock_face = dlsym(raster.library, "cairo_ft_scaled_font_lock_face");
    shaper.unlock_face = dlsym(raster.library, "cairo_ft_scaled_font_unlock_face");
    shaper.face_from_ft = dlsym(lib, "hb_ft_face_create_referenced");
    if (!shaper.lock_face || !shaper.unlock_face || !shaper.face_from_ft) {
      page_error("DOM shaping requires FreeType support");
    }
    shaper.library = lib;
  }
  cairo_scaled_font_t *scaled = raster.get_scaled_font(cr);
  void *ft = shaper.lock_face(scaled);
  if (!ft) {
    page_error("cannot access DOM font face");
  }
  hb_face_t *face = shaper.face_from_ft(ft);
  shaper.unlock_face(scaled);
  hb_font_t *font = shaper.font_create(face);
  shaper.face_destroy(face);
  shaper.ot_font_set_funcs(font);
  int scale = (int)fmin(INT_MAX, round(px * 65536));
  shaper.font_set_scale(font, scale, scale);
  return font;
}

#undef DOM_SHAPE

static unsigned text_scalar(const uint16_t *units, size_t count, size_t *at) {
  unsigned c = units[(*at)++];
  if (c >= 0xd800 && c <= 0xdbff && *at < count && units[*at] >= 0xdc00 &&
      units[*at] <= 0xdfff) {
    c = 0x10000 + ((c - 0xd800) << 10) + units[(*at)++] - 0xdc00;
  }
  return c;
}

/* Combining marks have no independent caret. Ligatures with several base
 * characters share their advance between the constituent caret positions. */
static int cluster_base(unsigned c) {
  hb_unicode_general_category_t category =
      shaper.unicode_general_category(shaper.unicode_funcs_get_default(), c);
  return category != HB_UNICODE_GENERAL_CATEGORY_NON_SPACING_MARK &&
         category != HB_UNICODE_GENERAL_CATEGORY_ENCLOSING_MARK &&
         category != HB_UNICODE_GENERAL_CATEGORY_SPACING_MARK && c != 0x200d;
}

static double shape_word(hb_font_t *font, const uint16_t *units, size_t start,
                         size_t end, int record) {
  if (end <= start) {
    return 0;
  }
  if (end - start > INT_MAX) {
    page_error("DOM word too long");
  }
  hb_buffer_t *buffer = shaper.buffer_create();
  shaper.buffer_add_utf16(buffer, units + start, (int)(end - start), 0, -1);
  shaper.buffer_guess_segment_properties(buffer);
  shaper.shape(font, buffer, NULL, 0);
  unsigned count;
  const hb_glyph_info_t *info = shaper.buffer_get_glyph_infos(buffer, &count);
  const hb_glyph_position_t *pos = shaper.buffer_get_glyph_positions(buffer, NULL);
  int back = HB_DIRECTION_IS_BACKWARD(shaper.buffer_get_direction(buffer));
  double width = 0;
  for (unsigned i = 0; i < count;) {
    size_t from = start + info[back ? count - 1 - i : i].cluster;
    double advance = 0;
    do {
      advance += pos[back ? count - 1 - i : i].x_advance / 65536.0;
      i++;
    } while (i < count && start + info[back ? count - 1 - i : i].cluster == from);
    size_t to = i == count ? end : start + info[back ? count - 1 - i : i].cluster;
    if (record) {
      size_t bases = 0;
      for (size_t at = from; at < to;) {
        size_t offset = at;
        unsigned c = text_scalar(units, to, &at);
        if (offset == from || cluster_base(c)) {
          bases++;
        }
      }
      size_t index = 0;
      for (size_t at = from; at < to;) {
        size_t offset = at;
        unsigned c = text_scalar(units, to, &at);
        if (offset == from || cluster_base(c)) {
          if (offset > start) {
            text_stop(offset, width + advance * index / bases);
          }
          page.stops[page.stop_count - 1].scalar = c;
          index++;
        }
      }
    }
    width += advance;
  }
  if (record) {
    text_stop(end, width);
  }
  shaper.buffer_destroy(buffer);
  return width;
}

/* A memory face must outlive every scaled font Cairo cached from it. Attach
 * the owned bytes and the FreeType handles to the Cairo face itself. */
#include <fontconfig/fontconfig.h>

typedef struct {
  void *library, *face;
  unsigned char *bytes;
  int (*done_face)(void *);
  int (*done_library)(void *);
} DomFontSource;

static void font_source_free(void *raw) {
  DomFontSource *f = raw;
  if (f->face) {
    f->done_face(f->face);
  }
  if (f->library) {
    f->done_library(f->library);
  }
  free(f->bytes);
  free(f);
}

static void font_face_free(void *raw) {
  raster.font_face_destroy(raw);
}

static const ZxClass loaded_face_class = {"FontFaceData", font_face_free, NULL};

static ZxValue font_memory(ZxRuntime *r, const void *bytes, size_t size) {
  if (!bytes || !size || size > LONG_MAX) {
    return zx_void();
  }
  dom_raster_backend();
  static cairo_user_data_key_t key;
  static _Thread_local void *lib;
  if (!lib) {
    lib = dlopen("libfreetype.so.6", RTLD_NOW | RTLD_LOCAL);
  }
  if (!lib) {
    zx_error("DOM fonts require FreeType");
  }
  int (*init)(void **) = dlsym(lib, "FT_Init_FreeType");
  int (*open)(void *, const unsigned char *, long, long, void **) =
      dlsym(lib, "FT_New_Memory_Face");
  cairo_font_face_t *(*create)(void *, int) =
      dlsym(raster.library, "cairo_ft_font_face_create_for_ft_face");
  DomFontSource *f = calloc(1, sizeof *f);
  if (!f) {
    zx_error("out of memory");
  }
  f->done_face = dlsym(lib, "FT_Done_Face");
  f->done_library = dlsym(lib, "FT_Done_FreeType");
  if (!init || !open || !create || !f->done_face || !f->done_library) {
    free(f);
    zx_error("Missing FreeType font loader");
  }
  f->bytes = malloc(size);
  if (!f->bytes) {
    free(f);
    zx_error("out of memory");
  }
  memcpy(f->bytes, bytes, size);
  if (init(&f->library) || open(f->library, f->bytes, (long)size, 0, &f->face)) {
    font_source_free(f);
    return zx_void();
  }
  cairo_font_face_t *face = create(f->face, 0);
  if (raster.font_face_status(face) != CAIRO_STATUS_SUCCESS ||
      raster.font_face_set_user_data(face, &key, f, font_source_free) !=
          CAIRO_STATUS_SUCCESS) {
    raster.font_face_destroy(face);
    font_source_free(f);
    return zx_void();
  }
  return zx_userdata(r, &loaded_face_class, face, zx_void());
}

/* local() requires a real matching face. Never accept a substitution picked
 * by the system for a missing name. */
static ZxValue font_local(ZxRuntime *r, const char *name) {
  dom_raster_backend();
  static _Thread_local void *lib;
  if (!lib) {
    lib = dlopen("libfontconfig.so.1", RTLD_NOW | RTLD_LOCAL);
  }
  if (!lib) {
    zx_error("DOM local fonts require Fontconfig");
  }
#define FONT_SYMBOL(fn)                                                                \
  __typeof__(fn) *use_##fn = dlsym(lib, #fn);                                          \
  if (!use_##fn) {                                                                     \
    zx_error("Missing Fontconfig function " #fn);                                      \
  }
  FONT_SYMBOL(FcPatternCreate)
  FONT_SYMBOL(FcPatternDestroy)
  FONT_SYMBOL(FcPatternGetString)
  FONT_SYMBOL(FcObjectSetBuild)
  FONT_SYMBOL(FcObjectSetDestroy)
  FONT_SYMBOL(FcFontList)
  FONT_SYMBOL(FcFontSetDestroy)
#undef FONT_SYMBOL
  cairo_font_face_t *(*create)(FcPattern *) =
      dlsym(raster.library, "cairo_ft_font_face_create_for_pattern");
  if (!create) {
    zx_error("Missing Cairo Fontconfig integration");
  }
  FcPattern *pattern = use_FcPatternCreate();
  FcObjectSet *keys =
      use_FcObjectSetBuild(FC_FULLNAME, FC_POSTSCRIPT_NAME, FC_FILE, FC_INDEX, NULL);
  FcFontSet *fonts = use_FcFontList(NULL, pattern, keys);
  cairo_font_face_t *face = NULL;
  const char *fields[] = {FC_FULLNAME, FC_POSTSCRIPT_NAME};
  for (int i = 0; fonts && i < fonts->nfont && !face; i++) {
    for (int k = 0; k < 2 && !face; k++) {
      FcChar8 *value;
      for (int j = 0; use_FcPatternGetString(fonts->fonts[i], fields[k], j, &value) ==
                      FcResultMatch;
           j++) {
        if (!strcasecmp(name, (const char *)value)) {
          face = create(fonts->fonts[i]);
          break;
        }
      }
    }
  }
  if (fonts) {
    use_FcFontSetDestroy(fonts);
  }
  use_FcObjectSetDestroy(keys);
  use_FcPatternDestroy(pattern);
  if (!face) {
    return zx_void();
  }
  if (raster.font_face_status(face) != CAIRO_STATUS_SUCCESS) {
    raster.font_face_destroy(face);
    return zx_void();
  }
  return zx_userdata(r, &loaded_face_class, face, zx_void());
}
