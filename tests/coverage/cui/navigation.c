#include "scenes.h"

static void keyboard(cui_ctx *ui) {
  const char *categories[] = {"Editing", "File"}, *other[] = {"Edit", "Navigation"};
  cui_keymap_binding keys[] = {{{0, CUI_KEY_F1}, "Help", 0},
                               {{CUI_MOD_CTRL, CUI_KEY_F1}, "Save", 1}};
#define MAP(name, ...)                                                                 \
  SHOW(                                                                                \
      name, cui_keymap_binding binds[] = {keys[0], keys[1]}; int mods = 0;             \
      cui_keymap_opts o = {.categories = categories,                                   \
                           .category_count = 2,                                        \
                           .mods = &mods};                                             \
      if (alt) { __VA_ARGS__; } cui_keymap_ex(ui, "keys", binds, 2, &o))
  MAP(cui_keymap_opts.categories, o.categories = other);
  MAP(cui_keymap_opts.category_count, o.category_count = 1);
  MAP(cui_keymap_opts.mods, mods = CUI_MOD_CTRL);
  MAP(cui_keymap_opts.width, o.width = CUI_PX(540));
  MAP(cui_keymap_opts.no_function_row, o.no_function_row = true);
  MAP(cui_keymap_binding.action, binds[0].action = "Go");
  MAP(cui_keymap_binding.category, binds[0].category = 1);
  MAP(cui_keymap_binding.combo, binds[0].combo.key = CUI_KEY_F2);
  for (int i = 0; i < 2; i++) {
    keys[1].combo.mods = i ? 0 : CUI_MOD_CTRL;
    for (int f = 0; f < 3; f++) {
      cui_input_mouse_move(ui, 110, 65);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(5010 + i);
      cui_keymap_result r = cui_keymap(ui, "hotkeys", keys, 2);
      finish();
      assert(r.conflicts == i);
      if (f == 2 && r.clicked != CUI_KEY_F1) {
        fprintf(stderr, "key=%d\n", r.clicked);
      }
      assert(r.clicked == (f == 2 ? CUI_KEY_F1 : CUI_KEY_NONE));
    }
  }
  puts("keys cui_keymap cui_keymap_ex cui_keymap_binding cui_keymap_opts "
       "cui_keymap_result cui_keymap_result.clicked cui_keymap_result.conflicts");
}

static void fields(cui_ctx *ui) {
#define KV(field, v)                                                                   \
  SHOW(cui_kv_editor_opts.field, cui_kv_pair pairs[3] = {{"Mode", "Debug", true}};     \
       int n = 1; cui_kv_editor_opts o = {0}; if (alt) o.field = v;                    \
       cui_kv_editor(ui, "env", pairs, &n, 3, .field = o.field))
  KV(no_secrets, true);
  KV(no_toggles, true);
  KV(read_only, true);
  KV(key_placeholder, "Name");
  KV(value_placeholder, "Contents");
  KV(width, CUI_PX(340));
  const char *options[] = {"Red", "Blue"}, *alt_names[] = {"Green", "Cyan"};
#define FILTER(field, v)                                                               \
  SHOW(cui_filter_field.field, uint32_t mask = 2;                                      \
       cui_filter_field item = {"Color", NULL, options, 2}; if (alt) item.field = v;   \
       cui_filter_bar(ui, "filter", &item, 1, &mask, NULL, 0))
  FILTER(icon, CUI_ICON_PLUS);
  FILTER(name, "Tint");
  FILTER(options, alt_names);
  FILTER(option_count, 1);
  SHOW(cui_response_status, cui_response_status(ui, alt ? 400 : 200, .25, 120));
  SHOW(cui_metric, cui_metric(ui, "Count", alt ? "10" : "11"));
  SHOW(
      cui_tree, bool open = alt;
      cui_tree(ui, "root", &open) { cui_text(ui, "child"); });
  puts("fields cui_kv_editor cui_kv_editor_ex cui_kv_editor_opts cui_filter_field "
       "cui_filter_bar");
}

