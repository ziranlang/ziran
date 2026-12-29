/* Calendar controls use UTC even when the host's local zone differs. Week one
 * starts on the Monday of the week containing January 4. */
#include "../../../modules/time/gregorian.h"

static long long input_first_monday(int year) {
  return ziran_ymd_to_ord(year, 1, 4) - ziran_weekday_of(year, 1, 4);
}

static double input_date_time(const char *type, char *text) {
  if (!calendar_value(text, type)) {
    return NAN;
  }
  if (!strcmp(type, "time")) {
    int ms = (two_digits(text) * 60 + two_digits(text + 3)) * 60000;
    if (text[5]) {
      ms += 1000 * two_digits(text + 6);
      if (text[8]) {
        int factor = 100;
        for (const char *p = text + 9; *p; p++, factor /= 10) {
          ms += (*p - '0') * factor;
        }
      }
    }
    return ms;
  }
  char *end;
  long year = strtol(text, &end, 10);
  if (year < 1 || year > 275760) {
    return NAN;
  }
  long long day =
      !strcmp(type, "week")
          ? input_first_monday((int)year) + 7 * (two_digits(end + 2) - 1)
          : ziran_ymd_to_ord((int)year, two_digits(end + 1),
                             !strcmp(type, "month") ? 1 : two_digits(end + 4));
  return (day - ziran_ymd_to_ord(1970, 1, 1)) * 86400000.;
}

static ZxValue input_date(ZxRuntime *r, Node *node) {
  const char *type = input_type(node);
  if (!token_in("date week month time", type)) {
    return zx_null();
  }
  char *text = zx_to_utf8(r, control_value(r, node));
  double time = input_date_time(type, text);
  free(text);
  if (!isfinite(time) || fabs(time) > 8.64e15) {
    return zx_null();
  }
  ZxValue arg = zx_number(time);
  /* Construct in the current JavaScript realm, using its Date implementation. */
  ZxValue create = language_value(r, host_state(r).heap->items[0],
                                  zx_utf8(r, "(value => new Date(value))"));
  return zx_call(r, create, &arg, 1);
}

static void set_input_date(ZxRuntime *r, Node *node, ZxValue value) {
  const char *type = input_type(node);
  if (!token_in("date week month time", type)) {
    dom_exception(r, "InvalidStateError", "Input type does not support valueAsDate");
  }
  double ms = NAN;
  if (value.type != ZX_NULL && value.type != ZX_VOID) {
    ZxValue get = language_value(r, host_state(r).heap->items[0],
                                 zx_utf8(r, "Date.prototype.getTime"));
    ms = zx_call_this(r, get, value, NULL, 0).number;
  }
  char result[48] = "";
  if (isfinite(ms)) {
    long long days = (long long)floor(ms / 86400000.);
    if (!strcmp(type, "time")) {
      int t = (int)(ms - days * 86400000.);
      snprintf(result, sizeof result, "%02d:%02d:%02d.%03d", t / 3600000,
               t / 60000 % 60, t / 1000 % 60, t % 1000);
      if (t % 1000 == 0) {
        result[t % 60000 ? 8 : 5] = 0;
      }
    } else {
      int year, month, day;
      long long ordinal = days + ziran_ymd_to_ord(1970, 1, 1);
      ziran_ord_to_ymd(ordinal, &year, &month, &day);
      if (!strcmp(type, "week")) {
        if (ordinal < input_first_monday(year)) {
          year--;
        } else if (ordinal >= input_first_monday(year + 1)) {
          year++;
        }
        if (year > 0) {
          snprintf(result, sizeof result, "%04d-W%02d", year,
                   1 + (int)((ordinal - input_first_monday(year)) / 7));
        }
      } else if (year > 0) {
        snprintf(result, sizeof result, "%04d-%02d-%02d", year, month, day);
        if (!strcmp(type, "month")) {
          *strrchr(result, '-') = 0;
        }
      }
    }
  }
  set_control_value(r, node, zx_utf8(r, result));
}

static ZxValue show_picker(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  Node *control = unwrap(fn.heap->items[0]);
  if (disabled(control) ||
      (accepts_readonly(control) && attribute(control, "readonly"))) {
    dom_exception(r, "InvalidStateError", "Control is not mutable");
  }
  Node *doc = tree_root(control);
  int input = element_in(control, "input");
  if (doc->isolated && (!input || !token_in("file color", input_type(control)))) {
    dom_exception(r, "SecurityError", "Cross-origin picker request");
  }
  if (!doc->transient_activation) {
    dom_exception(r, "NotAllowedError", "Picker requires transient activation");
  }
  if (!input && (doc->html.type != HTML_DOCUMENT || attribute(control, "hidden"))) {
    dom_exception(r, "NotSupportedError", "Select is not rendered");
  }
  dom_exception(r, "NotSupportedError", "No picker provider on this host");
}
