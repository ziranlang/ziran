#include "scenes.h"
#include <stdlib.h>
#include <time.h>

static bool equal(cui_color a, cui_color b) {
  return !memcmp(&a, &b, sizeof a);
}

static void themes(cui_ctx *ui) {
  cui_theme *t = cui_theme_get(ui);
  assert(t->radius_control == 10 && t->radius_panel == 14 && t->radius_surface == 18);
  assert(t->text_xs == 11 && t->text_sm == 12 && t->text_body == 13 &&
         t->text_lg == 15);
  assert(t->heading[0] == 36 && t->heading[1] == 28 && t->heading[2] == 22 &&
         t->heading[3] == 17);
  assert(equal(t->tone_amber, cui_token_color(ui, CUI_TOKEN_WARNING)) &&
         equal(t->tone_green, cui_token_color(ui, CUI_TOKEN_SUCCESS)));
  assert(equal(t->tone_rose, cui_oklch(.53f, .18f, 10, 1)) &&
         !equal(t->tone_rose, cui_token_color(ui, CUI_TOKEN_DANGER)));
  cui_shadow resting = t->shadow_resting[0], raised = t->shadow_raised[0],
             floating = t->shadow_floating[0];
  assert(resting.y == 1 && resting.blur == 2 && resting.spread == 0 &&
         resting.alpha == .035f);
  assert(raised.y == 6 && raised.blur == 18 && raised.spread == 0 &&
         raised.alpha == .065f);
  assert(floating.y == 12 && floating.blur == 32 && floating.spread == -4 &&
         floating.alpha == .12f);
  assert(equal(cui_token_color(ui, CUI_TOKEN_ACTIVE),
               cui_alpha(t->colors[CUI_TOKEN_FOREGROUND], .075f)));
  cui_accent accent = CUI_ACCENT_BLUE;
  cui_set_accent(ui, accent);
  begin(1);
  finish();
  assert(cui_get_accent(ui) == accent);
  assert(equal(
      cui_token_color(ui, CUI_TOKEN_FOCUS_RING),
      cui_mix(t->colors[CUI_TOKEN_ACCENT], t->colors[CUI_TOKEN_BACKGROUND], .45f)));
  puts("palette cui_accent cui_theme cui_theme.heading cui_theme.radius_control "
       "cui_theme.radius_panel cui_theme.radius_surface cui_theme.text_xs "
       "cui_theme.text_sm cui_theme.text_body cui_theme.text_lg cui_theme.tone_amber "
       "cui_theme.tone_green cui_theme.tone_rose cui_theme.shadow_resting "
       "cui_theme.shadow_raised cui_theme.shadow_floating cui_shadow cui_shadow.y "
       "cui_shadow.blur cui_shadow.spread cui_shadow.alpha CUI_TOKEN_ACTIVE "
       "CUI_TOKEN_FOCUS_RING");
  cui_input_mouse_move(ui, 14, 12);
  cui_theme base = *t;
#define CONTROL(token, widget, value)                                                  \
  SHOW(token, *t = base; cui_token slot = token;                                       \
       if (alt) t->colors[slot] = CUI_RGB(0xff00aa); bool on = value;                  \
       widget(ui, "Choice", &on));                                                     \
  *t = base
  CONTROL(CUI_TOKEN_CONTROL_THUMB, cui_switch, false);
  CONTROL(CUI_TOKEN_CONTROL_THUMB_ON, cui_switch, true);
  CONTROL(CUI_TOKEN_CONTROL_TRACK_HOVER, cui_switch, false);
  CONTROL(CUI_TOKEN_CONTROL_GLYPH, cui_checkbox, true);
  SHOW(cui_theme.font_scale, t->font_scale = alt ? 1.6f : 1; cui_text(ui, "Body"));
  for (int i = 0; i < 2; i++) {
    int mode = 0;
    bool changed = false;
    for (int f = 0; f < 3; f++) {
      cui_input_mouse_move(ui, i ? 42 : 12, 14);
      if (f) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      begin(100 + i);
      changed |= i ? cui_theme_switcher(ui, &mode, true) : cui_theme_toggle(ui);
      finish();
    }
    cui_theme_mode dark = cui_get_theme_mode(ui);
    assert(changed && dark == CUI_THEME_DARK && mode == i);
  }
  puts("switches cui_token cui_theme_switcher cui_theme_toggle cui_theme_mode");
}

