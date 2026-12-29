/* HTML value sanitization is distinct from parsing reflected attributes. A
 * script can change an input's current value without changing its default. */
static int two_digits(const char *p) {
  return isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[1])
             ? (p[0] - '0') * 10 + p[1] - '0'
             : -1;
}

static int valid_time(char *p, int normalize) {
  int hour = two_digits(p);
  if (hour < 0 || hour > 23 || p[2] != ':') {
    return 0;
  }
  int minute = two_digits(p + 3);
  if (minute < 0 || minute > 59) {
    return 0;
  }
  if (!p[5]) {
    return 1;
  }
  if (p[5] != ':') {
    return 0;
  }
  int second = two_digits(p + 6);
  if (second < 0 || second > 59) {
    return 0;
  }
  if (p[8]) {
    if (p[8] != '.') {
      return 0;
    }
    size_t digits = strspn(p + 9, "0123456789");
    if (!digits || digits > 3 || p[9 + digits]) {
      return 0;
    }
    if (normalize) {
      while (digits && p[8 + digits] == '0') {
        p[8 + digits--] = 0;
      }
      if (!digits) {
        p[8] = 0;
      }
    }
  }
  if (normalize && !second && !p[8]) {
    p[5] = 0;
  }
  return 1;
}

static int iso_month_days(unsigned year, int month) {
  static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
  return days[month - 1] + (month == 2 && leap);
}

static int calendar_value(char *p, const char *type) {
  if (!strcmp(type, "time")) {
    return valid_time(p, 0);
  }
  /* Both weekday and leap-year rules repeat every 400 Gregorian years. */
  unsigned year = 0, nonzero = 0;
  char *start = p;
  while (isdigit((unsigned char)*p)) {
    unsigned digit = (unsigned)(*p++ - '0');
    nonzero |= digit;
    year = (year * 10 + digit) % 400;
  }
  if (!nonzero || p - start < 4 || *p != '-') {
    return 0;
  }
  p++;
  int leap = year % 4 == 0 && (year % 100 != 0 || year == 0);
  if (!strcmp(type, "week")) {
    if (*p != 'W') {
      return 0;
    }
    unsigned prior = (year + 399) % 400;
    unsigned jan1 = (prior + prior / 4 - prior / 100) % 7; /* Monday is zero. */
    int max = 52 + (jan1 == 3 || (jan1 == 2 && leap));
    int week = two_digits(p + 1);
    return week >= 1 && week <= max && !p[3];
  }
  int month = two_digits(p);
  if (month < 1 || month > 12) {
    return 0;
  }
  if (!strcmp(type, "month")) {
    return !p[2];
  }
  if (p[2] != '-') {
    return 0;
  }
  int day = two_digits(p + 3);
  if (day < 1 || day > iso_month_days(year, month)) {
    return 0;
  }
  if (!strcmp(type, "date")) {
    return !p[5];
  }
  if (p[5] != 'T' && p[5] != ' ') {
    return 0;
  }
  p[5] = 'T';
  return valid_time(p + 6, 1);
}

static double input_number(const char *text, double missing) {
  if (!text) {
    return missing;
  }
  const char *p = text + (*text == '-');
  size_t digits = strspn(p, "0123456789");
  p += digits;
  if (*p == '.') {
    p++;
    digits = strspn(p, "0123456789");
    p += digits;
  }
  if (!digits || (*p && *p != 'e' && *p != 'E')) {
    return missing;
  }
  char *end;
  double value = ascii_strtod(text, &end);
  return !*end && isfinite(value) ? value : missing;
}

static double number_attr(Node *node, const char *key, double missing) {
  return input_number(attribute(node, key), missing);
}

static double step_size(Node *node) {
  const char *step = attribute(node, "step");
  if (step && !strcasecmp(step, "any")) {
    return 0;
  }
  double size = input_number(step, 1);
  return size > 0 ? size : 1;
}

static double step_base(Node *node) {
  return number_attr(node, "min", number_attr(node, "value", 0));
}

