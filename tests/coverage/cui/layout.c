#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void box(cui_ctx *ui, const char *name, float x, float y, float w, float h) {
  cui_rect r = cui_get_rect(ui, cui_make_id(ui, name));
  if (r.x != x || r.y != y || r.w != w || r.h != h) {
    fprintf(stderr, "%s got %g %g %g %g, expected %g %g %g %g\n", name, r.x, r.y, r.w,
            r.h, x, y, w, h);
    assert(false);
  }
}

/* 200 points inside the padding, two controls of 40 and 60, gap 4.
   The remaining 96 points go to margins or spacing. */
static void rows(CuiEngine *e) {
  static const cui_justify modes[] = {CUI_JUSTIFY_START, CUI_JUSTIFY_CENTER,
                                      CUI_JUSTIFY_END, CUI_JUSTIFY_BETWEEN,
                                      CUI_JUSTIFY_AROUND};
  static const int starts[][2] = {{8, 52}, {56, 100}, {104, 148}, {8, 148}, {32, 124}};
  static const cui_align align[] = {CUI_ALIGN_START, CUI_ALIGN_CENTER, CUI_ALIGN_END,
                                    CUI_ALIGN_DEFAULT};
  static const int tops[] = {6, 26, 46, 26};
  cui_ctx *ui = e->ui;
  for (int rtl = 0; rtl < 2; rtl++) {
    for (int j = 0; j < 5; j++) {
      for (int a = 0; a < 4; a++) {
        zx_cui_engine_begin(e, 320, 200, 0.016f, false);
        cui_box(ui, .id = "bar", .width = CUI_PX(220), .height = CUI_PX(76),
                .dir = CUI_ROW,
                .direction = rtl ? CUI_DIRECTION_RTL : CUI_DIRECTION_LTR, .pad_left = 8,
                .pad_right = 12, .pad_top = 6, .pad_bottom = 10, .gap = 4,
                .justify = modes[j], .align = align[a]) {
          cui_box(ui, .id = "one", .width = CUI_PCT(20), .height = CUI_PX(20)) {
          }
          cui_box(ui, .id = "two", .width = CUI_PX(60), .height = CUI_PX(20)) {
          }
        }
        zx_cui_engine_end(e);
        box(ui, "bar", 0, 0, 220, 76);
        box(ui, "one", rtl ? 180 - starts[j][0] : starts[j][0], tops[a], 40, 20);
        box(ui, "two", rtl ? 160 - starts[j][1] : starts[j][1], tops[a], 60, 20);
      }
    }
  }
  puts("mirrors cui_box cui_box_begin cui_box_end cui_box.id cui_box.dir cui_box.width "
       "cui_box.height cui_box.pad_left cui_box.pad_right cui_box.pad_top "
       "cui_box.pad_bottom cui_box.gap cui_box.align cui_box.justify cui_box.direction "
       "CUI_ROW CUI_PCT CUI_DIRECTION_LTR CUI_DIRECTION_RTL CUI_ALIGN_START "
       "CUI_ALIGN_CENTER CUI_ALIGN_END CUI_ALIGN_DEFAULT CUI_JUSTIFY_START "
       "CUI_JUSTIFY_CENTER CUI_JUSTIFY_END CUI_JUSTIFY_BETWEEN CUI_JUSTIFY_AROUND");
}

static void responsive(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const int widths[] = {310, 204, 88};
  const int cells[] = {98, 98, 88};
  for (int i = 0; i < 3; i++) {
    zx_cui_engine_begin(e, widths[i], 200, 0.016f, false);
    cui_box(ui, .dir = CUI_GRID, .columns = 3, .min_column_width = 90, .gap = 8,
            .width = CUI_FILL) {
      cui_box(ui, .id = "a", .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "b", .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "c", .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "d", .height = CUI_PX(20)) {
      }
    }
    zx_cui_engine_end(e);
    box(ui, "a", 0, 0, cells[i], 20);
    box(ui, "b", i == 2 ? 0 : 106, i == 2 ? 28 : 0, cells[i], 20);
    box(ui, "c", i == 0 ? 212 : 0, i * 28, cells[i], 20);
    box(ui, "d", i == 1 ? 106 : 0, i == 2 ? 84 : 28, cells[i], 20);
  }
  zx_cui_engine_begin(e, 320, 200, 0.016f, false);
  cui_box(ui, .dir = CUI_COLUMN, .width = CUI_FILL, .align = CUI_ALIGN_STRETCH,
          .pad_x = 10, .pad_y = 6) {
    cui_row(ui, .width = CUI_FILL, .gap = 4) {
      cui_box(ui, .id = "fixed", .width = CUI_PX(52), .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "small", .width = CUI_GROW(1), .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "large", .width = CUI_GROW(2), .height = CUI_PX(20)) {
      }
    }
    cui_gap(ui, 10);
    cui_row(ui, .width = CUI_FILL) {
      cui_box(ui, .id = "left", .width = CUI_PX(18), .height = CUI_PX(20)) {
      }
      cui_spacer(ui);
      cui_box(ui, .id = "right", .width = CUI_PX(18), .height = CUI_PX(20)) {
      }
    }
    cui_box(ui, .id = "stretch", .height = CUI_PX(8)) {
    }
  }
  zx_cui_engine_end(e);
  box(ui, "fixed", 10, 6, 52, 20);
  box(ui, "small", 66, 6, 80, 20);
  box(ui, "large", 150, 6, 160, 20);
  box(ui, "left", 10, 36, 18, 20);
  box(ui, "right", 292, 36, 18, 20);
  box(ui, "stretch", 10, 56, 300, 8);
  puts("resize CUI_GRID cui_box.columns cui_box.min_column_width CUI_FILL CUI_COLUMN "
       "CUI_ALIGN_STRETCH cui_box.pad_x cui_box.pad_y cui_row cui_row_begin CUI_GROW "
       "cui_gap cui_spacer");
}

static void layers(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  zx_cui_engine_begin(e, 320, 200, 0.016f, false);
  cui_box(ui, .dir = CUI_STACK, .width = CUI_PX(160), .height = CUI_PX(80),
          .align = CUI_ALIGN_CENTER, .justify = CUI_JUSTIFY_CENTER) {
    cui_box(ui, .id = "back", .width = CUI_FILL, .height = CUI_FILL) {
    }
    cui_box(ui, .id = "front", .width = CUI_PX(80), .height = CUI_PX(40)) {
    }
  }
  cui_row(ui, .wrap = true, .gap = 6, .width = CUI_PX(126)) {
    cui_box(ui, .id = "w1", .width = CUI_PX(60), .height = CUI_PX(18)) {
    }
    cui_box(ui, .id = "w2", .width = CUI_PX(60), .height = CUI_PX(18)) {
    }
    cui_box(ui, .id = "w3", .width = CUI_PX(60), .height = CUI_PX(18)) {
    }
  }
  zx_cui_engine_end(e);
  box(ui, "back", 0, 0, 160, 80);
  box(ui, "front", 40, 20, 80, 40);
  box(ui, "w1", 0, 80, 60, 18);
  box(ui, "w2", 66, 80, 60, 18);
  box(ui, "w3", 0, 104, 60, 18);
  puts("layers CUI_STACK cui_box.wrap");
}

void layout(void) {
  CuiEngine engine = {0};
  assert(zx_cui_engine_init(&engine));
  rows(&engine);
  responsive(&engine);
  layers(&engine);
  zx_cui_engine_close(&engine);
}
