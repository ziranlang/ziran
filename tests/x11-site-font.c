/* Compile this probe with -ffunction-sections -Wl,--gc-sections and the X11 flags. */
#include "../src/platform/x11/runner.c"
#include <assert.h>

int main(void) {
  const char *paths[] = {"tests/windows/fonts/regular.woff",
                         "tests/windows/fonts/regular.woff2",
                         "site/assets/manrope.woff2"};
  FT_Library library;
  assert(!FT_Init_FreeType(&library));
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) {
    FILE *source = fopen(paths[i], "rb"), *decoded = tmpfile();
    assert(source && decoded);
    assert(!fseek(source, 0, SEEK_END));
    long length = ftell(source);
    assert(length > 0);
    rewind(source);
    unsigned char *bytes = malloc(length);
    assert(bytes && fread(bytes, 1, length, source) == (size_t)length);
    fclose(source);
    CssResource resource = {paths[i], i ? "font/woff2" : "font/woff", bytes,
                            (size_t)length, 0};
    assert(write_site_font(decoded, &resource));
    assert(!fflush(decoded));
    rewind(decoded);
    unsigned char header[4];
    assert(fread(header, 1, 4, decoded) == 4 && !memcmp(header, "\0\1\0\0", 4));
    char path[64];
    snprintf(path, sizeof path, "/proc/self/fd/%d", fileno(decoded));
    FT_Face face;
    assert(!FT_New_Face(library, path, 0, &face) && face->num_glyphs > 0);
    FT_Done_Face(face);
    resource.length = 4;
    assert(!write_site_font(decoded, &resource));
    free(bytes);
    fclose(decoded);
  }
  FT_Done_FreeType(library);
  puts("PASS WOFF and WOFF2 decoding, reload and truncated font rejection");
}
