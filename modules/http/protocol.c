#include "protocol.h"
#include "zx/json.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static ZxValue field(ZxRuntime *r, ZxValue v, const char *name) {
  return v.type == ZX_OBJECT ? zx_get(r, v, zx_utf8(r, name)) : zx_void();
}

static char *text(ZxRuntime *r, ZxValue v, size_t max) {
  if (v.type != ZX_STRING || v.heap->length > max) {
    return NULL;
  }
  size_t n;
  char *s = zx_to_utf8_bytes(r, v, &n);
  if (n > max || memchr(s, 0, n)) {
    free(s);
    return NULL;
  }
  return s;
}

static int integer(ZxValue v, long min, long max) {
  return v.type == ZX_NUMBER && v.number >= min && v.number <= max &&
         floor(v.number) == v.number;
}

void zx_http_request_free(ZxHttpRequest *q) {
  free(q->url);
  free(q->method);
  free(q->body);
  for (size_t i = 0; i < 32; i++) {
    free(q->names[i]);
    free(q->values[i]);
  }
  memset(q, 0, sizeof *q);
}

int zx_http_request(ZxRuntime *r, ZxValue input, ZxHttpRequest *q) {
  if (input.type != ZX_STRING || input.heap->length > 8388608) {
    return 0;
  }
  ZxValue parsed = zx_json_parse(r, input, 1);
  if (!zx_truth(field(r, parsed, "ok"))) {
    return 0;
  }
  ZxValue v = field(r, parsed, "value");
  char *op = text(r, field(r, v, "op"), 6);
  if (!op) {
    return 0;
  }
  q->op = !strcmp(op, "start")    ? HTTP_START
          : !strcmp(op, "poll")   ? HTTP_POLL
          : !strcmp(op, "cancel") ? HTTP_CANCEL
                                  : 0;
  free(op);
  if (!q->op) {
    return 0;
  }
  if (q->op != HTTP_START) {
    ZxValue id = field(r, v, "id");
    if (!integer(id, 1, 2147483647)) {
      return 0;
    }
    q->id = (int)id.number;
    return 1;
  }
  q->url = text(r, field(r, v, "url"), 8192);
  q->method = text(r, field(r, v, "method"), 7);
  ZxValue body = field(r, v, "body"), timeout = field(r, v, "timeout"),
          max = field(r, v, "maxBytes"), headers = field(r, v, "headers");
  if (!q->url || !q->method || body.type != ZX_STRING || body.heap->length > 1048576 ||
      !integer(timeout, 1, 120000) || !integer(max, 1, 5242880) ||
      headers.type != ZX_ARRAY || headers.heap->length > 32) {
    return 0;
  }
  size_t offset = !strncmp(q->url, "https://", 8)  ? 8
                  : !strncmp(q->url, "http://", 7) ? 7
                                                   : 0;
  if (!offset || !q->url[offset] || q->url[offset] == '/' || q->url[offset] == '?') {
    return 0;
  }
  int authority = 1;
  for (size_t i = offset; q->url[i]; i++) {
    unsigned c = (unsigned char)q->url[i];
    if (c == '/' || c == '?') {
      authority = 0;
    }
    if (c < 33 || c > 126 || c == '#' || c == '\\' || (authority && c == '@')) {
      return 0;
    }
  }
  if (strcmp(q->method, "GET") && strcmp(q->method, "POST") &&
      strcmp(q->method, "PUT") && strcmp(q->method, "DELETE") &&
      strcmp(q->method, "HEAD") && strcmp(q->method, "OPTIONS")) {
    return 0;
  }
  q->body = zx_to_utf8_bytes(r, body, &q->body_length);
  if (q->body_length > 1048576 ||
      ((!strcmp(q->method, "GET") || !strcmp(q->method, "HEAD")) && q->body_length)) {
    return 0;
  }
  q->timeout = (long)timeout.number;
  q->max_bytes = (size_t)max.number;
  q->header_count = headers.heap->length;
  for (size_t i = 0; i < q->header_count; i++) {
    ZxValue h = headers.heap->items[i];
    char *name = q->names[i] = text(r, field(r, h, "name"), 128);
    char *value = q->values[i] = text(r, field(r, h, "value"), 8192);
    if (!name || !*name || !value) {
      return 0;
    }
    char lower[129];
    size_t j = 0;
    for (; name[j]; j++) {
      unsigned c = (unsigned char)name[j];
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') || strchr("!#$%&'*+-.^_`|~", c))) {
        return 0;
      }
      lower[j] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : (char)c;
    }
    lower[j] = 0;
    if (!strcmp(lower, "host") || !strcmp(lower, "content-length") ||
        !strcmp(lower, "connection") || !strcmp(lower, "transfer-encoding") ||
        !strcmp(lower, "accept-encoding") || !strcmp(lower, "cookie") ||
        !strcmp(lower, "origin") || !strcmp(lower, "referer") ||
        !strcmp(lower, "user-agent") || !strncmp(lower, "sec-", 4) ||
        !strncmp(lower, "proxy-", 6)) {
      return 0;
    }
    for (j = 0; value[j]; j++) {
      unsigned c = (unsigned char)value[j];
      if (c != 9 && (c < 32 || c > 126)) {
        return 0;
      }
    }
  }
  return 1;
}

ZxValue zx_http_error(ZxRuntime *r, const char *error) {
  ZxValue keys[] = {zx_utf8(r, "state"), zx_utf8(r, "error")};
  ZxValue values[] = {zx_utf8(r, "error"), zx_utf8(r, error)};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

int zx_http_utf8(const unsigned char *s, size_t n) {
  for (size_t i = 0; i < n;) {
    unsigned c = s[i++], k, value, min;
    if (c < 128) {
      continue;
    }
    if (c >= 194 && c <= 223) {
      k = 1;
      value = c & 31;
      min = 128;
    } else if (c >= 224 && c <= 239) {
      k = 2;
      value = c & 15;
      min = 2048;
    } else if (c >= 240 && c <= 244) {
      k = 3;
      value = c & 7;
      min = 65536;
    } else {
      return 0;
    }
    if (k > n - i) {
      return 0;
    }
    while (k--) {
      c = s[i++];
      if ((c & 192) != 128) {
        return 0;
      }
      value = (value << 6) | (c & 63);
    }
    if (value < min || value > 1114111 || (value >= 55296 && value <= 57343)) {
      return 0;
    }
  }
  return 1;
}

ZxValue zx_http_done(ZxRuntime *r, long status, const char *body, size_t n) {
  if (status < 200 || status > 599) {
    return zx_http_error(r, "network");
  }
  if (!zx_http_utf8((const unsigned char *)body, n)) {
    return zx_http_error(r, "utf8");
  }
  ZxValue keys[] = {zx_utf8(r, "state"), zx_utf8(r, "status"), zx_utf8(r, "body")};
  ZxValue values[] = {zx_utf8(r, "done"), zx_number(status), zx_utf8_bytes(r, body, n)};
  return zx_json_stringify(r, zx_object(r, keys, values, 3));
}
