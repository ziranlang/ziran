#include "engine.h"
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void message(cui_log_buffer *log, cui_log_level level, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  cui_log_appendv(log, level, fmt, args);
  va_end(args);
}

static void logs(void) {
  cui_log_buffer b;
  cui_log_line lines[3];
  char text[64];
  cui_log_init(&b, lines, 3, text, sizeof text);
  assert(b.lines == lines && b.line_cap == 3 && b.text == text && b.text_cap == 64);
  const cui_log_level levels[] = {CUI_LOG_TRACE, CUI_LOG_DEBUG, CUI_LOG_INFO,
                                  CUI_LOG_WARN, CUI_LOG_ERROR};
  assert(CUI_LOG_LEVEL_COUNT == 5);
  for (int i = 0; i < 5; i++) {
    b.now = 1.25 + i;
    if (i % 2) {
      message(&b, levels[i], "n%d", i);
    } else {
      cui_log_append(&b, levels[i], "n%d", i);
    }
    int first = i > 2 ? i - 2 : 0;
    assert(b.first == first && b.count == i + 1 - first && b.total == i + 1 &&
           b.text_end == 3 * (i + 1));
    for (int j = 0; j < 5; j++) {
      assert(b.level_count[j] == (j >= first && j <= i));
    }
    for (int j = first; j <= i; j++) {
      const char *s;
      const cui_log_line *l = cui_log_get(&b, j - first, &s);
      assert(l == lines + j % 3 && l->level == j && l->time == 1.25 + j);
      assert(l->offset == 3 * j && l->len == 2 && s == text + 3 * j);
      assert(s[0] == 'n' && s[1] == '0' + j && !s[2]);
    }
    assert(!cui_log_get(&b, b.count, NULL));
  }
  cui_log_append_text(&b, CUI_LOG_WARN, 13.5, "a\tb\r\nextra", 5);
  const char *s;
  const cui_log_line *l = cui_log_get(&b, 2, &s);
  assert(l->time == 13.5 && l->len == 3 && !strcmp(s, "a b"));
  cui_log_clear(&b);
  assert(!b.count && !b.first && !b.text_end && !b.level_count[CUI_LOG_WARN] &&
         b.total == 6);
  puts("log-ring cui_log_buffer cui_log_line cui_log_level cui_log_init cui_log_get "
       "cui_log_append cui_log_appendv cui_log_append_text cui_log_clear CUI_LOG_TRACE "
       "CUI_LOG_DEBUG CUI_LOG_INFO CUI_LOG_WARN CUI_LOG_ERROR CUI_LOG_LEVEL_COUNT "
       "cui_log_buffer.now cui_log_buffer.lines cui_log_buffer.line_cap "
       "cui_log_buffer.text cui_log_buffer.text_cap cui_log_buffer.first "
       "cui_log_buffer.count cui_log_buffer.text_end cui_log_buffer.total "
       "cui_log_buffer.level_count cui_log_line.time cui_log_line.level "
       "cui_log_line.offset cui_log_line.len");
}

static void terminal(void) {
  cui_terminal_buffer t;
  cui_terminal_line lines[2];
  char text[80];
  cui_terminal_init(&t, text, sizeof text, lines, 2);
  assert(t.text == text && t.text_cap == 80 && t.lines == lines && t.line_cap == 2);
  cui_terminal_printf(&t, "%d\n\033[3", 42);
  assert(t.mode == 2 && t.seq_n == 3 && !memcmp(t.seq, "\033[3", 3) && t.end == 2);
  cui_terminal_write(&t, "1mé!\r", -1);
  assert(!t.mode && t.cr && lines[1].offset == 2 && lines[1].len == 8 &&
         lines[1].cols == 2);
  assert(t.end == 10 && !memcmp(text, "42\033[31mé!", 10));
  cui_terminal_write(&t, "ok\nA\tZ\b!", -1);
  assert(!t.cr && t.first == 1 && t.count == 2 && t.total == 3 && t.end == 13);
  assert(lines[1].len == 2 && lines[0].offset == 4 && lines[0].cols == 9 &&
         !memcmp(text, "42okA       !", 13));
  cui_terminal_clear(&t);
  assert(!t.end && !t.first && t.count == 1 && t.total == 4 && !lines[0].cols);
  puts("terminal-chunks cui_terminal_init cui_terminal_printf cui_terminal_write "
       "cui_terminal_clear cui_terminal_buffer cui_terminal_line "
       "cui_terminal_line.offset cui_terminal_line.len cui_terminal_line.cols "
       "cui_terminal_buffer.text cui_terminal_buffer.text_cap "
       "cui_terminal_buffer.lines cui_terminal_buffer.line_cap "
       "cui_terminal_buffer.first cui_terminal_buffer.count cui_terminal_buffer.end "
       "cui_terminal_buffer.total cui_terminal_buffer.mode cui_terminal_buffer.seq_n "
       "cui_terminal_buffer.seq cui_terminal_buffer.cr");
}

