#include "scenes.h"

typedef struct {
  cui_window_frame frame;
  int calls;
  cui_window_button button;
} Window;

static bool get_frame(void *user, cui_window_frame *out) {
  *out = ((Window *)user)->frame;
  return true;
}

static void clicked(void *user, cui_window_button value) {
  Window *w = user;
  w->button = value;
  w->calls++;
}

static void windows(cui_ctx *ui) {
  Window w = {.frame.resizable = true};
  cui_platform_iface host = {
      .user = &w, .window_frame = get_frame, .window_button = clicked};
  cui_set_platform(ui, &host);
#define TITLE(field, v)                                                                \
  SHOW(cui_title_bar_opts.field, cui_title_bar_opts o = {0}; if (alt) o.field = v;     \
       cui_title_bar(ui, "caption", .field = o.field){})
  TITLE(icon, CUI_ICON_PLUS);
  TITLE(title, "Workshop");
  TITLE(no_border, true);
  TITLE(no_window_buttons, true);
  const int x[] = {705, 751, 751, 797, 751};
  const cui_window_button expected[] = {
      CUI_WINDOW_BUTTON_MINIMIZE, CUI_WINDOW_BUTTON_MAXIMIZE, CUI_WINDOW_BUTTON_RESTORE,
      CUI_WINDOW_BUTTON_CLOSE, CUI_WINDOW_BUTTON_MINIMIZE};
  for (int i = 0; i < 5; i++) {
    w.calls = 0;
    w.frame.maximized = i == 2;
    w.frame.resizable = i != 4;
    for (int f = 0; f < 3; f++) {
      cui_input_mouse_move(ui, x[i], 20);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(10 + i);
      cui_title_bar(ui, "window", .title = "Preview") {
      }
      finish();
      if (!f) {
        cui_title_bar_hit hit = cui_title_bar_hit_test(ui, x[i], 20);
        assert(hit ==
               ((i == 1 || i == 2) ? CUI_TITLE_BAR_MAXIMIZE : CUI_TITLE_BAR_NONE));
        assert(cui_title_bar_hit_test(ui, 300, 20) == CUI_TITLE_BAR_CAPTION);
        assert(cui_title_bar_hit_test(ui, 300, 80) == CUI_TITLE_BAR_NONE);
      }
    }
    assert(w.calls == 1 && w.button == expected[i]);
  }
  cui_set_platform(ui, NULL);
  puts("caption cui_platform_iface cui_platform_iface.window_frame "
       "cui_platform_iface.window_button cui_window_frame cui_window_frame.maximized "
       "cui_window_frame.resizable cui_window_button CUI_WINDOW_BUTTON_MINIMIZE "
       "CUI_WINDOW_BUTTON_MAXIMIZE CUI_WINDOW_BUTTON_RESTORE CUI_WINDOW_BUTTON_CLOSE "
       "cui_title_bar cui_title_bar_begin cui_title_bar_end cui_title_bar_opts "
       "cui_title_bar_hit cui_title_bar_hit_test CUI_TITLE_BAR_MAXIMIZE "
       "CUI_TITLE_BAR_NONE CUI_TITLE_BAR_CAPTION");
}

static void strip(cui_ctx *ui, cui_toolbar_style style, bool border, bool group,
                  bool sep, bool space) {
  cui_toolbar(ui, "edit", .style = style, .no_border = !border) {
    if (group) {
      cui_toolbar_group_begin(ui);
    }
    cui_toolbar_button(ui, CUI_ICON_PLUS);
    if (group) {
      cui_toolbar_group_end(ui);
    }
    if (sep) {
      cui_toolbar_separator(ui);
    }
    if (space) {
      cui_toolbar_spacer(ui);
    }
    cui_toolbar_primary(ui, CUI_ICON_PLUS, .label = "Add");
  }
}

