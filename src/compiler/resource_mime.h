#ifndef ZIRAN_RESOURCE_MIME_H
#define ZIRAN_RESOURCE_MIME_H
#include <string.h>

/* Resolution and lowering must agree on which imports carry binary data. */
static inline const char *binary_resource_mime(const char *file) {
  const char *ext = strrchr(file, '.');
  if (!ext) {
    return NULL;
  }

  static const struct {
    const char *extension, *mime;
  } types[] = {{".png", "image/png"},  {".webp", "image/webp"}, {".avif", "image/avif"},
               {".opus", "audio/ogg"}, {".wav", "audio/wav"},   {".ttf", "font/ttf"},
               {".otf", "font/otf"}};

  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    if (!strcmp(ext, types[i].extension)) {
      return types[i].mime;
    }
  }
  if (strcmp(ext, ".bin")) {
    return NULL;
  }
  return ext - file >= 3 && !memcmp(ext - 3, ".zx", 3) ? "application/vnd.ziran.zx"
                                                       : "application/octet-stream";
}
#endif
