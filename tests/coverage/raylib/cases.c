#define ZIRAN_RAYLIB_OFFSCREEN
#include <stdarg.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "releases.h"
#ifdef RAYLIB_REFERENCE
#include <rlgl.h>
#endif

static void header_font(Font font);
static void header_glyphs(const int *digests);
static void header_directory(FilePathList files);

static int scaled(float n) {
  return (int)round(n * 1000);
}

static void vector(const char *name, Vector2 p) {
  printf("%s %d %d\n", name, scaled(p.x), scaled(p.y));
}

static void color(const char *name, Color c) {
  printf("%s %d %d %d %d\n", name, c.r, c.g, c.b, c.a);
}

static void geometry(void) {
  Vector2 a = {0, 0}, b = {6, 0}, c = {0, 6}, d = {6, 6}, p = {2, 1}, hit = {0};
  Vector2 polygon[] = {a, b, d, c};
  Rectangle r = {1, 1, 5, 4}, s = {3, 3, 6, 4}, t = {6, 1, 5, 4};
  Camera2D camera = {{30, 40}, {2, 3}, 32, 1.5f};
  vector("GetWorldToScreen2D", GetWorldToScreen2D(p, camera));
  vector("GetScreenToWorld2D", GetScreenToWorld2D(d, camera));
  printf("CheckCollisionRecs %d %d\n", CheckCollisionRecs(r, s),
         CheckCollisionRecs(r, t));
  Rectangle intersection = GetCollisionRec(r, s);
  printf("GetCollisionRec %d %d %d %d\n", (int)intersection.x, (int)intersection.y,
         (int)intersection.width, (int)intersection.height);
  printf("CheckCollisionPointRec %d %d\n", CheckCollisionPointRec(p, r),
         CheckCollisionPointRec(d, r));
  printf("CheckCollisionCircles %d %d\n", CheckCollisionCircles(a, 3, b, 3),
         CheckCollisionCircles(a, 2, b, 3));
  printf("CheckCollisionCircleRec %d %d\n", CheckCollisionCircleRec(a, 2, r),
         CheckCollisionCircleRec(a, 1, r));
  printf("CheckCollisionCircleLine %d %d\n", CheckCollisionCircleLine(p, 2, a, b),
         CheckCollisionCircleLine(d, 1, a, b));
  printf("CheckCollisionPointCircle %d %d\n", CheckCollisionPointCircle(b, a, 6),
         CheckCollisionPointCircle(d, a, 6));
  printf("CheckCollisionPointTriangle %d %d\n", CheckCollisionPointTriangle(p, a, b, c),
         CheckCollisionPointTriangle(d, a, b, c));
  printf("CheckCollisionPointPoly %d %d\n", CheckCollisionPointPoly(p, polygon, 4),
         CheckCollisionPointPoly((Vector2){-1, 2}, polygon, 4));
  printf("CheckCollisionPointLine %d %d %d %d\n", CheckCollisionPointLine(p, a, b, 2),
         CheckCollisionPointLine(p, b, a, 1), CheckCollisionPointLine(p, c, a, 3),
         CheckCollisionPointLine(d, a, p, 10));
  int cross = CheckCollisionLines(a, d, b, c, &hit);
  printf("CheckCollisionLines %d %d %d %d\n", cross, (int)hit.x, (int)hit.y,
         CheckCollisionLines(a, b, c, d, NULL));
  BoundingBox box = {{0, 1, 2}, {3, 4, 5}}, other = {{3, 2, 4}, {6, 7, 8}};
  printf("CheckCollisionBoxes %d %d\n", CheckCollisionBoxes(box, other),
         CheckCollisionBoxes(box, (BoundingBox){{9, 9, 9}, {10, 10, 10}}));
  printf("CheckCollisionBoxSphere %d %d\n", CheckCollisionBoxSphere(box, other.min, 1),
         CheckCollisionBoxSphere(box, other.max, 1));
  printf("CheckCollisionSpheres %d %d\n", CheckCollisionSpheres(box.min, 3, box.max, 3),
         CheckCollisionSpheres(box.min, 1, box.max, 1));
  vector("GetSplinePointLinear", GetSplinePointLinear(p, b, 0.25f));
  vector("GetSplinePointBezierQuadratic",
         GetSplinePointBezierQuadratic(p, b, c, 0.25f));
  vector("GetSplinePointBezierCubic", GetSplinePointBezierCubic(p, b, c, d, 0.25f));
  vector("GetSplinePointBasis", GetSplinePointBasis(p, b, c, d, 0.25f));
  vector("GetSplinePointCatmullRom", GetSplinePointCatmullRom(p, b, c, d, 0.25f));
}

static void colors(void) {
  Color a = {21, 124, 200, 240}, b = {250, 51, 3, 80};
  printf("ColorIsEqual %d %d\n", ColorIsEqual(a, b), ColorIsEqual(b, b));
  printf("ColorToInt %d\n", ColorToInt(a));
  color("GetColor", GetColor(0x9a88bc17u));
  color("Fade", Fade(a, 0.4f));
  color("ColorAlpha", ColorAlpha(a, 1.5f));
  color("ColorTint", ColorTint(a, b));
  color("ColorBrightness", ColorBrightness(a, -0.25f));
  color("ColorContrast", ColorContrast(a, 0.3f));
  color("ColorLerp", ColorLerp(a, b, 0.4f));
  color("ColorAlphaBlend", ColorAlphaBlend(a, b, SKYBLUE));
  Vector4 v = ColorNormalize(a);
  printf("ColorNormalize %d %d %d %d\n", scaled(v.x), scaled(v.y), scaled(v.z),
         scaled(v.w));
  color("ColorFromNormalized", ColorFromNormalized((Vector4){0.7f, 0.3f, 0.1f, 1}));
  Vector3 hsv = ColorToHSV(a);
  printf("ColorToHSV %d %d %d\n", scaled(hsv.x), scaled(hsv.y), scaled(hsv.z));
  color("ColorFromHSV", ColorFromHSV(210, 0.75f, 0.9f));
}

static void image(const char *name, Image im) {
  const unsigned char *data = im.data;
  int sum = 1;
  for (int i = 0; i < GetPixelDataSize(im.width, im.height, im.format); i++) {
    sum = (sum * 257 + data[i]) % 1000003;
  }
  printf("%s %d %d %d %d\n", name, im.width, im.height, im.format, sum);
}

static void font_atlas_cases(void) {
  unsigned char alpha[] = {0,   32,  64,  96,  128, 160, 192, 224,
                           255, 220, 180, 140, 100, 60,  20,  0};
  GlyphInfo glyphs[4] = {0};
  for (int i = 0; i < 4; i++) {
    glyphs[i].value = 65 + i;
    glyphs[i].advanceX = 5 - i;
    glyphs[i].image =
        (Image){alpha, 4 - i, 4 - i, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE};
  }
  printf("GenImageFontAtlas");
  for (int method = 0; method < 2; method++) {
    Rectangle *rects = NULL;
    Image atlas = GenImageFontAtlas(glyphs, &rects, 4, 5, 1, method);
    int sum = 0;
    if (rects && atlas.data) {
      for (int i = 0; i < atlas.width * atlas.height * 2; i++) {
        sum = (sum * 31 + ((unsigned char *)atlas.data)[i]) % 1000003;
      }
      printf(" %d %d %d %d %d %d %d", atlas.width, atlas.height, atlas.format,
             (int)rects[1].x, (int)rects[2].y, (int)rects[3].x, sum);
    }
    MemFree(rects);
    UnloadImage(atlas);
  }
  printf("\n");
  Image sheet = GenImageColor(9, 6, MAGENTA);
  ImageDrawRectangle(&sheet, 1, 1, 2, 4, RED);
  ImageDrawRectangle(&sheet, 4, 1, 4, 4, WHITE);
  Font font = LoadFontFromImage(sheet, MAGENTA, 65);
  bool ok = ExportFontAsCode(font, "tiny_type.h");
  char *text = LoadFileText("tiny_type.h");
  printf("ExportFontAsCode %d %d %d %d %d %d\n", ok,
         text &&
             strstr(text, "fontData_TinyType[COMPRESSED_DATA_SIZE_FONT_TINYTYPE]") !=
                 NULL,
         text && strstr(text, "fontRecs_TinyType[2]") != NULL,
         text && strstr(text, "fontGlyphs_TinyType[2]") != NULL,
         text && strstr(text, "LoadFont_TinyType(void)") != NULL,
         text && strstr(text, "font.baseSize = 4;") != NULL);
  UnloadFileText(text);
  FileRemove("tiny_type.h");
  watch(font.glyphs);
  watch(font.recs);
  watch(font.glyphs[0].image.data);
  watch(font.glyphs[1].image.data);
  UnloadFont(font);
  printf("UnloadFont %d\n", release_mask());
  watch(sheet.data);
  UnloadImage(sheet);
  printf("UnloadImage %d\n", release_mask());
}

/* A small SFNT with a space and a triangular outline. Build the big-endian
 * tables here to keep the fixture independent of installed fonts. */
static void font_word(unsigned char *p, int value) {
  p[0] = (value >> 8) & 255;
  p[1] = value & 255;
}

static void font_table(unsigned char *p, const char *name, int offset, int size) {
  memcpy(p, name, 4);
  font_word(p + 10, offset);
  font_word(p + 14, size);
}

static void font_outline_cases(void) {
  unsigned char data[352] = {0};
  font_word(data, 1);
  font_word(data + 4, 7);
  font_table(data + 12, "head", 124, 54);
  font_table(data + 28, "hhea", 180, 36);
  font_table(data + 44, "hmtx", 216, 12);
  font_table(data + 60, "maxp", 228, 6);
  font_table(data + 76, "loca", 236, 8);
  font_table(data + 92, "glyf", 244, 26);
  font_table(data + 108, "cmap", 272, 52);
  font_word(data + 142, 1000);
  font_word(data + 184, 800);
  font_word(data + 186, -200);
  font_word(data + 214, 3);
  font_word(data + 216, 500);
  font_word(data + 220, 300);
  font_word(data + 224, 700);
  font_word(data + 232, 3);
  font_word(data + 242, 13);
  unsigned char *g = data + 244;
  font_word(g, 1);
  font_word(g + 2, 50);
  font_word(g + 6, 650);
  font_word(g + 8, 700);
  font_word(g + 10, 2);
  g[14] = 51;
  g[15] = 1;
  g[16] = 1;
  g[17] = 50;
  font_word(g + 18, 300);
  font_word(g + 20, 300);
  font_word(g + 22, 700);
  font_word(g + 24, -700);
  /* The closing edge returns to the baseline. */
  unsigned char *map = data + 272;
  font_word(map + 2, 1);
  font_word(map + 4, 3);
  font_word(map + 6, 10);
  font_word(map + 10, 12);
  font_word(map + 12, 12);
  font_word(map + 18, 40);
  font_word(map + 26, 2);
  font_word(map + 30, 32);
  font_word(map + 34, 32);
  font_word(map + 38, 1);
  font_word(map + 42, 65);
  font_word(map + 46, 65);
  font_word(map + 50, 2);
  int codes[] = {65, 42, 32};
  int masks[3] = {0}, digests[3] = {0};
  printf("LoadFontData");
  for (int type = FONT_DEFAULT; type <= FONT_SDF; type++) {
    int n = 0;
    GlyphInfo *glyphs = LoadFontData(data, sizeof(data), 20, codes, 3, type, &n);
    if (glyphs && n == 2) {
      GlyphInfo a = glyphs[0];
      Image im = a.image;
      int sum = 0, hash = 0;
      /* Half-covered edge pixels can round to 127 or 128. Hash coverage
       * to 1/16 of a pixel, keeping bitmap and distance bytes exact. */
      for (int j = 0; j < im.width * im.height; j++) {
        int v = ((unsigned char *)im.data)[j];
        if (type == FONT_DEFAULT) {
          v = (v * 16 + 127) / 255;
        }
        sum += v;
        hash = (hash * 31 + v) % 1000003;
      }
      digests[type] = hash;
      printf(" %d %d %d %d %d %d %d %d %d %d", n, a.value, a.offsetX, a.offsetY,
             a.advanceX, im.width, im.height, glyphs[1].advanceX, hash, sum);
    }
    watch(glyphs);
    if (glyphs && n == 2) {
      watch(glyphs[0].image.data);
    }
    UnloadFontData(glyphs, n);
    masks[type] = release_mask();
  }
  printf("\n");
  printf("UnloadFontData %d %d %d\n", masks[0], masks[1], masks[2]);
  header_glyphs(digests);
  Font font = LoadFontFromMemory(".ttf", data, sizeof(data), 20, codes, 3);
  if (IsFontValid(font)) {
    header_font(font);
    printf("LoadFontFromMemory %d %d %d %d %d %d %d %d\n", font.baseSize,
           font.glyphCount, font.glyphPadding, font.texture.width, font.texture.height,
           (int)font.recs[0].x, font.glyphs[0].image.format,
           GetImageColor(font.glyphs[0].image, 5, 9).a);
  }
  UnloadFont(font);
  SaveFileData("triangle.ttf", data, sizeof(data));
  font = LoadFontEx("triangle.ttf", 30, codes, 3);
  Font standard = LoadFont("triangle.ttf");
  FileRemove("triangle.ttf");
  if (IsFontValid(font) && font.glyphCount == 2) {
    printf("LoadFontEx %d %d %d %d %d %d %d %d %d\n", font.baseSize, font.glyphCount,
           font.glyphs[0].advanceX, font.glyphs[1].value, font.glyphs[1].advanceX,
           (int)font.recs[0].width, (int)MeasureTextEx(font, "A A", 30, 1).x,
           standard.baseSize, standard.glyphCount);
  }
  UnloadFont(standard);
  UnloadFont(font);
}

static void cubemaps(void) {
  const int w[] = {2, 18, 12, 20, 5}, h[] = {12, 3, 16, 15, 5};
  printf("LoadTextureCubemap");
  for (int i = 0; i < 5; i++) {
    Image faces = GenImageChecked(w[i], h[i], 1, 1, BLUE, RED);
    TextureCubemap cube =
        LoadTextureCubemap(faces, i == 2 ? CUBEMAP_LAYOUT_CROSS_THREE_BY_FOUR
                                         : CUBEMAP_LAYOUT_AUTO_DETECT);
    printf(" %d %d %d %d %d", IsTextureValid(cube), cube.width, cube.height,
           cube.format, cube.mipmaps);
    UnloadTexture(cube);
    UnloadImage(faces);
  }
  printf("\n");
}