static void tools(cui_ctx *ui) {
  cui_input_mouse_move(ui, 700, 260);
  SHOW(CUI_TOOLBAR_GROUPED, strip(ui, alt ? CUI_TOOLBAR_GROUPED : CUI_TOOLBAR_PLAIN,
                                  true, true, false, false));
  SHOW(CUI_TOOLBAR_FLOATING, strip(ui, alt ? CUI_TOOLBAR_FLOATING : CUI_TOOLBAR_PLAIN,
                                   true, true, false, false));
  SHOW(cui_toolbar_opts.style,
       strip(ui, alt ? CUI_TOOLBAR_GROUPED : CUI_TOOLBAR_FLOATING, true, true, false,
             false));
  SHOW(cui_toolbar_opts.no_border,
       strip(ui, CUI_TOOLBAR_PLAIN, alt, false, false, false));
  SHOW(cui_toolbar_group_begin,
       strip(ui, CUI_TOOLBAR_GROUPED, true, alt, false, false));
  SHOW(cui_toolbar_separator, strip(ui, CUI_TOOLBAR_PLAIN, true, false, alt, false));
  SHOW(cui_toolbar_spacer, strip(ui, CUI_TOOLBAR_PLAIN, true, false, false, alt));
#define TOOL(field, v) SHOW(cui_tool_opts.field,cui_tool_opts o={0};if(alt)o.field=v;cui_toolbar(ui,"bar"){cui_toolbar_group(ui){cui_toolbar_button_ex(ui,CUI_ICON_PLUS,&o); \
  }                                                                                                                                                                          \
  })
  TOOL(label, "Add");
  TOOL(disabled, true);
  TOOL(flyout, true);
  TOOL(tone, CUI_TONE_DANGER);
  const char *items[] = {"Red", "Blue"}, *icons[] = {CUI_ICON_PLUS, CUI_ICON_CHECK};
  for (int i = 0; i < 5; i++) {
    int value = 0, n = 0;
    bool on = false;
    for (int f = 0; f < 3; f++) {
      cui_input_mouse_move(ui, i == 3 ? 48 : 18, 18);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(50 + i);
      cui_toolbar(ui, "action") {
        if (i < 2) {
          n += cui_toolbar_button(ui, CUI_ICON_PLUS, .toggle = &on, .disabled = i == 1);
        }
        if (i == 2) {
          n += cui_toolbar_primary(ui, CUI_ICON_PLUS);
        }
        if (i == 3) {
          n += cui_toolbar_radio(ui, "pick", icons, 2, &value, .labels = items);
        }
        if (i == 4) {
          n += cui_toolbar_cycle(ui, "next", items, 2, &value);
        }
      }
      finish();
    }
    if (n != (i != 1)) {
      fprintf(stderr, "tool %d clicks %d\n", i, n);
    }
    assert(n == (i != 1) && on == (i == 0) && value == (i >= 3));
  }
  puts("toolbars cui_toolbar cui_toolbar_begin cui_toolbar_end cui_toolbar_style "
       "CUI_TOOLBAR_PLAIN cui_toolbar_opts cui_toolbar_group cui_toolbar_group_end "
       "cui_toolbar_button cui_toolbar_button_ex cui_tool_opts cui_tool_opts.toggle "
       "cui_toolbar_primary cui_toolbar_primary_ex cui_toolbar_radio "
       "cui_toolbar_radio_ex cui_toolbar_radio_opts cui_toolbar_cycle "
       "cui_toolbar_cycle_ex cui_flyout_mark");
}