static void requests(void) {
#define METHOD(m) assert(!strcmp(cui_http_method_name(CUI_HTTP_##m), #m))
  METHOD(GET);
  METHOD(POST);
  METHOD(PUT);
  METHOD(PATCH);
  METHOD(DELETE);
  METHOD(HEAD);
  METHOD(OPTIONS);
#undef METHOD
  assert(!strcmp(cui_http_reason(404), "Not Found") && !*cui_http_reason(999));
  char url[96] = "/list?skip=1&x%26y=a%2Fb#end";
  cui_kv_pair pairs[2] = {{.secret = true}, {.secret = true}};
  assert(cui_url_params(url, pairs, 2) == 2);
  assert(!strcmp(pairs[1].key, "x&y") && !strcmp(pairs[1].value, "a/b") &&
         !pairs[1].secret && pairs[0].enabled);
  pairs[0].enabled = false;
  assert(cui_url_set_params(url, sizeof url, pairs, 2) &&
         !strcmp(url, "/list?x%26y=a/b#end"));
  puts("request-params cui_http_method cui_http_method_name CUI_HTTP_GET CUI_HTTP_POST "
       "CUI_HTTP_PUT CUI_HTTP_PATCH CUI_HTTP_DELETE CUI_HTTP_HEAD CUI_HTTP_OPTIONS "
       "cui_http_reason cui_url_params cui_url_set_params cui_kv_pair cui_kv_pair.key "
       "cui_kv_pair.value cui_kv_pair.enabled cui_kv_pair.secret");
}

static void curves(void) {
  cui_curve_key k[] = {{.x = 2, .y = 3, .out_dx = 1, .out_dy = 4},
                       {.x = 6, .y = 11, .in_dx = -2, .in_dy = -2}};
  const cui_curve_mode modes[] = {CUI_CURVE_STEP, CUI_CURVE_LINEAR, CUI_CURVE_SMOOTH,
                                  CUI_CURVE_FREE};
  // Quarter of the segment for step, line and smooth. At t=1/2 the free
  // control polygon (2,3), (3,7), (4,9), (6,11) gives (3.625,7.75).
  const float expected[] = {3, 5, 4.25f, 7.75f};
  for (int i = 0; i < 4; i++) {
    k[0].mode = k[1].mode = modes[i];
    assert(fabsf(cui_curve_eval(k, 2, i == 3 ? 3.625f : 3) - expected[i]) < .0001f);
  }
  cui_gradient_stop stops[] = {{.25f, {10, 20, 30, 40}}, {.75f, {90, 60, 150, 200}}};
  cui_color c = cui_gradient_eval(stops, 2, .375f);
  assert(c.r == 30 && c.g == 30 && c.b == 60 && c.a == 80);
  puts("interpolation cui_curve_eval cui_curve_key cui_curve_key.x cui_curve_key.y "
       "cui_curve_key.in_dx cui_curve_key.in_dy cui_curve_key.out_dx "
       "cui_curve_key.out_dy cui_curve_key.mode cui_curve_mode CUI_CURVE_STEP "
       "CUI_CURVE_LINEAR CUI_CURVE_SMOOTH CUI_CURVE_FREE cui_gradient_eval "
       "cui_gradient_stop cui_gradient_stop.pos cui_gradient_stop.color");
}

static void query(void) {
  const cui_query_field fields[] = {{"Name", CUI_QUERY_TEXT},
                                    {"Age", CUI_QUERY_NUMBER},
                                    {"Role", CUI_QUERY_CHOICE},
                                    {"Active", CUI_QUERY_BOOL}};
  const cui_query_node rules[] = {{.group = true},
                                  {.depth = 1, .field = 0, .op = 4, .value = "Al"},
                                  {.depth = 1, .group = true, .any = true},
                                  {.depth = 2, .field = 1, .op = 3, .value = "18"},
                                  {.depth = 2, .field = 2, .value = "guest"},
                                  {.depth = 1, .field = 3}};
  char text[128];
  const char expected[] =
      "Name starts with \"Al\" and (Age >= 18 or Role is guest) and Active is true";
  assert(cui_query_text(fields, 4, rules, 6, text, sizeof text) == strlen(expected) &&
         !strcmp(text, expected));
  assert(!strcmp(cui_query_op_name(CUI_QUERY_TEXT, 5), "ends with") &&
         !cui_query_op_name(CUI_QUERY_CHOICE, 2));
  for (int i = 0; i < 16; i++) {
    const char *values[] = {i & 1 ? "alice" : "Val", i & 2 ? "18" : "9",
                            i & 4 ? "guest" : "Guest", i & 8 ? "true" : "0"};
    assert(cui_query_match(fields, 4, rules, 6, values) ==
           ((i & 1) && (i & 6) && (i & 8)));
  }
  puts("nested-filter cui_query_type CUI_QUERY_TEXT CUI_QUERY_NUMBER CUI_QUERY_CHOICE "
       "CUI_QUERY_BOOL cui_query_field cui_query_field.name cui_query_field.type "
       "cui_query_node cui_query_node.depth cui_query_node.group cui_query_node.any "
       "cui_query_node.field cui_query_node.op cui_query_node.value cui_query_text "
       "cui_query_match cui_query_op_name");
}

