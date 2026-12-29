#include "scenes.h"
#include <stdlib.h>
#include <time.h>

static void requests(cui_ctx *ui) {
  cui_net_request req = {"index.html",           "GET", 200, "html", 65536, 20,
                         {5, 10, 15, 20, 45, 30}};
  cui_net_request end = {"style.css",          "GET", 200, "css", 4096, 220,
                         {5, 0, 0, 10, 15, 25}};
#define NET(field, value)                                                              \
  SHOW(cui_net_request.field, cui_net_request rows[] = {req, end};                     \
       if (alt) rows[0].field = value; cui_waterfall(ui, "network", rows, 2))
  NET(name, "notes.json");
  NET(method, "POST");
  NET(status, 500);
  NET(type, "png");
  NET(size, 127);
  NET(start, 80);
  SHOW(cui_net_request.timing, cui_net_request rows[] = {req, end};
       if (alt) rows[0].timing[4] = 100; cui_waterfall(ui, "network", rows, 2));
  int selected = 0;
#define WATER(field, value)                                                            \
  SHOW(cui_waterfall_opts.field, cui_waterfall_opts o = {0}; if (alt) o.field = value; \
       cui_waterfall_ex(ui, "network", &req, 1, &o))
  WATER(width, CUI_PX(480));
  WATER(height, 195);
  WATER(selected, &selected);
  WATER(dom_loaded, 50);
  WATER(loaded, 80);
  puts(
      "network-bars cui_waterfall_opts cui_waterfall cui_waterfall_ex cui_net_request");
  selected = -1;
  for (int f = 0; f < 6; f++) {
    cui_input_mouse_move(ui, 110, 42);
    if (f >= 2) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2 == 0);
    }
    begin(900);
    cui_waterfall_result r = cui_waterfall(ui, "req", &req, 1, .selected = &selected);
    finish();
    if (f) {
      assert(r.hovered == 0);
    }
    assert(r.clicked == (f == 3 || f == 5 ? 0 : -1));
    assert(r.activated == (f == 5 ? 0 : -1));
  }
  assert(selected == 0);
  puts("network-click cui_waterfall_result cui_waterfall_result.clicked "
       "cui_waterfall_result.activated cui_waterfall_result.hovered");
  char url[64] = "";
  int method = 0;
#define REQUEST(field, value)                                                          \
  SHOW(cui_request_bar_opts.field, cui_request_bar_opts o = {0};                       \
       if (alt) o.field = value;                                                       \
       cui_request_bar_ex(ui, "query", &method, url, sizeof url, &o))
  REQUEST(width, CUI_PX(440));
  REQUEST(loading, true);
  REQUEST(placeholder, "Address");
  for (int f = 0; f < 10; f++) {
    cui_input_mouse_move(ui, f <= 3 ? 180 : 775, 18);
    if (f == 1 || f == 2 || f == 4 || f == 5 || f >= 8) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f % 2 == (f < 3));
    }
    if (f == 3) {
      cui_input_text(ui, "https://waozi.xyz");
    }
    begin(901);
    cui_request_bar_result r =
        cui_request_bar(ui, "url", &method, url, sizeof url, .loading = f >= 6);
    finish();
    assert(r.changed == (f == 3) && r.send == (f == 5) && r.cancel == (f == 9));
  }
  assert(!strcmp(url, "https://waozi.xyz"));
  puts("request-actions cui_request_bar_opts cui_request_bar cui_request_bar_ex "
       "cui_request_bar_result cui_request_bar_result.send "
       "cui_request_bar_result.cancel cui_request_bar_result.changed");
  char pattern[32] = "cat", text[80] = "Cat and cat";
  SHOW(cui_regex_tester_opts.width,
       cui_regex_tester(ui, "match", pattern, sizeof pattern, text, sizeof text,
                        .width = alt ? CUI_PX(430) : CUI_FILL));
  SHOW(cui_regex_tester_opts.height,
       cui_regex_tester(ui, "match", pattern, sizeof pattern, text, sizeof text,
                        .height = alt ? 165 : 300));
  for (int f = 0; f < 3; f++) {
    int flags = f == 1 ? CUI_REGEX_ICASE : 0;
    if (f == 2) {
      strcpy(pattern, "(");
    }
    begin(902);
    cui_regex_tester_result r = cui_regex_tester(ui, "regex", pattern, sizeof pattern,
                                                 text, sizeof text, .flags = &flags);
    assert(r.valid == (f < 2) && r.matches == (f == 2 ? 0 : f + 1));
    assert((r.error && *r.error) == (f == 2));
    finish();
  }
  puts("regex-panel cui_regex_tester cui_regex_tester_ex cui_regex_tester_opts "
       "cui_regex_tester_opts.flags cui_regex_tester_result "
       "cui_regex_tester_result.valid cui_regex_tester_result.matches "
       "cui_regex_tester_result.error");
}

