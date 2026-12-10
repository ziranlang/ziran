#include <errno.h>
#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int directory(const char *path) {
  if (!mkdir(path, 0755)) {
    return 1;
  }
  struct stat status;
  return errno == EEXIST && !stat(path, &status) && S_ISDIR(status.st_mode);
}

static uint32_t overlap(uint32_t start, uint32_t end, uint32_t pixel, uint32_t scale) {
  uint32_t left = start > pixel * scale ? start : pixel * scale;
  uint32_t right = end < (pixel + 1) * scale ? end : (pixel + 1) * scale;
  return right - left;
}

/* Average each source footprint in premultiplied alpha so transparent edges
 * retain their color when Android draws the launcher at its actual density. */
static void resize(const unsigned char *source, uint32_t width, unsigned char *target,
                   uint32_t size) {
  for (uint32_t y = 0; y < size; y++) {
    uint32_t top = y * width, bottom = (y + 1) * width;
    for (uint32_t x = 0; x < size; x++) {
      uint32_t left = x * width, right = (x + 1) * width;
      double color[3] = {0}, alpha = 0;
      for (uint32_t sy = top / size; sy < (bottom + size - 1) / size; sy++) {
        for (uint32_t sx = left / size; sx < (right + size - 1) / size; sx++) {
          const unsigned char *pixel = source + ((size_t)sy * width + sx) * 4;
          double weight =
              (double)overlap(top, bottom, sy, size) * overlap(left, right, sx, size);
          alpha += pixel[3] * weight;
          for (int c = 0; c < 3; c++) {
            color[c] += pixel[c] * pixel[3] * weight;
          }
        }
      }
      unsigned char *pixel = target + ((size_t)y * size + x) * 4;
      for (int c = 0; c < 3; c++) {
        pixel[c] = alpha ? (unsigned char)(color[c] / alpha + 0.5) : 0;
      }
      pixel[3] = (unsigned char)(alpha / ((double)width * width) + 0.5);
    }
  }
}

static int generate(const char *source, const char *output) {
  png_image image = {.version = PNG_IMAGE_VERSION};
  if (!png_image_begin_read_from_file(&image, source)) {
    fprintf(stderr, "ziran icons: %s\n", image.message);
    return 1;
  }
  if (!image.width || image.width != image.height || image.width > 8192) {
    fprintf(stderr, "ziran icons: expected a square PNG no larger than 8192 pixels\n");
    png_image_free(&image);
    return 1;
  }
  image.format = PNG_FORMAT_RGBA;
  unsigned char *pixels = malloc(PNG_IMAGE_SIZE(image));
  if (!pixels || !png_image_finish_read(&image, NULL, pixels, 0, NULL)) {
    fprintf(stderr, "ziran icons: cannot decode PNG: %s\n", image.message);
    free(pixels);
    png_image_free(&image);
    return 1;
  }
  uint32_t width = image.width;
  png_image_free(&image);

  static const struct {
    const char *name;
    uint32_t size;
  } densities[] = {
      {"mdpi", 48}, {"hdpi", 72}, {"xhdpi", 96}, {"xxhdpi", 144}, {"xxxhdpi", 192}};

  size_t capacity = strlen(output) + 64;
  char *path = malloc(capacity);
  unsigned char *scaled = malloc(192 * 192 * 4);
  int result = 1;
  if (!path || !scaled || !directory(output)) {
    fprintf(stderr, "ziran icons: cannot create output directory\n");
    goto done;
  }
  for (size_t i = 0; i < sizeof densities / sizeof *densities; i++) {
    snprintf(path, capacity, "%s/drawable-%s", output, densities[i].name);
    if (!directory(path)) {
      fprintf(stderr, "ziran icons: cannot create %s\n", path);
      goto done;
    }
    uint32_t size = densities[i].size;
    resize(pixels, width, scaled, size);
    snprintf(path, capacity, "%s/drawable-%s/icon.png", output, densities[i].name);
    png_image icon = {.version = PNG_IMAGE_VERSION,
                      .width = size,
                      .height = size,
                      .format = PNG_FORMAT_RGBA};
    if (!png_image_write_to_file(&icon, path, 0, scaled, 0, NULL)) {
      fprintf(stderr, "ziran icons: cannot write %s: %s\n", path, icon.message);
      png_image_free(&icon);
      goto done;
    }
    png_image_free(&icon);
  }
  result = 0;
done:
  free(pixels);
  free(scaled);
  free(path);
  return result;
}

int main(int argc, char **argv) {
  if (argc != 4 || strcmp(argv[2], "-o")) {
    fputs("usage: ziran icons SOURCE.png -o RESOURCE_DIRECTORY\n", stderr);
    return 1;
  }
  return generate(argv[1], argv[3]);
}
