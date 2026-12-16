/* Independent observations for two incomplete definitions in raylib 6.2.
 * These do not contribute to the direct API comparison score. */
#define ZIRAN_RAYLIB_OFFSCREEN
#include <raylib.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int messages;

static void diagnostic(int level, const char *format, va_list args) {
  char text[96];
  vsnprintf(text, sizeof(text), format, args);
  if (level == LOG_INFO &&
      !strcmp(text, "UnloadVrStereoConfig not implemented in rcore.c")) {
    messages++;
  } else {
    abort();
  }
}

static void text_case(const char *name, Vector2 pos, Vector2 origin, int angle,
                      Vector2 corner) {
  Image image = GenImageColor(48, 36, BLACK);
  Font font = GetFontDefault();
  Color tint = {180, 210, 90, 160};
#ifdef RAYLIB_REFERENCE
  // The corners are computed independently for each right-angle rotation.
  Image label = ImageTextEx(font, "ZX", 10, 2, tint);
  ImageDrawImageEx(&image, label, corner, angle, 1, WHITE);
  UnloadImage(label);
#else
  ImageDrawTextPro(&image, font, "ZX", pos, origin, angle, 10, 2, tint);
#endif
  int count = 0;
  unsigned hash = 0;
  for (int y = 0; y < image.height; y++) {
    for (int x = 0; x < image.width; x++) {
      Color pixel = GetImageColor(image, x, y);
      if (pixel.r || pixel.g || pixel.b) {
        count++;
      }
      hash = hash * 31u + pixel.r * 256u + pixel.g;
      hash = hash * 31u + pixel.b * 256u + pixel.a;
    }
  }
  if (!count) {
    abort();
  }
  printf("%s %d %u\n", name, count, hash);
  UnloadImage(image);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(48, 36, "Text and stereo");
  text_case("straight", (Vector2){18, 12}, (Vector2){3, 2}, 0, (Vector2){15, 10});
  text_case("quarter", (Vector2){18, 12}, (Vector2){3, 2}, 90, (Vector2){20, 9});
  text_case("clipped", (Vector2){-2, 8}, (Vector2){4, 3}, -90, (Vector2){-5, 12});
  VrDeviceInfo device = {
      2160, 1200, .133f, .074f, .041f, .064f, .065f, {1, .22f, .24f, 0}, {1, 0, 1, 0}};
  VrStereoConfig config = LoadVrStereoConfig(device);
  SetTraceLogCallback(diagnostic);
  UnloadVrStereoConfig(config);
  if (messages) {
    abort();
  }
  SetTraceLogLevel(LOG_INFO);
  BeginVrStereoMode(config);
  UnloadVrStereoConfig(config);
  EndVrStereoMode();
  if (messages != 1) {
    abort();
  }
  printf("stereo %d %d\n", messages, (int)(config.leftLensCenter[0] * 1000));
  SetTraceLogLevel(LOG_NONE);
  SetTraceLogCallback(NULL);
  CloseWindow();
  return 0;
}
