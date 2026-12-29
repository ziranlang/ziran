#include "scenes.h"
static const cui_grid_column col = {.title = "File", .width = 240};

static void edit(cui_ctx *ui, bool direct) {
  char text[32] = "Notes";
  for (int f = 0; f < 11; f++) {
    cui_input_mouse_move(ui, 80, 55);
    if (f >= 2 && f <= 5) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2 == 0);
    }
    if (f == 7) {
      cui_input_text(ui, "Draft");
    }
    if (f == 9 || f == 10) {
      cui_input_key(ui, direct ? CUI_KEY_ESCAPE : CUI_KEY_ENTER, f == 9, 0);
    }
    begin(5 + direct);
    int first, last;
    assert(cui_data_grid_begin(ui, "grid", &col, 1, 1, &first, &last));
    assert(first == 0 && last == 1);
    cui_data_grid_row(ui, 0);
    bool committed;
    if (direct) {
      cui_data_grid_cell(ui);
      committed = cui_data_grid_edit(ui, text, sizeof text);
    } else {
      committed = cui_data_grid_cell_edit(ui, text, sizeof text);
    }
    cui_data_grid_end(ui);
    finish();
    assert(committed == (f == 9 && !direct));
    assert(!strcmp(text, f < 7 || (direct && f >= 9) ? "Notes" : "Draft"));
  }
}

static void tree(cui_ctx *ui) {
  bool open = false;
  for (int f = 0; f < 4; f++) {
    cui_input_mouse_move(ui, 21, 55);
    if (f == 2 || f == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
    }
    begin(40);
    int first, last;
    assert(cui_data_grid_begin(ui, "tree", &col, 1, 1, &first, &last));
    cui_data_grid_row(ui, 0);
    cui_data_grid_cell(ui);
    assert(cui_tree_cell(ui, "Files", 0, true, &open, NULL) == (f == 3));
    cui_data_grid_end(ui);
    finish();
    assert(open == (f == 3));
  }
  cui_tree_node nodes[] = {{-1, -1, 1, 0}, {-1, -1, -1, 0}};
  for (int f = 0; f < 6; f++) {
    cui_input_mouse_move(ui, 80, 86);
    if (f == 2 || f == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_RIGHT, f == 2);
    }
    begin(41);
    cui_tree_table_begin(ui, "tree", &col, 1, nodes, 2);
    int row;
    while ((row = cui_tree_table_row(ui)) >= 0) {
      cui_tree_table_name(ui, row ? "Notes" : "Images", NULL);
    }
    cui_tree_table_end(ui);
    int node = -1;
    bool visible = false;
    cui_tree_table_menu(ui, "tree", &node) {
      visible = true;
      assert(node == 1);
      cui_menu_item(ui, "Rename");
    }
    finish();
    if (f < 2 || f >= 4) {
      assert(visible == (f >= 4));
    }
  }
  puts("tree-popup cui_tree_cell cui_tree_table_menu cui_tree_table_menu_begin "
       "cui_tree_table_menu_end");
}

static void json(cui_ctx *ui) {
  for (int f = 0; f < 6; f++) {
    cui_input_mouse_move(ui, 88, 44);
    if (f == 2 || f == 3) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
    }
    begin(20);
    assert(cui_json_view(ui, "json", f == 5 ? "{}" : "{\"name\":\"A\\nB\"}"));
    const char *path = cui_json_view_selected_path(ui, "json"),
               *value = cui_json_view_selected_value(ui, "json");
    if (f >= 3 && f < 5) {
      assert(path && !strcmp(path, "name"));
      assert(value && !strcmp(value, "A\nB"));
    } else if (f != 2) {
      assert(!path && !value);
    }
    finish();
  }
  puts("json-selection cui_json_view_selected_path cui_json_view_selected_value");
}

static void reveal(cui_ctx *ui) {
  cui_table_column c = {.title = "File", .width = CUI_PX(210)};
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 9; f++) {
      cui_input_mouse_move(ui, 75, 145);
      if (f == 7 || f == 8) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 7);
      }
      begin(320 + pass);
      int hit = -1;
      cui_table(ui, "scroll", &c, 1, .height = CUI_PX(170), .selectable = true) {
        for (int i = 0; i < 10; i++) {
          if (cui_table_row(ui, false)) {
            hit = i;
          }
          cui_table_cell_textf(ui, "File %d", i);
        }
        if (f == 2) {
          cui_table_reveal_row(ui, pass == 1 ? 9 : 0);
        }
      }
      finish();
      if (f == 8) {
        assert(hit == (pass == 1 ? 9 : 2));
      }
    }
  }
  puts("reveal cui_table_reveal_row");
}

// The pinned public header reserves selectable. Text must still pass clicks to its
// card.
static void reserved(cui_ctx *ui) {
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 5; f++) {
      cui_input_mouse_move(ui, 27, 22);
      if (f == 2 || f == 3) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      begin(600 + pass);
      cui_card_opts o = {.id = "card",
                         .hoverable = true,
                         .width = CUI_PX(180),
                         .height = CUI_PX(80),
                         .pad = 12};
      assert(cui_card_begin(ui, &o) == (f == 3));
      cui_text(ui, pass == 2 ? "Other text" : "Clickable label",
               .selectable = pass == 1);
      cui_card_end(ui);
      finish();
    }
    if (!pass) {
      memcpy(reference, surface, sizeof surface);
    } else {
      assert((memcmp(reference, surface, sizeof surface) != 0) == (pass == 2));
    }
  }
  puts("reserved-text cui_text_opts.selectable");
}

void grid_input(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  edit(engine.ui, false);
  edit(engine.ui, true);
  puts("grid-edit cui_data_grid_begin cui_data_grid_cell_edit cui_data_grid_edit");
  json(engine.ui);
  reveal(engine.ui);
  reserved(engine.ui);
  tree(engine.ui);
  zx_cui_engine_close(&engine);
}