static void tabs(cui_ctx *ui) {
  cui_input_mouse_move(ui, 700, 260);
#define DOC(field, v)                                                                  \
  SHOW(cui_doc_tab.field, cui_doc_tab doc = {.title = "File"}; if (alt) doc.field = v; \
       int i = 0; cui_doc_tabs(ui, "tabs", &doc, 1, &i);)
  DOC(title, "Report");
  DOC(icon, CUI_ICON_PLUS);
  DOC(dirty, true);
  cui_doc_tab docs[] = {{.title = "First"}, {.title = "Second"}, {.title = "Third"}};
  for (int mode = 0; mode < 3; mode++) {
    int sel = 0;
    for (int f = 0; f < 5; f++) {
      if (f) {
        cui_input_key(ui, f < 3 ? CUI_KEY_TAB : CUI_KEY_W, f % 2, CUI_MOD_CTRL);
      }
      begin(80 + mode);
      cui_doc_tabs_result r = cui_doc_tabs(
          ui, "files", docs, 3, &sel, .shortcuts = mode != 0, .no_close = mode == 2);
      finish();
      assert(sel == (mode && f > 0));
      assert(r.changed == (mode && f == 1));
      assert(r.close == ((mode == 1 && f == 3) ? 1 : -1));
    }
  }
  for (int locked = 0; locked < 2; locked++) {
    int sel = 0;
    for (int f = 0; f < 5; f++) {
      cui_input_mouse_move(ui, f < 2 ? 25 : 305, 14);
      if (f == 1 || f == 4) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(85 + locked);
      cui_doc_tabs_result r =
          cui_doc_tabs(ui, "move", docs, 3, &sel, .no_reorder = locked);
      finish();
      bool moved = f == 4 && !locked;
      assert(r.move_from == (moved ? 0 : -1) && r.move_to == (moved ? 2 : -1));
    }
  }
  puts("documents cui_doc_tabs cui_doc_tabs_ex cui_doc_tab cui_doc_tabs_opts "
       "cui_doc_tabs_opts.shortcuts cui_doc_tabs_opts.no_close "
       "cui_doc_tabs_opts.no_reorder cui_doc_tabs_result cui_doc_tabs_result.changed "
       "cui_doc_tabs_result.close cui_doc_tabs_result.move_from "
       "cui_doc_tabs_result.move_to");
}

static void launchers(cui_ctx *ui) {
  cui_input_mouse_move(ui, 410, 30);
  SHOW(
      cui_dock_opts.magnify, cui_dock(ui, "scale", .magnify = alt ? 2 : 1) {
        cui_dock_item(ui, CUI_ICON_PLUS, "Add");
      });
  cui_input_mouse_move(ui, 710, 220);
  SHOW(
      cui_dock_opts.size, cui_dock(ui, "size", .size = alt ? 32 : 56) {
        cui_dock_item(ui, CUI_ICON_PLUS, "Add");
      });
  SHOW(
      cui_dock_separator, cui_dock(ui, "line") {
        cui_dock_item(ui, CUI_ICON_CHECK, "Done");
        if (alt) {
          cui_dock_separator(ui);
        }
        cui_dock_item(ui, CUI_ICON_PLUS, "Add");
      });
#define LAUNCH(field, v)                                                               \
  SHOW(                                                                                \
      cui_dock_item_opts.field, cui_dock_item_opts o = {0}; if (alt) o.field = v;      \
      cui_dock(ui, "launcher") { cui_dock_item_ex(ui, CUI_ICON_CHECK, "Inbox", &o); })
  LAUNCH(running, true);
  LAUNCH(badge, 24);
  LAUNCH(color, CUI_RGB(0xfa0826));
  puts("launchers cui_dock cui_dock_begin cui_dock_end cui_dock_opts cui_dock_item "
       "cui_dock_item_ex cui_dock_item_opts");
}

