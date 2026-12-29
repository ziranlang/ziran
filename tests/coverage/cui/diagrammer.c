#include "scenes.h"

static void board_scene(cui_ctx *ui, cui_board_opts o, cui_board_item_opts item,
                        cui_board_link_opts link) {
  cui_node_view view = {0};
  cui_rect a = {60, 40, 160, 80}, b = {440, 170, 160, 80};
  assert(cui_board_begin_ex(ui, "flow", &view, &o));
  assert(cui_board_item_begin_ex(ui, 1, &a, &item));
  cui_text(ui, "Source");
  cui_board_item_end(ui);
  cui_board_item(ui, 2, &b) {
    cui_text(ui, "Target");
  }
  assert(!cui_board_link_ex(ui, 3, 1, 2, &link));
  cui_board_end(ui);
}

static void boards(cui_ctx *ui) {
  cui_board_opts o = {.height = CUI_PX(320)};
  cui_board_item_opts card = {0};
  cui_board_link_opts link = {0};
#define BOARD(field, v)                                                                \
  SHOW(cui_board_opts.field, cui_board_opts setting = o; if (alt) setting.field = v;   \
       board_scene(ui, setting, card, link))
  BOARD(width, CUI_PX(660));
  BOARD(height, CUI_PX(290));
  BOARD(no_grid, true);
  BOARD(minimap, true);
#define ITEM(field, v)                                                                 \
  SHOW(cui_board_item_opts.field, cui_board_item_opts setting = card;                  \
       if (alt) setting.field = v; board_scene(ui, o, setting, link))
  ITEM(fill, CUI_RGB(0xffcc11));
  ITEM(tone, CUI_TONE_SUCCESS);
  ITEM(border, CUI_RGB(0xdd3355));
  ITEM(border_width, 4);
  ITEM(radius, 30);
  ITEM(pad, 22);
  puts("canvas-items cui_board_opts cui_board_begin_ex cui_board_item_opts "
       "cui_board_item cui_board_item_begin_ex cui_board_item_end cui_board_end");
#define LINK(field, v)                                                                 \
  SHOW(cui_board_link_opts.field, cui_board_link_opts setting = link;                  \
       if (alt) setting.field = v; board_scene(ui, o, card, setting))
  LINK(path, CUI_BOARD_STRAIGHT);
  LINK(dash, CUI_BOARD_DASHED);
  LINK(start_cap, CUI_BOARD_CAP_ARROW);
  LINK(end_cap, CUI_BOARD_CAP_DOT);
  LINK(label, "Requires");
  LINK(width, 6);
  LINK(color, CUI_RGB(0x22bbcc));
  LINK(tone, CUI_TONE_DANGER);
  const cui_board_path paths[] = {CUI_BOARD_CURVE, CUI_BOARD_STRAIGHT, CUI_BOARD_ELBOW};
  const cui_board_dash dashes[] = {CUI_BOARD_SOLID, CUI_BOARD_DASHED, CUI_BOARD_DOTTED};
  const cui_board_cap caps[] = {CUI_BOARD_CAP_NONE, CUI_BOARD_CAP_ARROW,
                                CUI_BOARD_CAP_DOT};
  static unsigned char samples[3][180][300][4];
  for (int kind = 0; kind < 3; kind++) {
    for (int i = 0; i < 3; i++) {
      cui_board_link_opts variant = {.width = 4};
      if (kind == 0) {
        variant.path = paths[i];
      }
      if (kind == 1) {
        variant.dash = dashes[i];
      }
      if (kind == 2) {
        variant.end_cap = caps[i];
      }
      for (int f = 0; f < 3; f++) {
        begin(3000 + kind * 3 + i);
        board_scene(ui, o, card, variant);
        finish();
      }
      for (int y = 0; y < 180; y++) {
        memcpy(samples[i][y], surface[58 + y] + 180, sizeof samples[i][y]);
      }
      for (int j = 0; j < i; j++) {
        assert(memcmp(samples[i], samples[j], sizeof samples[i]));
      }
    }
  }
  puts("link-strokes cui_board_link_opts cui_board_link_ex cui_board_path "
       "cui_board_dash cui_board_cap CUI_BOARD_CURVE CUI_BOARD_STRAIGHT "
       "CUI_BOARD_ELBOW CUI_BOARD_SOLID CUI_BOARD_DASHED CUI_BOARD_DOTTED "
       "CUI_BOARD_CAP_NONE CUI_BOARD_CAP_ARROW CUI_BOARD_CAP_DOT");
}

