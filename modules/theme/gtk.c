#include "../host/services.h"
#include <gtk/gtk.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct {
  GtkWidget *window, *button, *entry;
  GSettings *interface;
  gboolean override, saved_dark;
} Appearance;

static void quote(GString *out, const char *text) {
  g_string_append_c(out, '"');
  for (const unsigned char *p = (const unsigned char *)text; *p; p++) {
    if (*p == '"' || *p == '\\') {
      g_string_append_c(out, '\\');
      g_string_append_c(out, *p);
    } else if (*p < 32) {
      g_string_append_printf(out, "\\u%04x", *p);
    } else {
      g_string_append_c(out, *p);
    }
  }
  g_string_append_c(out, '"');
}

static GdkRGBA background(GtkWidget *widget, GtkStateFlags flags, GdkRGBA base) {
  GtkStyleContext *context = gtk_widget_get_style_context(widget);
  gtk_style_context_save(context);
  gtk_style_context_set_state(context, flags);
  cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
  cairo_t *cr = cairo_create(surface);
  gdk_cairo_set_source_rgba(cr, &base);
  cairo_paint(cr);
  gtk_render_background(context, cr, 0, 0, 8, 8);
  cairo_surface_flush(surface);
  uint32_t pixel = ((uint32_t *)cairo_image_surface_get_data(
      surface))[4 * cairo_image_surface_get_stride(surface) / 4 + 4];
  GdkRGBA result = {((pixel >> 16) & 255) / 255.0, ((pixel >> 8) & 255) / 255.0,
                    (pixel & 255) / 255.0, 1};
  cairo_destroy(cr);
  cairo_surface_destroy(surface);
  gtk_style_context_restore(context);
  return result;
}

static GdkRGBA named(GtkWidget *widget, const char *name, GdkRGBA computed) {
  GdkRGBA value;
  if (gtk_style_context_lookup_color(gtk_widget_get_style_context(widget), name,
                                     &value)) {
    return value;
  }
  return computed;
}

static GdkRGBA foreground(GtkWidget *widget, GtkStateFlags flags) {
  GdkRGBA value;
  gtk_style_context_get_color(gtk_widget_get_style_context(widget), flags, &value);
  return value;
}

static void color(GString *out, const char *name, GdkRGBA value, GdkRGBA base,
                  int comma) {
  double a = CLAMP(value.alpha, 0, 1);
  int r = (int)round(255 * CLAMP(value.red * a + base.red * (1 - a), 0, 1));
  int g = (int)round(255 * CLAMP(value.green * a + base.green * (1 - a), 0, 1));
  int b = (int)round(255 * CLAMP(value.blue * a + base.blue * (1 - a), 0, 1));
  g_string_append_printf(out, "%s\"%s\":\"#%02x%02x%02x\"", comma ? "," : "", name, r,
                         g, b);
}

