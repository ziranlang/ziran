#include "protocol.h"
#include "zx/json.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static ZxValue field(ZxRuntime *r, ZxValue v, const char *name) {
  return v.type == ZX_OBJECT ? zx_get(r, v, zx_utf8(r, name)) : zx_void();
}

static int integer(ZxValue v, long min, long max) {
  return v.type == ZX_NUMBER && v.number >= min && v.number <= max &&
         floor(v.number) == v.number;
}

static char *text(ZxRuntime *r, ZxValue v, size_t max, int nul, size_t *length) {
  if (v.type != ZX_STRING || v.heap->length > max) {
    return NULL;
  }
  for (size_t i = 0; i < v.heap->length; i++) {
    unsigned c = v.heap->text[i];
    if (c >= 0xd800 && c <= 0xdbff) {
      if (++i >= v.heap->length || v.heap->text[i] < 0xdc00 ||
          v.heap->text[i] > 0xdfff) {
        return NULL;
      }
    } else if (c >= 0xdc00 && c <= 0xdfff) {
      return NULL;
    }
  }
  size_t n;
  char *s = zx_to_utf8_bytes(r, v, &n);
  if (n > max || (!nul && memchr(s, 0, n))) {
    free(s);
    return NULL;
  }
  if (length) {
    *length = n;
  }
  return s;
}

void zx_files_request_free(ZxFilesRequest *q) {
  free(q->title);
  free(q->confirm);
  free(q->cancel);
  free(q->name);
  if (q->text) {
    memset(q->text, 0, q->length);
    free(q->text);
  }
  for (size_t i = 0; i < 8; i++) {
    free(q->types[i]);
  }
  memset(q, 0, sizeof *q);
}

int zx_files_request(ZxRuntime *r, ZxValue input, ZxFilesRequest *q) {
  if (input.type != ZX_STRING || input.heap->length > 6300000) {
    return 0;
  }
  ZxValue parsed = zx_json_parse(r, input, 1);
  if (!zx_truth(field(r, parsed, "ok"))) {
    return 0;
  }
  ZxValue v = field(r, parsed, "value");
  char *op = text(r, field(r, v, "op"), 6, 0, NULL);
  if (!op) {
    return 0;
  }
  q->op = !strcmp(op, "open")     ? FILES_OPEN
          : !strcmp(op, "save")   ? FILES_SAVE
          : !strcmp(op, "poll")   ? FILES_POLL
          : !strcmp(op, "cancel") ? FILES_CANCEL
                                  : 0;
  free(op);
  if (!q->op) {
    return 0;
  }
  if (q->op >= FILES_POLL) {
    ZxValue id = field(r, v, "id");
    if (!integer(id, 1, 2147483647)) {
      return 0;
    }
    q->id = (int)id.number;
    return 1;
  }
  q->title = text(r, field(r, v, "title"), 256, 0, NULL);
  q->confirm = text(r, field(r, v, "confirm"), 256, 0, NULL);
  q->cancel = text(r, field(r, v, "cancel"), 256, 0, NULL);
  if (!q->title || !*q->title || !q->confirm || !*q->confirm || !q->cancel ||
      !*q->cancel) {
    return 0;
  }
  ZxValue types = field(r, v, "types");
  if (types.type != ZX_ARRAY || !types.heap->length || types.heap->length > 8) {
    return 0;
  }
  q->count = types.heap->length;
  for (size_t i = 0; i < q->count; i++) {
    char *s = q->types[i] = text(r, types.heap->items[i], 127, 0, NULL);
    if (!s) {
      return 0;
    }
    char *slash = strchr(s, '/');
    if (!slash || slash == s || !slash[1] || strchr(slash + 1, '/')) {
      return 0;
    }
    for (size_t j = 0; s[j]; j++) {
      unsigned c = (unsigned char)s[j];
      if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') || strchr("/!#$&^_.+-*", c))) {
        return 0;
      }
    }
  }
  if (q->op == FILES_OPEN) {
    ZxValue n = field(r, v, "maxBytes");
    if (!integer(n, 1, 1048576)) {
      return 0;
    }
    q->limit = (size_t)n.number;
    return 1;
  }
  q->name = text(r, field(r, v, "name"), 255, 0, NULL);
  q->text = text(r, field(r, v, "text"), 1048576, 1, &q->length);
  if (!q->name || !*q->name || !strcmp(q->name, ".") || !strcmp(q->name, "..") ||
      !q->text) {
    return 0;
  }
  for (size_t i = 0; q->name[i]; i++) {
    unsigned c = (unsigned char)q->name[i];
    if (c < 32 || c == 127 || c == '/' || c == '\\') {
      return 0;
    }
  }
  return 1;
}

int zx_files_utf8(const unsigned char *s, size_t n) {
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

ZxValue zx_files_error(ZxRuntime *r, const char *error) {
  ZxValue keys[] = {zx_utf8(r, "state"), zx_utf8(r, "error")},
          values[] = {zx_utf8(r, "error"), zx_utf8(r, error)};
  return zx_json_stringify(r, zx_object(r, keys, values, 2));
}

ZxValue zx_files_done(ZxRuntime *r, const char *name, const char *text, size_t n) {
  ZxValue keys[] = {zx_utf8(r, "state"), zx_utf8(r, "name"), zx_utf8(r, "text")},
          values[] = {zx_utf8(r, "done"), zx_utf8(r, name), zx_utf8_bytes(r, text, n)};
  return zx_json_stringify(r, zx_object(r, keys, values, 3));
}
