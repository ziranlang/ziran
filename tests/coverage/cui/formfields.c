#include "scenes.h"

static const char *names[] = {"First", "Second", "Last"},
                  *icons[] = {CUI_ICON_PLUS, CUI_ICON_CHECK, CUI_ICON_X};

static void entry(cui_ctx *ui) {
#define INPUT(field, value)                                                            \
  SHOW(cui_input_opts.field, char buf[24] = ""; cui_input_opts o = {0};                \
       if (alt) o.field = value; cui_input_ex(ui, "draft", buf, sizeof buf, &o))
  INPUT(label, "Subject");
  INPUT(hint, "Required");
  INPUT(error, "Too short");
  INPUT(icon, CUI_ICON_PLUS);
  INPUT(prefix, "USD");
  INPUT(suffix, "kg");
  INPUT(placeholder, "Search");
  INPUT(size, CUI_SIZE_LG);
  SHOW(cui_input_opts.clearable, char buf[24] = "Draft";
       cui_input(ui, "name", buf, sizeof buf, .clearable = alt));
#define NUM(field, value)                                                              \
  SHOW(cui_number_opts.field, double v = 3; cui_number_opts o = {0};                   \
       if (alt) o.field = value; cui_number_ex(ui, "num", &v, 0, 5, &o))
  NUM(label, "Duration");
  NUM(suffix, "sec");
  NUM(width, CUI_PX(240));
  NUM(disabled, true);
  SHOW(cui_date_opts.label, cui_date d = {2025, 11, 2};
       cui_date_picker(ui, "date", &d, .label = alt ? "Date" : NULL));
  SHOW(cui_date_opts.width, cui_date d = {2025, 11, 2};
       cui_date_picker(ui, "date", &d, .width = CUI_PX(alt ? 360 : 230)));
  SHOW(cui_date_opts.placeholder, cui_date d = {0};
       cui_date_picker(ui, "date", &d, .placeholder = alt ? "Today" : "Pick day"));
  SHOW(cui_check_opts.description, bool checked = false; cui_checkbox(
           ui, "Edit", &checked, .description = alt ? "Enable changes" : NULL));
  SHOW(cui_check_opts.indeterminate, bool checked = true;
       cui_checkbox(ui, "Edit", &checked, .indeterminate = alt));
  SHOW(cui_select_opts.placeholder, int i = -1;
       cui_select(ui, "list", names, 3, &i, .placeholder = alt ? "Pick fruit" : NULL));
  SHOW(cui_select_opts.icons, int i = 1;
       cui_select(ui, "list", names, 3, &i, .icons = alt ? icons : NULL));
  SHOW(cui_segmented_opts.icons, int i = 1;
       cui_segmented(ui, "seg", names, 3, &i, .icons = alt ? icons : NULL));
  SHOW(cui_tabs_opts.icons, int i = 1;
       cui_tabs(ui, "tabs", names, 3, &i, .icons = alt ? icons : NULL));
  SHOW(cui_tile_opts.icon, bool on = true; cui_control_tile(
           ui, "Sound", &on, .icon = alt ? CUI_ICON_PLUS : CUI_ICON_CHECK));
  SHOW(cui_time_dial, int hour = alt ? 9 : 2, minute = 10;
       cui_time_dial(ui, "time", &hour, &minute, 220));
  puts("fields cui_input_opts cui_date cui_date_picker cui_date_picker_ex "
       "cui_date_opts cui_tile_opts");
}