static void nodes(cui_ctx *ui, cui_node_view *view, cui_node_editor_opts o,
                  cui_node_opts node, int type) {
  float x = 48, y = 64, dx = 420, dy = 140;
  assert(cui_node_editor_begin_ex(ui, "nodes", view, &o));
  assert(!cui_node_begin_ex(ui, 1, &x, &y, "Input", &node));
  cui_node_output(ui, 11, "Value", .type = type);
  cui_node_content(ui) {
    cui_text(ui, "Format");
  }
  cui_node_end(ui);
  assert(!cui_node_begin(ui, 2, &dx, &dy, "Result"));
  cui_node_input(ui, 22, "Source", .type = type);
  cui_node_end(ui);
  cui_node_link(ui, 31, 11, 22);
  cui_node_editor_end(ui);
}

static void editors(cui_ctx *ui) {
  cui_node_editor_opts o = {.height = CUI_PX(320)};
  cui_node_opts node = {0};
#define EDITOR(field, v)                                                               \
  SHOW(cui_node_editor_opts.field, cui_node_editor_opts setting = o;                   \
       if (alt) setting.field = v; cui_node_view view = {0};                           \
       nodes(ui, &view, setting, node, 1))
  EDITOR(width, CUI_PX(695));
  EDITOR(height, CUI_PX(287));
  EDITOR(no_grid, true);
  EDITOR(minimap, true);
  EDITOR(plain, true);
#define TRANSFORM(field, v)                                                            \
  SHOW(cui_node_view.field, cui_node_view view = {0}; if (alt) view.field = v;         \
       nodes(ui, &view, o, node, 1))
  TRANSFORM(x, 60);
  TRANSFORM(y, 35);
  TRANSFORM(zoom, .7f);
  SHOW(cui_node_opts.width, cui_node_view view = {0}; node.width = alt ? 275 : 184;
       nodes(ui, &view, o, node, 1));
  SHOW(cui_node_opts.icon, cui_node_view view = {0};
       node.icon = alt ? CUI_ICON_PLUS : NULL; nodes(ui, &view, o, node, 1));
  SHOW(cui_pin_opts.type, cui_node_view view = {0};
       nodes(ui, &view, o, node, alt ? 3 : 1));
  for (int i = 0; i < 2; i++) {
    cui_node_view a = {.zoom = i ? 6 : .05f}, b = a;
    begin(3110 + i);
    assert(cui_node_editor_begin(ui, "graph", &a, .min_zoom = .5f, .max_zoom = 1.5f));
    cui_node_editor_end(ui);
    finish();
    begin(3120 + i);
    assert(cui_board_begin(ui, "board", &b, .min_zoom = .6f, .max_zoom = 1.75f));
    cui_board_end(ui);
    finish();
    assert(a.zoom == (i ? 1.5f : .5f) && b.zoom == (i ? 1.75f : .6f));
  }
  puts("node-layout cui_node_editor_begin cui_node_editor_begin_ex cui_node_editor_end "
       "cui_node_editor_opts cui_node_editor_opts.min_zoom "
       "cui_node_editor_opts.max_zoom cui_board_begin cui_board_opts.min_zoom "
       "cui_board_opts.max_zoom cui_node_view cui_node_begin cui_node_begin_ex "
       "cui_node_end cui_node_opts cui_node_content cui_node_content_begin "
       "cui_node_content_end cui_node_input cui_node_input_ex cui_node_output "
       "cui_node_output_ex cui_pin_opts");
}

static void board_motion(cui_ctx *ui);

static void wiring(cui_ctx *ui);
static void board_events(cui_ctx *ui);

void diagrammer(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  boards(engine.ui);
  editors(engine.ui);
  board_motion(engine.ui);
  wiring(engine.ui);
  board_events(engine.ui);
  zx_cui_engine_close(&engine);
}

