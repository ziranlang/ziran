#include "zx/runtime.h"
#include "text.h"
#include "zx/ui/internal.h"
#include <fontconfig/fontconfig.h>
#include <hb-ft.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Keep the bundled fonts private to this application. Fontconfig and
 * FreeType reopen the files lazily, so retain their anonymous descriptors
 * until the platform has released its text layouts. */
typedef struct SiteFont {
  struct SiteFont *next;
  FILE *file;
  const unsigned char *bytes;
  char family[BUNDLE_FONTNAME];
} SiteFont;

static void site_font(const char *family, const CssResource *resource) {
  static FcConfig *previous;
  static SiteFont *fonts;
  x11_text_web_fonts(resource != NULL);
  if (!resource) {
    if (previous) {
      FcConfigSetCurrent(previous);
      FcConfigDestroy(previous);
      previous = NULL;
      pango_font_map_changed(pango_cairo_font_map_get_default());
    }
    while (fonts) {
      SiteFont *next = fonts->next;
      fclose(fonts->file);
      free(fonts);
      fonts = next;
    }
    return;
  }
  for (SiteFont *font = fonts; font; font = font->next) {
    if (font->bytes == resource->bytes && !strcmp(font->family, family)) {
      return;
    }
  }
  if (!previous) {
    previous = FcConfigReference(FcConfigGetCurrent());
    FcConfig *config = FcInitLoadConfigAndFonts();
    if (!config || !FcConfigSetCurrent(config)) {
      zx_error("cannot initialize website font configuration");
    }
    FcConfigDestroy(config);
  }
  FILE *file = tmpfile();
  if (!file || fwrite(resource->bytes, 1, resource->length, file) != resource->length ||
      fflush(file)) {
    zx_error("cannot load packaged font %s", resource->path);
  }
  char path[64];
  snprintf(path, sizeof path, "/proc/self/fd/%d", fileno(file));
  if (!strcmp(resource->mime, "font/woff2") || !strcmp(resource->mime, "font/woff")) {
    /* Fontconfig can index WOFF directly but Pango maps the font as SFNT.
     * Ask FreeType for the unpacked tables through HarfBuzz. */
    hb_face_t *face = hb_ft_face_create_from_file_or_fail(path, 0);
    if (!face) {
      zx_error("cannot open packaged font %s", resource->path);
    }
    hb_blob_t *blob = hb_face_reference_blob(face);
    unsigned length = 0;
    const char *data = hb_blob_get_data(blob, &length);
    FILE *decoded = tmpfile();
    if (!length || !decoded || fwrite(data, 1, length, decoded) != length ||
        fflush(decoded)) {
      zx_error("cannot unpack packaged font %s", resource->path);
    }
    hb_blob_destroy(blob);
    hb_face_destroy(face);
    fclose(file);
    file = decoded;
    snprintf(path, sizeof path, "/proc/self/fd/%d", fileno(file));
  }
  FcConfig *config = FcConfigGetCurrent();
  FcFontSet *set = FcConfigGetFonts(config, FcSetApplication);
  int start = set ? set->nfont : 0;
  if (!FcConfigAppFontAddFile(config, (const FcChar8 *)path)) {
    zx_error("cannot decode packaged font %s", resource->path);
  }
  /* A CSS family can differ from the name in the font's name table. */
  set = FcConfigGetFonts(config, FcSetApplication);
  for (int i = start; set && i < set->nfont; i++) {
    FcPatternDel(set->fonts[i], FC_FAMILY);
    FcPatternAddString(set->fonts[i], FC_FAMILY, (const FcChar8 *)family);
  }
  SiteFont *font = malloc(sizeof *font);
  if (!font) {
    zx_error("cannot retain website font");
  }
  *font = (SiteFont){.next = fonts, .file = file, .bytes = resource->bytes};
  snprintf(font->family, sizeof font->family, "%s", family);
  fonts = font;
  pango_font_map_changed(pango_cairo_font_map_get_default());
}

void zx_data_prepare(ZxRuntime *);
void x11_images_prepare(void);
void x11_svg_prepare(void);
void x11_scene3d_prepare(void);
void x11_avif_prepare(void);

void zx_view_prepare(ZxRuntime *runtime) {
  zx_ui_prepare(runtime);
  zx_data_prepare(runtime);
  zx_ui_font_face = site_font;
  x11_images_prepare();
  x11_svg_prepare();
  x11_scene3d_prepare();
  x11_avif_prepare();
}