static void choices(cui_ctx *ui) {
#define CARD(field, value)                                                             \
  SHOW(cui_choice.field,                                                               \
       cui_choice choices[] = {{.title = "Plain"}, {.title = "Large"}};                \
       if (alt) choices[0].field = value; int i = 1;                                   \
       cui_radio_cards(ui, "choice", choices, 2, &i))
  CARD(icon, CUI_ICON_PLUS);
  CARD(description, "No extras");
  CARD(title, "Simple");
  CARD(badge, "Default");
  SHOW(cui_radio_cards_opts.columns,
       cui_choice choices[] = {{.title = "Plain"}, {.title = "Large"}};
       int i = 1;
       cui_radio_cards(ui, "choice", choices, 2, &i, .columns = alt ? 1 : 2));
  SHOW(cui_radio_group, int i = alt; cui_radio_group(ui, "radio", names, 3, &i));
  SHOW(cui_nav_section, if (alt) cui_nav_section(ui, "Files");
       cui_nav_item(ui, "Home"));
  SHOW(cui_nav_opts.selected, cui_nav_item(ui, "Home", .selected = alt));
  SHOW(cui_nav_opts.icon, cui_nav_item(ui, "Home", .icon = alt ? CUI_ICON_PLUS : NULL));
  SHOW(cui_nav_opts.badge, cui_nav_item(ui, "Home", .badge = alt ? "New" : NULL));
#define BAR(name, ...)                                                                 \
  SHOW(                                                                                \
      name, cui_tab_bar_item tabs[] = {{CUI_ICON_PLUS, "New", 0},                      \
                                       {CUI_ICON_CHECK, "Done", 0}};                   \
      int i = 1; cui_tab_bar_opts o = {0};                                             \
      if (alt) { __VA_ARGS__; } cui_tab_bar_ex(ui, "bar", tabs, 2, &i, &o))
  BAR(cui_tab_bar_item.label, tabs[0].label = "Tab");
  BAR(cui_tab_bar_item.icon, tabs[0].icon = CUI_ICON_X);
  BAR(cui_tab_bar_item.badge, tabs[0].badge = 4);
  BAR(cui_tab_bar_opts.labels_on_selected_only, o.labels_on_selected_only = true);
  SHOW(cui_breadcrumb, cui_breadcrumb(ui, names, alt ? 3 : 2));
  SHOW(cui_stepper, cui_stepper(ui, names, 3, alt ? 2 : 1));
  SHOW(cui_pagination, int i = alt ? 2 : 4; cui_pagination(ui, "page", &i, 9));
  puts("choices cui_radio_cards cui_radio_cards_ex cui_radio_cards_opts cui_choice "
       "cui_tab_bar_item cui_tab_bar_opts cui_nav_item cui_nav_item_ex cui_nav_opts");
}

