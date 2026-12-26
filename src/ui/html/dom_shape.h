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