static void indicators(cui_ctx *ui) {
  float values[] = {1, 2, 8, 4, 7}, other[] = {7, 1, 2, 4, 8};
#define METRIC(field, value)                                                           \
  SHOW(cui_metric_opts.field,                                                          \
       cui_metric_opts o = {.delta = 7, .spark = values, .spark_count = 5};            \
       if (alt) o.field = value; cui_metric_ex(ui, "Latency", "80 ms", &o))
  METRIC(delta, -5);
  METRIC(delta_label, "Faster");
  METRIC(spark, other);
  METRIC(spark_count, 3);
  METRIC(icon, CUI_ICON_PLUS);
  METRIC(width, CUI_PX(340));
  METRIC(lower_is_better, true);
  METRIC(color, CUI_RGB(0xff2255));
  puts("metric-card cui_metric_opts cui_metric_ex");
#define EVENT(field, value)                                                            \
  SHOW(cui_timeline_opts.field, cui_timeline_opts o = {0}; if (alt) o.field = value;   \
       cui_timeline_item(ui, "Updated", .field = o.field))
  EVENT(time, "12:00");
  EVENT(description, "New changes");
  EVENT(icon, CUI_ICON_PLUS);
  EVENT(tone, CUI_TONE_DANGER);
  EVENT(last, true);
  puts("events cui_timeline_item cui_timeline_item_ex cui_timeline_opts");
  cui_ticker_item price = {"Latency", "90", 4, false};
#define TICK(field, v)                                                                 \
  SHOW(cui_ticker_item.field, cui_ticker_item item = price; if (alt) item.field = v;   \
       cui_ticker(ui, "ticker", &item, 1))
  TICK(label, "Requests");
  TICK(value, "120");
  TICK(delta, -2);
  TICK(lower_is_better, true);
  SHOW(cui_ticker_opts.height,
       cui_ticker(ui, "ticker", &price, 1, .height = alt ? 74 : 40));
  cui_set_reduced_motion(ui, false);
  cui_input_mouse_move(ui, -1, -1);
  SHOW(cui_ticker_opts.speed,
       cui_ticker(ui, "ticker", &price, 1, .speed = alt ? 420 : 20));
  cui_set_reduced_motion(ui, true);
  puts("ticker-motion cui_ticker_item cui_ticker_opts cui_ticker cui_ticker_ex");
  const cui_task_status status[] = {CUI_TASK_PENDING, CUI_TASK_RUNNING, CUI_TASK_DONE,
                                    CUI_TASK_FAILED, CUI_TASK_SKIPPED};
  static unsigned char states[5][75][360][4];
  for (int i = 0; i < 5; i++) {
    for (int f = 0; f < 2; f++) {
      begin(950 + i);
      cui_plan_step step = {"Build", "Testing", status[i]};
      cui_agent_plan(ui, "plan", &step, 1);
      finish();
    }
    for (int y = 0; y < 75; y++) {
      memcpy(states[i][y], surface[y], sizeof states[i][y]);
    }
    for (int j = 0; j < i; j++) {
      assert(memcmp(states[i], states[j], sizeof states[i]));
    }
  }
  puts("task-states cui_task_status CUI_TASK_PENDING CUI_TASK_RUNNING CUI_TASK_DONE "
       "CUI_TASK_FAILED CUI_TASK_SKIPPED");
}