static void notices(cui_ctx *ui) {
#define NOTICE(field, value)                                                           \
  SHOW(cui_alert_opts.field, cui_alert_opts o = {0}; if (alt) o.field = value;         \
       cui_alert(ui, "Alert", .field = o.field))
  NOTICE(description, "Check your details");
  NOTICE(icon, CUI_ICON_PLUS);
  NOTICE(tone, CUI_TONE_DANGER);
  NOTICE(dismissible, true);
  SHOW(cui_empty_opts.description,
       cui_empty_state(ui, "Inbox", .description = alt ? "No mail" : NULL));
  SHOW(cui_empty_opts.action,
       cui_empty_state(ui, "Inbox", .action = alt ? "Send" : NULL));
  SHOW(cui_empty_opts.icon,
       cui_empty_state(ui, "Inbox", .icon = alt ? CUI_ICON_PLUS : NULL));
#define EXPAND(field, value)                                                           \
  SHOW(                                                                                \
      cui_expandable_card_opts.field, bool open = true;                                \
      cui_expandable_card_opts o = {.badge = "2"}; if (alt) o.field = value;           \
      if (cui_expandable_card_begin(ui, "Files", &open, &o)) {                         \
        cui_text(ui, "New");                                                           \
        cui_expandable_card_end(ui);                                                   \
      })
  EXPAND(description, "Open files");
  EXPAND(icon, CUI_ICON_CHECK);
  EXPAND(badge, "10 new");
  EXPAND(badge_tone, CUI_TONE_DANGER);
  SHOW(
      cui_expandable_card, bool open = alt;
      cui_expandable_card(ui, "Files", &open) { cui_text(ui, "New"); });
  SHOW(
      cui_accordion, bool open = alt;
      cui_accordion(ui, "Files", &open) { cui_text(ui, "New"); });
  SHOW(cui_avatar_group, cui_avatar_group(ui, names, 3, alt ? 2 : 3, 40));
  SHOW(cui_typing_indicator, cui_typing_indicator(ui, alt ? "Bob" : "Ann"));
  SHOW(cui_meter, cui_meter(ui, "Used", alt ? 40 : 80, 100, "GB"));
  SHOW(cui_progress_ring, cui_progress_ring(ui, "Used", alt ? .2f : .7f, 100));
  SHOW(cui_gauge, cui_gauge(ui, "Charge", alt ? .2f : .7f, 100));
  SHOW(cui_separator, cui_text(ui, "Top"); if (alt) cui_separator(ui);
       cui_text(ui, "Bottom"));
  SHOW(cui_code, cui_code(ui, alt ? "size_t" : "float"));
  SHOW(cui_icon,
       cui_icon(ui, alt ? CUI_ICON_PLUS : CUI_ICON_CHECK, 30, CUI_RGB(0xff0000)));
  SHOW(cui_kbd, cui_kbd(ui, alt ? "Ctrl+K" : "F5"));
  SHOW(cui_link, cui_link(ui, alt ? "About" : "Home"));
  SHOW(cui_secondary, cui_secondary(ui, alt ? "Notes" : "Tasks"));
  SHOW(cui_muted, cui_muted(ui, alt ? "Notes" : "Tasks"));
  puts("notices cui_alert cui_alert_ex cui_alert_opts cui_empty_state "
       "cui_empty_state_ex cui_empty_opts cui_expandable_card_opts "
       "cui_expandable_card_begin cui_expandable_card_end");
}

static void tags(cui_ctx *ui) {
  SHOW(cui_tag_opts.placeholder, char buf[64] = {0}; cui_tag_input(
           ui, "tags", buf, sizeof buf, .placeholder = alt ? "Languages" : NULL));
  SHOW(cui_tag_opts.label, char buf[64] = {0};
       cui_tag_input(ui, "tags", buf, sizeof buf, .label = alt ? "Tags" : NULL));
  SHOW(cui_tag_opts.width, char buf[64] = {0};
       cui_tag_input(ui, "tags", buf, sizeof buf, .width = CUI_PX(alt ? 300 : 500)));
  for (int i = 0; i < 3; i++) {
    char buf[64] = {0};
    int changes = 0;
    for (int f = 0; f < 5; f++) {
      cui_input_mouse_move(ui, 18, 16);
      if (f == 1 || f == 2) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      if (f == 3) {
        cui_input_text(ui, i == 2 ? "1234" : "a, b, c,");
      }
      begin(3100 + i);
      if (i == 2) {
        changes += cui_otp_input(ui, "otp", buf, 4);
      } else {
        changes += cui_tag_input(ui, "tags", buf, sizeof buf, .max_tags = i ? 2 : 0);
      }
      finish();
    }
    if (changes != 1) {
      fprintf(stderr, "input %d %d '%s'\n", i, changes, buf);
    }
    assert(changes == 1 && !strcmp(buf, i == 2 ? "1234" : i ? "a, b" : "a, b, c"));
  }
  const char *sample[] = {"", "aA!", "Eightabc", "Eightab1", "Eightab1!"};
  for (int i = 0; i < 5; i++) {
    begin(3110 + i);
    assert(cui_password_strength(ui, sample[i]) == i);
    finish();
  }
  puts("tag-entry cui_tag_input cui_tag_input_ex cui_tag_opts cui_tag_opts.max_tags "
       "cui_otp_input cui_password_strength");
}

static void clipboard(void *data, const char *text) {
  assert(!strcmp(text, "Selected text"));
  (*(int *)data)++;
}

