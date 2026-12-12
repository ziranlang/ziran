/* Document cookies live in the browsing session. The network transport is
 * credential-free and never imports cookies from the desktop browser. */
enum { COOKIE_NAME, COOKIE_PAIR, COOKIE_PATH, COOKIE_EXPIRES, COOKIE_SECURE };

static char *trim_cookie(char *text) {
  text += strspn(text, " \t");
  size_t length = strlen(text);
  while (length && (text[length - 1] == ' ' || text[length - 1] == '\t')) {
    text[--length] = 0;
  }
  return text;
}

static double cookie_expiration(const char *value) {
  static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const char *start = strchr(value, ',');
  if (start) {
    value = start + 1;
  }
  int day, year, hour, minute, second;
  char month[4];
  if (sscanf(value, " %2d%*[- ]%3[a-zA-Z]%*[- ]%4d %2d:%2d:%2d", &day, month, &year,
             &hour, &minute, &second) != 6) {
    return INFINITY;
  }
  if (year < 100) {
    year += year < 70 ? 2000 : 1900;
  }
  if (year < 1601 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 ||
      minute > 59 || second < 0 || second > 59) {
    return INFINITY;
  }
  for (int i = 0; i < 12; i++) {
    if (!strcasecmp(month, months[i])) {
      struct tm t = {.tm_year = year - 1900,
                     .tm_mon = i,
                     .tm_mday = day,
                     .tm_hour = hour,
                     .tm_min = minute,
                     .tm_sec = second};
      return (double)timegm(&t);
    }
  }
  return INFINITY;
}

static void store_cookie(ZxRuntime *r, ZxValue jar, char *line, char *path,
                         const char *host, int secure_origin, double now) {
  if (strlen(line) > 4096 || strpbrk(line, "\r\n")) {
    return;
  }
  char *next_attribute = strchr(line, ';');
  if (next_attribute) {
    *next_attribute++ = 0;
  }
  char *value = strchr(line, '=');
  if (!value) {
    return;
  }
  *value++ = 0;
  value = trim_cookie(value);
  char *name = trim_cookie(line);
  if (!*name || strpbrk(name, " \t,;")) {
    return;
  }
  int secure = 0, domain = 0, explicit_path = 0, none = 0;
  double expires = INFINITY, max_age = NAN;
  char *slash = strrchr(path, '/');
  if (!slash || slash == path) {
    path = "/";
  } else {
    *slash = 0;
  }
  while (next_attribute) {
    char *key = next_attribute;
    next_attribute = strchr(key, ';');
    if (next_attribute) {
      *next_attribute++ = 0;
    }
    char *val = strchr(key, '=');
    if (val) {
      *val++ = 0;
      val = trim_cookie(val);
    } else {
      val = "";
    }
    key = trim_cookie(key);
    if (!strcasecmp(key, "Max-Age")) {
      char *end;
      long seconds = strtol(val, &end, 10);
      if (end != val && !*end) {
        max_age = (double)seconds;
      }
    } else if (!strcasecmp(key, "Expires")) {
      expires = cookie_expiration(val);
    } else if (!strcasecmp(key, "Path") && *val == '/') {
      path = val;
      explicit_path = 1;
    } else if (!strcasecmp(key, "Domain")) {
      if (*val == '.') {
        val++;
      }
      if (!*val || strcasecmp(host, val)) {
        return;
      }
      domain = 1;
    } else if (!strcasecmp(key, "Secure")) {
      secure = 1;
    } else if (!strcasecmp(key, "HttpOnly")) {
      return;
    } else if (!strcasecmp(key, "SameSite")) {
      none = !strcasecmp(val, "None");
    }
  }
  int host_prefix = !strncasecmp(name, "__Host-", 7);
  if ((secure && !secure_origin) ||
      (!secure && (none || host_prefix || !strncasecmp(name, "__Secure-", 9))) ||
      (host_prefix && (domain || !explicit_path || strcmp(path, "/")))) {
    return;
  }
  if (!isnan(max_age)) {
    expires = now + max_age;
  }
  ZxValue key = zx_utf8(r, name), scope = zx_utf8(r, path);
  ZxValue pair =
      zx_binary(r, 0, zx_binary(r, 0, key, zx_utf8(r, "=")), zx_utf8(r, value));
  ZxValue record[] = {key, pair, scope, zx_number(expires), zx_boolean(secure)};
  size_t index = jar.heap->length;
  for (size_t i = 0; i < jar.heap->length; i++) {
    ZxValue *item = jar.heap->items[i].heap->items;
    if (zx_truth(zx_binary(r, 6, item[COOKIE_NAME], key)) &&
        zx_truth(zx_binary(r, 6, item[COOKIE_PATH], scope))) {
      if (expires <= now) {
        remove_index(jar, i);
      } else {
        jar.heap->items[i] = zx_array(r, record, 5);
      }
      return;
    }
    if (index == jar.heap->length &&
        item[COOKIE_PATH].heap->length < scope.heap->length) {
      index = i;
    }
  }
  if (expires > now) {
    push(r, jar, zx_void());
    ZxValue *items = jar.heap->items;
    memmove(items + index + 1, items + index,
            (jar.heap->length - index - 1) * sizeof *items);
    items[index] = zx_array(r, record, 5);
  }
}

