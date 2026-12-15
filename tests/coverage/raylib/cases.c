#include <math.h>
#include <raylib.h>
#include <stdio.h>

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
  for (int i = 0; i < im.width * im.height * 4; i++) {
    sum = (sum * 257 + data[i]) % 1000003;
  }
  printf("%s %d %d %d %d\n", name, im.width, im.height, im.format, sum);
}

static void images(void) {
  printf("GetPixelDataSize %d %d\n",
         GetPixelDataSize(7, 5, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8),
         GetPixelDataSize(8, 4, PIXELFORMAT_UNCOMPRESSED_R5G6B5));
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
  UnloadImageColors(copy);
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

int main(void) {
  geometry();
  colors();
  images();
  text();
  return 0;
}
