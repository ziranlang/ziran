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
  puts("mirrors cui_justify cui_box cui_box_begin cui_box_end cui_box.id cui_box.dir "
       "cui_box.width "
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

static unsigned char frame[200][320][4];

static void finish(CuiEngine *e) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, frame, 320, 200, sizeof frame[0]);
}

static void sizes(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_size widths[] = {CUI_FIT, CUI_PX(47), CUI_PCT(25), CUI_GROW(2)};
  cui_size_kind kinds[] = {CUI_SIZE_FIT, CUI_SIZE_FIXED, CUI_SIZE_PERCENT,
                           CUI_SIZE_GROW};
  float values[] = {0, 47, 25, 2};
  zx_cui_engine_begin(e, 320, 200, .016f, false);
  cui_row(ui, .width = CUI_PX(240), .height = CUI_PX(40), .align = CUI_ALIGN_START) {
    for (int i = 0; i < 4; i++) {
      assert(widths[i].kind == kinds[i] && widths[i].value == values[i]);
      const char *ids[] = {"fit", "fixed", "percent", "grow"};
      cui_box(ui, .id = ids[i], .width = widths[i], .height = CUI_PX(20)) {
        if (!i) {
          cui_box(ui, .width = CUI_PX(31), .height = CUI_PX(5)) {
          }
        }
      }
    }
    cui_box(ui, .id = "remaining", .width = CUI_FILL, .height = CUI_PX(10)) {
    }
  }
  cui_box(ui, .id = "minimum", .width = CUI_PX(10), .height = CUI_PX(10),
          .min_width = 60, .min_height = 35) {
  }
  cui_box(ui, .id = "maximum", .width = CUI_PX(150), .height = CUI_PX(100),
          .max_width = 90, .max_height = 50) {
  }
  finish(e);
  box(ui, "fit", 0, 0, 31, 20);
  box(ui, "fixed", 31, 0, 47, 20);
  box(ui, "percent", 78, 0, 60, 20);
  box(ui, "grow", 138, 0, 68, 20);
  box(ui, "remaining", 206, 0, 34, 10);
  box(ui, "minimum", 0, 40, 60, 35);
  box(ui, "maximum", 0, 75, 90, 50);
  puts("constraints cui_size cui_size_kind cui_size.kind cui_size.value CUI_FIT "
       "CUI_SIZE_FIT CUI_SIZE_FIXED CUI_SIZE_PERCENT CUI_SIZE_GROW cui_box.min_width "
       "cui_box.max_width cui_box.min_height cui_box.max_height");
}