static void paths(cui_ctx *ui) {
  const char *path[] = {"Home", "Docs", "Notes"};
  SHOW(cui_path_bar_opts.icon,
       cui_path_bar(ui, "p", path, 3, .icon = alt ? CUI_ICON_PLUS : NULL));
  SHOW(cui_path_bar_opts.menus, cui_path_bar(ui, "p", path, 3, .menus = alt));
  SHOW(cui_path_bar_opts.size,
       cui_path_bar(ui, "p", path, 3, .size = alt ? CUI_SIZE_SM : CUI_SIZE_LG));
  SHOW(cui_path_bar_opts.width,
       cui_path_bar(ui, "p", path, 3, .width = CUI_PX(alt ? 260 : 440)));
  for (int i = 0; i < 5; i++) {
    bool menu = false;
    for (int f = 0; f < 6; f++) {
      cui_input_mouse_move(ui, i == 0 ? 18 : i == 4 ? 64 : 460, 15);
      if (f == 1 || f == 2) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      if (i == 1 || i == 2) {
        if (f >= 4) {
          cui_input_key(ui, CUI_KEY_ENTER, f == 4, 0);
        }
      }
      begin(5060 + i);
      cui_path_bar_result r =
          cui_path_bar(ui, "path", path, 3, .menus = i == 4,
                       .text = i == 1 ? "/media" : NULL, .no_edit = i == 3);
      int parent = -1;
      if (cui_path_bar_menu_begin(ui, "path", &parent)) {
        assert(i == 4 && parent == 0);
        menu = true;
        cui_menu_item(ui, "Projects");
        cui_path_bar_menu_end(ui);
      }
      assert(r.clicked == (i == 0 && f == 2 ? 0 : -1));
      if (f == 3) {
        assert(r.editing == (i == 1 || i == 2));
      }
      if ((i == 1 || i == 2) && f == 4) {
        assert(r.submitted &&
               !strcmp(r.submitted, i == 1 ? "/media" : "Home/Docs/Notes"));
      } else {
        assert(!r.submitted);
      }
      finish();
    }
    assert(menu == (i == 4));
  }
  cui_input_key(ui, CUI_KEY_ESCAPE, true, 0);
  begin(5080);
  finish();
  cui_input_key(ui, CUI_KEY_ESCAPE, false, 0);
  FRAMES(cui_path_bar_opts.placeholder, 450, 18, 5,
         cui_path_bar(ui, "blank", path, 3, .text = "",
                      .placeholder = alt ? "Location" : "Enter path"));
  puts("paths cui_path_bar cui_path_bar_ex cui_path_bar_opts cui_path_bar_opts.text "
       "cui_path_bar_opts.no_edit cui_path_bar_menu_begin cui_path_bar_menu_end "
       "cui_path_bar_result cui_path_bar_result.clicked cui_path_bar_result.editing "
       "cui_path_bar_result.submitted");
}

static void commands(cui_ctx *ui) {
// Give the search caret the same blink phase in each rendering.
#define COMMAND(field, v)                                                              \
  do {                                                                                 \
    for (int pass = 0; pass < 3; pass++) {                                             \
      zx_cui_engine_close(&engine);                                                    \
      engine = (CuiEngine){0};                                                         \
      assert(zx_cui_engine_init(&engine));                                             \
      ui = engine.ui;                                                                  \
      cui_set_reduced_motion(ui, true);                                                \
      bool open = true;                                                                \
      cui_command cmd = {.title = "Run"};                                              \
      if (pass == 1)                                                                   \
        cmd.field = v;                                                                 \
      for (int f = 0; f < 3; f++) {                                                    \
        begin(1);                                                                      \
        cui_command_palette(ui, &open, &cmd, 1);                                       \
        finish();                                                                      \
      }                                                                                \
      check(pass, "cui_command." #field);                                              \
    }                                                                                  \
  } while (0)
  COMMAND(icon, CUI_ICON_PLUS);
  COMMAND(group, "Build");
  COMMAND(title, "Debug");
  COMMAND(shortcut, "F5");
  cui_command cmds[] = {{.title = "Close"}, {.title = "Inspect"}};
  bool open = true;
  for (int f = 0; f < 5; f++) {
    if (f == 2) {
      cui_input_text(ui, "insp");
    }
    if (f == 4) {
      cui_input_key(ui, CUI_KEY_ENTER, true, 0);
    }
    begin(5090);
    int chosen = cui_command_palette(ui, &open, cmds, 2);
    assert(chosen == (f == 4 ? 1 : -1) && open == (f != 4));
    assert(!strcmp(cui_command_palette_query(ui), f >= 2 && f < 4 ? "insp" : ""));
    finish();
  }
  puts("commands cui_command cui_command_palette cui_command_palette_query");
}

void navigation(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  keyboard(engine.ui);
  fields(engine.ui);
  paths(engine.ui);
  commands(engine.ui);
  zx_cui_engine_close(&engine);
}