static void docking(cui_ctx *ui) {
  const char *horizontal = "dock1 h0.25([*Files],[*View])",
             *vertical = "dock1 v0.2([*Files],[*View])";
#define PANE(name, layoutstr, ...)                                                     \
  FRAMES(                                                                              \
      name, 0, 0, 5, char id[64]; snprintf(id, sizeof id, "%d/%d", __LINE__, pass);    \
      cui_dockspace_opts o = {.layout = layoutstr}; cui_dock_panel_opts a = {0};       \
      __VA_ARGS__; cui_dockspace_begin_ex(ui, id, &o);                                 \
      if (cui_dock_panel_begin_ex(ui, "Files", &(bool){true}, &a)) {                   \
        cui_text(ui, "Files");                                                         \
        cui_dock_panel_end(ui);                                                        \
      } cui_dock_panel(ui, "View", NULL) {                                             \
        cui_text(ui, "View");                                                          \
      } cui_dockspace_end(ui);)
  PANE(cui_dockspace_opts.layout, horizontal, if (alt) o.layout = vertical);
  PANE(cui_dockspace_opts.width, horizontal, if (alt) o.width = CUI_PX(530));
  PANE(cui_dockspace_opts.height, vertical, if (alt) o.height = CUI_PX(250));
  PANE(cui_dockspace_opts.min_panel_width, horizontal,
       if (alt) o.min_panel_width = 290);
  PANE(cui_dockspace_opts.min_panel_height, vertical,
       if (alt) o.min_panel_height = 155);
  PANE(cui_dock_panel_opts.icon, horizontal, if (alt) a.icon = CUI_ICON_CHECK);
  PANE(cui_dock_panel_opts.dirty, horizontal, a.dirty = alt);
  char saved[128], shortbuf[8];
  begin(499);
  cui_dockspace(ui, "single", .layout = "dock1 [*One]") {
    cui_dock_panel(ui, "One", NULL) {
      cui_text(ui, "One");
    }
  }
  finish();
  assert(cui_dock_save(ui, "single", saved, sizeof saved) > 0 &&
         !strcmp(saved, "dock1 [*One]"));
  for (int enable = 0; enable < 2; enable++) {
    const char *id = enable ? "on" : "off";
    const char *layout = "dock1 [*Files,View,-Hidden]";
    assert(cui_dock_load(ui, id, layout));
    assert(!cui_dock_load(ui, id, "dock1 h0.2([View],"));
    assert(cui_dock_save(ui, id, saved, sizeof saved) == strlen(layout) &&
           !strcmp(saved, layout));
    assert(cui_dock_save(ui, id, shortbuf, sizeof shortbuf) == strlen(layout) &&
           !strcmp(shortbuf, "dock1 ["));
    bool hidden = true;
    for (int f = 0; f < 7; f++) {
      cui_input_mouse_move(ui, 45, 90);
      if (f == 2 || f == 3) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2);
      }
      if (f == 4 || f == 5) {
        cui_input_key(ui, CUI_KEY_TAB, f == 4, CUI_MOD_CTRL);
      }
      begin(70 + enable);
      bool files = false, view = false;
      cui_dockspace_begin(ui, id, .shortcuts = enable);
      {
        cui_dock_panel(ui, "Files", NULL) {
          files = true;
        }
        if (cui_dock_panel_begin(ui, "View", NULL)) {
          view = true;
          cui_dock_panel_end(ui);
        }
        cui_dock_panel(ui, "Hidden", &hidden) {
          assert(false);
        }
      }
      cui_dockspace_end(ui);
      finish();
      if (f == 6) {
        assert(!hidden && view == enable && files != view);
      }
    }
  }
  puts("docking cui_dock_load cui_dock_save cui_dockspace_begin cui_dockspace "
       "cui_dockspace_begin_ex "
       "cui_dockspace_end cui_dockspace_opts cui_dockspace_opts.shortcuts "
       "cui_dock_panel cui_dock_panel_begin cui_dock_panel_begin_ex cui_dock_panel_end "
       "cui_dock_panel_opts");
}