static void history(cui_ctx *ui);
static void bars(cui_ctx *ui);

static void action_flags(cui_ctx *ui);

void monitoring(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  requests(engine.ui);
  indicators(engine.ui);
  history(engine.ui);
  bars(engine.ui);
  action_flags(engine.ui);
  zx_cui_engine_close(&engine);
}

static void history(cui_ctx *ui) {
  float days[] = {1, .2f, 1, .98f, -1, .8f}, normal[] = {1, 1, 1, 1, 1, 1};
  cui_uptime_service service = {"API", days, 6};
#define SERVICE(field, value)                                                          \
  SHOW(cui_uptime_service.field, cui_uptime_service row = service;                     \
       if (alt) row.field = value; cui_uptime(ui, "service", &row, 1))
  SERVICE(name, "Website");
  SERVICE(days, normal);
  SERVICE(day_count, 3);
  SHOW(cui_uptime_opts.width,
       cui_uptime(ui, "service", &service, 1, .width = alt ? CUI_PX(415) : CUI_FILL));
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 50; f++) {
      cui_input_mouse_move(ui, 40, 40);
      begin(1800 + pass);
      cui_date day = {2024, 3, pass == 1 ? 10 : 21};
      cui_uptime_result r = cui_uptime(ui, "service", &service, 1, .last_day = day);
      finish();
      if (f >= 2) {
        assert(r.service == 0 && r.day == 2);
      }
    }
    check(pass, "cui_uptime_opts.last_day");
  }
  puts("uptime-hover cui_uptime_service cui_uptime_opts cui_uptime cui_uptime_ex "
       "cui_uptime_result cui_uptime_result.service cui_uptime_result.day");
  float a[] = {1, 3, 6, 4, 2, 1}, b[] = {4, 2, 1, 3, 2, 1};
  cui_histogram_series series[] = {{"Visits", a, CUI_TONE_SUCCESS},
                                   {"Orders", b, CUI_TONE_DANGER}};
  cui_input_mouse_move(ui, -1, -1);
  const double start = 1704067200;
#define SERIES(field, v)                                                               \
  SHOW(cui_histogram_series.field,                                                     \
       cui_histogram_series rows[] = {series[0], series[1]};                           \
       if (alt) rows[0].field = v;                                                     \
       cui_time_histogram(ui, "traffic", start, 600, 6, rows, 2, NULL, NULL))
  SERIES(name, "Views");
  SERIES(counts, b);
  SERIES(tone, CUI_TONE_DANGER);
#define HIST(field, v)                                                                 \
  SHOW(cui_time_histogram_opts.field, cui_time_histogram_opts o = {0};                 \
       if (alt) o.field = v;                                                           \
       cui_time_histogram_ex(ui, "traffic", start, 600, 6, series, 2, NULL, NULL, &o))
  HIST(width, CUI_PX(440));
  HIST(height, 230);
  char *zone = getenv("TZ");
  char *saved = zone ? strdup(zone) : NULL;
  assert(setenv("TZ", "EST5", 1) == 0);
  tzset();
  HIST(utc, true);
  if (saved) {
    assert(setenv("TZ", saved, 1) == 0);
    free(saved);
  } else {
    assert(unsetenv("TZ") == 0);
  }
  tzset();
  double lo = 0, hi = 0;
  for (int f = 0; f < 7; f++) {
    cui_input_mouse_move(ui, f < 3 ? 210 : 510, 70);
    if (f == 2 || f >= 4) {
      cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2 || f == 5);
    }
    begin(1850);
    cui_time_histogram_result r =
        cui_time_histogram(ui, "range", start, 600, 6, series, 2, &lo, &hi);
    finish();
    if (f == 1) {
      assert(r.hovered == 1);
    }
    if (f == 4) {
      assert(r.hovered == 3);
    }
    assert(r.selection_changed == (f == 3 || f == 6));
    if (f >= 3 && f < 6) {
      assert(lo == start + 600 && hi == start + 2400);
    } else {
      assert(lo == 0 && hi == 0);
    }
  }
  puts("time-range cui_histogram_series cui_time_histogram cui_time_histogram_ex "
       "cui_time_histogram_opts cui_time_histogram_result "
       "cui_time_histogram_result.selection_changed cui_time_histogram_result.hovered");
}

