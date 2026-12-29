#include "engine.h"
#include <assert.h>
#include <stdio.h>

static unsigned char rgba[480][640][4];

static void begin(CuiEngine *e, cui_key key) {
  if (key) {
    cui_input_key(e->ui, key, true, 0);
    cui_input_key(e->ui, key, false, 0);
  }
  zx_cui_engine_begin(e, 640, 480, .03125f, false);
}

static void paint(CuiEngine *e) {
  zx_cui_engine_end(e);
  zx_cui_engine_render(e, rgba, 640, 480, 2560);
}

/* A 100 by 36 anchor at (240,180) and a 160 by 60 panel. The first
   child's origin is inset ten points from each panel edge. */
static void placements(CuiEngine *e) {
  cui_ctx *ui = e->ui;

  const struct {
    cui_placement placement;
    int x, y;
  } cases[] = {{CUI_PLACE_BOTTOM_START, 240, 222}, {CUI_PLACE_BOTTOM, 210, 222},
               {CUI_PLACE_BOTTOM_END, 180, 222},   {CUI_PLACE_TOP_START, 240, 114},
               {CUI_PLACE_TOP, 210, 114},          {CUI_PLACE_TOP_END, 180, 114},
               {CUI_PLACE_RIGHT_START, 346, 180},  {CUI_PLACE_LEFT_START, 74, 180},
               {CUI_PLACE_RIGHT, 346, 168},        {CUI_PLACE_LEFT, 74, 168}};

  for (int i = 0; i < 10; i++) {
    for (int f = 0; f < 4; f++) {
      begin(e, f == 3 ? CUI_KEY_ESCAPE : CUI_KEY_NONE);
      cui_box(ui, .pad_left = 240, .pad_top = 180) {
        cui_button(ui, "Open", .width = CUI_PX(100));
      }
      if (!f) {
        cui_popover_open(ui, "help");
      }
      if (f == 1) {
        cui_popover_close(ui, "help");
      }
      if (f == 2) {
        cui_popover_toggle(ui, "help");
      }
      cui_id first = 0, second = 0;
      cui_popover(ui, "help", .placement = cases[i].placement, .width = 160, .pad = 10,
                  .gap = 8) {
        first = cui_make_id(ui, "first");
        second = cui_make_id(ui, "second");
        cui_box(ui, .id = "first", .height = CUI_PX(16), .width = CUI_FILL,
                .bg = CUI_RGB(0x11aa44)) {
        }
        cui_box(ui, .id = "second", .height = CUI_PX(16), .width = CUI_FILL) {
        }
      }
      assert(cui_popover_is_open(ui, "help") == !(f % 2));
      paint(e);
      assert((first != 0) == !(f % 2));
      int x = cases[i].x + 10, y = cases[i].y + 10;
      if (first) {
        cui_rect a = cui_get_rect(ui, first), b = cui_get_rect(ui, second);
        if (a.x != x || a.y != y) {
          fprintf(stderr,
                  "placement cui_placement cui_popover_opts %d: %g,%g expected %d,%d\n",
                  i, a.x, a.y, x, y);
        }
        assert(a.x == x && a.y == y && a.w == 140 && b.y == y + 24);
      }
      unsigned char *p = rgba[y + 8][x + 12];
      assert((p[0] == 17 && p[1] == 170 && p[2] == 68) == !!first);
    }
  }
  puts("placement cui_popover cui_popover_begin cui_popover_end cui_popover_open "
       "cui_popover_close cui_popover_toggle cui_popover_is_open "
       "cui_popover_opts.width cui_popover_opts.gap cui_popover_opts.pad "
       "cui_popover_opts.placement CUI_PLACE_BOTTOM_START CUI_PLACE_BOTTOM "
       "CUI_PLACE_BOTTOM_END CUI_PLACE_TOP_START CUI_PLACE_TOP CUI_PLACE_TOP_END "
       "CUI_PLACE_RIGHT_START CUI_PLACE_LEFT_START CUI_PLACE_RIGHT CUI_PLACE_LEFT");
}

