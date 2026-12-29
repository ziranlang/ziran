/* The POSIX DOM host uses Cairo's image surfaces. Load the drawing library
 * only on first use so that the headless runner has no graphical link-time
 * dependency and never needs a window or display connection. */
#include <cairo/cairo.h>
#include <dlfcn.h>

// clang-format off
#define DOM_CAIRO(X) \
  X(image_surface_create) X(image_surface_get_data) X(image_surface_get_stride) \
  X(surface_status) X(surface_destroy) X(surface_flush) X(surface_mark_dirty) \
  X(surface_write_to_png_stream) X(create) X(destroy) X(status) X(save) \
  X(restore) X(get_scaled_font) X(get_matrix) X(set_matrix) X(transform) X(translate) X(scale) \
  X(rotate) X(identity_matrix) X(set_operator) X(set_source_rgba) \
  X(set_source_surface) X(get_source) X(pattern_set_filter) X(pattern_set_extend) X(paint) \
  X(pattern_create_linear) X(pattern_create_radial) X(pattern_add_color_stop_rgba) \
  X(pattern_destroy) X(set_source) X(clip_extents) X(mask_surface) \
  X(get_line_cap) X(get_line_join) X(get_fill_rule) \
  X(paint_with_alpha) X(new_path) X(append_path) X(copy_path) X(path_destroy) \
  X(copy_path_flat) X(path_extents) X(stroke_extents) X(set_tolerance) \
  X(move_to) X(line_to) X(curve_to) X(has_current_point) X(get_current_point) X(close_path) \
  X(rectangle) X(arc) X(arc_negative) X(in_fill) X(in_stroke) X(device_to_user) \
  X(set_fill_rule) X(clip) X(clip_preserve) X(fill_preserve) X(stroke_preserve) \
  X(set_line_width) X(set_line_cap) X(set_line_join) X(set_miter_limit) \
  X(font_face_destroy) X(font_face_status) X(font_face_set_user_data) X(set_font_face) \
  X(font_options_create) X(font_options_destroy) X(font_options_set_hint_metrics) \
  X(set_font_options) X(set_dash) X(select_font_face) X(set_font_size) X(font_extents) X(text_extents) X(text_path)
// clang-format on

static struct {
  void *library;
#define DOM_CAIRO_SYMBOL(name) __typeof__(cairo_##name) *name;
  DOM_CAIRO(DOM_CAIRO_SYMBOL)
#undef DOM_CAIRO_SYMBOL
} raster;

static void dom_raster_backend(void) {
  if (raster.library) {
    return;
  }
  void *library = dlopen("libcairo.so.2", RTLD_NOW | RTLD_LOCAL);
  if (!library) {
    zx_error("DOM text and canvas rendering require Cairo: %s", dlerror());
  }
#define DOM_CAIRO_LOAD(name)                                                           \
  raster.name = dlsym(library, "cairo_" #name);                                        \
  if (!raster.name) {                                                                  \
    zx_error("missing Cairo operation: " #name);                                       \
  }
  DOM_CAIRO(DOM_CAIRO_LOAD)
#undef DOM_CAIRO_LOAD
  raster.library = library;
}

#undef DOM_CAIRO
