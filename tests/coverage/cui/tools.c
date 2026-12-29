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

void tools(void) {
  logs();
  terminal();
  requests();
  curves();
}