static void cards(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  unsigned char edge[4], center[4];
  cui_dir dir = CUI_ROW;
  cui_align align = CUI_ALIGN_START;
  for (int i = 0; i < 3; i++) {
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_card(ui, .id = "row-card", .width = CUI_FILL, .max_width = 150,
             .height = CUI_PX(100), .dir = dir, .align = align, .gap = 5, .pad_x = 10,
             .pad_y = 8, .wrap = true, .selected = i == 1, .muted = i == 2) {
      cui_box(ui, .id = "first", .width = CUI_PX(60), .height = CUI_PX(20)) {
      }
      cui_box(ui, .id = "second", .width = CUI_PX(60), .height = CUI_PX(10)) {
      }
      cui_box(ui, .id = "third", .width = CUI_PX(60), .height = CUI_PX(10)) {
      }
    }
    cui_card(ui, .id = "small-card", .width = CUI_PX(30), .min_width = 90, .pad = 7) {
      cui_box(ui, .id = "child", .height = CUI_PX(12)) {
      }
    }
    finish(e);
    box(ui, "row-card", 0, 0, 150, 100);
    box(ui, "first", 10, 8, 60, 20);
    box(ui, "second", 75, 8, 60, 10);
    box(ui, "third", 10, 33, 60, 10);
    box(ui, "small-card", 0, 100, 90, 26);
    box(ui, "child", 7, 107, 76, 12);
    if (!i) {
      memcpy(edge, frame[0][75], 4);
      memcpy(center, frame[50][75], 4);
    } else if (i == 1) {
      assert(memcmp(edge, frame[0][75], 4) && !memcmp(center, frame[50][75], 4));
    } else {
      assert(memcmp(center, frame[50][75], 4) &&
             !memcmp(frame[0][75], frame[50][75], 4));
    }
  }
  for (int i = 0; i < 3; i++) {
    if (i) {
      zx_cui_engine_pointer(
          e, &(CuiPointerEvent){.action = i == 1 ? CUI_POINTER_DOWN : CUI_POINTER_UP,
                                .has_position = true,
                                .x = 50,
                                .y = 45});
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_card_opts opts = {.id = "interactive",
                          .hoverable = true,
                          .width = CUI_PX(120),
                          .height = CUI_PX(90)};
    assert(cui_card_begin(ui, &opts) == (i == 2));
    cui_card_end(ui);
    finish(e);
  }
  puts("cards cui_card cui_card_begin cui_card_end cui_card_opts cui_card_opts.id "
       "cui_card_opts.width cui_card_opts.height cui_card_opts.min_width "
       "cui_card_opts.max_width cui_card_opts.pad cui_card_opts.pad_x "
       "cui_card_opts.pad_y cui_card_opts.gap cui_card_opts.dir cui_card_opts.align "
       "cui_card_opts.wrap cui_card_opts.hoverable cui_card_opts.muted "
       "cui_card_opts.selected cui_dir cui_align");
}

static void scrolling(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const int offsets[] = {0, 24, 42, 42, 4, 0};
  for (int i = 0; i < 6; i++) {
    if (i == 1) {
      cui_scroll_to(ui, "list", 24);
    }
    if (i == 2 || i == 3) {
      cui_scroll_reveal(ui, "list", cui_make_id(ui, "four"));
    }
    if (i == 4) {
      cui_scroll_reveal(ui, "list", cui_make_id(ui, "one"));
    }
    if (i == 5) {
      cui_scroll_to(ui, "list", -10);
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_scroll(ui, .id = "list", .width = CUI_PX(120), .height = CUI_PX(54), .pad = 4,
               .gap = 4, .fade_edges = i == 1, .fade_color = CUI_RGB(0xff0000)) {
      const char *ids[] = {"one", "two", "three", "four", "five"};
      for (int j = 0; j < 5; j++) {
        cui_box(ui, .id = ids[j], .height = CUI_PX(20), .bg = CUI_RGB(0x000000)) {
        }
      }
    }
    finish(e);
    box(ui, "list", 0, 0, 120, 54);
    box(ui, "one", 4, 4 - offsets[i], 112, 20);
    box(ui, "four", 4, 76 - offsets[i], 112, 20);
    if (i == 1) {
      assert(frame[5][50][0] > 60 && !frame[5][50][1] && !frame[5][50][2]);
    }
    assert(frame[60][50][1] > 200);
  }
  puts("reveal cui_scroll cui_scroll_begin cui_scroll_end cui_scroll_to "
       "cui_scroll_reveal cui_scroll_opts cui_scroll_opts.id cui_scroll_opts.width "
       "cui_scroll_opts.height cui_scroll_opts.pad cui_scroll_opts.gap "
       "cui_scroll_opts.fade_edges cui_scroll_opts.fade_color");
  for (int i = 0; i < 3; i++) {
    if (i) {
      cui_input_mouse_move(ui, 35, 25);
      cui_input_scroll(ui, -1, 0);
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_scroll(ui, .id = "wide", .width = CUI_PX(120), .height = CUI_PX(70),
               .horizontal = true) {
      cui_box(ui, .id = "strip", .width = CUI_PX(200), .height = CUI_PX(30)) {
      }
    }
    finish(e);
    box(ui, "strip", i == 0 ? 0 : i == 1 ? -44 : -80, 0, 200, 30);
  }
  puts("sideways cui_scroll_opts.horizontal");
  for (int i = 0; i < 4; i++) {
    if (i % 2) {
      cui_input_mouse_move(ui, 35, 25);
      cui_input_scroll(ui, -1, -1);
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_box(ui, .id = i < 2 ? "vertical" : "both", .scroll_y = i < 2,
            .scroll_x = i >= 2, .width = CUI_PX(100), .height = CUI_PX(60)) {
      cui_box(ui, .id = "overflow", .width = CUI_PX(180), .height = CUI_PX(160)) {
      }
    }
    finish(e);
    box(ui, "overflow", i == 3 ? -44 : 0, i % 2 ? -44 : 0, 180, 160);
  }
  for (int clip = 0; clip < 2; clip++) {
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_box(ui, .width = CUI_PX(80), .height = CUI_PX(60), .clip = clip) {
      cui_box(ui, .width = CUI_PX(120), .height = CUI_PX(40), .bg = CUI_RGB(0x162132)) {
      }
    }
    finish(e);
    assert(frame[20][79][0] == 22 && (frame[20][80][0] == 22) == !clip);
  }
  puts("overflow cui_box.scroll_x cui_box.scroll_y cui_box.clip");
}

static void decoration(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  for (int i = 0; i < 6; i++) {
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_box(ui, .width = CUI_PX(100), .height = CUI_PX(100), .bg = CUI_RGB(0x134578),
            .border = 4, .border_color = CUI_RGB(0xe51c64), .radius = i == 4 ? 24 : 0,
            .radius_tl = i == 0 ? 24 : 0, .radius_tr = i == 1 ? 24 : 0,
            .radius_br = i == 2 ? 24 : 0, .radius_bl = i == 3 ? 24 : 0,
            .opacity = i == 5 ? .5f : 1) {
    }
    finish(e);
    if (i == 5) {
      assert(frame[50][50][0] > 125 && frame[50][50][0] < 140);
      continue;
    }
    assert(!memcmp(frame[50][50], "\x13\x45\x78\xff", 4));
    assert(!memcmp(frame[2][50], "\xe5\x1c\x64\xff", 4));
    assert(!memcmp(frame[5][50], frame[50][50], 4));
    for (int corner = 0; corner < 4; corner++) {
      int x = corner == 1 || corner == 2 ? 98 : 1, y = corner >= 2 ? 98 : 1;
      assert((memcmp(frame[y][x], frame[2][50], 4) != 0) == (i == 4 || i == corner));
    }
  }
  puts("corners cui_corners cui_box.bg cui_box.border cui_box.border_color "
       "cui_box.radius "
       "cui_box.radius_tl cui_box.radius_tr cui_box.radius_br cui_box.radius_bl "
       "cui_box.opacity");
  cui_elevation levels[] = {CUI_ELEVATION_NONE, CUI_ELEVATION_RESTING,
                            CUI_ELEVATION_RAISED, CUI_ELEVATION_FLOATING};
  int previous = -1;
  for (int i = 0; i < 4; i++) {
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_box(ui, .width = CUI_PX(100), .height = CUI_PX(100), .bg = CUI_RGB(0xffffff),
            .elevation = levels[i]) {
    }
    finish(e);
    int shadow = 0;
    for (int y = 100; y < 180; y++) {
      shadow += frame[y][300][0] - frame[y][50][0];
    }
    assert((shadow == 0) == (i == 0) && shadow > previous);
    previous = shadow;
  }
  puts("shadow-depth cui_box.elevation cui_elevation CUI_ELEVATION_NONE "
       "CUI_ELEVATION_RESTING CUI_ELEVATION_RAISED CUI_ELEVATION_FLOATING");
}

static void data_rows(CuiEngine *e);

void containers(void) {
  CuiEngine engine = {0};
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  cui_set_accent(engine.ui, CUI_ACCENT_BLUE);
  sizes(&engine);
  cards(&engine);
  scrolling(&engine);
  decoration(&engine);
  data_rows(&engine);
  zx_cui_engine_close(&engine);
}

static void data_rows(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  for (int f = 0; f < 5; f++) {
    int first, last, count = f == 4 ? 3 : 1000000;
    if (f == 2) {
      cui_scroll_to(ui, "window", 1000);
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_virtual_list(ui, "window", count, 20, CUI_PX(100), &first, &last) {
      if (f == 1) {
        assert(!first && last == 7);
      }
      if (f == 3) {
        assert(first == 48 && last == 57);
      }
      if (f == 4) {
        assert(!first && last == 3);
      }
      for (int n = first; n < last; n++) {
        cui_textf(ui, "Row %d", n);
      }
    }
    cui_box(ui, .id = "below", .height = CUI_PX(10), .width = CUI_PX(20)) {
    }
    zx_cui_engine_end(e);
    assert(cui_get_rect(ui, cui_make_id(ui, "below")).y == 100);
  }
  puts("virtual-shrink cui_virtual_list cui_virtual_list_begin cui_virtual_list_end");
  cui_set_click_on_press(ui, false);
  for (int tree = 0; tree < 2; tree++) {
    bool open = false;
    for (int f = 0; f <= 4; f++) {
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2);
      }
      cui_input_mouse_move(ui, 24, 14);
      zx_cui_engine_begin(e, 320, 200, .016f, false);
      bool visible = tree ? cui_tree_begin(ui, "Project", &open, NULL)
                          : cui_accordion_begin(ui, "Section", &open);
      if (tree) {
        assert(cui_tree_clicked(ui) == (f == 2 || f == 4));
      }
      assert(open == (f == 2 || f == 3) && visible == open);
      if (visible) {
        cui_text(ui, "Item");
        if (tree) {
          cui_tree_end(ui);
        } else {
          cui_accordion_end(ui);
        }
      }
      cui_box(ui, .id = "next", .height = CUI_PX(8)) {
      }
      zx_cui_engine_end(e);
      static float closed;
      float y = cui_get_rect(ui, cui_make_id(ui, "next")).y;
      if (!f) {
        closed = y;
      } else {
        assert(open ? y > closed : y == closed);
      }
    }
  }
  puts(
      "disclosure cui_tree_clicked cui_tree_end cui_accordion_begin cui_accordion_end");
  cui_table_column cols[] = {{.title = "Name", .width = CUI_PX(120)},
                             {.title = "Count",
                              .sortable = true,
                              .descending_first = true,
                              .align = CUI_TEXT_RIGHT}};
  cui_table_sort sort = {.column = -1};
  bool open = false;
  for (int f = 0; f <= 12; f++) {
    cui_input_mouse_move(ui, f < 3 ? 26 : 195, f <= 6 ? 18 : f <= 10 ? 55 : 98);
    if (f) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2);
    }
    zx_cui_engine_begin(e, 320, 200, .016f, false);
    cui_table(ui, "files", cols, 2, .sort = &sort, .selectable = true,
              .height = CUI_PX(170)) {
      bool changed = cui_table_group_row(ui, &open, .disabled = f <= 8);
      assert(changed == (f == 10) && open == (f >= 10));
      cui_table_cell_text(ui, "Folder");
      cui_table_cell_textf(ui, "%d", 12);
      if (open) {
        assert(cui_table_row(ui, false) == (f == 12));
        cui_table_cell(ui);
        cui_text(ui, "notes");
        cui_table_cell_text(ui, "2");
      }
    }
    zx_cui_engine_end(e);
    assert(sort.column == (f < 4 ? -1 : 1) && sort.descending == (f == 4 || f == 5));
    if (f == 11) {
      assert(cui_get_cursor(ui) == CUI_CURSOR_HAND);
    }
  }
  puts("table-sort cui_table_cell cui_table cui_table_begin_ex cui_table_end "
       "cui_table_column "
       "cui_table_column.width cui_table_column.sortable "
       "cui_table_column.descending_first cui_table_opts cui_table_opts.sort "
       "cui_table_opts.selectable cui_table_sort cui_table_sort.column "
       "cui_table_sort.descending cui_table_group_row cui_table_group_row_ex "
       "cui_table_group_row_opts cui_table_group_row_opts.disabled cui_table_row");
}