static void labels(CuiEngine *e) {
  zx_cui_engine_begin(e, 320, 180, .016f, false);
  cui_key_combo combo = {.mods = CUI_MOD_SHIFT | CUI_MOD_CTRL,
                         .key = CUI_KEY_PAGE_DOWN};
  assert(!strcmp(cui_key_name(combo.key), "PgDn"));
  assert(!strcmp(cui_shortcut_label(e->ui, combo), "Ctrl Shift PgDn"));
  combo.mods = CUI_MOD_CTRL;
  combo.key = CUI_KEY_F9;
  assert(!strcmp(cui_shortcut_label(e->ui, combo), "Ctrl F9"));
  int64_t next;
  assert(cui_cron_next("30 1 * JAN THU", 0, 60, &next) && next == 1800);
  assert(cui_cron_next("*/15 * * * *", 900, 0, &next) && next == 1800);
  assert(!cui_cron_next("60 * * * *", 0, 0, &next));
  assert(!strcmp(cui_cron_describe(e->ui, "*/15 * * * *"), "Every 15 minutes"));
  assert(!cui_cron_describe(e->ui, "invalid"));
  zx_cui_engine_end(e);
  puts("frame-labels cui_key_combo cui_key_combo.mods cui_key_combo.key cui_key_name "
       "cui_shortcut_label cui_cron_describe cui_cron_next");
}

/* Render each variant on a fresh surface so cursor blink, animation time,
   scroll position and cached damage cannot distinguish identical options. */
typedef unsigned char Image[180][320][4];

static void panel(Image image, const cui_log_view_opts *log,
                  const cui_terminal_opts *term) {
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  char bytes[256];
  cui_terminal_buffer t;
  cui_terminal_line tl[4];
  cui_log_buffer b;
  cui_log_line ll[4];
  cui_log_init(&b, ll, 4, bytes, sizeof bytes);
  cui_terminal_init(&t, bytes, sizeof bytes, tl, 4);
  if (log) {
    cui_log_append_text(&b, CUI_LOG_WARN, 123.5, "Build warning", -1);
  } else {
    cui_terminal_write(&t, "Build output", -1);
  }
  for (int i = 0; i < 2; i++) {
    zx_cui_engine_begin(&e, 320, 180, .016f, false);
    if (log) {
      cui_log_view_ex(e.ui, "log", &b, log);
    } else {
      cui_terminal_ex(e.ui, "term", &t, term);
    }
    zx_cui_engine_end(&e);
    zx_cui_engine_render(&e, image, 320, 180, 1280);
  }
  zx_cui_engine_close(&e);
}

static int changes(Image a, Image b, int x0, int y0, int x1, int y1) {
  int n = 0;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      n += memcmp(a[y][x], b[y][x], 4) != 0;
    }
  }
  return n;
}

static void panels(void) {
  static Image base, variant;
  cui_terminal_opts t = {
      .width = CUI_PX(280), .height = 150, .prompt = "$ ", .size = 12};
  cui_log_view_opts l = {
      .width = CUI_PX(280), .height = 150, .no_toolbar = true, .size = 12};
  for (int log = 0; log <= 1; log++) {
    panel(base, log ? &l : NULL, &t);
    panel(variant, log ? &l : NULL, &t);
    assert(!changes(base, variant, 0, 0, 320, 180));
    cui_terminal_opts u = t;
    cui_log_view_opts m = l;
    u.width = m.width = CUI_PX(180);
    panel(variant, log ? &m : NULL, &u);
    assert(changes(base, variant, 190, 0, 285, 150) > 50);
    u = t;
    m = l;
    u.height = m.height = 90;
    panel(variant, log ? &m : NULL, &u);
    assert(changes(base, variant, 0, 100, 280, 155) > 50);
    u = t;
    m = l;
    u.size = m.size = 20;
    panel(variant, log ? &m : NULL, &u);
    assert(changes(base, variant, 0, 0, 200, 45) > 50);
    u = t;
    m = l;
    u.prompt = "run > ";
    m.timestamps = true;
    panel(variant, log ? &m : NULL, &u);
    assert(changes(base, variant, 0, log ? 0 : 100, 200, log ? 45 : 150) > 20);
    u = t;
    m = l;
    u.no_input = true;
    m.no_toolbar = false;
    panel(variant, log ? &m : NULL, &u);
    assert(changes(base, variant, 0, log ? 0 : 100, 280, log ? 60 : 150) > 50);
  }
  puts("panel-options cui_terminal_ex cui_terminal_opts cui_terminal_opts.width "
       "cui_terminal_opts.height cui_terminal_opts.size cui_terminal_opts.prompt "
       "cui_terminal_opts.no_input cui_log_view_ex cui_log_view_opts "
       "cui_log_view_opts.width cui_log_view_opts.height cui_log_view_opts.size "
       "cui_log_view_opts.timestamps cui_log_view_opts.no_toolbar");
}

void tools(void) {
  logs();
  terminal();
  requests();
  curves();
  query();
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  labels(&e);
  zx_cui_engine_close(&e);
  panels();
}