static ZxValue read_theme(ZxRuntime *r, Appearance *a) {
  if (!a->window) {
    gtk_disable_setlocale();
    if (!gtk_init_check(NULL, NULL)) {
      return zx_utf8(r, "{\"state\":\"error\",\"error\":\"unavailable\"}");
    }
    a->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    a->button = gtk_button_new();
    a->entry = gtk_entry_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(a->window), box);
    gtk_container_add(GTK_CONTAINER(box), a->button);
    gtk_container_add(GTK_CONTAINER(box), a->entry);
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema = source ? g_settings_schema_source_lookup(
                                           source, "org.gnome.desktop.interface", TRUE)
                                     : NULL;
    if (schema) {
      if (g_settings_schema_has_key(schema, "color-scheme")) {
        a->interface = g_settings_new_full(schema, NULL, NULL);
      }
      g_settings_schema_unref(schema);
    }
  }
  for (int i = 0; i < 32 && g_main_context_pending(NULL); i++) {
    g_main_context_iteration(NULL, FALSE);
  }
  GtkSettings *settings = gtk_settings_get_default();
  // GTK_THEME is the user's explicit toolkit override. Otherwise honor GNOME's
  // appearance preference, including on desktops that also publish XSettings.
  if (a->interface && !g_getenv("GTK_THEME")) {
    char *scheme = g_settings_get_string(a->interface, "color-scheme");
    gboolean prefer = FALSE;
    g_object_get(settings, "gtk-application-prefer-dark-theme", &prefer, NULL);
    gboolean explicit_scheme =
        !strcmp(scheme, "prefer-dark") || !strcmp(scheme, "prefer-light");
    if (explicit_scheme) {
      if (!a->override) {
        a->saved_dark = prefer;
        a->override = TRUE;
      }
      gboolean wanted = !strcmp(scheme, "prefer-dark");
      if (prefer != wanted) {
        g_object_set(settings, "gtk-application-prefer-dark-theme", wanted, NULL);
      }
    } else if (a->override) {
      g_object_set(settings, "gtk-application-prefer-dark-theme", a->saved_dark, NULL);
      a->override = FALSE;
    }
    g_free(scheme);
  }
  char *name = NULL, *font = NULL;
  gboolean animations = TRUE;
  g_object_get(settings, "gtk-theme-name", &name, "gtk-font-name", &font,
               "gtk-enable-animations", &animations, NULL);
  if (!name || !font) {
    g_free(name);
    g_free(font);
    return zx_utf8(r, "{\"state\":\"error\",\"error\":\"unavailable\"}");
  }
  GdkRGBA clear = {0, 0, 0, 0};
  GdkRGBA window = named(a->window, "theme_bg_color",
                         background(a->window, GTK_STATE_FLAG_NORMAL, clear));
  GdkRGBA text =
      named(a->window, "theme_fg_color", foreground(a->window, GTK_STATE_FLAG_NORMAL));
  GdkRGBA surface = background(a->button, GTK_STATE_FLAG_NORMAL, window);
  GdkRGBA field = named(a->entry, "theme_base_color",
                        background(a->entry, GTK_STATE_FLAG_NORMAL, window));
  GdkRGBA selected = named(a->entry, "theme_selected_bg_color",
                           background(a->entry, GTK_STATE_FLAG_SELECTED, field));
  GdkRGBA selected_text = named(a->entry, "theme_selected_fg_color",
                                foreground(a->entry, GTK_STATE_FLAG_SELECTED));
  GdkRGBA border;
  gtk_style_context_get_border_color(gtk_widget_get_style_context(a->entry),
                                     GTK_STATE_FLAG_NORMAL, &border);
  border = named(a->entry, "borders", border);
  PangoFontDescription *description = pango_font_description_from_string(font);
  double size = pango_font_description_get_size(description) / (double)PANGO_SCALE;
  if (!pango_font_description_get_size_is_absolute(description)) {
    double dpi = gdk_screen_get_resolution(gtk_widget_get_screen(a->window));
    if (dpi <= 0) {
      dpi = 96;
    }
    size *= dpi / 72;
  }
  const char *family = pango_font_description_get_family(description);
  if (!family || size < 1 || size > 255) {
    pango_font_description_free(description);
    g_free(name);
    g_free(font);
    return zx_utf8(r, "{\"state\":\"error\",\"error\":\"unavailable\"}");
  }
  gboolean dark = (window.red * .2126 + window.green * .7152 + window.blue * .0722) <
                  (text.red * .2126 + text.green * .7152 + text.blue * .0722);
  char *lower = g_ascii_strdown(name, -1);
  gboolean contrast = strstr(lower, "highcontrast") || strstr(lower, "high-contrast");
  g_free(lower);
  GString *out =
      g_string_new("{\"state\":\"ready\",\"theme\":{\"source\":\"gtk\",\"name\":");
  quote(out, name);
  g_string_append_printf(
      out, ",\"mode\":\"%s\",\"highContrast\":%s,\"reducedMotion\":%s,\"fontFamily\":",
      dark ? "dark" : "light", contrast ? "true" : "false",
      animations ? "false" : "true");
  char number[G_ASCII_DTOSTR_BUF_SIZE];
  g_ascii_dtostr(number, sizeof number, size);
  quote(out, family);
  g_string_append_printf(out, ",\"fontSize\":%s,\"fontWeight\":%d,\"colors\":{", number,
                         pango_font_description_get_weight(description));
  color(out, "window", window, window, 0);
  color(out, "text", text, window, 1);
  color(out, "surface", surface, window, 1);
  color(out, "surfaceText", foreground(a->button, GTK_STATE_FLAG_NORMAL), surface, 1);
  color(out, "field", field, window, 1);
  color(
      out, "fieldText",
      named(a->entry, "theme_text_color", foreground(a->entry, GTK_STATE_FLAG_NORMAL)),
      field, 1);
  color(out, "border", border, window, 1);
  color(out, "accent", selected, window, 1);
  color(out, "accentText", selected_text, selected, 1);
  color(out, "selection", selected, window, 1);
  color(out, "selectionText", selected_text, selected, 1);
  color(out, "disabledText", foreground(a->button, GTK_STATE_FLAG_INSENSITIVE), window,
        1);
  g_string_append(out, "}}}");
  ZxValue value = zx_utf8(r, out->str);
  g_string_free(out, TRUE);
  pango_font_description_free(description);
  g_free(name);
  g_free(font);
  return value;
}

static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  char *text = zx_to_utf8(r, request);
  gboolean valid = text && !strcmp(text, "{\"op\":\"read\"}");
  g_free(text);
  return valid ? read_theme(r, state)
               : zx_utf8(r, "{\"state\":\"error\",\"error\":\"protocol\"}");
}

static void dispose(void *state) {
  Appearance *a = state;
  if (a->window) {
    gtk_widget_destroy(a->window);
  }
  g_clear_object(&a->interface);
  g_free(a);
}

void zx_theme_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_service(r, "theme", call, g_new0(Appearance, 1), dispose);
}