static ZxValue document_cookies(ZxRuntime *r, Node *doc, const ZxValue *write) {
  if (doc->opaque_origin) {
    dom_exception(r, "SecurityError", "opaque documents cannot access cookies");
  }
  if (doc->window.type == ZX_VOID) {
    return zx_utf8(r, "");
  }
  Node *owner = doc;
  while (!owner->isolated && owner->frame.type == ZX_USERDATA) {
    Node *parent_doc = tree_root(unwrap(owner->frame));
    if (parent_doc->html.type != HTML_DOCUMENT || parent_doc->isolated) {
      break;
    }
    owner = parent_doc;
  }
  if (owner->cookies.type == ZX_VOID) {
    owner->cookies = zx_array(r, NULL, 0);
  }
  ZxValue jar = owner->cookies;
  ZxValue url = doc->inherited_base.type == ZX_STRING ? document_url(r, owner)
                                                      : document_url(r, doc);
  char *path = zx_to_utf8(r, url_part(r, url, "pathname"));
  if (*path != '/') {
    free(path);
    path = strdup("/");
    if (!path) {
      zx_error("out of memory");
    }
  }
  int secure =
      zx_truth(zx_binary(r, 6, url_part(r, url, "protocol"), zx_utf8(r, "https:")));
  double now = (double)time(NULL);
  for (size_t i = jar.heap->length; i; i--) {
    if (jar.heap->items[i - 1].heap->items[COOKIE_EXPIRES].number <= now) {
      remove_index(jar, i - 1);
    }
  }
  ZxValue result = zx_void();
  if (write) {
    char *line = zx_to_utf8(r, zx_text(r, *write));
    char *host = zx_to_utf8(r, url_part(r, url, "hostname"));
    store_cookie(r, jar, line, path, host, secure, now);
    free(host);
    free(line);
  } else {
    ZxValue pairs = zx_array(r, NULL, 0);
    for (size_t i = 0; i < jar.heap->length; i++) {
      ZxValue *item = jar.heap->items[i].heap->items;
      if (!secure && zx_truth(item[COOKIE_SECURE])) {
        continue;
      }
      char *scope = zx_to_utf8(r, item[COOKIE_PATH]);
      size_t n = strlen(scope);
      if (n && !strncmp(scope, path, n) &&
          (scope[n - 1] == '/' || path[n] == '/' || !path[n])) {
        push(r, pairs, item[COOKIE_PAIR]);
      }
      free(scope);
    }
    ZxValue separator = zx_utf8(r, "; ");
    result = zx_method(r, pairs, zx_utf8(r, "join"), &separator, 1);
  }
  free(path);
  return result;
}
