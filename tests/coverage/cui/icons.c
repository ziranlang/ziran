#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Each pinned macro must draw a distinct glyph, centered in its cell. Compare
   the icon API with explicit UTF-8 text placement and the opposite ink color. */
static const struct {
  const char *name, *glyph;
} icons[] = {

#include "icon-list.inc"
};

enum {
  count = sizeof icons / sizeof *icons,
  columns = 14,
  side = 40,
  size = 32,
  width = columns * side,
  height = ((count + columns - 1) / columns) * side
};

static void sheet(cui_ctx *ui, cui_rect box, void *user) {
  assert(box.w == width && box.h == height);
  cui_draw_rect(ui, box, CUI_CORNERS(0), CUI_RGB(0xffffff));
  for (int i = 0; i < count; i++) {
    int x = i % columns * side, y = i / columns * side;
    const char *glyph = icons[i].glyph;
    if (*(bool *)user) {
      int inset = (side - size) / 2;
      cui_draw_text(ui, CUI_FONT_ICONS, size, (cui_vec2){x + inset, y + inset},
                    CUI_RGB(0xff0000), glyph, strlen(glyph));
    } else {
      cui_draw_icon(ui, glyph, (cui_rect){x, y, side, side}, size, CUI_RGB(0x0000ff));
    }
  }
}

void icon_sheet(void) {
  static unsigned char pixels[height][width][4], masks[count][side][side];
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  for (int pass = 0; pass < 2; pass++) {
    bool text = pass != 0;
    zx_cui_engine_begin(&e, width, height, .016f, false);
    cui_canvas(e.ui, "icons", CUI_PX(width), CUI_PX(height), sheet, &text, sizeof text);
    zx_cui_engine_end(&e);
    assert(zx_cui_engine_render(&e, pixels, width, height, width * 4));
    for (int i = 0; i < count; i++) {
      int ink = 0;
      for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
          const unsigned char *p =
              pixels[i / columns * side + y][i % columns * side + x];
          assert(p[3] == 255 && p[text ? 0 : 2] == 255 && p[text ? 2 : 0] == p[1]);
          if (x == 0 || y == 0 || x == side - 1 || y == side - 1) {
            assert(p[1] == 255);
          }
          ink += p[1] < 128;
          if (text) {
            assert(masks[i][y][x] == p[1]);
          } else {
            masks[i][y][x] = p[1];
          }
        }
      }
      assert(ink >= 12);
      for (int j = 0; j < i; j++) {
        assert(memcmp(masks[i], masks[j], sizeof masks[i]) != 0);
      }
    }
  }
  zx_cui_engine_close(&e);
  printf("icon-sheet CUI_FONT_ICONS cui_draw_icon cui_draw_text");
  for (int i = 0; i < count; i++) {
    printf(" %s", icons[i].name);
  }
  putchar('\n');
}