static void metrics(cui_ctx *ui) {
  begin(350);
  cui_text_metrics a = cui_measure_text(ui, CUI_FONT_BODY, 20, "word", -1),
                   b = cui_measure_text(ui, CUI_FONT_BODY, 40, "wordy", 4),
                   c = cui_measure_text(ui, CUI_FONT_BODY, 20, "a\nb\nc", -1);
  assert(a.width > 10 && b.width > a.width * 1.8f && b.width < a.width * 2.2f &&
         b.width == cui_measure_text(ui, CUI_FONT_BODY, 40, "word", -1).width &&
         a.ascent > 0 && b.ascent == 2 * a.ascent);
  assert(a.descent < 0 && b.descent == 2 * a.descent && a.height == 29 &&
         a.line_height == 29 && c.height == 87 && c.line_height == 29);
  finish();
  puts("metrics cui_measure_text cui_text_metrics cui_text_metrics.width "
       "cui_text_metrics.ascent cui_text_metrics.descent cui_text_metrics.height "
       "cui_text_metrics.line_height");
  for (int lang = 0; lang < 2; lang++) {
    for (int i = 0; i < 3; i++) {
      cui_direction dirs[] = {CUI_DIRECTION_AUTO, CUI_DIRECTION_LTR, CUI_DIRECTION_RTL};
      begin(350 + i);
      cui_text(ui, lang ? "אב 123" : "Test", .direction = dirs[i], .width = CUI_PX(400),
               .align = CUI_TEXT_START);
      finish();
      if (!i) {
        memcpy(reference, surface, sizeof surface);
      } else {
        assert((!memcmp(reference, surface, sizeof surface)) == (lang == i - 1));
      }
    }
  }
  puts("auto-direction cui_direction CUI_DIRECTION_AUTO");
}

static void language(cui_ctx *ui) {
  cui_strings s = {.month = {"Enero"},
                   .month_short = {"Ene"},
                   .weekday = {"lunes"},
                   .weekday_short = {"lun"},
                   .weekday_min = {"Lu"},
                   .today = "Hoy"};
  assert(!cui_get_strings(ui));
  cui_set_strings(ui, &s);
  assert(cui_get_strings(ui) == &s);
  begin(501);
  assert(strstr(cui_cron_describe(ui, "0 9 * * 1"), "lunes"));
  finish();
  cui_strings change = {0};
  cui_set_strings(ui, &change);
#define LOCAL(field)                                                                   \
  SHOW(cui_strings.field, change = (cui_strings){0};                                   \
       if (alt) change.field[0] = s.field[0]; cui_date d = {2024, 1, 1};               \
       cui_month_calendar(ui, "month", &d, NULL, 0))
  LOCAL(month);
  LOCAL(weekday_short);
  SHOW(cui_strings.today, change = (cui_strings){.today = alt ? s.today : NULL};
       cui_date d = {2024, 1, 1}; cui_month_calendar(ui, "month", &d, NULL, 0));
  SHOW(cui_strings.weekday_min, change = (cui_strings){0};
       if (alt) change.weekday_min[0] = "XX"; cui_date d = {2024, 1, 1};
       cui_calendar(ui, "cal", &d));
  SHOW(cui_strings.month_short, change = (cui_strings){0};
       if (alt) change.month_short[0] = "Ene"; char cron[64] = "0 9 * * *";
       cui_schedule_picker(ui, "next", cron, sizeof cron, .now = 60, .utc = true,
                           .next_count = 2));
  cui_set_strings(ui, NULL);
  assert(!cui_get_strings(ui));
  puts("locales cui_strings cui_set_strings cui_get_strings cui_strings.weekday");
}