static void bars(cui_ctx *ui) {
  cui_input_mouse_move(ui, -1, -1);
#define STATUS(field, v)                                                               \
  SHOW(                                                                                \
      cui_status_item_opts.field, cui_status_item_opts o = {0}; if (alt) o.field = v;  \
      cui_status_bar(ui, "bar") {                                                      \
        cui_status_bar_item(ui, "Ready", .field = o.field);                            \
      })
  STATUS(icon, CUI_ICON_X);
  SHOW(
      cui_status_item_opts.tone, cui_status_bar(ui, "bar") {
        cui_status_bar_text(ui, "Warning", .icon = CUI_ICON_X,
                            .tone = alt ? CUI_TONE_DANGER : CUI_TONE_SUCCESS);
      });
  STATUS(disabled, true);
#define PROGRESS(field, v)                                                             \
  SHOW(                                                                                \
      cui_status_progress_opts.field, cui_status_progress_opts o = {0};                \
      if (alt) o.field = v; cui_status_bar(ui, "bar") {                                \
        cui_status_bar_progress(ui, .4f, .field = o.field);                            \
      })
  PROGRESS(label, "Build");
  PROGRESS(width, 230);
  PROGRESS(indeterminate, true);
  SHOW(
      cui_status_bar_opts.no_border,
      cui_status_bar(ui, "bar", .no_border = alt) { cui_status_bar_text(ui, "OK"); });
  SHOW(
      cui_status_bar_spacer, cui_status_bar(ui, "bar") {
        cui_status_bar_text(ui, "Ready");
        if (alt) {
          cui_status_bar_spacer(ui);
        }
        cui_status_bar_text(ui, "Done");
      });
  for (int pass = 0; pass < 3; pass++) {
    for (int f = 0; f < 55; f++) {
      cui_input_mouse_move(ui, 24, 12);
      begin(1900 + pass);
      cui_status_bar(ui, "bar") {
        cui_status_bar_item(
            ui, "Ready", .tooltip = pass == 1 ? "Build details" : "More information");
      }
      finish();
    }
    check(pass, "cui_status_item_opts.tooltip");
  }
  puts("status-strip cui_status_item_opts cui_status_bar_opts cui_status_progress_opts "
       "cui_status_bar cui_status_bar_begin cui_status_bar_end cui_status_bar_item "
       "cui_status_bar_item_ex cui_status_bar_text cui_status_bar_text_ex "
       "cui_status_bar_progress cui_status_bar_progress_ex");
#define REASON(field, v)                                                               \
  SHOW(                                                                                \
      cui_reasoning_opts.field, cui_reasoning_opts o = {0}; if (alt) o.field = v;      \
      cui_reasoning(ui, "steps", .field = o.field) { cui_text(ui, "First step"); })
  REASON(title, "Review");
  REASON(seconds, 12);
  REASON(thinking, true);
  puts("reasoning-panel cui_reasoning cui_reasoning_begin cui_reasoning_end "
       "cui_reasoning_opts");
}

static void tap_key(cui_ctx *ui, cui_key key) {
  cui_input_key(ui, key, true, 0);
  cui_input_key(ui, key, false, 0);
}