static double range_value(Node *node, const char *text) {
  double min = number_attr(node, "min", 0);
  double max = number_attr(node, "max", 100);
  double result = input_number(text, min / 2 + max / 2);
  result = fmax(min, fmin(max, result));
  double step = step_size(node);
  if (step) {
    double base = step_base(node);
    double rounded = base + floor((result - base) / step + 0.5) * step;
    if (rounded > max) {
      rounded -= step;
    }
    if (rounded < min) {
      rounded += step;
    }
    if (rounded >= min && rounded <= max) {
      result = rounded;
    }
  }
  return result;
}

static void strip_whitespace(char *text, int trim, int multiple) {
  char *out = text, *start = text;
  for (const char *p = text;; p++) {
    if (*p == '\r' || *p == '\n') {
      continue;
    }
    if (!*p || (multiple && *p == ',')) {
      while (trim && out > start && strchr(" \t\f", out[-1])) {
        out--;
      }
      *out++ = *p;
      if (!*p) {
        break;
      }
      start = out;
    } else if (!(trim && out == start && strchr(" \t\f", *p))) {
      *out++ = *p;
    }
  }
}

static ZxValue sanitize_input(ZxRuntime *r, Node *node, char *text) {
  const char *type = input_type(node);
  if (token_in("month date week time datetime-local", type)) {
    if (!calendar_value(text, type)) {
      *text = 0;
    }
  } else if (!strcmp(type, "color")) {
    if (*text != '#' || strspn(text + 1, "0123456789abcdefABCDEF") != 6 || text[7]) {
      return zx_utf8(r, "#000000");
    }
    for (char *p = text; *p; p++) {
      *p = (char)tolower((unsigned char)*p);
    }
  } else if (!strcmp(type, "number")) {
    if (isnan(input_number(text, NAN))) {
      *text = 0;
    }
  } else if (!strcmp(type, "range")) {
    return zx_text(r, zx_number(range_value(node, text)));
  } else if (token_in("text search url tel email password", type)) {
    strip_whitespace(text, token_in("email url", type),
                     !strcmp(type, "email") && attribute(node, "multiple"));
  }
  return zx_utf8(r, text);
}

static void set_control_value(ZxRuntime *r, Node *node, ZxValue value) {
  if (value.type == ZX_NULL) {
    value = zx_utf8(r, "");
  }
  if (element_in(node, "textarea")) {
    node->value = zx_text(r, value);
    return;
  }
  const char *type = input_type(node);
  if (!strcmp(type, "file")) {
    if (zx_text(r, value).heap->length) {
      dom_exception(r, "InvalidStateError", "file inputs can only be cleared");
    }
    node->files = zx_void();
    node->value = zx_void();
    return;
  }
  char *text = zx_to_utf8(r, value);
  node->value = sanitize_input(r, node, text);
  free(text);
}

static ZxValue control_value(ZxRuntime *r, Node *node) {
  if (node->value.type != ZX_VOID) {
    return node->value;
  }
  if (element_in(node, "textarea")) {
    return text_content(r, node);
  }
  const char *type = input_type(node);
  const char *raw = attribute(node, "value");
  if (!strcmp(type, "file")) {
    if (node->files.type == ZX_USERDATA && field(r, node->files, "length").number) {
      ZxValue file = zx_get(r, node->files, zx_number(0));
      return zx_join_strings(r, zx_utf8(r, "C:\\fakepath\\"), field(r, file, "name"));
    }
    return zx_utf8(r, "");
  }
  if (!raw && token_in("checkbox radio", type)) {
    return zx_utf8(r, "on");
  }
  size_t size = raw ? strlen(raw) : 0;
  char *copy = malloc(size + 1);
  if (!copy) {
    zx_error("out of memory");
  }
  memcpy(copy, raw ? raw : "", size + 1);
  ZxValue result = sanitize_input(r, node, copy);
  free(copy);
  return result;
}