static void board_motion(cui_ctx *ui) {
  enum { MOVE, SNAP, LOCKED, READ_ONLY, RESIZE, FIXED, PAN, MARQUEE, MIDDLE };

  for (int mode = MOVE; mode <= MIDDLE; mode++) {
    cui_rect a = {60, 40, 160, 80};
    cui_node_view v = {0};
    for (int f = 0; f < 8; f++) {
      bool edge = mode == RESIZE || mode == FIXED;
      int x = edge          ? 218
              : mode >= PAN ? 25
                            : 105,
          y = edge          ? 118
              : mode >= PAN ? 20
                            : 75;
      if (f >= 3) {
        x += edge ? -114 : mode >= PAN ? 225 : 37;
        y += edge ? -62 : mode >= PAN ? 125 : 28;
      }
      cui_input_mouse_move(ui, x, y);
      if (f == 2 || f == 4) {
        cui_input_mouse_button(ui, mode == MIDDLE ? CUI_MOUSE_MIDDLE : CUI_MOUSE_LEFT,
                               f == 2);
      }
      if (f == 6 && mode <= READ_ONLY) {
        cui_input_key(ui, CUI_KEY_DELETE, true, 0);
        cui_input_key(ui, CUI_KEY_DELETE, false, 0);
      }
      begin(3300 + mode);
      assert(cui_board_begin(
          ui, "edit", &v, .height = CUI_PX(320), .snap = mode == SNAP ? 20 : 0,
          .read_only = mode == READ_ONLY, .drag_selects = mode >= MARQUEE));
      int deleted = -1;
      bool removed = cui_board_item_deleted(ui, &deleted);
      assert(removed == (f == 7 && (mode == MOVE || mode == SNAP)));
      if (removed) {
        assert(deleted == 1);
      }
      cui_board_item(ui, 1, &a, .locked = mode == LOCKED, .fixed_size = mode == FIXED,
                     .min_width = 90, .min_height = 55) {
        cui_text(ui, "Card");
      }
      if (f == 5) {
        assert(cui_board_selected(ui, 1) == (mode != PAN && mode != MIDDLE));
      }
      cui_board_end(ui);
      finish();
    }
    if (mode == MOVE) {
      assert(a.x == 97 && a.y == 68);
    }
    if (mode == SNAP) {
      assert(a.x == 100 && a.y == 60);
    }
    if (mode == LOCKED || mode == READ_ONLY) {
      assert(a.x == 60 && a.y == 40);
    }
    assert(a.w == (mode == RESIZE ? 90 : 160) && a.h == (mode == RESIZE ? 55 : 80));
    if (mode == PAN || mode == MIDDLE) {
      assert(v.x == 225 && v.y == 125);
    } else {
      assert(v.x == 0 && v.y == 0);
    }
  }
  puts("board-drag cui_board_selected cui_board_item_deleted cui_board_opts.snap "
       "cui_board_opts.drag_selects cui_board_opts.read_only "
       "cui_board_item_opts.locked cui_board_item_opts.fixed_size "
       "cui_board_item_opts.min_width cui_board_item_opts.min_height CUI_MOUSE_MIDDLE");
}

static void key(cui_ctx *ui, cui_key k) {
  cui_input_key(ui, k, true, 0);
  cui_input_key(ui, k, false, 0);
}

static void wiring(cui_ctx *ui) {
  for (int compatible = 0; compatible <= 1; compatible++) {
    cui_node_view v = {0};
    float x = 48, y = 64, dx = 420, dy = 140;
    bool connected = false;
    for (int f = 0; f <= 9; f++) {
      cui_input_mouse_move(ui,
                           f < 3   ? 232
                           : f < 6 ? 420
                                   : 95,
                           f < 3   ? 117
                           : f < 6 ? 193
                                   : 80);
      if (f == 2 || f == 4 || f == 6 || f == 7) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2 || f == 6);
      }
      if (f == 8) {
        key(ui, CUI_KEY_DELETE);
      }
      begin(3400 + compatible);
      assert(cui_node_editor_begin(ui, "graph", &v));
      int from = -1, to = -1, link = -1, node = -1;
      bool created = cui_node_link_created(ui, &from, &to);
      assert(created == (compatible && f == 4));
      if (created) {
        assert(from == 11 && to == 22 && !cui_node_link_created(ui, NULL, NULL));
        connected = true;
      }
      assert(cui_node_deleted(ui, &node) == (f == 8));
      if (f == 8) {
        assert(node == 1);
      }
      assert(cui_node_link_removed(ui, &link) == (f == 8 && compatible));
      if (f == 8 && compatible) {
        assert(link == 31);
        connected = false;
      }
      if (f < 8) {
        bool selected = cui_node_begin(ui, 1, &x, &y, "Input");
        if (f == 7) {
          assert(selected);
        }
        bool out = cui_node_output(ui, 11, "Value", .type = 1);
        assert(out == (compatible && f >= 5));
        cui_node_end(ui);
      }
      cui_node_begin(ui, 2, &dx, &dy, "Result");
      bool in = cui_node_input(ui, 22, "Source", .type = compatible ? 1 : 2);
      cui_node_end(ui);
      if (f == 5 || f == 9) {
        assert(in == (compatible && f == 5));
      }
      if (connected) {
        assert(!cui_node_link(ui, 31, 11, 22));
      }
      cui_node_editor_end(ui);
      finish();
    }
  }
  puts("connected-pins cui_node_link_created cui_node_link cui_node_link_removed "
       "cui_node_deleted");
}