static void inspect(cui_ctx *ui) {
  cui_input_mouse_move(ui, 730, 310);
  SHOW(
      cui_inspector_opts.width, float v = 4;
      cui_inspector(ui, "width", .width = CUI_PX(alt ? 350 : 580)) {
        cui_prop_float(ui, "Size", &v);
      });
  SHOW(
      cui_inspector_opts.label_width, float v = 4;
      cui_inspector(ui, "width", .label_width = alt ? 150 : 240) {
        cui_prop_float(ui, "Size", &v);
      });
  SHOW(cui_inspector_group, bool open = alt; int n = 5;
       assert(cui_inspector_begin(ui, "groups"));
       if (cui_inspector_group(ui, "Style", &open)) cui_prop_int(ui, "Lines", &n);
       cui_inspector_end(ui););
#define PROP(name, ...) SHOW(name, cui_inspector(ui, "props") { __VA_ARGS__; })
  PROP(cui_prop_opts.format, float v = 4.5f;
       cui_prop_float(ui, "Size", &v, .format = alt ? "%.4f" : "%.1f"));
  PROP(cui_prop_opts.suffix, int n = 12;
       cui_prop_int(ui, "Length", &n, .suffix = alt ? "cm" : NULL));
  PROP(cui_prop_opts.placeholder, char text[32] = {0}; cui_prop_text(
           ui, "Name", text, sizeof text, .placeholder = alt ? "Name" : NULL));
  PROP(cui_prop_opts.checkbox, bool b = true;
       cui_prop_bool(ui, "Visible", &b, .checkbox = alt));
  PROP(cui_prop_enum, const char *items[] = {"Left", "Right"}; int i = alt;
       cui_prop_enum(ui, "Align", items, 2, &i));
  PROP(cui_prop_color, cui_color c = alt ? CUI_RGB(0xea10ab) : CUI_RGB(0x20b9cd);
       cui_prop_color(ui, "Fill", &c));
  PROP(cui_prop_vec2, float v[] = {1, alt ? 48 : 24}; cui_prop_vec2(ui, "Size", v));
  PROP(cui_prop_vec3, float v[] = {1, 2, alt ? 48 : 24};
       cui_prop_vec3(ui, "Position", v));
  PROP(cui_prop_vec4, float v[] = {1, 2, 3, alt ? 48 : 24};
       cui_prop_vec4(ui, "Rotation", v));
  const float expected[] = {20, -12, 10, 0};
  for (int i = 0; i < 4; i++) {
    float v = 0;
    int changes = 0;
    for (int f = 0; f < 4; f++) {
      cui_input_mouse_move(ui, f < 2 ? 70 : i == 1 ? 30 : 110, 16);
      if (f == 1 || f == 3) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(400 + i);
      cui_inspector(ui, "drag") {
        changes += cui_prop_float(ui, "Length", &v, .min = -12, .max = 20,
                                  .step = i == 2 ? .25f : 1, .disabled = i == 3);
      }
      finish();
    }
    assert(v == expected[i] && changes == (i != 3));
  }
  puts("inspector cui_inspector cui_inspector_begin cui_inspector_begin_ex "
       "cui_inspector_end cui_inspector_opts cui_prop_opts cui_prop_opts.min "
       "cui_prop_opts.max cui_prop_opts.step cui_prop_opts.disabled cui_prop_float "
       "cui_prop_float_ex cui_prop_int cui_prop_int_ex cui_prop_bool cui_prop_bool_ex "
       "cui_prop_enum_ex cui_prop_color_ex cui_prop_text cui_prop_text_ex "
       "cui_prop_vec_ex");
}

static void tips(cui_ctx *ui) {
  HOVER(cui_doc_tab.tooltip, 22, 15,
        cui_doc_tab d = {.title = "Doc", .tooltip = alt ? "A.txt" : "B.md"};
        int n = 0; cui_doc_tabs(ui, "doc", &d, 1, &n));
  HOVER(
      cui_tool_opts.tooltip, 20, 16, cui_toolbar(ui, "bar") {
        cui_toolbar_button(ui, CUI_ICON_PLUS, .tooltip = alt ? "New tab" : "New file");
      });
  HOVER(
      cui_tool_opts.shortcut, 20, 16, cui_toolbar(ui, "bar") {
        cui_toolbar_button(ui, CUI_ICON_PLUS, .tooltip = "New",
                           .shortcut = alt ? "Ctrl+N" : NULL);
      });
  HOVER(
      cui_prop_opts.tooltip, 24, 14, float v = 6; cui_inspector(ui, "opts") {
        cui_prop_float(ui, "Length", &v, .tooltip = alt ? "Height" : "Width");
      });
}

void workspaces(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  windows(engine.ui);
  tools(engine.ui);
  tabs(engine.ui);
  launchers(engine.ui);
  docking(engine.ui);
  inspect(engine.ui);
  tips(engine.ui);
  zx_cui_engine_close(&engine);
}
