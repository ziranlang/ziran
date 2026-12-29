#include "engine.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned char pixels[180][320][4], reference[180][320][4];

static void begin(CuiEngine *e) {
  zx_cui_engine_begin(e, 320, 180, .016f, false);
}

static void end(CuiEngine *e) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, pixels, 320, 180, sizeof pixels[0]);
}

static void positioning(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_text_align align[] = {CUI_TEXT_START, CUI_TEXT_CENTER, CUI_TEXT_END,
                            CUI_TEXT_LEFT, CUI_TEXT_RIGHT};
  const int centers[][5] = {{20, 100, 180, 20, 180}, {180, 100, 20, 20, 180}};
  for (int rtl = 0; rtl < 2; rtl++) {
    for (int a = 0; a < 5; a++) {
      begin(e);
      cui_text(ui, "MMM", .size = 22, .font = CUI_FONT_MONO, .color = CUI_RGB(0xf90000),
               .align = align[a], .width = CUI_PX(200),
               .direction = rtl ? CUI_DIRECTION_RTL : CUI_DIRECTION_LTR);
      end(e);
      int left = 320, right = -1, ink = 0;
      for (int y = 0; y < 50; y++) {
        for (int x = 0; x < 320; x++) {
          if (pixels[y][x][0] > 230 && pixels[y][x][1] < 40) {
            if (x < left) {
              left = x;
            }
            if (x > right) {
              right = x;
            }
            ink++;
          }
        }
      }
      assert(ink > 60 && right - left >= 34 && right - left <= 42);
      int center = (left + right) / 2;
      assert(center >= centers[rtl][a] - 3 && center <= centers[rtl][a] + 3);
    }
  }
  puts("text-position cui_text cui_text_ex cui_text_opts cui_text_opts.size "
       "cui_text_opts.color cui_text_opts.font cui_text_opts.align cui_text_opts.width "
       "cui_text_opts.direction cui_text_align CUI_TEXT_LEFT CUI_TEXT_RIGHT "
       "CUI_TEXT_START CUI_TEXT_END CUI_TEXT_CENTER CUI_FONT_MONO");
}

static void metrics(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  for (int pass = 0; pass < 3; pass++) {
    begin(e);
    cui_text_opts opts = {.width = CUI_PX(80),
                          .size = 20,
                          .line_height = pass == 2 ? 2 : 1.5f,
                          .nowrap = pass != 0};
    cui_text_ex(ui, "hello hello hello", &opts);
    cui_box(ui, .id = "after", .height = CUI_PX(2)) {
    }
    end(e);
    assert(cui_get_rect(ui, cui_make_id(ui, "after")).y == (pass == 0   ? 90
                                                            : pass == 1 ? 30
                                                                        : 40));
  }
  float widths[4];
  for (int i = 0; i < 4; i++) {
    begin(e);
    cui_row(ui, .width = CUI_FILL) {
      cui_text(ui, i % 2 ? "8888" : "1111", .tabular = i >= 2, .size = 24);
      cui_box(ui, .id = "mark", .width = CUI_PX(2), .height = CUI_PX(2)) {
      }
    }
    end(e);
    widths[i] = cui_get_rect(ui, cui_make_id(ui, "mark")).x;
  }
  assert(widths[0] < widths[1] && widths[2] == widths[3] && widths[2] > 0);
  puts("lines cui_text_opts.nowrap cui_text_opts.line_height cui_text_opts.tabular");
}

static void labels(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  assert(CUI_VERSION_MAJOR == 1 && CUI_VERSION_MINOR == 5 && CUI_VERSION_PATCH == 0 &&
         !strcmp(CUI_VERSION_STRING, "1.5.0"));
  for (int i = 0; i < 3; i++) {
    begin(e);
    if (i == 0) {
      cui_textf(ui, "v%d.%d.%d", CUI_VERSION_MAJOR, CUI_VERSION_MINOR,
                CUI_VERSION_PATCH);
    } else {
      cui_text(ui, i == 1 ? "v" CUI_VERSION_STRING : "v1.5.1");
    }
    cui_label(ui, i ? "Title##2" : "Title##1");
    end(e);
    if (i == 0) {
      memcpy(reference, pixels, sizeof pixels);
    } else {
      assert((memcmp(reference, pixels, sizeof pixels) == 0) == (i == 1));
    }
  }
  puts("version-label cui_label cui_textf CUI_VERSION_MAJOR CUI_VERSION_MINOR "
       "CUI_VERSION_PATCH CUI_VERSION_STRING");
  float last = 180;
  for (int i = 1; i <= 4; i++) {
    begin(e);
    cui_heading(ui, "Chapter", i);
    cui_box(ui, .id = "body", .height = CUI_PX(1)) {
    }
    end(e);
    float h = cui_get_rect(ui, cui_make_id(ui, "body")).y;
    assert(h > 10 && h < last);
    last = h;
  }
  puts("heading-scale cui_heading");
}

void typography(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  positioning(&e);
  metrics(&e);
  labels(&e);
  zx_cui_engine_close(&e);
}
