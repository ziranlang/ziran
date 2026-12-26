#include "zx/runtime.h"
#include "text.h"
#include "zx/ui/internal.h"
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include <limits.h>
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

/* Fontconfig indexes WOFF directly, but Pango maps an SFNT. Read FreeType's
 * decoded stream in bounded chunks using the API available on older desktops. */
static int write_site_font(FILE *file, const CssResource *resource) {
  if (strcmp(resource->mime, "font/woff2") && strcmp(resource->mime, "font/woff")) {
    return fwrite(resource->bytes, 1, resource->length, file) == resource->length;
  }
  FT_Library library;
  if (resource->length > LONG_MAX || FT_Init_FreeType(&library)) {
    return 0;
  }
  FT_Face face = NULL;
  FT_ULong length = 0;
  int ok = !FT_New_Memory_Face(library, resource->bytes, (FT_Long)resource->length, 0,
                               &face) &&
           !FT_Load_Sfnt_Table(face, 0, 0, NULL, &length) && length &&
           length <= LONG_MAX;
  for (FT_ULong offset = 0; ok && offset < length;) {
    unsigned char bytes[16384];
    FT_ULong count = length - offset;
    if (count > sizeof bytes) {
      count = sizeof bytes;
    }
    ok = !FT_Load_Sfnt_Table(face, 0, (FT_Long)offset, bytes, &count) && count &&
         fwrite(bytes, 1, count, file) == count;
    offset += count;
  }
  if (face) {
    FT_Done_Face(face);
  }
  FT_Done_FreeType(library);
  return ok;
}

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
  if (!file || !write_site_font(file, resource) || fflush(file)) {
    if (file) {
      fclose(file);
    }
    zx_error("cannot load packaged font %s", resource->path);
  }
  char path[64];
  snprintf(path, sizeof path, "/proc/self/fd/%d", fileno(file));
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
