/* Time complete label draws, including glyph assembly and disposal. */
#define ZIRAN_RAYLIB_OFFSCREEN
#include <raylib.h>
#include <stdio.h>
#include <time.h>

static void measure(Font font, int angle, Color tint) {
  Image dst = GenImageColor(320, 160, BLACK);
  Vector2 pos = {20, 12};
  const char *text = "Frame time 16.67 ms / 60 FPS";
  for (int sample = 0; sample < 6; sample++) {
    clock_t start = clock();
    for (int i = 0; i < 1000; i++) {
      pos.x = 20 + i % 8;
#ifdef RAYLIB_REFERENCE
      Image label = ImageTextEx(font, text, 10, 1, tint);
      if (angle) {
        ImageDrawImageEx(&dst, label, pos, angle, 1, WHITE);
      } else {
        ImageDrawImage(&dst, label, (int)pos.x, (int)pos.y, WHITE);
      }
      UnloadImage(label);
#else
      ImageDrawTextPro(&dst, font, text, pos, (Vector2){0}, angle, 10, 1, tint);
#endif
    }
    double us = (clock() - start) * 1000.0 / CLOCKS_PER_SEC;
    unsigned hash = 0;
    for (int j = 0; j < dst.width * dst.height * 4; j++) {
      hash = hash * 31u + ((unsigned char *)dst.data)[j];
    }
    if (sample) {
      printf("%d %d %.3f %u\n", angle, tint.a, us, hash);
    }
  }
  UnloadImage(dst);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(320, 160, "Text benchmark");
  measure(GetFontDefault(), 0, WHITE);
  measure(GetFontDefault(), 0, (Color){180, 210, 90, 160});
  measure(GetFontDefault(), 30, WHITE);
  CloseWindow();
  return 0;
}
