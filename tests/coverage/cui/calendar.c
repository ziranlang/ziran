#include "engine.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <time.h>

static bool same(cui_date a, cui_date b) {
  return a.year == b.year && a.month == b.month && a.day == b.day;
}

static void conversions(void) {
  /* Count forward from 1600-01-01 using ordinary month lengths. */
  static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int days = -135140;
  for (int y = 1600; y < 2400; y++) {
    bool leap = y % 400 == 0 || (y % 4 == 0 && y % 100 != 0);
    for (int m = 1; m <= 12; m++) {
      int length = lengths[m - 1] + (m == 2 && leap);
      for (int d = 1; d <= length; d++, days++) {
        cui_date date = {y, m, d};
        assert(cui_date_to_days(date) == days);
        assert(same(cui_date_from_days(days), date));
      }
      assert(cui_date_to_days((cui_date){y, m, length + 1}) == 0);
    }
  }
  assert(days == 157054);
  assert(same(cui_date_from_days(-1), (cui_date){1969, 12, 31}));
  assert(same(cui_date_from_days(-719528), (cui_date){0, 1, 1}));
  assert(cui_date_to_days((cui_date){0}) == 0);
  assert(cui_date_to_days((cui_date){INT_MIN, 1, 1}) == INT_MIN);
  assert(cui_date_to_days((cui_date){INT_MAX, 12, 31}) == INT_MAX);
  assert(cui_date_to_days(cui_date_from_days(INT_MIN)) == INT_MIN);
  assert(cui_date_to_days(cui_date_from_days(INT_MAX)) == INT_MAX);
  puts("epoch cui_date_to_days cui_date_from_days cui_date.year cui_date.month "
       "cui_date.day");
}

static cui_date local_date(void) {
  time_t t = time(NULL);
  struct tm *v = localtime(&t);
  return (cui_date){v->tm_year + 1900, v->tm_mon + 1, v->tm_mday};
}

void calendar(void) {
  conversions();
  cui_date before = local_date(), today = cui_date_today();
  assert(same(today, before) || same(today, local_date()));
  CuiEngine e = {0};
  assert(zx_cui_engine_init(&e));
  cui_ctx *ui = e.ui;
  /* Weeks begin on Monday. Feb 29 was Thursday, Mar 1 Friday. After
     entering March, its first Monday was the 4th in the second row. */
  cui_date value = {2024, 2, 1};
  const cui_date expected[] = {{2024, 2, 29}, {2024, 3, 1}, {2024, 3, 4}};
  const int x[] = {125, 161, 17}, y[] = {228, 228, 120};
  for (int i = 0; i < 3; i++) {
    for (int f = 0; f < 3; f++) {
      if (f) {
        cui_input_mouse_move(ui, x[i], y[i]);
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, f == 1);
      }
      zx_cui_engine_begin(&e, 480, 400, .016f, false);
      bool changed = cui_calendar(ui, "month", &value);
      zx_cui_engine_end(&e);
      assert(changed == (f == 2));
    }
    assert(same(value, expected[i]));
  }
  zx_cui_engine_close(&e);
  puts("month cui_calendar cui_date_today");
}
