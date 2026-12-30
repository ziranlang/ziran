/* The pointers of the CSS cursor keywords on Windows: the system's own where Chrome
 * uses them, and the pictures Ziran draws where Windows has none (col-resize,
 * row-resize, vertical-text, cell, zoom-in, zoom-out, grab, grabbing, copy, alias), at
 * the size of a system pointer for each DPI. */
#include "platform/windows/cursors.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  failures += !ok;
}

/* Clear pixels, and how many pixels the dark and the light ink cover together. */
typedef struct {
  int clear;
  double black, white;
} Inks;

static Inks inks(const uint32_t *pixels, int size) {
  Inks found = {0};
  for (int i = 0; i < size * size; i++) {
    const uint32_t alpha = pixels[i] >> 24, gray = pixels[i] & 255;
    found.clear += alpha == 0;
    *(gray < 128 ? &found.black : &found.white) += alpha / 255.;
  }
  return found;
}

/* The width of the color bitmap of CURSOR, and where its hot spot is. */
static int measure(HCURSOR cursor, int *x, int *y) {
  ICONINFO info;
  if (!cursor || !GetIconInfo(cursor, &info)) {
    return 0;
  }
  BITMAP bitmap = {0};
  int width = info.hbmColor && GetObject(info.hbmColor, sizeof bitmap, &bitmap)
                  ? bitmap.bmWidth
                  : 0;
  *x = (int)info.xHotspot;
  *y = (int)info.yHotspot;
  DeleteObject(info.hbmColor);
  DeleteObject(info.hbmMask);
  return width;
}

int main(void) {
  setvbuf(stdout, NULL, _IONBF, 0);
  for (int kind = 0; kind < CURSOR_KINDS; kind++) {
    HCURSOR cursor = windows_cursor(kind, 96);
    if ((kind == CURSOR_NONE) != !cursor) {
      printf("FAIL cursor: %s\n", style_cursor_name(kind));
      failures++;
    }
  }
  check(!failures, "every keyword has a pointer, and none has none");
  check(windows_cursor(CURSOR_COL_RESIZE, 96) != windows_cursor(CURSOR_EW_RESIZE, 96) &&
            windows_cursor(CURSOR_ROW_RESIZE, 96) !=
                windows_cursor(CURSOR_NS_RESIZE, 96) &&
            windows_cursor(CURSOR_COL_RESIZE, 96) != windows_cursor(CURSOR_AUTO, 96),
        "col-resize and row-resize differ from the sizing arrows");
  check(
      windows_cursor(CURSOR_EW_RESIZE, 96) == LoadCursorW(NULL, (LPCWSTR)IDC_SIZEWE) &&
          windows_cursor(CURSOR_NWSE_RESIZE, 96) ==
              LoadCursorW(NULL, (LPCWSTR)IDC_SIZENWSE) &&
          windows_cursor(CURSOR_MOVE, 96) == LoadCursorW(NULL, (LPCWSTR)IDC_SIZEALL) &&
          windows_cursor(CURSOR_PROGRESS, 96) ==
              LoadCursorW(NULL, (LPCWSTR)IDC_APPSTARTING),
      "the other keywords use the system's pointers as Chrome does");

  static const unsigned dpis[] = {96, 120, 144, 192};
  for (size_t d = 0; d < sizeof dpis / sizeof *dpis; d++) {
    const int want = GetSystemMetricsForDpi(SM_CXCURSOR, dpis[d]);
    int sized = 1;
    for (int kind = 0; kind < CURSOR_KINDS; kind++) {
      const CursorPicture *picture = cursor_picture(kind);
      int x, y;
      if (picture && (measure(windows_cursor(kind, dpis[d]), &x, &y) != want || x < 0 ||
                      y < 0 || x >= want || y >= want)) {
        printf("FAIL size of %s at %u dpi\n", style_cursor_name(kind), dpis[d]);
        sized = 0;
      }
    }
    char what[96];
    snprintf(what, sizeof what, "drawn pointers are %d pixels at %u dpi", want,
             dpis[d]);
    check(sized, what);
  }

  static uint32_t one[64 * 64], other[64 * 64];
  int inked = 1;
  for (int kind = 0; kind < CURSOR_KINDS; kind++) {
    const CursorPicture *picture = cursor_picture(kind);
    if (!picture) {
      continue;
    }
    cursor_paint(picture, 32, one);
    const Inks small = inks(one, 32);
    cursor_paint(picture, 48, other);
    const Inks large = inks(other, 48);
    const double grown =
        (double)(large.black + large.white) / (small.black + small.white);
    if (small.clear < 200 || small.black < 10 || small.white < 10 || grown < 2.1 ||
        grown > 2.4) {
      printf("FAIL picture of %s: %d clear, %.0f black, %.0f white, %.2f times at 48\n",
             style_cursor_name(kind), small.clear, small.black, small.white, grown);
      inked = 0;
    }
  }
  check(inked, "each picture is black and white on clear, and grows with the size");

  cursor_paint(cursor_picture(CURSOR_COL_RESIZE), 32, one);
  cursor_paint(cursor_picture(CURSOR_ROW_RESIZE), 32, other);
  int turned = 1;
  for (int y = 0; y < 32; y++) {
    for (int x = 0; x < 32; x++) {
      turned &= one[y * 32 + x] == other[x * 32 + y];
    }
  }
  /* Black bars beside the hot spot, black arrow heads at the sides. */
  check(turned && one[16 * 32 + 13] == 0xff000000 && one[16 * 32 + 18] == 0xff000000 &&
            one[16 * 32 + 5] == 0xff000000 && one[16 * 32 + 26] == 0xff000000 &&
            one[2 * 32 + 2] == 0,
        "row-resize is col-resize turned, two bars between arrows");
  cursor_paint(cursor_picture(CURSOR_ZOOM_IN), 32, one);
  cursor_paint(cursor_picture(CURSOR_ZOOM_OUT), 32, other);
  check(memcmp(one, other, 32 * 32 * sizeof *one) && one[10 * 32 + 12] == 0xff000000 &&
            other[10 * 32 + 12] == 0xffffffff,
        "zoom-in has a plus where zoom-out has none");
  printf(failures ? "%d checks failed\n" : "all cursor checks passed\n", failures);
  return failures != 0;
}