static void gif_cases(void) {
  /* GIF89a with a two-color global palette. The second frame redraws one
   * pixel of the previous frame using a local color table. */
  unsigned char gif[] = {
      'G', 'I', 'F', '8', '9',  'a',  2, 0, 1,    0,    128,  0,   0,    220,  40,
      10,  20,  150, 240, 0x21, 0xf9, 4, 4, 5,    0,    0,    0,   0x2c, 0,    0,
      0,   0,   2,   0,   1,    0,    0, 2, 2,    0x44, 0x0a, 0,   0x21, 0xf9, 4,
      4,   5,   0,   0,   0,    0x2c, 1, 0, 0,    0,    1,    0,   1,    0,    128,
      0,   235, 90,  180, 120,  0,    2, 2, 0x44, 1,    0,    0x3b};
  Image still = LoadImageFromMemory(".gif", gif, sizeof(gif));
  Color first = GetImageColor(still, 1, 0);
  UnloadImage(still);
  int count = 0;
  Image animation = LoadImageAnimFromMemory(".gif", gif, sizeof(gif), &count);
  Color *pixels = animation.data;
  if (count == 2 && pixels) {
    printf("LoadImageAnimFromMemory %d %d %d %d %d %d %d %d %d\n", first.b,
           animation.width, animation.height, count, pixels[0].r, pixels[1].b,
           pixels[2].r, pixels[3].g, pixels[3].a);
  }
  UnloadImage(animation);
  SaveFileData("clip.gif", gif, sizeof(gif));
  animation = LoadImageAnim("clip.gif", &count);
  pixels = animation.data;
  if (count == 2 && pixels) {
    printf("LoadImageAnim %d %d %d %d %d %d %d\n", animation.format, count, pixels[0].g,
           pixels[1].r, pixels[2].a, pixels[3].b, pixels[3].r);
  }
  UnloadImage(animation);
  FileRemove("clip.gif");
}

static void images(void) {
  SetRandomSeed(934);
  int first = GetRandomValue(-200, 500);
  SetRandomSeed(934);
  printf("SetRandomSeed %d %d\n", first, GetRandomValue(-200, 500));
  int reversed = GetRandomValue(700, 120);
  printf("GetRandomValue %d %d\n", reversed, GetRandomValue(-10, 10));
  int *sequence = LoadRandomSequence(5, -1, 4);
  printf("LoadRandomSequence %d %d %d %d %d\n", sequence[0], sequence[1], sequence[2],
         sequence[3], sequence[4]);
  watch(sequence);
  UnloadRandomSequence(sequence);
  printf("UnloadRandomSequence %d\n", release_mask());
  Image noise = GenImageWhiteNoise(8, 6, 0.45f);
  image("GenImageWhiteNoise", noise);
  UnloadImage(noise);
  noise = GenImagePerlinNoise(13, 7, -2, 3, 1.75f);
  image("GenImagePerlinNoise", noise);
  UnloadImage(noise);
  noise = GenImageCellular(9, 8, 3);
  image("GenImageCellular", noise);
  ImageDither(&noise, 5, 6, 5, 0);
  image("ImageDither", noise);
  UnloadImage(noise);
  unsigned char raw[] = {90, 88, 10, 20, 30, 255, 45, 62, 250, 85};
  SaveFileData("sample.raw", raw, sizeof(raw));
  Image pixels = LoadImageRaw("sample.raw", 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 2);
  image("LoadImageRaw", pixels);
  FileRemove("sample.raw");
  Image mask = ImageFromChannel(pixels, 1);
  image("ImageFromChannel", mask);
  ImageAlphaMask(&pixels, mask);
  image("ImageAlphaMask", pixels);
  UnloadImage(pixels);
  UnloadImage(mask);
  Image pattern = GenImageChecked(9, 9, 3, 3, WHITE, BLACK);
  float kernel[] = {0, 0, 0, 0, 0.5f, 0.5f, 0, 0, 0};
  ImageKernelConvolution(&pattern, kernel, 9);
  image("ImageKernelConvolution", pattern);
  ImageBlurGaussian(&pattern, 2);
  image("ImageBlurGaussian", pattern);
  UnloadImage(pattern);
  printf("GetPixelDataSize %d %d\n",
         GetPixelDataSize(7, 5, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8),
         GetPixelDataSize(8, 4, PIXELFORMAT_UNCOMPRESSED_R5G6B5));
  Image levels = GenImageColor(8, 4, (Color){41, 87, 150, 255});
  ImageResize(&levels, 5, 3);
  image("ImageResize", levels);
  ImageMipmaps(&levels);
  Color *last = (Color *)levels.data + 5 * 3 + 2;
  printf("ImageMipmaps %d %d %d %d\n", levels.mipmaps, last->r, last->g, last->b);
  UnloadImage(levels);
  Image im = GenImageColor(9, 8, WHITE);
  image("GenImageColor", im);
  printf("IsImageValid %d %d\n", IsImageValid(im), IsImageValid((Image){0}));
  ImageClearBackground(&im, GREEN);
  image("ImageClearBackground", im);
  ImageDrawPixel(&im, 1, 2, RED);
  image("ImageDrawPixel", im);
  ImageDrawPixelV(&im, (Vector2){4, 6}, BLUE);
  image("ImageDrawPixelV", im);
  color("GetImageColor", GetImageColor(im, 1, 2));
  Color *copy = LoadImageColors(im);
  color("LoadImageColors", copy[58]);
  watch(copy);
  UnloadImageColors(copy);
  printf("UnloadImageColors %d\n", release_mask());
  ImageDrawLine(&im, 0, 0, 7, 3, BLACK);
  image("ImageDrawLine", im);
  ImageDrawLineV(&im, (Vector2){6, 2}, (Vector2){1, 7}, GOLD);
  image("ImageDrawLineV", im);
  Vector2 line[] = {{0, 7}, {4, 3}, {8, 7}};
  ImageDrawLineStrip(&im, line, 3, PINK);
  image("ImageDrawLineStrip", im);
  ImageDrawRectangle(&im, 1, 2, 3, 4, GRAY);
  image("ImageDrawRectangle", im);
  ImageDrawRectangleV(&im, (Vector2){0, 1}, (Vector2){3, 3}, YELLOW);
  image("ImageDrawRectangleV", im);
  ImageDrawRectangleRec(&im, (Rectangle){3, 1, 2, 2}, RED);
  image("ImageDrawRectangleRec", im);
  ImageDrawRectangleLines(&im, 0, 0, 9, 8, PURPLE);
  image("ImageDrawRectangleLines", im);
  ImageDrawRectangleLinesEx(&im, (Rectangle){1, 1, 7, 6}, 2, MAROON);
  image("ImageDrawRectangleLinesEx", im);
  Image saved = ImageCopy(im);
  UnloadImage(im);
  image("ImageCopy", saved);
  Image part = ImageFromImage(saved, (Rectangle){2, 2, 5, 3});
  image("ImageFromImage", part);
  UnloadImage(part);
  ImageCrop(&saved, (Rectangle){1, 2, 6, 5});
  image("ImageCrop", saved);
  ImageFlipHorizontal(&saved);
  image("ImageFlipHorizontal", saved);
  ImageFlipVertical(&saved);
  image("ImageFlipVertical", saved);
  ImageRotateCW(&saved);
  image("ImageRotateCW", saved);
  ImageRotateCCW(&saved);
  image("ImageRotateCCW", saved);
  ImageResizeNN(&saved, 10, 9);
  image("ImageResizeNN", saved);
  UnloadImage(saved);
  Image tiles = GenImageChecked(7, 6, 2, 3, WHITE, BLUE);
  image("GenImageChecked", tiles);
  ImageColorReplace(&tiles, WHITE, RED);
  image("ImageColorReplace", tiles);
  ImageColorTint(&tiles, ORANGE);
  image("ImageColorTint", tiles);
  ImageColorInvert(&tiles);
  image("ImageColorInvert", tiles);
  UnloadImage(tiles);
}

static void text(void) {
  char buffer[64];
  int n = TextCopy(buffer, "ray");
  printf("TextCopy %s %d\n", buffer, n);
  TextAppend(buffer, "lib", &n);
  printf("TextAppend %s %d\n", buffer, n);
  printf("TextLength %d\n", (int)TextLength("Hello, 世界"));
  printf("TextIsEqual %d %d\n", TextIsEqual("Ray", "ray"), TextIsEqual("ray", "ray"));
  printf("TextFindIndex %d %d\n", TextFindIndex(buffer, "lib"),
         TextFindIndex(buffer, "xyz"));
  printf("TextToUpper %s\n", TextToUpper("Ray-lib_42"));
  printf("TextToLower %s\n", TextToLower("Ray-LIB_42"));
  printf("TextSubtext %s\n", TextSubtext(buffer, 1, 4));
  printf("TextToInteger %d\n", TextToInteger("-1234"));
  printf("TextToFloat %d\n", scaled(TextToFloat("-1.375")));
  const char *file = "/foo.bar/image.old.png";
  printf("GetFileName %s\n", GetFileName(file));
  printf("GetFileExtension %s\n", GetFileExtension(file));
  printf("GetFileNameWithoutExt %s\n", GetFileNameWithoutExt(file));
  printf("IsPathAbsolute %d %d\n", IsPathAbsolute(file),
         IsPathAbsolute("relative/path"));
}

static void words(void) {
  int n = 0;
  const char *s = "Aé界";
  int cp[] = {65, 233, 30028};
  char *utf = LoadUTF8(cp, 3);
  printf("LoadUTF8 %s\n", utf);
  watch(utf);
  UnloadUTF8(utf);
  printf("UnloadUTF8 %d\n", release_mask());
  int *points = LoadCodepoints(s, &n);
  printf("LoadCodepoints %d %d %d\n", n, points[1], points[2]);
  watch(points);
  UnloadCodepoints(points);
  printf("UnloadCodepoints %d\n", release_mask());
  printf("GetCodepointCount %d\n", GetCodepointCount(s));
  int v = GetCodepoint(s + 1, &n);
  printf("GetCodepoint %d %d\n", v, n);
  v = GetCodepointNext(s + 3, &n);
  printf("GetCodepointNext %d %d\n", v, n);
  v = GetCodepointPrevious(s + 6, &n);
  printf("GetCodepointPrevious %d %d\n", v, n);
  const char *unit = CodepointToUTF8(233, &n);
  printf("CodepointToUTF8 %d %d %d\n", n, (unsigned char)unit[0],
         (unsigned char)unit[1]);
  char **lines = LoadTextLines("red\nblue\ngold", &n);
  printf("LoadTextLines %d %s\n", n, lines[1]);
  watch(lines);
  watch(lines[0]);
  watch(lines[1]);
  watch(lines[2]);
  UnloadTextLines(lines, n);
  printf("UnloadTextLines %d\n", release_mask());
  printf("TextFormat %s\n", TextFormat("%s/%d", "abc", 42));
  printf("TextRemoveSpaces %s\n", TextRemoveSpaces("a b  c"));
  printf("GetTextBetween %s\n", GetTextBetween("one[two]three", "[", "]"));
  printf("TextReplace %s\n", TextReplace("abcabc", "bc", "d"));
  char *p = TextReplaceAlloc("abcdabc", "ab", "xyz");
  printf("TextReplaceAlloc %s\n", p);
  MemFree(p);
  printf("TextReplaceBetween %s\n", TextReplaceBetween("a{bbb}c", "{", "}", "x"));
  p = TextReplaceBetweenAlloc("a{boo}b", "{", "}", "xyz");
  printf("TextReplaceBetweenAlloc %s\n", p);
  MemFree(p);
  printf("TextInsert %s\n", TextInsert("ac", "b", 1));
  p = TextInsertAlloc("1234", "ab", 2);
  printf("TextInsertAlloc %s\n", p);
  MemFree(p);
  char **parts = TextSplit("a/b/c", '/', &n);
  printf("TextSplit %d %s\n", n, parts[2]);
  printf("TextJoin %s\n", TextJoin(parts, n, "-"));
  printf("TextToPascal %s\n", TextToPascal("some_value"));
  printf("TextToSnake %s\n", TextToSnake("someValue"));
  printf("TextToCamel %s\n", TextToCamel("some_value"));
}

static void digest(const char *name, unsigned int *d, int n) {
  int sum = 0;
  for (int i = 0; i < n; i++) {
    sum = (sum * 17 + (int)(d[i] % 65536)) % 1000003;
  }
  printf("%s %d\n", name, sum);
}

static unsigned char *read_blob(const char *path, int *size) {
  unsigned char *result = MemAlloc(2);
  *size = 2;
  result[0] = path[0];
  result[1] = 240;
  return result;
}

static bool write_blob(const char *path, const void *data, int size) {
  return path[0] == 's' && size == 5 && ((const unsigned char *)data)[3] == 255;
}

static char *read_text(const char *path) {
  char *copy = MemAlloc(strlen(path) + 1);
  return strcpy(copy, path);
}

static bool write_text(const char *path, const char *text) {
  return TextIsEqual(path, text);
}

static void file_callbacks(void) {
  int n;
  SetLoadFileDataCallback(read_blob);
  unsigned char *data = LoadFileData("key", &n);
  printf("SetLoadFileDataCallback %d %d %d\n", n, data[0], data[1]);
  UnloadFileData(data);
  SetLoadFileDataCallback(NULL);
  unsigned char bytes[] = {0, 1, 2, 255, 4};
  SetSaveFileDataCallback(write_blob);
  printf("SetSaveFileDataCallback %d %d\n", SaveFileData("sample", bytes, 5),
         SaveFileData("sample", bytes, 2));
  SetSaveFileDataCallback(NULL);
  SetLoadFileTextCallback(read_text);
  char *text = LoadFileText("virtual.txt");
  printf("SetLoadFileTextCallback %s\n", text);
  UnloadFileText(text);
  SetLoadFileTextCallback(NULL);
  SetSaveFileTextCallback(write_text);
  printf("SetSaveFileTextCallback %d %d\n", SaveFileText("job", "job"),
         SaveFileText("job", "fail"));
  SetSaveFileTextCallback(NULL);
}

static int has_path(FilePathList files, const char *expected) {
  for (unsigned i = 0; i < files.count; i++) {
    if (!strcmp(files.paths[i], expected)) {
      return 1;
    }
  }
  return 0;
}