static void buttons(cui_ctx *ui) {
  cui_input_mouse_move(ui, 670, 230);
  const cui_button_variant variants[] = {CUI_BUTTON_DEFAULT, CUI_BUTTON_SECONDARY,
                                         CUI_BUTTON_PRIMARY, CUI_BUTTON_LINK,
                                         CUI_BUTTON_GHOST};
  for (int i = 0; i < 5; i++) {
    for (int j = i + 1; j < 5; j++) {
      for (int k = 0; k < 2; k++) {
        begin(3200 + k);
        cui_button(ui, "Apply", .variant = variants[k ? j : i]);
        finish();
        if (!k) {
          memcpy(reference, surface, sizeof surface);
        }
      }
      assert((memcmp(reference, surface, sizeof surface) == 0) == (i == 0 && j == 1));
    }
  }
  SHOW(cui_button_opts.selected,
       cui_button(ui, "Apply", .selected = alt, .variant = CUI_BUTTON_GHOST));
  SHOW(
      cui_button_group,
      if (alt) {
        cui_button_group(ui) {
          cui_button(ui, "A");
          cui_button(ui, "B");
        }
      } else {
        cui_button(ui, "A");
        cui_button(ui, "B");
      });
  SHOW(cui_hold_opts.icon,
       cui_hold_button(ui, "Remove", .icon = alt ? CUI_ICON_PLUS : NULL));
  SHOW(cui_hold_opts.variant,
       cui_hold_button(ui, "Remove",
                       .variant = alt ? CUI_BUTTON_PRIMARY : CUI_BUTTON_DANGER));
  HOVER(cui_button_opts.tooltip, 15, 12,
        cui_button(ui, "Save", .tooltip = alt ? "Write" : "Commit"));
  HOVER(cui_button_opts.shortcut, 15, 12,
        cui_button(ui, "Save", .tooltip = "Write", .shortcut = alt ? "Ctrl+S" : NULL));
  int copied = 0;
  cui_set_platform(ui,
                   &(cui_platform_iface){.user = &copied, .set_clipboard = clipboard});
  for (int mode = 0; mode < 4; mode++) {
    cui_set_click_on_press(ui, mode == 1 || mode == 2);
    for (int f = 0; f < 3; f++) {
      cui_input_mouse_move(ui, 12, 14);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(3300 + mode);
      bool hit = false;
      if (mode == 3) {
        hit = cui_copy_button(ui, "copy", "Selected text");
      } else if (mode == 2) {
        cui_click_on_press_scope(ui, false) {
          hit = cui_button(ui, "Save");
        }
      } else {
        hit = cui_button(ui, "Save");
      }
      if (f == 1) {
        assert(cui_last_hovered(ui));
      }
      finish();
      assert(hit == (f == (mode == 1 ? 1 : 2)));
    }
  }
  assert(copied == 1);
  cui_set_platform(ui, NULL);
  for (int slow = 0; slow < 2; slow++) {
    int fired = 0;
    for (int f = 0; f < 12; f++) {
      cui_input_mouse_move(ui, 13, 15);
      if (f == 1 || f == 11) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(3400 + slow);
      fired += cui_hold_button(ui, "Hold", .duration = slow ? .5f : .05f);
      finish();
      if (f < 4) {
        assert(!fired);
      }
    }
    assert(fired == !slow);
  }
  puts("buttons cui_button_opts cui_button_opts.variant cui_button_variant "
       "CUI_BUTTON_DEFAULT CUI_BUTTON_SECONDARY CUI_BUTTON_GHOST CUI_BUTTON_PRIMARY "
       "CUI_BUTTON_LINK cui_button_group_begin cui_button_group_end cui_hold_opts "
       "cui_hold_opts.duration cui_hold_button cui_hold_button_ex cui_tooltip "
       "cui_copy_button cui_last_hovered cui_set_click_on_press "
       "cui_click_on_press_scope");
}

void formfields(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  entry(engine.ui);
  choices(engine.ui);
  notices(engine.ui);
  tags(engine.ui);
  buttons(engine.ui);
  zx_cui_engine_close(&engine);
}