static void sheets(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const cui_side sides[] = {CUI_SIDE_RIGHT, CUI_SIDE_LEFT, CUI_SIDE_BOTTOM,
                            CUI_SIDE_TOP};
  const int points[][2] = {{600, 240}, {40, 240}, {320, 440}, {320, 40}};
  cui_theme_get(ui)->colors[CUI_TOKEN_SURFACE_RAISED] = CUI_RGB(0x208060);
  for (int i = 0; i < 4; i++) {
    bool open = true;
    for (int f = 0; f < 3; f++) {
      begin(e, f == 1 ? CUI_KEY_ESCAPE : CUI_KEY_NONE);
      bool submitted = false;
      cui_sheet(ui, "Inspector", &open, .side = sides[i], .size = 180,
                .description = "Details") {
        submitted = true;
      }
      paint(e);
      assert(submitted == (f < 2) && open == (f == 0));
      for (int k = 0; k < 4; k++) {
        unsigned char *p = rgba[points[k][1]][points[k][0]];
        assert((p[0] == 32 && p[1] == 128 && p[2] == 96) == (submitted && i == k));
      }
      if (!f) {
        int x = i == 0 ? 455 : i == 1 ? 185 : 320;
        int y = i == 2 ? 295 : i == 3 ? 185 : 240;
        assert(rgba[y][x][1] == 128);
        if (i < 2) {
          x += i == 0 ? -12 : 12;
        } else {
          y += i == 2 ? -12 : 12;
        }
        assert(rgba[y][x][1] != 128);
      }
    }
  }
  puts("sheets cui_side cui_sheet_opts cui_sheet cui_sheet_begin cui_sheet_end "
       "cui_sheet_opts.side "
       "cui_sheet_opts.size CUI_SIDE_RIGHT CUI_SIDE_LEFT CUI_SIDE_BOTTOM CUI_SIDE_TOP");
}

static void modal(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  bool open = false;
  cui_id opener = 0, save = 0;
  for (int f = 0; f < 6; f++) {
    if (f == 1) {
      cui_focus_id(ui, opener);
      open = true;
    }
    if (f == 2) {
      cui_focus_id(ui, save);
    }
    begin(e, f == 3 || f == 4 ? CUI_KEY_ESCAPE : CUI_KEY_NONE);
    cui_button(ui, "Edit");
    opener = cui_last_id(ui);
    bool submitted = false;
    cui_dialog(ui, "Settings", &open, .width = 320, .persistent = f < 4,
               .no_close_button = true) {
      submitted = true;
      cui_dialog_footer(ui) {
        cui_button(ui, "Save", .width = CUI_PX(80));
        save = cui_last_id(ui);
      }
    }
    paint(e);
    assert(open == (f > 0 && f < 4));
    assert(submitted == (f > 0 && f <= 4));
    if (submitted) {
      cui_rect r = cui_get_rect(ui, save);
      assert(r.x + r.w == 456 && r.y > 220);
      assert(rgba[240][162][1] == 128 && rgba[240][155][1] != 128);
    }
    if (f == 3) {
      assert(cui_focused_id(ui) == save);
    }
    if (f == 5) {
      assert(cui_focused_id(ui) == opener);
    }
  }
  puts("modal cui_dialog_opts cui_dialog cui_dialog_begin cui_dialog_end "
       "cui_dialog_opts.width "
       "cui_dialog_opts.persistent cui_dialog_footer cui_dialog_footer_begin "
       "cui_dialog_footer_end");
}