static void directories(void) {
  const char *root = "rl-fixtures";
  int create = MakeDirectory("rl-fixtures/sub");
  printf("MakeDirectory %d %d %d\n", create, MakeDirectory(root), MakeDirectory(""));
  printf("DirectoryExists %d %d %d\n", DirectoryExists(root),
         DirectoryExists("rl-fixtures/sub"), DirectoryExists("rl-fixtures/missing"));
  SaveFileText("rl-fixtures/a.txt", "hello");
  SaveFileText("rl-fixtures/b.dat", "abc");
  SaveFileText("rl-fixtures/sub/c.txt", "nested");
  printf("GetFileModTime %d %d\n", GetFileModTime("rl-fixtures/a.txt") > 0,
         GetFileModTime("rl-fixtures/missing") == 0);
  printf("GetDirectoryFileCount %d %d\n", (int)GetDirectoryFileCount(root),
         (int)GetDirectoryFileCount("rl-fixtures/missing"));
  printf("GetDirectoryFileCountEx %d %d %d %d\n",
         (int)GetDirectoryFileCountEx(root, ".txt", true),
         (int)GetDirectoryFileCountEx(root, "FILES*", false),
         (int)GetDirectoryFileCountEx(root, "DIRS*", true),
         (int)GetDirectoryFileCountEx(root, "*.*", true));
  FilePathList files = LoadDirectoryFiles(root);
  printf("LoadDirectoryFiles %d %d %d %d\n", (int)files.count,
         has_path(files, "rl-fixtures/a.txt"), has_path(files, "rl-fixtures/sub"),
         has_path(files, "rl-fixtures/sub/c.txt"));
  watch(files.paths);
  for (unsigned i = 0; i < files.count; i++) {
    watch(files.paths[i]);
  }
  UnloadDirectoryFiles(files);
  printf("UnloadDirectoryFiles %d\n", release_mask());
  files = LoadDirectoryFilesEx(root, ".txt", true);
  header_directory(files);
  printf("LoadDirectoryFilesEx %d %d %d %d\n", (int)files.count,
         has_path(files, "rl-fixtures/a.txt"), has_path(files, "rl-fixtures/b.dat"),
         has_path(files, "rl-fixtures/sub/c.txt"));
  UnloadDirectoryFiles(files);
  char start[4096];
  strcpy(start, GetWorkingDirectory());
  int cd = ChangeDirectory("rl-fixtures/sub");
  printf("ChangeDirectory %d %d %d %d\n", cd, FileExists("c.txt"),
         FileExists("../a.txt"), ChangeDirectory("missing"));
  const char *wd = GetWorkingDirectory();
  printf("GetWorkingDirectory %d %d %d\n", IsPathAbsolute(wd),
         strstr(wd, "/rl-fixtures/sub") != NULL, strcmp(wd, start) != 0);
  const char *app = GetApplicationDirectory();
  printf("GetApplicationDirectory %d %d %d\n", IsPathAbsolute(app),
         DirectoryExists(app), app[strlen(app) - 1] == '/');
  ChangeDirectory(start);
  FileRemove("rl-fixtures/sub/c.txt");
  FileRemove("rl-fixtures/a.txt");
  FileRemove("rl-fixtures/b.dat");
  remove("rl-fixtures/sub");
  remove(root);
}

static void data_cases(void) {
  file_callbacks();
  unsigned char *bytes = MemAlloc(6);
  bytes[4] = 35;
  printf("MemAlloc %d\n", bytes[4]);
  bytes = MemRealloc(bytes, 12);
  bytes[11] = 14;
  printf("MemRealloc %d %d\n", bytes[4], bytes[11]);
  watch(bytes);
  MemFree(bytes);
  printf("MemFree %d\n", release_mask());
  const char *file = "sample.txt";
  int n;
  printf("SaveFileText %d\n", SaveFileText(file, "alpha bravo"));
  char *txt = LoadFileText(file);
  printf("LoadFileText %s\n", txt);
  watch(txt);
  UnloadFileText(txt);
  printf("UnloadFileText %d\n", release_mask());
  printf("FileExists %d %d\n", FileExists(file), FileExists("absent"));
  printf("GetFileLength %d\n", GetFileLength(file));
  printf("IsPathFile %d\n", IsPathFile(file));
  printf("IsPathDirectory %d %d\n", IsPathDirectory(file), IsPathDirectory("."));
  printf("FileTextFindIndex %d\n", FileTextFindIndex(file, "bravo"));
  int ret = FileTextReplace(file, "bravo", "charlie");
  txt = LoadFileText(file);
  printf("FileTextReplace %d %s\n", ret, txt);
  UnloadFileText(txt);
  ret = FileCopy(file, "rl-copy/new/copy.txt");
  printf("FileCopy %d %d\n", ret, GetFileLength("rl-copy/new/copy.txt"));
  ret = FileMove("rl-copy/new/copy.txt", "rl-copy/other/moved.txt");
  printf("FileMove %d %d %d\n", ret, FileExists("rl-copy/new/copy.txt"),
         GetFileLength("rl-copy/other/moved.txt"));
  ret = FileRename("rl-copy/other/moved.txt", "renamed.txt");
  printf("FileRename %d %d\n", ret, FileExists("renamed.txt"));
  ret = FileRemove("renamed.txt");
  printf("FileRemove %d %d\n", ret, FileExists("renamed.txt"));
  remove("rl-copy/new");
  remove("rl-copy/other");
  remove("rl-copy");
  unsigned char blob[] = {65, 0, 66, 255, 4};
  printf("SaveFileData %d\n", SaveFileData(file, blob, 5));
  bytes = LoadFileData(file, &n);
  printf("LoadFileData %d %d %d\n", n, bytes[1], bytes[3]);
  watch(bytes);
  UnloadFileData(bytes);
  printf("UnloadFileData %d\n", release_mask());
  FileRemove(file);
  printf("IsFileExtension %d %d\n", IsFileExtension(file, ".png;.txt"),
         IsFileExtension(file, ".png"));
  printf("IsFileHidden %d %d\n", IsFileHidden("/a/.x"), IsFileHidden(file));
  printf("IsFileNameValid %d %d\n", IsFileNameValid(file), IsFileNameValid("x*y"));
  printf("GetDirectoryPath %s\n", GetDirectoryPath("/tmp/dir/name.txt"));
  printf("GetPrevDirectoryPath %s\n", GetPrevDirectoryPath("/tmp/dir/sub"));
  const unsigned char phrase[] = "abcabcabcabcabcabcabcabcabcabcabcabcabcabcabcabc";
  int compressedSize = 0;
  unsigned char *compressed = CompressData(phrase, sizeof(phrase), &compressedSize);
  unsigned char *plain = DecompressData(compressed, compressedSize, &n);
  printf("CompressData %d %d %d\n",
         compressedSize > 0 && compressedSize < (int)sizeof(phrase), n,
         plain && n == sizeof(phrase) && !memcmp(phrase, plain, n));
  MemFree(plain);
  MemFree(compressed);
  const unsigned char stream[] = {0x4b, 0x4c, 0x4a, 0x06, 0x00};
  plain = DecompressData(stream, sizeof(stream), &n);
  printf("DecompressData %d %d %d %d\n", n, plain[0], plain[1], plain[2]);
  MemFree(plain);
  char *encoded = EncodeDataBase64(blob, 5, &n);
  printf("EncodeDataBase64 %d %s\n", n, encoded);
  bytes = DecodeDataBase64(encoded, &n);
  printf("DecodeDataBase64 %d %d %d\n", n, bytes[3], bytes[4]);
  MemFree(bytes);
  MemFree(encoded);
  printf("ComputeCRC32 %d\n", (int)ComputeCRC32(blob, 5));
  digest("ComputeMD5", ComputeMD5(blob, 5), 4);
  digest("ComputeSHA1", ComputeSHA1(blob, 5), 5);
  digest("ComputeSHA256", ComputeSHA256(blob, 5), 8);
  bool wrote = ExportDataAsCode(blob, 5, "test-blob.h");
  char *header = LoadFileText("test-blob.h");
  printf("ExportDataAsCode %d %d %d %d\n", wrote,
         header && strstr(header, "#define TEST_BLOB_DATA_SIZE     5") != NULL,
         header && strstr(header, "TEST_BLOB_DATA[TEST_BLOB_DATA_SIZE]") != NULL,
         header && strstr(header, "0xff, 0x4 };") != NULL);
  UnloadFileText(header);
  FileRemove("test-blob.h");
  short pcm[] = {-32768, -16384, 8192, 16384, 30000};
  Wave wave = {5, 22050, 16, 1, pcm};
  printf("IsWaveValid %d %d\n", IsWaveValid(wave), IsWaveValid((Wave){0}));
  bool saved = ExportWave(wave, "clip.wav");
  bytes = LoadFileData("clip.wav", &n);
  float fractional[] = {0.5f, -0.25f, 0.1f};
  bool savedFloat = ExportWave((Wave){3, 48000, 32, 1, fractional}, "float.wav");
  int floatLength = 0;
  unsigned char *floatBytes = LoadFileData("float.wav", &floatLength);
  printf("ExportWave %d %d %d %d %d", saved, n, bytes[0], bytes[n - 1], savedFloat);
  if (floatBytes && floatLength >= 12) {
    for (int i = floatLength - 12; i < floatLength; i++) {
      printf(" %d", floatBytes[i]);
    }
  }
  printf("\n");
  Wave decoded = LoadWaveFromMemory(".wav", floatBytes, floatLength);
  Wave clip = LoadWaveFromMemory(".wav", bytes, n);
  printf("LoadWaveFromMemory %d %d %d %d %d %d", clip.frameCount, clip.channels,
         clip.sampleSize, ((short *)clip.data)[2], decoded.frameCount,
         decoded.sampleSize);
  if (decoded.data && decoded.frameCount == 3 && decoded.sampleSize == 16) {
    for (int i = 0; i < 3; i++) {
      printf(" %d", ((short *)decoded.data)[i]);
    }
  }
  printf("\n");
  UnloadWave(decoded);
  UnloadFileData(floatBytes);
  FileRemove("float.wav");
  watch(clip.data);
  UnloadWave(clip);
  printf("UnloadWave %d\n", release_mask());
  UnloadFileData(bytes);
  clip = LoadWave("clip.wav");
  printf("LoadWave %d %d %d\n", clip.sampleRate, clip.frameCount,
         ((short *)clip.data)[4]);
  UnloadWave(clip);
  FileRemove("clip.wav");
  wrote = ExportWaveAsCode(wave, "samples.h");
  header = LoadFileText("samples.h");
  printf("ExportWaveAsCode %d %d %d %d\n", wrote,
         header && strstr(header, "SAMPLES_SAMPLE_RATE      22050") != NULL,
         header && strstr(header, "SAMPLES_DATA[10]") != NULL,
         header && strstr(header, "0x30, 0x75 };") != NULL);
  UnloadFileText(header);
  FileRemove("samples.h");
  Wave copy = WaveCopy(wave);
  pcm[2] = 0;
  printf("WaveCopy %d %d\n", (int)copy.frameCount, ((short *)copy.data)[2]);
  WaveCrop(&copy, 1, 4);
  printf("WaveCrop %d %d\n", (int)copy.frameCount, ((short *)copy.data)[0]);
  float *samples = LoadWaveSamples(copy);
  printf("LoadWaveSamples %d %d\n", scaled(samples[0]), scaled(samples[2]));
  watch(samples);
  UnloadWaveSamples(samples);
  printf("UnloadWaveSamples %d\n", release_mask());
  WaveFormat(&copy, 22050, 32, 2);
  printf("WaveFormat %u %u %u %d %d\n", copy.frameCount, copy.channels, copy.sampleSize,
         scaled(((float *)copy.data)[1]), scaled(((float *)copy.data)[4]));
  UnloadWave(copy);
}

static void hit(const char *name, RayCollision h) {
  printf("%s %d %d %d %d\n", name, h.hit, scaled(h.distance), scaled(h.point.z),
         scaled(h.normal.z));
}