static void board_events(cui_ctx *ui) {
  enum { CREATE, DROP, DISABLED, DELETE_LINK, ACTIVATE, EDIT, MENU_CARD, MENU_LINE };

  for (int mode = CREATE; mode <= MENU_LINE; mode++) {
    // Separate independent gestures by more than the double-click interval.
    for (int idle = 0; idle < 6; idle++) {
      zx_cui_engine_begin(&engine, W, H, .1f, false);
      zx_cui_engine_end(&engine);
    }
    cui_node_view v = {0};
    cui_rect a = {60, 40, 160, 80}, b = {440, 40, 160, 80};
    bool activated = false, menu = false, changed = false;
    char label[16] = "Text";
    for (int f = 0; f < 10; f++) {
      int x = mode <= DISABLED                        ? (f < 2          ? 180
                                                         : f < 4        ? 232
                                                         : mode == DROP ? 350
                                                                        : 480)
              : mode == ACTIVATE || mode == MENU_CARD ? 110
                                                      : 330;
      cui_input_mouse_move(ui, x, 80);
      if (f == 3 || f == 5 || (mode == ACTIVATE && (f == 6 || f == 7))) {
        cui_input_mouse_button(ui, mode >= MENU_CARD ? CUI_MOUSE_RIGHT : CUI_MOUSE_LEFT,
                               f == 3 || f == 6);
      }
      if (mode == DELETE_LINK && f == 6) {
        key(ui, CUI_KEY_DELETE);
      }
      if (mode == EDIT && f == 6) {
        cui_input_text(ui, "New label");
      }
      if (mode == EDIT && f == 7) {
        key(ui, CUI_KEY_ENTER);
      }
      if (mode >= MENU_CARD && f == 8) {
        key(ui, CUI_KEY_ESCAPE);
      }
      begin(3500 + mode);
      assert(cui_board_begin(ui, "diagram", &v, .no_connect = mode == DISABLED));
      int from = -1, to = -1, id = -1;
      float px = -1, py = -1;
      bool created = cui_board_link_created(ui, &from, &to);
      assert(created == (mode == CREATE && f == 5));
      if (created) {
        assert(from == 1 && to == 2);
      }
      bool dropped = cui_board_link_dropped(ui, &from, &px, &py);
      assert(dropped == (mode == DROP && f == 5));
      if (dropped) {
        assert(from == 1 && px == 350 && py == 80);
      }
      bool removed = cui_board_link_removed(ui, &id);
      assert(removed == (mode == DELETE_LINK && f == 7));
      if (removed) {
        assert(id == 3);
      }
      if (cui_board_activated(ui, &id, &px, &py)) {
        assert(id == 1 && px == 110 && py == 80 && !activated);
        activated = true;
      }
      if (cui_board_label_changed(ui, &id)) {
        assert(id == 3 && !changed);
        changed = true;
      }
      cui_board_item(ui, 1, &a) {
        cui_text(ui, "A");
      }
      cui_board_item(ui, 2, &b) {
        cui_text(ui, "B");
      }
      if (mode == EDIT) {
        cui_board_link(ui, 3, 1, 2, .label_edit = label, .label_cap = 6);
      } else if (mode == MENU_LINE || (mode == DELETE_LINK && f < 7)) {
        bool selected = cui_board_link(ui, 3, 1, 2);
        if (mode == DELETE_LINK && f == 5) {
          assert(selected);
        }
      }
      cui_board_end(ui);
      if (mode >= MENU_CARD) {
        cui_board_target target;
        cui_board_menu(ui, "diagram", &target) {
          menu = true;
          assert(target.item == (mode == MENU_CARD ? 1 : -1) &&
                 target.link == (mode == MENU_CARD ? -1 : 3));
          assert(target.x == x && target.y == 80);
          cui_text(ui, "Inspect");
        }
      }
      finish();
    }
    assert(activated == (mode == ACTIVATE));
    assert(menu == (mode >= MENU_CARD));
    assert(changed == (mode == EDIT));
    if (changed) {
      assert(!strcmp(label, "New l"));
    }
  }
  puts("board-events cui_board_opts.no_connect cui_board_link cui_board_link_created "
       "cui_board_link_dropped cui_board_link_removed cui_board_activated "
       "cui_board_label_changed cui_board_link_opts.label_edit "
       "cui_board_link_opts.label_cap cui_board_menu cui_board_menu_begin "
       "cui_board_menu_end cui_board_target cui_board_target.item "
       "cui_board_target.link cui_board_target.x cui_board_target.y");
}
