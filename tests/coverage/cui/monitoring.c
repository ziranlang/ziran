#include "scenes.h"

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

void monitoring(void) {
  assert(zx_cui_engine_init(&engine));
  cui_set_reduced_motion(engine.ui, true);
  requests(engine.ui);
  indicators(engine.ui);
  zx_cui_engine_close(&engine);
}