static void schedules(cui_ctx *ui) {
  const char *tz = getenv("TZ");
  char *saved = tz ? strdup(tz) : NULL;
  assert(!setenv("TZ", "UTC-2", 1));
  tzset();
  for (int i = 0; i < 4; i++) {
    char cron[64] = "0 9 * * *";
    if (i == 3) {
      strcpy(cron, "invalid");
    }
    begin(650 + i);
    cui_schedule_result r = cui_schedule_picker(
        ui, "next", cron, sizeof cron, .now = i == 2 ? 32400 : 60, .utc = i != 1);
    finish();
    assert(!r.changed && r.valid == (i != 3) &&
           r.next == (i == 3   ? 0
                      : i == 2 ? 118800
                      : i == 1 ? 25200
                               : 32400));
  }
  if (saved) {
    setenv("TZ", saved, 1);
    free(saved);
  } else {
    unsetenv("TZ");
  }
  tzset();
  SHOW(cui_schedule_opts.width, char cron[64] = "bad";
       cui_schedule_picker(ui, "run", cron, sizeof cron,
                           .width = CUI_PX(alt ? 490 : 700), .utc = true, .now = 60));
  SHOW(cui_schedule_opts.next_count, char cron[64] = "0 9 * * *";
       cui_schedule_picker(ui, "run", cron, sizeof cron, .next_count = alt ? 3 : 0,
                           .utc = true, .now = 60));
  char cron[64] = "0 9 * * *";
  int changes = 0;
  for (int f = 0; f < 3; f++) {
    cui_input_mouse_move(ui, 24, 14);
    if (f) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
    }
    begin(660);
    cui_schedule_result r =
        cui_schedule_picker(ui, "modes", cron, sizeof cron, .now = 60, .utc = true);
    changes += r.changed;
    assert(r.valid);
    finish();
  }
  assert(changes == 1 && strcmp(cron, "0 9 * * *"));
  puts(
      "schedules cui_schedule_picker cui_schedule_picker_ex cui_schedule_opts "
      "cui_schedule_opts.now cui_schedule_opts.utc cui_schedule_result "
      "cui_schedule_result.changed cui_schedule_result.valid cui_schedule_result.next");
  const char *values[] = {"Low", "High"};
  cui_query_field field = {"Priority", CUI_QUERY_CHOICE, values, 2};
  for (int i = 0; i < 3; i++) {
    int n = 2;
    cui_query_node nodes[4] = {{.group = true}, {.depth = 1}};
    field.choice_count = i ? 2 : 0;
    begin(671 + i);
    cui_query_builder(ui, "edit", &field, 1, nodes, &n, 4, .read_only = i == 2);
    finish();
    assert(n == 2 && !strcmp(nodes[1].value, i == 1 ? "Low" : ""));
  }
  SHOW(cui_query_opts.width, int n = 2;
       cui_query_node nodes[4] = {{.group = true}, {.depth = 1}}; cui_query_builder(
           ui, "size", &field, 1, nodes, &n, 4, .width = CUI_PX(alt ? 420 : 780)));
  SHOW(cui_query_opts.max_depth, int n = 1; cui_query_node nodes[4] = {{.group = true}};
       cui_query_builder(ui, "group", &field, 1, nodes, &n, 4,
                         .max_depth = alt ? 1 : 3));
  puts("queries cui_query_builder cui_query_builder_ex cui_query_field.choices "
       "cui_query_field.choice_count cui_query_opts cui_query_opts.read_only");
}

void appearance(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  themes(engine.ui);
  metrics(engine.ui);
  language(engine.ui);
  schedules(engine.ui);
  zx_cui_engine_close(&engine);
}
