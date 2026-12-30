/* Document cookies live in the browsing session. The network transport is
 * credential-free and never imports cookies from the desktop browser. */
enum {
  COOKIE_NAME,
  COOKIE_VALUE,
  COOKIE_PATH,
  COOKIE_EXPIRES,
  COOKIE_SECURE,
  COOKIE_SAME_SITE,
  COOKIE_PARTITIONED,
  COOKIE_FIELDS
};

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

/* Puts the cookie RECORD in the place of an older one, or takes that away when the new
 * one has expired. The cookie store of the page of DOC hears of a change. */
static void keep_cookie(ZxRuntime *r, Node *doc, ZxValue jar, const ZxValue *record) {
  int gone = record[COOKIE_EXPIRES].number <= (double)time(NULL), found = 0, same = 1;
  size_t index = jar.heap->length;
  for (size_t i = 0; i < jar.heap->length && !found; i++) {
    ZxValue *item = jar.heap->items[i].heap->items;
    if (zx_same_value(item[COOKIE_NAME], record[COOKIE_NAME]) &&
        zx_same_value(item[COOKIE_PATH], record[COOKIE_PATH]) &&
        zx_same_value(item[COOKIE_PARTITIONED], record[COOKIE_PARTITIONED])) {
      found = 1;
      for (int k = 0; k < COOKIE_FIELDS; k++) {
        same &= zx_same_value(item[k], record[k]);
      }
      if (gone) {
        remove_index(jar, i);
      } else {
        jar.heap->items[i] = zx_array(r, record, COOKIE_FIELDS);
      }
    } else if (index == jar.heap->length &&
               item[COOKIE_PATH].heap->length < record[COOKIE_PATH].heap->length) {
      index = i;
    }
  }
  if (gone ? !found : found && same) {
    return;
  }
  if (!found) {
    push(r, jar, zx_void());
    ZxValue *items = jar.heap->items;
    memmove(items + index + 1, items + index,
            (jar.heap->length - index - 1) * sizeof *items);
    items[index] = zx_array(r, record, COOKIE_FIELDS);
  }
  ZxValue watcher = field(r, doc->self, "[[cookies]]");
  if (watcher.type == ZX_FUNCTION) {
    ZxValue change[] = {zx_array(r, record, COOKIE_FIELDS), zx_boolean(gone)};
    zx_call(r, watcher, change, 2);
  }
}

static void store_cookie(ZxRuntime *r, Node *doc, ZxValue jar, char *line, char *path,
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
  int secure = 0, domain = 0, explicit_path = 0, partitioned = 0;
  const char *same_site = "lax";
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
      same_site = !strcasecmp(val, "None")     ? "none"
                  : !strcasecmp(val, "Strict") ? "strict"
                                               : "lax";
    } else if (!strcasecmp(key, "Partitioned")) {
      partitioned = 1;
    }
  }
  int host_prefix = !strncasecmp(name, "__Host-", 7);
  if ((secure && !secure_origin) ||
      (!secure && (partitioned || !strcmp(same_site, "none") || host_prefix ||
                   !strncasecmp(name, "__Secure-", 9))) ||
      (host_prefix && (domain || !explicit_path || strcmp(path, "/")))) {
    return;
  }
  if (!isnan(max_age)) {
    expires = now + max_age;
  }
  ZxValue record[] = {zx_utf8(r, name),       zx_utf8(r, value),  zx_utf8(r, path),
                      zx_number(expires),     zx_boolean(secure), zx_utf8(r, same_site),
                      zx_boolean(partitioned)};
  keep_cookie(r, doc, jar, record);
}

/* The cookies that DOC shares with the pages of its origin around it. */
static ZxValue cookie_jar(ZxRuntime *r, Node *doc) {
  while (!doc->isolated && doc->frame.type == ZX_USERDATA) {
    Node *parent_doc = tree_root(unwrap(doc->frame));
    if (parent_doc->html.type != HTML_DOCUMENT || parent_doc->isolated) {
      break;
    }
    doc = parent_doc;
  }
  if (doc->cookies.type == ZX_VOID) {
    doc->cookies = zx_array(r, NULL, 0);
  }
  ZxValue jar = doc->cookies;
  double now = (double)time(NULL);
  for (size_t i = jar.heap->length; i; i--) {
    if (jar.heap->items[i - 1].heap->items[COOKIE_EXPIRES].number <= now) {
      remove_index(jar, i - 1);
    }
  }
  return jar;
}

static ZxValue document_cookies(ZxRuntime *r, Node *doc, const ZxValue *write) {
  if (doc->opaque_origin) {
    dom_exception(r, "SecurityError", "opaque documents cannot access cookies");
  }
  if (doc->window.type == ZX_VOID) {
    return zx_utf8(r, "");
  }
  ZxValue jar = cookie_jar(r, doc);
  Node *owner = doc;
  while (!owner->isolated && owner->frame.type == ZX_USERDATA &&
         tree_root(unwrap(owner->frame))->html.type == HTML_DOCUMENT &&
         !tree_root(unwrap(owner->frame))->isolated) {
    owner = tree_root(unwrap(owner->frame));
  }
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
  /* What a program makes itself is as trustworthy as the program. */
  int secure = !zx_same_value(url_part(r, url, "protocol"), zx_utf8(r, "http:"));
  double now = (double)time(NULL);
  ZxValue result = zx_void();
  if (write) {
    char *line = zx_to_utf8(r, zx_text(r, *write));
    char *host = zx_to_utf8(r, url_part(r, url, "hostname"));
    store_cookie(r, doc, jar, line, path, host, secure, now);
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
        ZxValue pair = zx_join_strings(r, item[COOKIE_NAME], zx_utf8(r, "="));
        push(r, pairs, zx_join_strings(r, pair, item[COOKIE_VALUE]));
      }
      free(scope);
    }
    ZxValue separator = zx_utf8(r, "; ");
    result = zx_array_join(r, pairs, separator);
  }
  free(path);
  return result;
}