static void action_flags(cui_ctx *ui) {
  const int response[] = {CUI_RESPONSE_COPY, CUI_RESPONSE_REGENERATE, CUI_RESPONSE_UP,
                          CUI_RESPONSE_DOWN, CUI_RESPONSE_SHARE};
  const int comment[] = {CUI_COMMENT_LIKE, CUI_COMMENT_REPLY};
  const int player[] = {CUI_PLAYER_PREV, CUI_PLAYER_TOGGLE, CUI_PLAYER_NEXT};
  cui_input_mouse_move(ui, -1, -1);
  for (int group = 0; group < 3; group++) {
    int count = group == 0 ? 5 : group == 1 ? 2 : 3;
    int vote = 0, likes = 4;
    bool liked = false;
    cui_now_playing song = {.title = "Song", .artist = "Artist", .duration = 100};
    cui_focus_id(ui, 0);
    for (int f = 0; f <= 2 * count; f++) {
      if (f) {
        tap_key(ui, f % 2 ? CUI_KEY_TAB : CUI_KEY_ENTER);
      }
      begin(2300 + group);
      int action =
          group == 0   ? cui_response_actions(ui, "response", .copy_text = "Answer",
                                              .vote = &vote)
          : group == 1 ? cui_comment(ui, "comment", "Ada", "Text", .likes = &likes,
                                     .liked = &liked)
                       : cui_now_playing(ui, "player", &song, .width = CUI_PX(510));
      finish();
      int expected = f && f % 2 == 0 ? (group == 0   ? response
                                        : group == 1 ? comment
                                                     : player)[f / 2 - 1]
                                     : 0;
      if (action != expected) {
        fprintf(stderr, "group %d frame %d got %d expected %d\n", group, f, action,
                expected);
      }
      assert(action == expected);
      if (group == 0) {
        assert(vote == (f >= 8 ? -1 : f >= 6 ? 1 : 0));
      }
      if (group == 1) {
        assert(liked == (f >= 2) && likes == (f >= 2 ? 5 : 4));
      }
    }
  }
  puts("keyboard-actions CUI_RESPONSE_COPY CUI_RESPONSE_REGENERATE CUI_RESPONSE_UP "
       "CUI_RESPONSE_DOWN CUI_RESPONSE_SHARE CUI_COMMENT_LIKE CUI_COMMENT_REPLY "
       "CUI_PLAYER_PREV CUI_PLAYER_NEXT");
  const char *files[] = {"A", "B"};
  const cui_model choices[] = {{.name = "Quick"}, {.name = "Deep"}};

  struct {
    int x, y, flag;
  } clicks[] = {{24, 62, CUI_COMPOSER_ATTACH},  {794, 62, CUI_COMPOSER_SEND},
                {794, 62, CUI_COMPOSER_STOP},   {756, 62, CUI_COMPOSER_RECORD},
                {24, 44, CUI_COMPOSER_CANCEL},  {794, 44, CUI_COMPOSER_VOICE},
                {151, 25, CUI_COMPOSER_REMOVE}, {65, 62, CUI_COMPOSER_MODEL}};

  for (int i = 0; i < 8; i++) {
    int flag = clicks[i].flag, removed = -1, model = 0;
    char draft[64] = "Question";
    bool picker = flag == CUI_COMPOSER_MODEL;
    int last = picker ? 6 : 3;
    for (int f = 0; f <= last; f++) {
      cui_input_mouse_move(ui, clicks[i].x, f > 3 ? 132 : clicks[i].y);
      if (f == 2 || f == 3 || f >= 5) {
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 2 || f == 5);
      }
      begin(2400 + i);
      int action = cui_chat_composer(
          ui, "ask", draft, sizeof draft, .mic = true,
          .busy = flag == CUI_COMPOSER_STOP,
          .recording = flag == CUI_COMPOSER_CANCEL || flag == CUI_COMPOSER_VOICE,
          .attachments = files, .attachment_count = flag == CUI_COMPOSER_REMOVE ? 2 : 0,
          .removed = &removed, .models = choices, .model_count = picker ? 2 : 0,
          .model = &model);
      finish();
      if (action != (f == last ? flag : 0)) {
        fprintf(stderr, "composer %d frame %d got %d expected %d\n", i, f, action,
                flag);
      }
      assert(action == (f == last ? flag : 0));
    }
    assert(removed == (flag == CUI_COMPOSER_REMOVE ? 1 : -1) && model == (int)picker);
    assert(!strcmp(draft, "Question"));
  }
  puts("composer-actions CUI_COMPOSER_ATTACH CUI_COMPOSER_SEND CUI_COMPOSER_STOP "
       "CUI_COMPOSER_RECORD CUI_COMPOSER_CANCEL CUI_COMPOSER_VOICE CUI_COMPOSER_REMOVE "
       "CUI_COMPOSER_MODEL cui_composer_opts.removed");
}