static void menus(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  cui_theme_get(ui)->colors[CUI_TOKEN_SURFACE_RAISED] = CUI_RGB(0xffffff);
  cui_theme_get(ui)->colors[CUI_TOKEN_DANGER] = CUI_RGB(0xff0000);
  for (int f = 0; f < 8; f++) {
    if (f == 1 || f == 2) {
      cui_input_mouse_move(ui, 12, 16);
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
    }
    begin(e, f == 4 || f == 6   ? CUI_KEY_ENTER
             : f == 3 || f == 5 ? CUI_KEY_DOWN
                                : CUI_KEY_NONE);
    cui_id disabled = 0, remove = 0;
    bool chosen = false;
    cui_menu(ui, "Actions", .width = 212, .icon_only = true, .icon = CUI_ICON_PLUS,
             .placement = CUI_PLACE_RIGHT_START) {
      cui_menu_label(ui, "Items");
      disabled = cui_make_id(ui, "Unavailable");
      assert(!cui_menu_item(ui, "Unavailable", .disabled = true));
      cui_menu_separator(ui);
      remove = cui_make_id(ui, "Remove");
      chosen =
          cui_menu_item(ui, "Remove", .danger = true, .text_size = 18, .checked = true);
    }
    paint(e);
    assert(!!remove == (f >= 2 && f <= 6) && chosen == (f == 6));
    if (remove) {
      cui_rect a = cui_get_rect(ui, disabled), b = cui_get_rect(ui, remove);
      assert(a.x == 48 && a.y > 30 && a.w == 200 && b.h == 38 && b.y == a.y + a.h + 9);
      int red = 0, check = 0;
      for (int y = b.y; y < b.y + b.h; y++) {
        for (int x = b.x; x < b.x + b.w; x++) {
          unsigned char *p = rgba[y][x];
          if (p[0] > 200 && p[1] < 100) {
            red++;
          }
          if (x > b.x + b.w - 30 && p[0] < 150) {
            check++;
          }
        }
      }
      assert(red > 20 && check > 4);
    }
  }
  puts("dropdown cui_menu_opts cui_menu_item_opts cui_menu cui_menu_begin cui_menu_end "
       "cui_menu_opts.icon_only "
       "cui_menu_opts.width cui_menu_opts.placement cui_menu_label cui_menu_separator "
       "cui_menu_item cui_menu_item_ex cui_menu_item_opts.disabled "
       "cui_menu_item_opts.danger cui_menu_item_opts.checked "
       "cui_menu_item_opts.text_size");
  for (int f = 0; f < 4; f++) {
    if (f == 1 || f == 2) {
      cui_input_mouse_move(ui, 86, 22);
      cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, f == 1);
    }
    begin(e, f == 3 ? CUI_KEY_ESCAPE : CUI_KEY_NONE);
    cui_button(ui, "Target", .width = CUI_PX(160));
    cui_id option = 0;
    cui_context_menu(ui, "context") {
      option = cui_make_id(ui, "Copy");
      assert(!cui_menu_item(ui, "Copy", .shortcut = "Ctrl C", .icon = CUI_ICON_PLUS));
    }
    paint(e);
    assert(!!option == (f == 1 || f == 2));
    if (option) {
      cui_rect r = cui_get_rect(ui, option);
      assert(r.x >= 86 && r.x < 100 && r.y >= 22 && r.y < 36);
      int icon = 0, hint = 0;
      for (int y = r.y; y < r.y + r.h; y++) {
        for (int x = r.x; x < r.x + r.w; x++) {
          if (rgba[y][x][1] < 190) {
            if (x < r.x + 27) {
              icon++;
            }
            if (x > r.x + 100) {
              hint++;
            }
          }
        }
      }
      assert(icon > 5 && hint > 10);
    }
  }
  puts("context cui_context_menu cui_context_menu_begin cui_context_menu_end "
       "CUI_MOUSE_RIGHT cui_menu_item_opts.shortcut cui_menu_item_opts.icon");
}

static void combo(CuiEngine *e) {
  cui_ctx *ui = e->ui;
  const char *cities[] = {"Lisbon", "Kyoto", "Asunción"};
  int index = 0;
  for (int f = 0; f < 10; f++) {
    cui_id trigger = cui_make_id(ui, "city");
    if (f == 1 || f == 8) {
      cui_focus_id(ui, trigger);
    }
    if (f == 3) {
      cui_input_text(ui, "yOt");
    }
    begin(e, f == 1 || f == 4 || f == 5 || f == 8 ? CUI_KEY_ENTER
             : f == 7                             ? CUI_KEY_ESCAPE
                                                  : CUI_KEY_NONE);
    bool changed =
        cui_select(ui, "city", cities, 3, &index, .label = "Destination",
                   .searchable = true, .width = CUI_PX(240), .disabled = f >= 8);
    paint(e);
    cui_rect r = cui_get_rect(ui, trigger);
    assert(r.w == 240 && r.y > 16);
    assert(changed == (f == 4) && index == (f >= 4));
    if (f == 2 || f == 6) {
      assert(cui_focused_id(ui) && cui_focused_id(ui) != trigger);
    }
    if (f == 4 || f == 7) {
      assert(cui_focused_id(ui) == trigger);
    }
    if (f == 9) {
      assert(!cui_focused_id(ui));
    }
  }
  puts("filter cui_select_opts cui_select cui_select_ex cui_select_opts.searchable "
       "cui_select_opts.width cui_select_opts.label cui_select_opts.disabled");
}

void overlays(void) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_set_reduced_motion(e.ui, true);
  cui_set_click_on_press(e.ui, false);
  placements(&e);
  sheets(&e);
  modal(&e);
  menus(&e);
  combo(&e);
  zx_cui_engine_close(&e);
}