static void camera_cases(void) {
  Camera camera = {{0, 0, 5}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
  Camera moved = camera;
  UpdateCameraPro(&moved, (Vector3){2, -1, 3}, (Vector3){35, 10, 6}, -1);
  printf("UpdateCameraPro %d %d %d %d %d\n", scaled(moved.position.x),
         scaled(moved.position.y), scaled(moved.position.z), scaled(moved.target.z),
         scaled(moved.up.x));
  VrDeviceInfo headset = {2160,        1200,   0.133f, 0.074f,
                          0.041f,      0.064f, 0.065f, {1, 0.22f, 0.24f, 0},
                          {1, 0, 1, 0}};
  VrStereoConfig stereo = LoadVrStereoConfig(headset);
  printf("LoadVrStereoConfig %d %d %d %d %d\n", scaled(stereo.leftLensCenter[0]),
         scaled(stereo.rightLensCenter[0]), scaled(stereo.projection[1].m0),
         scaled(stereo.viewOffset[0].m12), scaled(stereo.scale[1]));
  Matrix m = GetCameraMatrix(camera);
  printf("GetCameraMatrix %d %d\n", scaled(m.m0), scaled(m.m14));
  Camera2D cam = {{10, 20}, {2, 3}, 0, 2};
  m = GetCameraMatrix2D(cam);
  printf("GetCameraMatrix2D %d %d %d\n", scaled(m.m0), scaled(m.m12), scaled(m.m13));
  vector("GetWorldToScreenEx", GetWorldToScreenEx((Vector3){1, 2, 0}, camera, 100, 80));
  vector("GetWorldToScreen", GetWorldToScreen((Vector3){1, 2, 0}, camera));
  Ray ray = GetScreenToWorldRayEx((Vector2){50, 40}, camera, 100, 80);
  printf("GetScreenToWorldRayEx %d %d\n", scaled(ray.position.z),
         scaled(ray.direction.z));
  Ray direct = GetScreenToWorldRay((Vector2){20, 16}, camera);
  printf("GetScreenToWorldRay %d %d\n", scaled(direct.position.z),
         scaled(direct.direction.z));
  Vector3 a = {-1, -1, 0}, b = {1, -1, 0}, c = {1, 1, 0}, d = {-1, 1, 0};
  hit("GetRayCollisionSphere", GetRayCollisionSphere(ray, (Vector3){0}, 2));
  hit("GetRayCollisionBox",
      GetRayCollisionBox(ray, (BoundingBox){{-1, -1, -1}, {1, 1, 1}}));
  hit("GetRayCollisionTriangle", GetRayCollisionTriangle(ray, a, b, c));
  hit("GetRayCollisionQuad", GetRayCollisionQuad(ray, a, b, c, d));
  Image terrain = GenImageChecked(3, 2, 1, 1, BLUE, WHITE);
  Mesh relief = GenMeshHeightmap(terrain, (Vector3){6, 4, 3});
  printf("GenMeshHeightmap %d %d %d %d %d %d\n", relief.vertexCount,
         relief.triangleCount, scaled(relief.vertices[1]), scaled(relief.vertices[33]),
         scaled(relief.normals[1]), scaled(relief.texcoords[13]));
  UnloadMesh(relief);
  UnloadImage(terrain);
  Mesh cube = GenMeshCube(2, 4, 6);
  printf("GenMeshCube %d %d %d %d %d\n", cube.vertexCount, cube.triangleCount,
         scaled(cube.vertices[2]), scaled(cube.normals[2]), cube.indices[35]);
  BoundingBox box = GetMeshBoundingBox(cube);
  printf("GetMeshBoundingBox %d %d %d\n", scaled(box.min.y), scaled(box.max.z),
         scaled(box.max.x));
  Matrix translation = {0};
  translation.m0 = translation.m5 = translation.m10 = translation.m15 = 1;
  translation.m14 = -1;
  hit("GetRayCollisionMesh", GetRayCollisionMesh(ray, cube, translation));
  watch(cube.vertices);
  watch(cube.texcoords);
  watch(cube.normals);
  watch(cube.indices);
  UnloadMesh(cube);
  printf("UnloadMesh %d\n", release_mask());
  Mesh plane = GenMeshPlane(8, 6, 3, 2);
  printf("GenMeshPlane %d %d %d %d %d\n", plane.vertexCount, plane.triangleCount,
         scaled(plane.vertices[2]), scaled(plane.texcoords[2]), plane.indices[7]);
  GenMeshTangents(&plane);
  printf("GenMeshTangents %d %d %d %d\n", scaled(plane.tangents[0]),
         scaled(plane.tangents[1]), scaled(plane.tangents[2]),
         scaled(plane.tangents[3]));
  bool wrote = ExportMesh(plane, "floor.obj");
  char *obj = LoadFileText("floor.obj");
  printf("ExportMesh %d %d %d %d\n", wrote,
         obj && strstr(obj, "v -4.000000 0.000000 -3.000000") != NULL,
         obj && strstr(obj, "vn 0.0000 1.0000 0.0000") != NULL,
         obj && strstr(obj, "f 5/5/5 2/2/2 1/1/1") != NULL);
  UnloadFileText(obj);
  FileRemove("floor.obj");
  wrote = ExportMeshAsCode(plane, "floor.h");
  obj = LoadFileText("floor.h");
  printf("ExportMeshAsCode %d %d %d %d\n", wrote,
         obj && strstr(obj, "FLOOR_VERTEX_DATA[36]") != NULL,
         obj && strstr(obj, "FLOOR_INDEX_DATA[36]") != NULL,
         obj && strstr(obj, "-4.000f") != NULL);
  UnloadFileText(obj);
  FileRemove("floor.h");
  UnloadMesh(plane);
  Mesh polygon = GenMeshPoly(6, 3);
  printf("GenMeshPoly %d %d %d %d\n", polygon.vertexCount, polygon.triangleCount,
         scaled(polygon.vertices[6]), scaled(polygon.vertices[8]));
  UnloadMesh(polygon);
}

static void paint(void) {
  unsigned char pix[4] = {12, 45, 89, 255};
  color("GetPixelColor", GetPixelColor(pix, 7));
  SetPixelColor(pix, RED, 7);
  printf("SetPixelColor %d %d %d\n", pix[0], pix[1], pix[2]);
  Image im;
  Vector2 a = {2, 2}, b = {3, 9}, c = {9, 3}, d = {6, 6};
  Rectangle rec = {2, 2, 8, 4};
  Vector2 pts[] = {a, b, c, d};
  im = GenImageGradientLinear(9, 8, 90, RED, BLUE);
  image("GenImageGradientLinear", im);
  UnloadImage(im);
  im = GenImageGradientRadial(8, 8, 0.5f, WHITE, BLACK);
  image("GenImageGradientRadial", im);
  UnloadImage(im);
  im = GenImageGradientSquare(8, 8, 0.5f, GREEN, BLUE);
  image("GenImageGradientSquare", im);
  UnloadImage(im);
  im = GenImageText(4, 3, "raylib");
  image("GenImageText", im);
  UnloadImage(im);
  im = GenImageColor(12, 12, BLANK);
  Image stamp = GenImageChecked(4, 4, 2, 2, LIME, GOLD);
  ImageClearBackground(&im, BLANK);
  ImageDrawLineEx(&im, a, c, 3, BLUE);
  image("ImageDrawLineEx", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawTriangle(&im, a, b, c, RED);
  image("ImageDrawTriangle", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawTriangleGradient(&im, a, b, c, RED, BLUE, GREEN);
  image("ImageDrawTriangleGradient", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawTriangleLines(&im, a, b, c, WHITE);
  image("ImageDrawTriangleLines", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawTriangleFan(&im, pts, 4, GOLD);
  image("ImageDrawTriangleFan", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawTriangleStrip(&im, pts, 4, SKYBLUE);
  image("ImageDrawTriangleStrip", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawRectanglePro(&im, rec, (Vector2){1, 1}, 25, RED);
  image("ImageDrawRectanglePro", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawRectangleGradientEx(&im, rec, RED, GREEN, BLUE, WHITE);
  image("ImageDrawRectangleGradientEx", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawCircle(&im, 6, 5, 3, RED);
  image("ImageDrawCircle", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawCircleV(&im, d, 4, BLUE);
  image("ImageDrawCircleV", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawCircleLines(&im, 4, 5, 3, WHITE);
  image("ImageDrawCircleLines", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawCircleLinesV(&im, d, 4, PINK);
  image("ImageDrawCircleLinesV", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawCircleGradient(&im, d, 5, RED, BLUE);
  image("ImageDrawCircleGradient", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawImage(&im, stamp, 3, 5, WHITE);
  image("ImageDrawImage", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawImageEx(&im, stamp, d, 90, 1, WHITE);
  image("ImageDrawImageEx", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawImageRec(&im, stamp, (Rectangle){1, 1, 3, 2}, a, WHITE);
  image("ImageDrawImageRec", im);
  ImageClearBackground(&im, BLANK);
  ImageDrawImagePro(&im, stamp, (Rectangle){0, 0, 4, 4}, (Rectangle){4, 3, 4, 4},
                    (Vector2){0}, 0, WHITE);
  image("ImageDrawImagePro", im);
  int n;
  Color *palette = LoadImagePalette(stamp, 8, &n);
  printf("LoadImagePalette %d %d %d\n", n, palette[0].g, palette[1].r);
  watch(palette);
  UnloadImagePalette(palette);
  printf("UnloadImagePalette %d\n", release_mask());
  UnloadImage(stamp);
  Rectangle box = GetImageAlphaBorder(im, 0.1f);
  printf("GetImageAlphaBorder %d %d %d %d\n", (int)box.x, (int)box.y, (int)box.width,
         (int)box.height);
  ImageAlphaCrop(&im, 0.1f);
  image("ImageAlphaCrop", im);
  ImageResizeCanvas(&im, 7, 5, 1, 1, BLANK);
  image("ImageResizeCanvas", im);
  ImageToPOT(&im, BLUE);
  image("ImageToPOT", im);
  ImageAlphaClear(&im, (Color){80, 90, 100, 128}, 0.5f);
  image("ImageAlphaClear", im);
  ImageAlphaPremultiply(&im);
  image("ImageAlphaPremultiply", im);
  ImageColorBrightness(&im, 23);
  image("ImageColorBrightness", im);
  ImageColorContrast(&im, -30);
  image("ImageColorContrast", im);
  ImageRotate(&im, 45);
  int channels[4] = {0};
  for (int i = 0; i < im.width * im.height * 4; i++) {
    channels[i % 4] += ((unsigned char *)im.data)[i];
  }
  printf("ImageRotate sums %d %d %d %d %d %d\n", im.width, im.height, channels[0],
         channels[1], channels[2], channels[3]);
  UnloadImage(im);
  im = GenImageColor(5, 4, RED);
  ImageColorGrayscale(&im);
  printf("ImageColorGrayscale %d %d\n", im.format, ((unsigned char *)im.data)[0]);
  ImageFormat(&im, 7);
  image("ImageFormat", im);
  UnloadImage(im);
}

static int logged;

static void capture_log(int level, const char *text, va_list args) {
  char buf[64];
  vsnprintf(buf, 64, text, args);
  if (TextIsEqual(buf, "message 17")) {
    logged += level;
  }
}

static void event(int type, int a, int b, int c) {
  AutomationEvent e = {0, type, {a, b, c, 0}};
  PlayAutomationEvent(e);
}

#include "members.h"

static void recording(void) {
  SaveFileText("input.rae",
               "# example\nc 2\ne 3 2 65 0 0 0\ne 9 7 19 -8 0 0 // move\n");
  AutomationEventList input = LoadAutomationEventList("input.rae");
  printf("LoadAutomationEventList %d %d %d %d\n", input.count, input.events[0].frame,
         input.events[1].type, input.events[1].params[1]);
  bool saved = ExportAutomationEventList(input, "out.rae");
  AutomationEventList out = LoadAutomationEventList("out.rae");
  header_recording(out);
  printf("ExportAutomationEventList %d %d %d %d\n", saved, out.count,
         out.events[0].params[0], out.events[1].params[1]);
  watch(input.events);
  UnloadAutomationEventList(input);
  printf("UnloadAutomationEventList %d\n", release_mask());
  UnloadAutomationEventList(out);
  FileRemove("input.rae");
  FileRemove("out.rae");
  AutomationEventList recorded = LoadAutomationEventList(NULL);
  SetAutomationEventList(&recorded);
  SetAutomationEventBaseFrame(57);
  event(1, KEY_B, 0, 0);
  PollInputEvents();
  event(2, KEY_C, 0, 0);
  StartAutomationEventRecording();
  event(2, KEY_B, 0, 0);
  BeginDrawing();
  ClearBackground(ORANGE);
  Image screen = LoadImageFromScreen();
  color("BeginDrawing", GetImageColor(screen, 12, 11));
  TakeScreenshot("capture.png");
  Image captured = LoadImage("capture.png");
  color("TakeScreenshot", GetImageColor(captured, 4, 5));
  UnloadImage(captured);
  FileRemove("capture.png");
  UnloadImage(screen);
  EndDrawing();
  printf("EndDrawing %d %d\n", IsKeyPressed(KEY_C), IsKeyDown(KEY_C));
  printf("SetAutomationEventList %d %d\n", recorded.events[0].type,
         recorded.events[0].params[0]);
  printf("SetAutomationEventBaseFrame %d\n", recorded.events[0].frame);
  printf("StartAutomationEventRecording %d %d\n", recorded.count > 0, IsKeyDown(KEY_B));
  StopAutomationEventRecording();
  unsigned int count = recorded.count;
  event(1, KEY_C, 0, 0);
  BeginDrawing();
  EndDrawing();
  printf("StopAutomationEventRecording %d %d\n", recorded.count == count,
         IsKeyUp(KEY_C));
  SetAutomationEventList(NULL);
  UnloadAutomationEventList(recorded);
}

/* raylib 6.2 exposes the normalized touch event entry points from rgestures.h
 * in the Linux archive. Automation IDs by themselves contain no coordinates. */
#ifndef ZIRAN_RAYLIB_H
typedef enum {
  TOUCH_ACTION_UP,
  TOUCH_ACTION_DOWN,
  TOUCH_ACTION_MOVE,
  TOUCH_ACTION_CANCEL
} TouchAction;

typedef struct GestureEvent {
  int touchAction, pointCount;
  int pointId[8];
  Vector2 position[8];
} GestureEvent;

void ProcessGestureEvent(GestureEvent event);
void UpdateGestures(void);
#endif
static void gesture_cases(void) {
  SetGesturesEnabled(0xffffffffu);
  GestureEvent touch = {0};
  touch.touchAction = TOUCH_ACTION_DOWN;
  touch.pointCount = 1;
  touch.position[0] = (Vector2){0.25f, 0.75f};
  ProcessGestureEvent(touch);
  UpdateGestures();
  WaitTime(0.004);
  int held = GetGestureHoldDuration() > 0;
  touch.touchAction = TOUCH_ACTION_MOVE;
  touch.position[0] = (Vector2){0.75f, 0.25f};
  ProcessGestureEvent(touch);
  vector("GetGestureDragVector", GetGestureDragVector());
  touch.touchAction = TOUCH_ACTION_UP;
  ProcessGestureEvent(touch);
  printf("GetGestureDragAngle %d %d\n", scaled(GetGestureDragAngle()),
         GetGestureDetected());
  printf("GetGestureHoldDuration %d %d\n", held, GetGestureHoldDuration() == 0);
  UpdateGestures();
  touch.pointCount = 2;
  touch.touchAction = TOUCH_ACTION_DOWN;
  touch.pointId[1] = 1;
  touch.position[0] = (Vector2){0.25f, 0.25f};
  touch.position[1] = (Vector2){0.75f, 0.75f};
  ProcessGestureEvent(touch);
  touch.touchAction = TOUCH_ACTION_MOVE;
  touch.position[1] = (Vector2){0.5f, 0.5f};
  ProcessGestureEvent(touch);
  Vector2 inward = GetGesturePinchVector();
  int first = GetGestureDetected();
  int angle = scaled(GetGesturePinchAngle());
  touch.position[1] = (Vector2){1, 0};
  ProcessGestureEvent(touch);
  Vector2 outward = GetGesturePinchVector();
  printf("GetGesturePinchVector %d %d %d %d %d %d\n", scaled(inward.x),
         scaled(inward.y), first, scaled(outward.x), scaled(outward.y),
         GetGestureDetected());
  printf("GetGesturePinchAngle %d %d\n", angle, scaled(GetGesturePinchAngle()));
  touch.touchAction = TOUCH_ACTION_UP;
  ProcessGestureEvent(touch);
}

static void input_cases(void) {
  printf("InitWindow %d %d\n", GetScreenWidth(), GetScreenHeight());
  printf("IsWindowFullscreen %d\n", IsWindowFullscreen());
  printf("IsWindowMinimized %d\n", IsWindowMinimized());
  printf("IsWindowMaximized %d\n", IsWindowMaximized());
  printf("IsWindowFocused %d\n", IsWindowFocused());
  printf("IsWindowResized %d\n", IsWindowResized());
  printf("IsWindowReady %d\n", IsWindowReady());
  printf("SetConfigFlags %d\n", IsWindowState(FLAG_WINDOW_HIDDEN));
  printf("IsWindowHidden %d\n", IsWindowHidden());
  printf("IsWindowState %d %d\n", IsWindowState(FLAG_WINDOW_HIDDEN),
         IsWindowState(FLAG_FULLSCREEN_MODE));
  printf("GetScreenWidth %d\n", GetScreenWidth());
  printf("GetScreenHeight %d\n", GetScreenHeight());
  printf("GetRenderWidth %d\n", GetRenderWidth());
  printf("GetRenderHeight %d\n", GetRenderHeight());
  SetTraceLogCallback(capture_log);
  SetTraceLogLevel(LOG_WARNING);
  TraceLog(LOG_INFO, "message %d", 17);
  printf("SetTraceLogLevel %d\n", logged);
  TraceLog(LOG_WARNING, "message %d", 17);
  printf("SetTraceLogCallback %d\n", logged);
  TraceLog(LOG_ERROR, "message %d", 17);
  printf("TraceLog %d\n", logged);
  SetTraceLogLevel(LOG_NONE);
  SetTraceLogCallback(NULL);
  SetMousePosition(8, 9);
  vector("SetMousePosition", GetMousePosition());
  event(7, 12, 14, 0);
  vector("GetMouseDelta", GetMouseDelta());
  SetMouseOffset(2, -1);
  vector("SetMouseOffset", GetMousePosition());
  SetMouseScale(2, 3);
  vector("SetMouseScale", GetMousePosition());
  printf("GetMouseX %d\n", GetMouseX());
  printf("GetMouseY %d\n", GetMouseY());
  vector("GetMousePosition", GetMousePosition());
  SetMouseOffset(0, 0);
  SetMouseScale(1, 1);
  event(8, 2, -5, 0);
  vector("GetMouseWheelMoveV", GetMouseWheelMoveV());
  printf("GetMouseWheelMove %d\n", scaled(GetMouseWheelMove()));
  event(16, 0, 17, 22);
  printf("GetTouchX %d\n", GetTouchX());
  printf("GetTouchY %d\n", GetTouchY());
  vector("GetTouchPosition", GetTouchPosition(0));
  printf("GetTouchPointId %d %d\n", GetTouchPointId(0), GetTouchPointId(1));
  printf("GetTouchPointCount %d\n", GetTouchPointCount());
  event(17, GESTURE_TAP, 0, 0);
  SetGesturesEnabled(GESTURE_DRAG);
  printf("SetGesturesEnabled %d\n", GetGestureDetected());
  SetGesturesEnabled(GESTURE_TAP | GESTURE_DRAG);
  printf("GetGestureDetected %d\n", GetGestureDetected());
  printf("IsGestureDetected %d %d\n", IsGestureDetected(GESTURE_TAP),
         IsGestureDetected(GESTURE_DRAG));
  event(2, KEY_A, 0, 0);
  event(2, KEY_B, 0, 0);
  printf("PlayAutomationEvent %d %d\n", IsKeyDown(KEY_A), IsKeyDown(KEY_B));
  printf("IsKeyPressed %d %d\n", IsKeyPressed(KEY_A), IsKeyPressed(KEY_C));
  printf("IsKeyDown %d %d\n", IsKeyDown(KEY_B), IsKeyDown(KEY_C));
  printf("IsKeyUp %d %d\n", IsKeyUp(KEY_B), IsKeyUp(KEY_C));
  printf("GetCharPressed %d\n", GetCharPressed());
  printf("IsKeyPressedRepeat %d %d\n", IsKeyPressedRepeat(KEY_A),
         IsKeyPressedRepeat(KEY_C));
  int first = GetKeyPressed();
  printf("GetKeyPressed %d %d\n", first, GetKeyPressed());
  event(6, 0, 0, 0);
  printf("IsMouseButtonPressed %d %d\n", IsMouseButtonPressed(0),
         IsMouseButtonPressed(1));
  printf("IsMouseButtonDown %d %d\n", IsMouseButtonDown(0), IsMouseButtonDown(1));
  event(15, 0, 0, 0);
  printf("IsMouseButtonUp %d %d\n", IsMouseButtonUp(0), IsMouseButtonUp(1));
  event(9, 0, 0, 0);
  event(12, 0, 2, 0);
  event(13, 0, 1, 16384);
  printf("IsGamepadAvailable %d %d\n", IsGamepadAvailable(0), IsGamepadAvailable(1));
  printf("IsGamepadButtonPressed %d %d\n", IsGamepadButtonPressed(0, 2),
         IsGamepadButtonPressed(0, 3));
  printf("IsGamepadButtonDown %d %d\n", IsGamepadButtonDown(0, 2),
         IsGamepadButtonDown(0, 3));
  printf("IsGamepadButtonUp %d %d\n", IsGamepadButtonUp(0, 2), IsGamepadButtonUp(0, 3));
  printf("GetGamepadName %d %d\n", GetGamepadName(0) != NULL,
         GetGamepadName(-1) == NULL);
  printf("GetGamepadButtonPressed %d\n", GetGamepadButtonPressed());
  printf("GetGamepadAxisCount %d %d\n", GetGamepadAxisCount(0),
         GetGamepadAxisCount(-1));
  printf("GetGamepadAxisMovement %d\n", scaled(GetGamepadAxisMovement(0, 1)));
  PollInputEvents();
  printf("PollInputEvents %d %d %d\n", IsKeyPressed(KEY_A), IsKeyDown(KEY_A),
         scaled(GetMouseWheelMove()));
  event(1, KEY_A, 0, 0);
  event(5, 0, 0, 0);
  event(14, 0, 0, 0);
  event(9, 0, 0, 0);
  event(11, 0, 2, 0);
  printf("IsGamepadButtonReleased %d %d\n", IsGamepadButtonReleased(0, 2),
         IsGamepadButtonReleased(0, 3));
  printf("IsKeyReleased %d %d\n", IsKeyReleased(KEY_A), IsKeyReleased(KEY_B));
  printf("IsMouseButtonReleased %d %d\n", IsMouseButtonReleased(0),
         IsMouseButtonReleased(1));
  int before = WindowShouldClose();
  event(18, 0, 0, 0);
  printf("WindowShouldClose %d %d\n", before, WindowShouldClose());
}

/* Compare both texels after each change. Reversed sampling of the second
 * texture distinguishes the sampler binding from the base texture. */
static void shader_pixels(const char *name, RenderTexture2D dst, Texture2D src,
                          Shader program, Texture2D extra) {
  BeginTextureMode(dst);
  ClearBackground(BLACK);
  if (program.id) {
    BeginShaderMode(program);
    if (extra.id) {
      SetShaderValueTexture(program, GetShaderLocation(program, "layer"), extra);
    }
  }
  DrawTexture(src, 0, 0, WHITE);
  if (program.id) {
    EndShaderMode();
  }
  EndTextureMode();
  Image pixels = LoadImageFromTexture(dst.texture);
  Color a = GetImageColor(pixels, 0, 0), b = GetImageColor(pixels, 1, 0);
  printf("%s %d %d %d %d %d %d %d %d\n", name, a.r, a.g, a.b, a.a, b.r, b.g, b.b, b.a);
  UnloadImage(pixels);
}

static void shader_cases(void) {
  Color base[] = {{40, 80, 120, 255}, {64, 16, 200, 255}};
  Color accent[] = {{36, 48, 72, 255}, {160, 8, 96, 255}};
  Texture2D src = LoadTextureFromImage((Image){base, 2, 1, 1, 7});
  Texture2D overlay = LoadTextureFromImage((Image){accent, 2, 1, 1, 7});
  RenderTexture2D dst = LoadRenderTexture(2, 1);
  Texture2D none = {0};
  const char *swap = "#version 330\nin vec2 fragTexCoord; uniform sampler2D texture0;\n"
                     "out vec4 result; void main() {\n"
                     "  result = texture(texture0, fragTexCoord).bgra;\n}";
  SaveFileText("swap.fs", swap);
  Shader file = LoadShader(NULL, "swap.fs");
  FileRemove("swap.fs");
  shader_pixels("LoadShader", dst, src, file, none);
  Shader memory = LoadShaderFromMemory(
      NULL,
      "#version 330\nin vec2 fragTexCoord; in vec4 fragColor; out vec4 result;\n"
      "uniform sampler2D texture0; uniform vec3 gains[2]; uniform mat4 transform;\n"
      "void main() { vec4 texel = texture(texture0, fragTexCoord) * fragColor;\n"
      "  vec3 value = texel.rgb * gains[0] + gains[1];\n"
      "  result = transform * vec4(value, texel.a); }\n");
  Shader invalid =
      LoadShaderFromMemory(NULL, "#version 330\nout vec4 c;void main(){c=vec3(1.0);}");
  Shader standard = LoadShaderFromMemory(NULL, NULL);
  int gain = GetShaderLocation(memory, "gains"),
      matrix = GetShaderLocation(memory, "transform");
  printf("LoadShaderFromMemory %d %d %d %d %d %d %d %d %d\n", IsShaderValid(memory),
         memory.id != file.id, gain >= 0,
         GetShaderLocation(memory, "gains[1]") == gain + 1,
         matrix >= 0 && matrix != gain, GetShaderLocation(memory, "unused"),
         IsShaderValid(standard) && standard.id != memory.id, IsShaderValid(invalid),
         invalid.locs && invalid.locs[SHADER_LOC_MATRIX_MVP] == -1);
  UnloadShader(standard);
  Matrix m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  SetShaderValueMatrix(memory, matrix, m);
  float factors[] = {1, 1, 1, 0, 0, 0};
  SetShaderValueV(memory, gain, factors, SHADER_UNIFORM_VEC3, 2);
  Shader gray = LoadShaderFromMemory(
      NULL, "#version 330 core\nin vec2 fragTexCoord; uniform sampler2D texture0;\n"
            "out vec4 result; void main() { // weighted luminance\n"
            "  vec4 t = texture(texture0, fragTexCoord);\n"
            "  float y = dot(t.rgb, vec3(0.25, 0.5, 0.25));\n"
            "  result = vec4(vec3(clamp(y * 2.0 - 0.2, 0.0, 1.0)), t.a); }\n");
  shader_pixels("BeginShaderMode", dst, src, gray, none);
  shader_pixels("EndShaderMode", dst, src, (Shader){0}, none);
  factors[0] = 0.5f;
  factors[2] = 0.25f;
  SetShaderValue(memory, gain, factors, SHADER_UNIFORM_VEC3);
  shader_pixels("SetShaderValue", dst, src, memory, none);
  factors[1] = 0.25f;
  factors[3] = 0.2f;
  factors[5] = 0.4f;
  SetShaderValueV(memory, gain, factors, SHADER_UNIFORM_VEC3, 2);
  shader_pixels("SetShaderValueV", dst, src, memory, none);
  m.m0 = 0;
  m.m8 = 1;
  m.m2 = 0.5f;
  m.m10 = 0;
  m.m14 = 0.2f;
  SetShaderValueMatrix(memory, matrix, m);
  shader_pixels("SetShaderValueMatrix", dst, src, memory, none);
  Shader combine = LoadShaderFromMemory(
      NULL, "#version 330\nin vec2 fragTexCoord; out vec4 result;\n"
            "uniform sampler2D texture0; uniform sampler2D layer;\n"
            "void main() { vec2 uv=vec2(1.0-fragTexCoord.x,fragTexCoord.y);\n"
            "  result=mix(texture(texture0,fragTexCoord),texture(layer,uv),0.25); }\n");
  shader_pixels("SetShaderValueTexture", dst, src, combine, overlay);
  watch(file.locs);
  watch(memory.locs);
  watch(combine.locs);
  watch(gray.locs);
  watch(invalid.locs);
  UnloadShader(file);
  UnloadShader(memory);
  UnloadShader(combine);
  UnloadShader(gray);
  UnloadShader(invalid);
  printf("UnloadShader %d\n", release_mask());
  UnloadRenderTexture(dst);
  UnloadTexture(overlay);
  UnloadTexture(src);
}

static RenderTexture2D target;

static void begin(void) {
  BeginTextureMode(target);
  ClearBackground(BLANK);
}

/* Compare coverage, bounds, centroid and mean color. Single-pixel edges vary
   across rasterizers. Reject empty draws on both sides. */
static void observe(const char *name) {
  EndTextureMode();
  Image im = LoadImageFromTexture(target.texture);
  int count = 0, x0 = im.width, y0 = im.height, x1 = -1, y1 = -1, r = 0, g = 0, b = 0,
      sx = 0, sy = 0;
  Color *pixels = im.data;
  for (int y = 0; y < im.height; y++) {
    for (int x = 0; x < im.width; x++) {
      Color col = pixels[(im.height - 1 - y) * im.width + x];
      if (!col.a) {
        continue;
      }
      count++;
      sx += x;
      sy += y;
      r += col.r;
      g += col.g;
      b += col.b;
      if (x < x0) {
        x0 = x;
      }
      if (y < y0) {
        y0 = y;
      }
      if (x > x1) {
        x1 = x;
      }
      if (y > y1) {
        y1 = y;
      }
    }
  }
  int n = count ? count : 1;
  printf("%s ink %d %d %d %d %d %d %d %d %d %d\n", name, count, x0, y0, x1, y1,
         sx * 10 / n, sy * 10 / n, r / n, g / n, b / n);
  UnloadImage(im);
}

static void models(void) {
  Camera camera = {{0, 0, 6}, {0, 0, 0}, {0, 1, 0}, 6, CAMERA_ORTHOGRAPHIC};
  Vector3 center = {0};
  Matrix identity = {0};
  identity.m0 = identity.m5 = identity.m10 = identity.m15 = 1;
  Mesh mesh = {0};
  mesh.vertexCount = 3;
  mesh.triangleCount = 1;
  float points[] = {-2, -1, 0, 2, -1, 0, 0, 2, 0};
  mesh.vertices = MemAlloc(sizeof(points));
  memcpy(mesh.vertices, points, sizeof(points));
  mesh.texcoords = MemAlloc(6 * sizeof(float));
  memset(mesh.texcoords, 0, 6 * sizeof(float));
  UploadMesh(&mesh, true);
  Material mat = LoadMaterialDefault();
  printf("LoadMaterialDefault %d %d %d %d\n", mat.maps[MATERIAL_MAP_ALBEDO].color.r,
         mat.maps[MATERIAL_MAP_ALBEDO].texture.width,
         mat.maps[MATERIAL_MAP_SPECULAR].color.g,
         mat.maps[MATERIAL_MAP_NORMAL].texture.id == 0);
  printf("IsMaterialValid %d %d\n", IsMaterialValid(mat),
         IsMaterialValid((Material){0}));
  Shader shader = mat.shader;
  printf("IsShaderValid %d %d %d %d\n", IsShaderValid(shader),
         IsShaderValid((Shader){0}), IsShaderValid((Shader){shader.id, NULL}),
         IsShaderValid((Shader){0, shader.locs}));
  int mvp = GetShaderLocation(shader, "mvp"),
      sampler = GetShaderLocation(shader, "texture0"),
      diffuse = GetShaderLocation(shader, "colDiffuse");
  printf("GetShaderLocation %d %d %d %d %d %d %d\n",
         mvp >= 0 && mvp == shader.locs[SHADER_LOC_MATRIX_MVP],
         sampler >= 0 && sampler == shader.locs[SHADER_LOC_MAP_DIFFUSE],
         diffuse >= 0 && diffuse == shader.locs[SHADER_LOC_COLOR_DIFFUSE],
         mvp != sampler && sampler != diffuse && mvp != diffuse,
         GetShaderLocation(shader, "vertexPosition"),
         GetShaderLocation(shader, "texture1"), shader.locs[SHADER_LOC_MATRIX_NORMAL]);
  int pos = GetShaderLocationAttrib(shader, "vertexPosition"),
      uv = GetShaderLocationAttrib(shader, "vertexTexCoord"),
      col = GetShaderLocationAttrib(shader, "vertexColor");
  printf("GetShaderLocationAttrib %d %d %d %d %d %d %d\n",
         pos >= 0 && pos == shader.locs[SHADER_LOC_VERTEX_POSITION],
         uv >= 0 && uv == shader.locs[SHADER_LOC_VERTEX_TEXCOORD01],
         col >= 0 && col == shader.locs[SHADER_LOC_VERTEX_COLOR],
         pos != uv && uv != col && pos != col, GetShaderLocationAttrib(shader, "mvp"),
         GetShaderLocationAttrib(shader, "vertexNormal"),
         shader.locs[SHADER_LOC_VERTEX_NORMAL]);
  header_attributes(mesh, mat, identity, camera, col);
  mat.maps[MATERIAL_MAP_ALBEDO].color = ORANGE;
  target = LoadRenderTexture(96, 48);
  VrDeviceInfo device = {2160,        1200,   0.133f, 0.074f,
                         0.041f,      0.064f, 0.065f, {1, 0.22f, 0.24f, 0},
                         {1, 0, 1, 0}};
  VrStereoConfig config = LoadVrStereoConfig(device);
  begin();
  BeginVrStereoMode(config);
  BeginMode3D(camera);
  DrawTriangle3D((Vector3){-2, -1, 0}, (Vector3){2, -1, 0}, (Vector3){0, 2, 0}, ORANGE);
  DrawTriangle3D((Vector3){-1, 0, 0}, (Vector3){1, 0, 0}, (Vector3){0, 2, 7}, SKYBLUE);
  EndMode3D();
  EndVrStereoMode();
  observe("BeginVrStereoMode");
  begin();
  BeginMode3D(camera);
  DrawTriangle3D((Vector3){-2, -1, 0}, (Vector3){2, -1, 0}, (Vector3){0, 2, 0}, ORANGE);
  EndMode3D();
  observe("EndVrStereoMode");
  UnloadRenderTexture(target);
  target = LoadRenderTexture(24, 24);
  begin();
  BeginMode3D(camera);
  mesh.vertices[0] = 3;
  DrawMesh(mesh, mat, identity);
  EndMode3D();
  observe("UploadMesh");
  float apex[] = {1, 0, 0};
  UpdateMeshBuffer(mesh, 0, apex, sizeof(apex), 6 * sizeof(float));
  begin();
  BeginMode3D(camera);
  DrawMesh(mesh, mat, identity);
  EndMode3D();
  observe("UpdateMeshBuffer");
  UpdateMeshBuffer(mesh, 0, points, sizeof(points), 0);
  mesh.vertices[0] = -2;
  Matrix shift = identity;
  shift.m12 = -0.5f;
  begin();
  BeginMode3D(camera);
  DrawMesh(mesh, mat, shift);
  EndMode3D();
  observe("DrawMesh");
  /* The default shader has no per-instance matrix attribute. Two overlapping
   * translucent copies make the instance count observable in the blended RGB. */
  Matrix copies[] = {identity, identity};
  float overlay[] = {2, 2, 0, 2, 18, 0, 18, 2, 0};
  UpdateMeshBuffer(mesh, 0, overlay, sizeof(overlay), 0);
  mat.maps[MATERIAL_MAP_ALBEDO].color = (Color){240, 100, 64, 128};
  begin();
  DrawMeshInstanced(mesh, mat, copies, 2);
  observe("DrawMeshInstanced");
  UpdateMeshBuffer(mesh, 0, points, sizeof(points), 0);
  mat.maps[MATERIAL_MAP_ALBEDO].color = ORANGE;

  Image blue = GenImageColor(2, 2, BLUE);
  Texture2D texture = LoadTextureFromImage(blue);
  UnloadImage(blue);
  SetMaterialTexture(&mat, MATERIAL_MAP_DIFFUSE, texture);
  mat.maps[MATERIAL_MAP_DIFFUSE].color = WHITE;
  begin();
  BeginMode3D(camera);
  DrawMesh(mesh, mat, identity);
  EndMode3D();
  observe("SetMaterialTexture");
  watch(mat.maps);
  UnloadMaterial(mat);
  printf("UnloadMaterial %d\n", release_mask());
  Model model = LoadModelFromMesh(mesh);
  printf("LoadModelFromMesh %d %d %d %d\n", model.meshCount, model.materialCount,
         model.meshes[0].vertexCount, scaled(model.transform.m15));
  printf("IsModelValid %d %d\n", IsModelValid(model), IsModelValid((Model){0}));
  model.transform.m12 = 3;
  BoundingBox box = GetModelBoundingBox(model);
  printf("GetModelBoundingBox %d %d %d %d\n", scaled(box.min.x), scaled(box.max.x),
         scaled(box.min.y), scaled(box.max.y));
  model.transform = identity;
  model.materials = MemRealloc(model.materials, 2 * sizeof(Material));
  model.materialCount = 2;
  model.materials[1] = LoadMaterialDefault();
  model.materials[1].maps[MATERIAL_MAP_DIFFUSE].color = GREEN;
  SetModelMeshMaterial(&model, 0, 1);
  header_model(model);
  begin();
  BeginMode3D(camera);
  DrawModel(model, center, 1, WHITE);
  EndMode3D();
  observe("SetModelMeshMaterial");
  SetModelMeshMaterial(&model, 0, 0);
  begin();
  BeginMode3D(camera);
  DrawModel(model, (Vector3){0.5f, 0, 0}, 0.75f, RED);
  EndMode3D();
  observe("DrawModel");
  begin();
  BeginMode3D(camera);
  DrawModelEx(model, center, (Vector3){0, 0, 1}, 25, (Vector3){1, 0.75f, 1}, YELLOW);
  EndMode3D();
  observe("DrawModelEx");
  begin();
  BeginMode3D(camera);
  DrawModelWires(model, center, 1, BLUE);
  EndMode3D();
  observe("DrawModelWires");
  begin();
  BeginMode3D(camera);
  DrawModelWiresEx(model, center, (Vector3){0, 0, 1}, 15, (Vector3){1, 0.75f, 1}, RED);
  EndMode3D();
  observe("DrawModelWiresEx");
  watch(model.meshes);
  watch(model.meshes[0].vertices);
  watch(model.materials);
  watch(model.materials[0].maps);
  watch(model.meshMaterial);
  UnloadModel(model);
  printf("UnloadModel %d\n", release_mask());
  UnloadRenderTexture(target);
}

static void animation(void) {
  BoneInfo bone = {"root", -1};
  Transform rest = {{1, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}}, current = {0};
  Transform end = {{5, 2, 1}, {0, 0, 1, 0}, {2, 1, 1}};
  Matrix matrices[1] = {0};
  Model model = {0};
  model.currentPose = &current;
  model.skeleton = (ModelSkeleton){1, &bone, &rest};
  model.boneMatrices = matrices;
  ModelAnimPose frames[] = {&rest, &end};
  ModelAnimation anim = {"turn", 1, 2, frames};
  printf("IsModelAnimationValid %d %d\n", IsModelAnimationValid(model, anim),
         IsModelAnimationValid(model, (ModelAnimation){0}));
  UpdateModelAnimation(model, anim, 0.5f);
  header_pose(model, anim);
  printf("UpdateModelAnimation %d %d %d %d %d\n", scaled(current.translation.x),
         scaled(current.rotation.z), scaled(current.scale.x), scaled(matrices[0].m1),
         scaled(matrices[0].m12));
  ModelAnimPose second[] = {&rest};
  ModelAnimation idle = {"idle", 1, 1, second};
  UpdateModelAnimationEx(model, anim, 0.5f, idle, 0, 0.25f);
  printf("UpdateModelAnimationEx %d %d %d %d %d\n", scaled(current.translation.x),
         scaled(current.rotation.z), scaled(current.scale.x), scaled(matrices[0].m1),
         scaled(matrices[0].m12));
}

static void obj_cases(void) {
  SaveFileText("paint.mtl", "newmtl amber\nKd 1.0 0.5 0.2\nKs 0.0 0.7 1.0\nNs "
                            "17.0\nnewmtl sky\nKd 0.2 0.5 0.8\n");
  int n = 0;
  Material *materials = LoadMaterials("paint.mtl", &n);
  printf("LoadMaterials %d %d %d %d %d\n", n,
         n > 1 ? materials[0].maps[MATERIAL_MAP_DIFFUSE].color.g : -1,
         n > 1 ? materials[0].maps[MATERIAL_MAP_SPECULAR].color.b : -1,
         n > 1 ? (int)materials[0].maps[MATERIAL_MAP_NORMAL].value : -1,
         n > 1 ? materials[1].maps[MATERIAL_MAP_DIFFUSE].color.b : -1);
  if (n > 1) {
    HEADER(MaterialMap.value, scaled(materials[0].maps[MATERIAL_MAP_NORMAL].value));
  }
  for (int i = 0; i < n; i++) {
    UnloadMaterial(materials[i]);
  }
  MemFree(materials);
  SaveFileText("tri.obj",
               "mtllib paint.mtl\no tri\nv -2 -1 0\nv 2 -1 0\nv 0 1.5 0\nvt 0 0\nvt 1 "
               "0\nvt 0.5 0.75\nvn 0 0 1\nusemtl sky\nf 1/1/1 2/2/1 3/3/1\n");
  Model m = LoadModel("tri.obj");
  printf("LoadModel %d %d %d %d %d %d %d\n", m.meshCount, m.materialCount,
         m.meshMaterial[0], m.meshes[0].vertexCount, scaled(m.meshes[0].vertices[7]),
         scaled(m.meshes[0].texcoords[5]), scaled(m.meshes[0].normals[2]));
  UnloadModel(m);
  FileRemove("tri.obj");
  FileRemove("paint.mtl");
}

static void form(const char *name, Mesh mesh) {
  BoundingBox b = GetMeshBoundingBox(mesh);
  int end = mesh.vertexCount - 1;
  printf("%s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n", name, mesh.vertexCount,
         mesh.triangleCount, scaled(b.min.x), scaled(b.max.y), scaled(b.max.z),
         scaled(mesh.vertices[0]), scaled(mesh.vertices[1]), scaled(mesh.vertices[2]),
         scaled(mesh.texcoords[0]), scaled(mesh.texcoords[3]), scaled(mesh.normals[0]),
         scaled(mesh.normals[1]), scaled(mesh.normals[2]),
         scaled(mesh.vertices[end * 3]), scaled(mesh.vertices[end * 3 + 2]),
         scaled(mesh.texcoords[end * 2 + 1]));
  UnloadMesh(mesh);
}

static void mesh_forms(void) {
  form("GenMeshSphere", GenMeshSphere(1.5f, 5, 8));
  form("GenMeshHemiSphere", GenMeshHemiSphere(1.25f, 6, 7));
  form("GenMeshCylinder", GenMeshCylinder(1.5f, 4, 10));
  form("GenMeshCone", GenMeshCone(2, 3, 10));
  form("GenMeshTorus", GenMeshTorus(0.4f, 4, 6, 9));
  form("GenMeshKnot", GenMeshKnot(1, 3, 8, 18));
  Image cells = GenImageColor(3, 2, WHITE);
  ImageDrawPixel(&cells, 1, 0, BLACK);
  ImageDrawPixel(&cells, 2, 1, RED);
  form("GenMeshCubicmap", GenMeshCubicmap(cells, (Vector3){2, 3, 4}));
  UnloadImage(cells);
}

static void animation_file(void) {
  /* Two IQM poses. The parent moves along X. The child translates along Y. */
  unsigned char data[712] = {0};
  memcpy(data, "INTERQUAKEMODEL", 16);
  unsigned header[] = {2, sizeof(data), 0, 32, 124, 1, 456, 5, 3,   480,
                       1, 580,          0, 2,  156, 2, 252, 1, 428, 2,
                       2, 448,          0, 0,  0,   0, 0};
  memcpy(data + 16, header, sizeof(header));
  memcpy(data + 124, "walk", 5);
  int parent = -1;
  unsigned channels[] = {0x3f800000, 0,          0,          0,          0,
                         0,          0x3f800000, 0x3f800000, 0x3f800000, 0x3f800000};
  for (int i = 0; i < 2; i++) {
    int pose = 252 + i * 88, joint = 156 + i * 48;
    memcpy(data + joint + 4, &parent, 4);
    memcpy(data + joint + 8, channels, 40);
    memcpy(data + pose, &parent, 4);
    memcpy(data + pose + 8, channels, 40);
    data[pose + 4] = 1 << i;
    data[pose + 48 + i * 4 + 3] = 0x3f; /* 0.5 as little-endian float32 */
    parent = 0;
  }
  data[436] = 2;
  data[442] = 0xc0;
  data[443] = 0x41; /* 24 frames per second */
  data[448] = 2;
  data[450] = 4;
  data[452] = 8;
  data[454] = 6;
  /* The same file includes a triangle skinned to both joints. IQM stores
   * mesh ranges and indices in file-wide vertex coordinates. */
  unsigned mesh[] = {16, 21, 0, 3, 0, 1};
  unsigned arrays[] = {0, 0,   7, 3, 592, 1, 0,   7, 2, 628, 2, 0,  7,
                       3, 652, 4, 0, 1,   4, 688, 5, 0, 1,   4, 700};
  unsigned triangle[] = {0, 1, 2};
  float vertices[] = {-2, -1, 0, 2, -1, 0, 0, 2, 0};
  float uv[] = {0, 0, 1, 0, 0.5f, 1};
  float normals[] = {0, 0, 1, 0, 0, 1, 0, 0, 1};
  memcpy(data + 129, "root\0child\0body\0paint", 22);
  data[156] = 5;
  data[204] = 10;
  memcpy(data + 456, mesh, sizeof(mesh));
  memcpy(data + 480, arrays, sizeof(arrays));
  memcpy(data + 580, triangle, sizeof(triangle));
  memcpy(data + 592, vertices, sizeof(vertices));
  memcpy(data + 628, uv, sizeof(uv));
  memcpy(data + 652, normals, sizeof(normals));
  data[696] = 1;
  data[700] = data[704] = data[708] = 255;
  SaveFileData("walk.iqm", data, sizeof(data));
  int count = 0;
  ModelAnimation *a = LoadModelAnimations("walk.iqm", &count);
  if (a && count) {
    header_keyframes(a[0]);
    Model rig = LoadModel("walk.iqm");
    header_rig(rig, a[0]);
    UnloadModel(rig);
    printf("LoadModelAnimations %d %s %d %d %d %d %d\n", count, a->name,
           (int)a->boneCount, a->keyframeCount,
           scaled(a->keyframePoses[0][0].translation.x),
           scaled(a->keyframePoses[1][1].translation.x),
           scaled(a->keyframePoses[1][1].translation.y));
  }
  watch(a);
  if (a && count == 1 && a[0].keyframeCount == 2) {
    watch(a[0].keyframePoses);
    watch(a[0].keyframePoses[0]);
    watch(a[0].keyframePoses[1]);
  }
  UnloadModelAnimations(a, count);
  printf("UnloadModelAnimations %d\n", release_mask());
  FileRemove("walk.iqm");
}

/* A copied Texture2D descriptor outlives the resource. Query the backing
 * texture and framebuffer registries, never the stale descriptor fields. */
#ifndef RAYLIB_REFERENCE
static int texture_live(unsigned id) {
  return zr_find(id) != NULL;
}

static int target_live(RenderTexture2D target) {
  zr_surface *surface = zr_find(target.id);
  return texture_live(target.texture.id) | ((surface && surface->target) << 1) |
         ((surface && surface->depth) << 2);
}
#else
/* The pinned Linux archive exports its loaded OpenGL entry points. */
extern unsigned char (*glad_glIsTexture)(unsigned);
extern unsigned char (*glad_glIsFramebuffer)(unsigned);
extern unsigned char (*glad_glIsRenderbuffer)(unsigned);

static int texture_live(unsigned id) {
  return glad_glIsTexture(id) != 0;
}

static int target_live(RenderTexture2D target) {
  return texture_live(target.texture.id) |
         ((glad_glIsFramebuffer(target.id) != 0) << 1) |
         ((glad_glIsRenderbuffer(target.depth.id) != 0) << 2);
}
#endif

static void drawing(void) {
  Image stamp = GenImageChecked(4, 4, 2, 2, RED, BLUE);
  bool wrote = ExportImageAsCode(stamp, "tiles.h");
  char *header = LoadFileText("tiles.h");
  printf("ExportImageAsCode %d %d %d %d\n", wrote,
         header && strstr(header, "TILES_WIDTH    4") != NULL,
         header && strstr(header, "TILES_DATA[64]") != NULL,
         header && strstr(header, "0x29, 0x37, 0xff") != NULL);
  UnloadFileText(header);
  FileRemove("tiles.h");
  int byteCount = 0;
  unsigned char *png = ExportImageToMemory(stamp, ".png", &byteCount);
  printf("ExportImageToMemory %d %d %d %d\n", byteCount > 40, png[0], png[19], png[23]);
  Image decoded = LoadImageFromMemory(".png", png, byteCount);
  image("LoadImageFromMemory", decoded);
  UnloadImage(decoded);
  MemFree(png);
  bool exported = ExportImage(stamp, "tile.png");
  printf("ExportImage %d %d\n", exported, GetFileLength("tile.png") > 40);
  decoded = LoadImage("tile.png");
  image("LoadImage", decoded);
  UnloadImage(decoded);
  Texture2D loaded = LoadTexture("tile.png");
  decoded = LoadImageFromTexture(loaded);
  image("LoadTexture", decoded);
  UnloadImage(decoded);
  int live = texture_live(loaded.id);
  UnloadTexture(loaded);
  printf("UnloadTexture %d %d\n", live, texture_live(loaded.id));
  FileRemove("tile.png");
  Texture2D tex = LoadTextureFromImage(stamp);
  printf("LoadTextureFromImage %d %d %d\n", tex.width, tex.height, tex.format);
  printf("IsTextureValid %d %d\n", IsTextureValid(tex), IsTextureValid((Texture2D){0}));
  Image read = LoadImageFromTexture(tex);
  image("LoadImageFromTexture", read);
  UnloadImage(read);
  Texture2D filtered = LoadTextureFromImage(stamp);
  GenTextureMipmaps(&filtered);
  printf("GenTextureMipmaps %d %d %d\n", filtered.mipmaps, filtered.width,
         filtered.height);
  ImageClearBackground(&stamp, WHITE);
  UpdateTexture(tex, stamp.data);
  read = LoadImageFromTexture(tex);
  image("UpdateTexture", read);
  UnloadImage(read);
  Color patch[] = {BLUE, PINK};
  UpdateTextureRec(tex, (Rectangle){1, 0, 2, 1}, patch);
  read = LoadImageFromTexture(tex);
  image("UpdateTextureRec", read);
  UnloadImage(read);
  UpdateTexture(tex, stamp.data);
  Texture originalShapes = GetShapesTexture();
  Rectangle originalRegion = GetShapesTextureRectangle();
  SetShapesTexture(tex, (Rectangle){0, 1, 2, 3});
  printf("SetShapesTexture %d\n", GetShapesTexture().id == tex.id);
  Texture2D shapes = GetShapesTexture();
  printf("GetShapesTexture %d %d\n", shapes.width, shapes.height);
  Rectangle shape = GetShapesTextureRectangle();
  printf("GetShapesTextureRectangle %d %d %d\n", (int)shape.y, (int)shape.width,
         (int)shape.height);
  RenderTexture2D extra = LoadRenderTextureEx(7, 6, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
  printf("LoadRenderTextureEx %d %d %d\n", extra.texture.width, extra.texture.height,
         extra.texture.format);
  live = target_live(extra);
  UnloadRenderTexture(extra);
  printf("UnloadRenderTexture %d %d %d\n", live, target_live(extra),
         texture_live(tex.id));
  target = LoadRenderTexture(24, 24);
  printf("LoadRenderTexture %d %d\n", target.texture.width, target.texture.height);
  printf("IsRenderTextureValid %d %d\n", IsRenderTextureValid(target),
         IsRenderTextureValid((RenderTexture2D){0}));
  SetTextureFilter(filtered, TEXTURE_FILTER_BILINEAR);
  begin();
  DrawTextureEx(filtered, (Vector2){3, 3}, 0, 4, WHITE);
  EndTextureMode();
  read = LoadImageFromTexture(target.texture);
  Color left = GetImageColor(read, 9, 17), right = GetImageColor(read, 11, 17);
  printf("SetTextureFilter %d %d %d %d %d %d\n", left.r, left.g, left.b, right.r,
         right.g, right.b);
  UnloadImage(read);
  SetTextureFilter(filtered, TEXTURE_FILTER_POINT);
  SetTextureWrap(filtered, TEXTURE_WRAP_MIRROR_REPEAT);
  begin();
  DrawTextureRec(filtered, (Rectangle){3, 0, 7, 2}, (Vector2){3, 4}, WHITE);
  EndTextureMode();
  read = LoadImageFromTexture(target.texture);
  printf("SetTextureWrap %d %d %d %d\n", GetImageColor(read, 4, 19).r,
         GetImageColor(read, 5, 19).r, GetImageColor(read, 6, 19).r,
         GetImageColor(read, 8, 19).r);
  UnloadImage(read);
  UnloadTexture(filtered);
  begin();
  ClearBackground((Color){30, 20, 10, 255});
  BeginBlendMode(BLEND_ADDITIVE);
  DrawRectangle(0, 0, 12, 12, (Color){80, 20, 90, 255});
  EndBlendMode();
  DrawRectangle(12, 12, 8, 8, RED);
  EndTextureMode();
  read = LoadImageFromTexture(target.texture);
  color("BeginBlendMode", GetImageColor(read, 4, 19));
  color("EndBlendMode", GetImageColor(read, 15, 8));
  UnloadImage(read);
  BeginDrawing();
  ClearBackground(GREEN);
  BeginTextureMode(target);
  ClearBackground(RED);
  EndTextureMode();
  read = LoadImageFromTexture(target.texture);
  color("BeginTextureMode", GetImageColor(read, 2, 2));
  color("ClearBackground", GetImageColor(read, 14, 15));
  UnloadImage(read);
  ClearBackground(BLUE);
  read = LoadImageFromScreen();
  color("EndTextureMode", GetImageColor(read, 4, 4));
  color("LoadImageFromScreen", GetImageColor(read, 13, 8));
  UnloadImage(read);
  EndDrawing();
  Vector2 a = {4, 4}, b = {4, 19}, c = {19, 5}, d = {19, 19}, mid = {12, 12},
          size = {14, 12}, zero = {0};
  Vector2 pts[] = {a, b, c, d};
  Rectangle rec = {4, 4, 14, 12};
  Camera2D view = {{5, 6}, {0, 0}, 0, 1};
  GlyphInfo glyphs[3] = {0};
  glyphs[0].value = 63;
  glyphs[1].value = 65;
  glyphs[1].advanceX = 5;
  glyphs[2].value = 66;
  glyphs[2].advanceX = 4;
  Rectangle rects[] = {{0, 0, 2, 3}, {0, 1, 3, 3}, {1, 1, 2, 3}};
  Font font = {4, 3, 0, tex, rects, glyphs};
  int codes[] = {65, 66, 65};
  printf("IsFontValid %d %d\n", IsFontValid(font), IsFontValid((Font){0}));
  printf("GetGlyphIndex %d %d\n", GetGlyphIndex(font, 66), GetGlyphIndex(font, 90));
  GlyphInfo glyph = GetGlyphInfo(font, 65);
  printf("GetGlyphInfo %d %d\n", glyph.value, glyph.advanceX);
  Rectangle atlas = GetGlyphAtlasRec(font, 66);
  printf("GetGlyphAtlasRec %d %d\n", (int)atlas.x, (int)atlas.width);
  vector("MeasureTextEx", MeasureTextEx(font, "AB", 8, 1));
  vector("MeasureTextCodepoints", MeasureTextCodepoints(font, codes, 3, 8, 1));
  SetTextLineSpacing(5);
  vector("SetTextLineSpacing", MeasureTextEx(font, "AB\nA", 8, 1));
  begin();
  BeginScissorMode(6, 4, 8, 10);
  DrawRectangle(0, 0, 22, 22, RED);
  EndScissorMode();
  observe("BeginScissorMode");
  begin();
  EndScissorMode();
  DrawRectangle(1, 1, 20, 20, BLUE);
  observe("EndScissorMode");
  begin();
  BeginMode2D(view);
  DrawRectangle(1, 1, 5, 5, GOLD);
  EndMode2D();
  observe("BeginMode2D");
  begin();
  EndMode2D();
  DrawRectangle(1, 1, 5, 5, GOLD);
  observe("EndMode2D");
  begin();
  DrawPixel(8, 9, RED);
  observe("DrawPixel");
  begin();
  DrawPixelV(mid, GOLD);
  observe("DrawPixelV");
  begin();
  DrawLine(3, 4, 20, 17, RED);
  observe("DrawLine");
  begin();
  DrawLineV(a, d, GREEN);
  observe("DrawLineV");
  begin();
  DrawLineEx(a, d, 3, BLUE);
  observe("DrawLineEx");
  begin();
  DrawLineStrip(pts, 4, PINK);
  observe("DrawLineStrip");
  begin();
  DrawLineBezier(a, d, 3, RED);
  observe("DrawLineBezier");
  begin();
  DrawLineDashed(a, d, 4, 2, RED);
  observe("DrawLineDashed");
  begin();
  DrawTriangle(a, b, c, RED);
  observe("DrawTriangle");
  begin();
  DrawTriangleGradient(a, b, c, RED, BLUE, GREEN);
  observe("DrawTriangleGradient");
  begin();
  DrawTriangleLines(a, b, c, RED);
  observe("DrawTriangleLines");
  begin();
  DrawTriangleLinesEx(a, b, c, 3, RED);
  observe("DrawTriangleLinesEx");
  begin();
  DrawTriangleFan(pts, 4, BLUE);
  observe("DrawTriangleFan");
  begin();
  DrawTriangleStrip(pts, 4, SKYBLUE);
  observe("DrawTriangleStrip");
  begin();
  DrawRectangle(3, 4, 15, 13, GOLD);
  observe("DrawRectangle");
  begin();
  DrawRectangleV(a, size, RED);
  observe("DrawRectangleV");
  begin();
  DrawRectangleRec(rec, BLUE);
  observe("DrawRectangleRec");
  begin();
  DrawRectanglePro(rec, (Vector2){1, 1}, 12, GREEN);
  observe("DrawRectanglePro");
  begin();
  DrawRectangleGradientV(4, 4, 14, 12, RED, BLUE);
  observe("DrawRectangleGradientV");
  begin();
  DrawRectangleGradientH(4, 4, 14, 12, RED, BLUE);
  observe("DrawRectangleGradientH");
  begin();
  DrawRectangleGradientEx(rec, RED, GREEN, BLUE, WHITE);
  observe("DrawRectangleGradientEx");
  begin();
  DrawRectangleLines(4, 4, 14, 12, RED);
  observe("DrawRectangleLines");
  begin();
  DrawRectangleLinesEx(rec, 2, RED);
  observe("DrawRectangleLinesEx");
  begin();
  DrawRectangleRounded(rec, 0.6f, 6, RED);
  observe("DrawRectangleRounded");
  begin();
  DrawRectangleRoundedLines(rec, 0.6f, 6, GREEN);
  observe("DrawRectangleRoundedLines");
  begin();
  DrawRectangleRoundedLinesEx(rec, 0.6f, 6, 2, RED);
  observe("DrawRectangleRoundedLinesEx");
  begin();
  DrawPoly(mid, 5, 9, 15, RED);
  observe("DrawPoly");
  begin();
  DrawPolyLines(mid, 6, 8, 15, PINK);
  observe("DrawPolyLines");
  begin();
  DrawPolyLinesEx(mid, 6, 8, 15, 3, GREEN);
  observe("DrawPolyLinesEx");
  begin();
  DrawCircle(12, 12, 8, RED);
  observe("DrawCircle");
  begin();
  DrawCircleV(mid, 9, BLUE);
  observe("DrawCircleV");
  begin();
  DrawCircleGradient(mid, 9, RED, BLUE);
  observe("DrawCircleGradient");
  begin();
  DrawCircleSector(mid, 9, 10, 260, 16, RED);
  observe("DrawCircleSector");
  begin();
  DrawCircleSectorLines(mid, 9, 10, 260, 16, GREEN);
  observe("DrawCircleSectorLines");
  begin();
  DrawCircleSectorLinesEx(mid, 9, 10, 260, 16, 2, RED);
  observe("DrawCircleSectorLinesEx");
  begin();
  DrawCircleLines(12, 12, 8, RED);
  observe("DrawCircleLines");
  begin();
  DrawCircleLinesV(mid, 7, PINK);
  observe("DrawCircleLinesV");
  begin();
  DrawCircleLinesEx(mid, 8, 3, RED);
  observe("DrawCircleLinesEx");
  begin();
  DrawEllipse(12, 12, 9, 6, GOLD);
  observe("DrawEllipse");
  begin();
  DrawEllipseV(mid, 9, 6, BLUE);
  observe("DrawEllipseV");
  begin();
  DrawEllipseLines(12, 12, 9, 6, RED);
  observe("DrawEllipseLines");
  begin();
  DrawEllipseLinesV(mid, 8, 5, GREEN);
  observe("DrawEllipseLinesV");
  begin();
  DrawEllipseLinesEx(mid, 8, 5, 2, RED);
  observe("DrawEllipseLinesEx");
  begin();
  DrawRing(mid, 4, 9, 0, 270, 16, RED);
  observe("DrawRing");
  begin();
  DrawRingLines(mid, 4, 9, 0, 270, 16, PINK);
  observe("DrawRingLines");
  begin();
  DrawRingLinesEx(mid, 4, 9, 0, 270, 16, 2, BLUE);
  observe("DrawRingLinesEx");
  begin();
  DrawSplineLinear(pts, 4, 3, RED);
  observe("DrawSplineLinear");
  begin();
  DrawSplineBasis(pts, 4, 3, BLUE);
  observe("DrawSplineBasis");
  begin();
  DrawSplineCatmullRom(pts, 4, 3, RED);
  observe("DrawSplineCatmullRom");
  begin();
  DrawSplineBezierQuadratic(pts, 3, 3, BLUE);
  observe("DrawSplineBezierQuadratic");
  begin();
  DrawSplineBezierCubic(pts, 4, 3, RED);
  observe("DrawSplineBezierCubic");
  begin();
  DrawSplineSegmentLinear(a, b, 3, BLUE);
  observe("DrawSplineSegmentLinear");
  begin();
  DrawSplineSegmentBasis(a, b, c, d, 3, GREEN);
  observe("DrawSplineSegmentBasis");
  begin();
  DrawSplineSegmentCatmullRom(a, b, c, d, 3, RED);
  observe("DrawSplineSegmentCatmullRom");
  begin();
  DrawSplineSegmentBezierQuadratic(a, b, c, 3, BLUE);
  observe("DrawSplineSegmentBezierQuadratic");
  begin();
  DrawSplineSegmentBezierCubic(a, b, c, d, 3, RED);
  observe("DrawSplineSegmentBezierCubic");
  UpdateTextureRec(tex, (Rectangle){1, 0, 2, 1}, patch);
  begin();
  DrawTexture(tex, 4, 6, WHITE);
  observe("DrawTexture");
  begin();
  DrawTextureV(tex, mid, WHITE);
  observe("DrawTextureV");
  begin();
  DrawTextureEx(tex, a, 0, 2, WHITE);
  observe("DrawTextureEx");
  begin();
  DrawTextureRec(tex, (Rectangle){1, 1, 3, 3}, a, RED);
  observe("DrawTextureRec");
  begin();
  DrawTexturePro(tex, (Rectangle){0, 0, 4, 4}, rec, zero, 0, WHITE);
  observe("DrawTexturePro");
  begin();
  DrawTextureNPatch(tex, (NPatchInfo){{0, 0, 4, 4}, 1, 1, 1, 1, NPATCH_NINE_PATCH}, rec,
                    zero, 0, WHITE);
  observe("DrawTextureNPatch");
  begin();
  Image sheet = GenImageColor(9, 6, MAGENTA);
  ImageDrawRectangle(&sheet, 1, 1, 2, 4, RED);
  ImageDrawRectangle(&sheet, 4, 1, 4, 4, WHITE);
  Font bitmap = LoadFontFromImage(sheet, MAGENTA, 65);
  printf("LoadFontFromImage %d %d %d %d %d\n", bitmap.glyphCount, bitmap.baseSize,
         bitmap.glyphs[1].value, (int)bitmap.recs[1].width,
         GetImageColor(bitmap.glyphs[0].image, 0, 1).r);
  UnloadFont(bitmap);
  ExportImage(sheet, "letters.png");
  bitmap = LoadFont("letters.png");
  printf("LoadFont %d %d %d %d\n", bitmap.glyphCount, bitmap.baseSize,
         bitmap.glyphs[0].value, (int)bitmap.recs[1].x);
  UnloadFont(bitmap);
  FileRemove("letters.png");
  UnloadImage(sheet);
  Font builtin = GetFontDefault();
  printf("GetFontDefault %d %d %d %d\n", builtin.glyphCount, builtin.baseSize,
         builtin.glyphs[33].value, (int)builtin.recs[33].width);
  printf("MeasureText %d %d\n", MeasureText("Hello", 10), MeasureText("ABC", 20));
  Image words = ImageText("A7", 10, BLUE);
  image("ImageText", words);
  UnloadImage(words);
  words = ImageTextEx(builtin, "AZ", 20, 2, RED);
  image("ImageTextEx", words);
  UnloadImage(words);
  words = GenImageColor(24, 18, BLACK);
  ImageDrawText(&words, "Ab", 2, 3, 10, GREEN);
  image("ImageDrawText", words);
  ImageDrawTextEx(&words, builtin, "Z", (Vector2){10, 1}, 10, 1, RED);
  image("ImageDrawTextEx", words);
  UnloadImage(words);
  DrawText("AZ", 2, 3, 10, RED);
  observe("DrawText");
  begin();
  DrawTextEx(font, "AB", a, 8, 1, RED);
  observe("DrawTextEx");
  begin();
  DrawTextPro(font, "AB", a, zero, 15, 7, 1, BLUE);
  observe("DrawTextPro");
  begin();
  DrawTextCodepoint(font, 65, a, 8, RED);
  observe("DrawTextCodepoint");
  begin();
  DrawTextCodepoints(font, codes, 3, a, 5, 1, BLUE);
  observe("DrawTextCodepoints");
  Camera3D camera = {{3, 4, 7}, {0, 0, 0}, {0, 1, 0}, 6, CAMERA_ORTHOGRAPHIC};
  Vector3 center = {0}, side = {2, 2, 2}, from = {0, -1, 0}, to = {0, 1, 0},
          verts[] = {{-2, -1, 0}, {1, -1, 0}, {0, 2, 0}, {2, 2, 0}};
  begin();
  BeginMode3D(camera);
  DrawBillboard(camera, tex, center, 2, RED);
  EndMode3D();
  observe("DrawBillboard");
  begin();
  BeginMode3D(camera);
  DrawBillboardRec(camera, tex, (Rectangle){0, 0, 3, 3}, center, (Vector2){3, 2},
                   GREEN);
  EndMode3D();
  observe("DrawBillboardRec");
  begin();
  BeginMode3D(camera);
  DrawBillboardPro(camera, tex, (Rectangle){0, 0, 4, 4}, center, (Vector3){0, 1, 0},
                   (Vector2){3, 2}, (Vector2){1, 1}, 26, BLUE);
  EndMode3D();
  observe("DrawBillboardPro");
  begin();
  BeginMode3D(camera);
  DrawRay((Ray){{-1, 0, 0}, {1, 0, 0}}, YELLOW);
  EndMode3D();
  observe("DrawRay");
  begin();
  Camera3D detail = {{2, 0, 0}, {0, 0, 0}, {0, 1, 0}, 0.6f, CAMERA_ORTHOGRAPHIC};
  BeginMode3D(detail);
  DrawPoint3D((Vector3){0, 0.06f, -0.08f}, RED);
  EndMode3D();
  observe("DrawPoint3D");
  begin();
  BeginMode3D(camera);
  DrawLine3D(verts[0], verts[2], RED);
  EndMode3D();
  observe("DrawLine3D");
  begin();
  BeginMode3D(camera);
  DrawCircle3D(center, 2, to, 45, GREEN);
  EndMode3D();
  observe("DrawCircle3D");
  begin();
  BeginMode3D(camera);
  DrawTriangle3D(verts[0], verts[1], verts[2], BLUE);
  EndMode3D();
  observe("DrawTriangle3D");
  begin();
  BeginMode3D(camera);
  DrawTriangleStrip3D(verts, 4, RED);
  EndMode3D();
  observe("DrawTriangleStrip3D");
  begin();
  BeginMode3D(camera);
  DrawCube(center, 2, 3, 2, BLUE);
  EndMode3D();
  observe("DrawCube");
  begin();
  BeginMode3D(camera);
  DrawCubeV(center, side, RED);
  EndMode3D();
  observe("DrawCubeV");
  begin();
  BeginMode3D(camera);
  DrawCubeWires(center, 2, 3, 2, RED);
  EndMode3D();
  observe("DrawCubeWires");
  begin();
  BeginMode3D(camera);
  DrawCubeWiresV(center, side, GREEN);
  EndMode3D();
  observe("DrawCubeWiresV");
  begin();
  BeginMode3D(camera);
  DrawSphere(center, 1.6f, GREEN);
  EndMode3D();
  observe("DrawSphere");
  begin();
  BeginMode3D(camera);
  DrawSphereEx(center, 1.6f, 5, 8, RED);
  EndMode3D();
  observe("DrawSphereEx");
  begin();
  BeginMode3D(camera);
  DrawSphereWires(center, 1.6f, 5, 8, GOLD);
  EndMode3D();
  observe("DrawSphereWires");
  begin();
  BeginMode3D(camera);
  DrawCylinder(from, 1, 1.5f, 2, 8, RED);
  EndMode3D();
  observe("DrawCylinder");
  begin();
  BeginMode3D(camera);
  DrawCylinderEx(from, to, 1, 1.5f, 8, RED);
  EndMode3D();
  observe("DrawCylinderEx");
  begin();
  BeginMode3D(camera);
  DrawCylinderWires(from, 1, 1.5f, 2, 8, BLUE);
  EndMode3D();
  observe("DrawCylinderWires");
  begin();
  BeginMode3D(camera);
  DrawCylinderWiresEx(from, to, 1, 1.5f, 8, RED);
  EndMode3D();
  observe("DrawCylinderWiresEx");
  begin();
  BeginMode3D(camera);
  DrawCapsule(from, to, 0.7f, 4, 8, RED);
  EndMode3D();
  observe("DrawCapsule");
  begin();
  BeginMode3D(camera);
  DrawCapsuleWires(from, to, 0.7f, 4, 8, GREEN);
  EndMode3D();
  observe("DrawCapsuleWires");
  begin();
  BeginMode3D(camera);
  DrawPlane(center, (Vector2){3, 4}, RED);
  EndMode3D();
  observe("DrawPlane");
  begin();
  BeginMode3D(camera);
  DrawGrid(4, 1);
  EndMode3D();
  observe("DrawGrid");
  begin();
  BeginMode3D(camera);
  DrawBoundingBox((BoundingBox){{-1, -1, -1}, {1, 1, 1}}, BLUE);
  EndMode3D();
  observe("DrawBoundingBox");
  begin();
  BeginMode3D(camera);
  DrawCubeV(center, side, GREEN);
  EndMode3D();
  observe("BeginMode3D");
  begin();
  BeginMode3D(camera);
  EndMode3D();
  DrawRectangleRec(rec, BLUE);
  observe("EndMode3D");
  // A later texture may reuse this name. Restore the drawing state first.
  SetShapesTexture(originalShapes, originalRegion);
  UnloadTexture(tex);
  UnloadImage(stamp);
  UnloadRenderTexture(target);
}

int main(void) {
  SetTraceLogLevel(LOG_NONE);
  geometry();
  colors();
  images();
  gif_cases();
  text();
  words();
  data_cases();
  directories();
  paint();
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(40, 32, "ZX");
  shader_cases();
  cubemaps();
  font_atlas_cases();
  font_outline_cases();
  target = LoadRenderTexture(80, 24);
  begin();
  DrawFPS(2, 2);
  observe("DrawFPS");
  UnloadRenderTexture(target);
  camera_cases();
  input_cases();
  gesture_cases();
  recording();
  drawing();
  models();
  animation();
  obj_cases();
  mesh_forms();
  animation_file();
  PollInputEvents();
  event(7, 14, 26, 0);
  Camera camera = {{0, 0, 5}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
  UpdateCamera(&camera, CAMERA_FIRST_PERSON);
  printf("UpdateCamera %d %d %d\n", scaled(camera.target.x), scaled(camera.target.y),
         scaled(camera.target.z));
  header_camera_modes();
  SetWindowSize(52, 44);
  PollInputEvents();
  printf("SetWindowSize %d %d\n", GetScreenWidth(), GetScreenHeight());
  double start = GetTime();
  WaitTime(0.012);
  double elapsed = GetTime() - start;
  printf("WaitTime %d\n", elapsed >= 0.011);
  printf("GetTime %d %d\n", start > 0, GetTime() > start);
  // EndDrawing records the next frame's start before polling input. Bracket
  // that boundary so polling and scheduling time count on both clocks.
  BeginDrawing();
  double paceStart = GetTime();
  EndDrawing();
  SetTargetFPS(25);
  int paced = 1;
  for (int frame = 0; frame < 3; frame++) {
    BeginDrawing();
    EndDrawing();
    if (GetFrameTime() < 0.039f) {
      paced = 0;
    }
  }
  printf("SetTargetFPS %d\n", GetTime() - paceStart >= 0.119);
  printf("GetFrameTime %d\n", paced);
  printf("GetFPS %d %d\n", GetFPS() > 0, GetFPS() <= 26);
  SetTargetFPS(0);
  header_inputs();
  header_formats();
  header_cameras();
  header_stereo();
  header_mesh();
  header_mesh_streams();
  header_textures();
  header_layouts();
  header_patches();
  header_uniforms();
  header_blends();
  header_samplers();
  header_filtering();
  HEADER(SHADER_UNIFORM_SAMPLER2D, sampler_units(SHADER_UNIFORM_SAMPLER2D));
  CloseWindow();
  printf("CloseWindow %d\n", IsWindowReady());
  header_flags();
  return 0;
}
