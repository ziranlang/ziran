/* Xlib expects one native long per CARDINAL, including on LP64 hosts. */
#include <cairo.h>

#ifdef ZIRAN_UI
#define ZIRAN_MASCOT "src/platform/x11/capybara.png"
#endif

#ifdef ZIRAN_MASCOT
/* The standalone runner also works on machines with no Ziran installation. */
__asm__(".pushsection .rodata\n"
        "ziran_mascot:\n"
        ".incbin \"" ZIRAN_MASCOT "\"\n"
        "ziran_mascot_end:\n"
        ".popsection\n");
extern const unsigned char ziran_mascot[], ziran_mascot_end[];

static cairo_status_t read_mascot(void *context, unsigned char *data,
                                  unsigned int length) {
  const unsigned char **cursor = context;
  if ((uintptr_t)ziran_mascot_end - (uintptr_t)*cursor < length) {
    return CAIRO_STATUS_READ_ERROR;
  }
  memcpy(data, *cursor, length);
  *cursor += length;
  return CAIRO_STATUS_SUCCESS;
}
#endif

static void publish_icon(Display *display, Window window, cairo_surface_t *source) {
  const int sizes[] = {16, 32, 48, 64, 128};
  unsigned long pixels[16 * 16 + 32 * 32 + 48 * 48 + 64 * 64 + 128 * 128 + 10];
  int used = 0;
  int width = cairo_image_surface_get_width(source);
  int height = cairo_image_surface_get_height(source);
  for (size_t i = 0; i < G_N_ELEMENTS(sizes); i++) {
    int n = sizes[i];
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, n, n);
    cairo_t *cr = cairo_create(surface);
    double scale = (double)n / MAX(width, height);
    cairo_translate(cr, (n - width * scale) / 2, (n - height * scale) / 2);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, source, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
      cairo_surface_destroy(surface);
      return;
    }
    pixels[used++] = n;
    pixels[used++] = n;
    unsigned char *data = cairo_image_surface_get_data(surface);
    for (int y = 0; y < n; y++) {
      uint32_t *row = (uint32_t *)(data + y * cairo_image_surface_get_stride(surface));
      for (int x = 0; x < n; x++) {
        uint32_t pixel = row[x], alpha = pixel >> 24;
        /* EWMH uses straight alpha, Cairo uses premultiplied channels. */
        if (alpha && alpha != 255) {
          uint32_t rgb = 0;
          for (int shift = 0; shift <= 16; shift += 8) {
            rgb |= ((((pixel >> shift) & 255) * 255 + alpha / 2) / alpha) << shift;
          }
          pixel = (alpha << 24) | rgb;
        }
        pixels[used++] = pixel;
      }
    }
    cairo_surface_destroy(surface);
  }
  XChangeProperty(display, window, XInternAtom(display, "_NET_WM_ICON", False),
                  XA_CARDINAL, 32, PropModeReplace, (unsigned char *)pixels, used);
}

static void window_identity(Display *display, Window window,
                            const char *explicit_class) {
  char *exe = g_file_read_link("/proc/self/exe", NULL);
  char *dir = g_path_get_dirname(exe ? exe : "/");
  char *base = g_path_get_basename(exe ? exe : "ziran");
  const char *id = explicit_class;
  if (!id || !*id) {
    id = getenv("ZIRAN_DESKTOP_ID");
  }
  if (!id || !*id) {
    id = getenv("ZIRAN_INSTALLED_APP");
  }
  char *package = NULL;
  if ((!id || !*id) && !strcmp(base, "ziran-ui")) {
    char *file = g_build_filename(dir, "ziran-app-id", NULL);
    if (g_file_get_contents(file, &package, NULL, NULL)) {
      id = g_strstrip(package);
    }
    g_free(file);
  }
  if (!id || !*id) {
    id = base;
  }
  XClassHint hint = {(char *)id, (char *)id};
  XSetClassHint(display, window, &hint);
  XChangeProperty(display, window, XInternAtom(display, "_GTK_APPLICATION_ID", False),
                  XInternAtom(display, "UTF8_STRING", False), 8, PropModeReplace,
                  (const unsigned char *)id, strlen(id));
  char *name = g_strconcat(strrchr(id, '/') ? strrchr(id, '/') + 1 : id, ".png", NULL);
  const char *override = getenv("ZIRAN_DESKTOP_ICON");
  char *paths[] = {
      g_strdup(override && g_path_is_absolute(override) ? override : ""),
      g_build_filename(dir, "ziran-icon.png", NULL),
      g_build_filename(dir, "assets", "icon.png", NULL),
      g_build_filename(g_get_user_data_dir(), "icons/hicolor/512x512/apps", name, NULL),
      g_build_filename(g_get_user_data_dir(), "icons/hicolor/256x256/apps", name, NULL),
      g_build_filename(g_get_user_data_dir(), "icons/hicolor/512x512/apps",
                       "org.ziran_lang.capybara.png", NULL)};
  gboolean found = FALSE;
  for (size_t i = 0; i < G_N_ELEMENTS(paths); i++) {
    if (!found && g_file_test(paths[i], G_FILE_TEST_IS_REGULAR)) {
      cairo_surface_t *icon = cairo_image_surface_create_from_png(paths[i]);
      if (cairo_surface_status(icon) == CAIRO_STATUS_SUCCESS) {
        publish_icon(display, window, icon);
        found = TRUE;
      }
      cairo_surface_destroy(icon);
    }
    g_free(paths[i]);
  }
#ifdef ZIRAN_MASCOT
  if (!found) {
    const unsigned char *cursor = ziran_mascot;
    cairo_surface_t *icon = cairo_image_surface_create_from_png_stream(read_mascot, &cursor);
    if (cairo_surface_status(icon) == CAIRO_STATUS_SUCCESS) {
      publish_icon(display, window, icon);
    }
    cairo_surface_destroy(icon);
  }
#endif
  g_free(name);
  g_free(package);
  g_free(base);
  g_free(dir);
  g_free(exe);
}
