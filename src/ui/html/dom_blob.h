/* Object URLs retain the immutable byte sequence, not the mutable source
 * arrays. All windows in this runner share a registry until revocation. */
#include "zx/numeric_views.h"
#include <stdio.h>
#include <unistd.h>

typedef struct {
  size_t size;
  int file;
  char *bytes;
} BlobData;

static void free_blob(void *data) {
  BlobData *blob = data;
  free(blob->bytes);
  free(blob);
}

static const ZxClass blob_class = {"Blob", free_blob, NULL};

static char *extend_blob(BlobData *blob, size_t size) {
  if (size >= SIZE_MAX - blob->size) {
    zx_error("blob is too large");
  }
  char *bytes = realloc(blob->bytes, blob->size + size + 1);
  if (!bytes) {
    zx_error("out of memory");
  }
  blob->bytes = bytes;
  bytes += blob->size;
  blob->size += size;
  bytes[size] = 0;
  return bytes;
}

static void blob_part(ZxRuntime *r, BlobData *blob, ZxValue part, int native_endings) {
  BlobData *other = zx_userdata_data(part, &blob_class);
  if (other) {
    memcpy(extend_blob(blob, other->size), other->bytes, other->size);
    return;
  }
  if (part.type == ZX_USERDATA) {
    const char *name = part.heap->userdata_class->name;
    if (token_in("ArrayBuffer TypedArray DataView", name)) {
      int view = strcmp(name, "ArrayBuffer") != 0;
      ZxValue bytes = field(r, part, "byteLength");
      ZxValue params[] = {zx_number(ZX_TA_U8), zx_number(ZX_TA_NEW),
                          view ? field(r, part, "buffer") : part,
                          view ? field(r, part, "byteOffset") : zx_number(0), bytes};
      ZxValue array = zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMERIC_ARRAY), params, 5);
      size_t n = (size_t)bytes.number;
      unsigned char *out = (unsigned char *)extend_blob(blob, n);
      for (size_t i = 0; i < n; i++) {
        out[i] = (unsigned char)zx_get(r, array, zx_number(i)).number;
      }
      return;
    }
  }
  size_t length;
  char *text = zx_to_utf8_bytes(r, zx_text(r, part), &length);
  /* Normalize each string part independently. Binary views and nested
   * blobs are already bytes and never undergo newline conversion. */
  if (native_endings) {
    size_t out = 0;
#ifdef _WIN32
    size_t lines = 0;
#endif
    for (size_t i = 0; i < length; ++i) {
      if (text[i] == '\r') {
        if (i + 1 < length && text[i + 1] == '\n') {
          ++i;
        }
        text[out++] = '\n';
      } else {
        text[out++] = text[i];
      }
#ifdef _WIN32
      lines += text[out - 1] == '\n';
#endif
    }
#ifdef _WIN32
    if (lines > SIZE_MAX - out) {
      zx_error("blob is too large");
    }
    char *dest = extend_blob(blob, out + lines);
    for (size_t i = 0; i < out; ++i) {
      if (text[i] == '\n') {
        *dest++ = '\r';
      }
      *dest++ = text[i];
    }
    free(text);
    return;
#endif
    length = out;
  }
  memcpy(extend_blob(blob, length), text, length);
  free(text);
}

enum { BLOB_TEXT, BLOB_BUFFER, BLOB_BYTES, BLOB_READERS };

static const char *const blob_readers[] = {"text", "arrayBuffer", "bytes"};

static ZxValue blob_content(ZxRuntime *r, ZxValue value, int reader) {
  BlobData *blob = zx_userdata_data(value, &blob_class);
  if (reader == BLOB_TEXT) {
    return zx_utf8_bytes(r, blob->bytes, blob->size);
  }
  ZxValue bytes = zx_numeric_array(r, ZX_TA_U8, blob->bytes, blob->size);
  return reader == BLOB_BYTES ? bytes : field(r, bytes, "buffer");
}

static ZxValue blob_read(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue *captures = fn.heap->items;
  return zx_promise_resolve(r, zx_promise_new(r),
                            blob_content(r, captures[0], (int)captures[1].number));
}

static ZxValue new_blob(ZxRuntime *, ZxValue type, BlobData **);

/* A position in the content, which counts from the end when it is negative. */
static size_t blob_position(ZxValue value, size_t size, size_t initial) {
  if (value.type == ZX_VOID) {
    return initial;
  }
  double at =
      value.type == ZX_NUMBER && value.number == value.number ? trunc(value.number) : 0;
  at = at < 0 ? at + size : at;
  return at < 0 ? 0 : at > size ? size : (size_t)at;
}

static ZxValue blob_slice(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  BlobData *blob = zx_userdata_data(fn.heap->items[0], &blob_class), *part;
  size_t start = blob_position(count ? args[0] : zx_void(), blob->size, 0);
  size_t end = blob_position(count > 1 ? args[1] : zx_void(), blob->size, blob->size);
  ZxValue result = new_blob(r, count > 2 ? zx_text(r, args[2]) : zx_utf8(r, ""), &part);
  if (end > start) {
    memcpy(extend_blob(part, end - start), blob->bytes + start, end - start);
  }
  return result;
}

static ZxValue blob_stream(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue blob_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  ZxValue fields = fn.heap->items[0];
  if (count == 3) {
    zx_set(r, fields, args[1], args[2]);
    return zx_void();
  }
  if (args[1].type == ZX_STRING) {
    for (int i = 0; i < BLOB_READERS; i++) {
      if (zx_same_value(args[1], zx_utf8(r, blob_readers[i]))) {
        ZxValue captures[] = {args[0], zx_number(i)};
        return zx_native_closure(r, blob_read, captures, 2);
      }
    }
    if (zx_same_value(args[1], zx_utf8(r, "slice"))) {
      return zx_native_closure(r, blob_slice, args, 1);
    }
    if (zx_same_value(args[1], zx_utf8(r, "stream"))) {
      return zx_native_closure(r, blob_stream, args, 1);
    }
    if (zx_same_value(args[1], zx_utf8(r, "size"))) {
      BlobData *blob = zx_userdata_data(args[0], &blob_class);
      return zx_number(blob->size);
    }
  }
  return zx_get(r, fields, args[1]);
}

static ZxValue new_blob(ZxRuntime *r, ZxValue type, BlobData **content) {
  BlobData *blob = calloc(1, sizeof *blob);
  if (!blob) {
    zx_error("out of memory");
  }
  ZxValue fields = own_fields(r),
          result = zx_userdata(r, &blob_class, blob,
                               zx_native_closure(r, blob_access, &fields, 1));
  extend_blob(blob, 0);
  char *mime = zx_to_utf8(r, type);
  for (char *p = mime; *p; p++) {
    if ((unsigned char)*p < 32 || (unsigned char)*p > 126) {
      mime[0] = 0;
      break;
    }
    *p = html_ascii_lower(*p);
  }
  put(r, fields, "type", zx_utf8(r, mime));
  free(mime);
  *content = blob;
  return result;
}

static ZxValue canvas_blob(ZxRuntime *r, Canvas *c, ZxValue type, ZxValue quality) {
  if (!c->width || !c->height) {
    return zx_null();
  }
  webgl_snapshot(r, c);
  CanvasPng png = {0};
  const char *format = canvas_encode(r, c, type, quality, &png);
  if (!format) {
    return zx_null();
  }
  BlobData *data;
  ZxValue blob = new_blob(r, zx_utf8(r, format), &data);
  memcpy(extend_blob(data, png.size), png.data, png.size);
  free(png.data);
  return blob;
}

static ZxValue blob_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (count && args[0].type != ZX_VOID && args[0].type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "expected blob parts");
  }
  int native_endings = 0;
  if (count > 1) {
    ZxValue endings =
        zx_text(r, init_field(r, args[1], "endings", zx_utf8(r, "transparent")));
    native_endings = zx_same_value(endings, zx_utf8(r, "native"));
    if (!native_endings && !zx_same_value(endings, zx_utf8(r, "transparent"))) {
      dom_exception(r, "TypeError", "invalid Blob endings");
    }
  }
  BlobData *blob;
  ZxValue result = new_blob(
      r, count > 1 ? init_field(r, args[1], "type", zx_utf8(r, "")) : zx_utf8(r, ""),
      &blob);
  if (count && args[0].type == ZX_ARRAY) {
    for (size_t i = 0; i < args[0].heap->length; i++) {
      blob_part(r, blob, args[0].heap->items[i], native_endings);
    }
  }
  return result;
}

/* A File owns the same immutable byte sequence and readers as a Blob. */
static ZxValue file_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  if (count < 2 || args[0].type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "File requires parts and a name");
  }
  ZxValue options = count > 2 ? args[2] : zx_void();
  ZxValue parts[] = {args[0], options};
  ZxValue name = zx_text(r, args[1]);
  ZxValue modified = init_field(r, options, "lastModified", zx_void());
  if (modified.type == ZX_VOID) {
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    modified = zx_number((double)now.tv_sec * 1000 + now.tv_nsec / 1000000);
  } else {
    modified = zx_number(event_number(r, modified, 1));
  }
  ZxValue file = blob_constructor(r, fn, parts, 2);
  BlobData *data = zx_userdata_data(file, &blob_class);
  data->file = 1;
  ZxValue fields = file.heap->items[0].heap->items[0];
  define_hidden(r, fields, "name", name, 0);
  define_hidden(r, fields, "lastModified", modified, 0);
  define_hidden(r, fields, "webkitRelativePath", zx_utf8(r, ""), 0);
  return file;
}

static ZxValue blob_registry(ZxRuntime *r) {
  return host_state(r).heap->items[4];
}

static void random_bytes(unsigned char *bytes, size_t length) {
  for (size_t at = 0; at < length; at += 256) {
    if (getentropy(bytes + at, length - at < 256 ? length - at : 256)) {
      zx_error("this system gives no random numbers");
    }
  }
}

/* A new random UUID. */
static void random_id(char id[37]) {
  unsigned char random[16];
  random_bytes(random, sizeof random);
  random[6] = (random[6] & 15) | 64;
  random[8] = (random[8] & 63) | 128;
  size_t at = 0;
  for (size_t i = 0; i < 16; i++) {
    if (i == 4 || i == 6 || i == 8 || i == 10) {
      id[at++] = '-';
    }
    snprintf(id + at, 3, "%02x", random[i]);
    at += 2;
  }
}

static int is_media_source(ZxRuntime *, ZxValue);

static ZxValue blob_url(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "object URL requires an argument");
  }
  ZxValue blobs = blob_registry(r);
  if (zx_truth(fn.heap->items[0])) {
    for (size_t i = 0; i < blobs.heap->length; i++) {
      if (zx_same_value(blobs.heap->items[i].heap->items[0], args[0])) {
        remove_index(blobs, i);
        break;
      }
    }
    return zx_void();
  }
  if (!zx_userdata_data(args[0], &blob_class) && !is_media_source(r, args[0])) {
    dom_exception(r, "TypeError", "expected Blob");
  }
  char id[37];
  random_id(id);
  ZxValue url = zx_join_strings(r, zx_utf8(r, "blob:"), fn.heap->items[1]);
  url = zx_join_strings(r, zx_join_strings(r, url, zx_utf8(r, "/")), zx_utf8(r, id));
  ZxValue pair[] = {url, args[0]};
  push(r, blobs, zx_array(r, pair, 2));
  return url;
}

static ZxValue lookup_blob(ZxRuntime *r, const char *src) {
  ZxValue url = zx_utf8_bytes(r, src, strcspn(src, "#")), blobs = blob_registry(r);
  for (size_t i = 0; i < blobs.heap->length; i++) {
    ZxValue *pair = blobs.heap->items[i].heap->items;
    if (zx_same_value(pair[0], url)) {
      return pair[1];
    }
  }
  return zx_void();
}

static void blob_constructors(ZxRuntime *r, ZxValue fields) {
  ZxValue statics = zx_object(r, NULL, NULL, 0);
  const char *ops[] = {"createObjectURL", "revokeObjectURL"};
  for (int i = 0; i < 2; i++) {
    ZxValue captures[] = {zx_boolean(i), field(r, fields, "origin")};
    put(r, statics, ops[i], zx_native_closure(r, blob_url, captures, 2));
  }
  for (int i = 0; i < 2; i++) {
    ZxValue predicate = zx_boolean(i);
    put(r, statics, i ? "canParse" : "parse",
        zx_native_closure(r, url_parse, &predicate, 1));
  }
  ZxValue url = zx_native_closure(r, url_constructor, &statics, 1);
  url.heap->function_properties = url.heap->items;
  put(r, fields, "URL", url);
  put(r, fields, "Blob", zx_native_closure(r, blob_constructor, NULL, 0));
  put(r, fields, "File", zx_native_closure(r, file_constructor, NULL, 0));
}

static void resource_constructors(ZxRuntime *r, Node *doc, ZxValue fields) {
  blob_constructors(r, fields);
  ZxValue constants = zx_object(r, NULL, NULL, 0);
  put(r, constants, "CONNECTING", zx_number(SSE_CONNECTING));
  put(r, constants, "OPEN", zx_number(SSE_OPEN));
  put(r, constants, "CLOSED", zx_number(SSE_CLOSED));
  ZxValue pair[] = {doc->self, constants};
  ZxValue source = zx_native_closure(r, event_source, pair, 2);
  source.heap->function_properties = source.heap->items + 1;
  put(r, fields, "EventSource", source);
}

/* The HTML tokenizer recognizes declarations inside actual meta tags and
 * excludes comments and raw text. A late declaration can restart decoding. */
static const char *charset_parameter(const char *text) {
  if (!text) {
    return NULL;
  }
  for (const char *p = text; *p; p++) {
    if (strncasecmp(p, "charset", 7)) {
      continue;
    }
    p += 7;
    p += strspn(p, " \t\n\r\f");
    if (!*p) {
      break;
    }
    if (*p != '=') {
      continue;
    }
    p++;
    p += strspn(p, " \t\n\r\f\"'");
    return p;
  }
  return NULL;
}

static int encoding_label(const char *label) {
  if (!label) {
    return 0;
  }
  label += strspn(label, " \t\n\r\f");
  size_t n = strcspn(label, " \t\n\r\f;\"'");
  const char *names[] = {"utf-8",      "utf8",   "windows-1252",
                         "iso-8859-1", "latin1", "us-ascii"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (strlen(names[i]) == n && !strncasecmp(names[i], label, n)) {
      return i < 2 ? 1 : 2;
    }
  }
  return 0;
}

static int meta_encoding(const HtmlNode *root) {
  for (const HtmlNode *n = root->first_child; n;) {
    if (n->type == HTML_ELEMENT && n->ns == HTML_NS_HTML && !strcmp(n->name, "meta")) {
      const char *label = html_element_attribute(n, "charset"),
                 *http = html_element_attribute(n, "http-equiv");
      if (!label && http && !strcasecmp(http, "content-type")) {
        label = charset_parameter(html_element_attribute(n, "content"));
      }
      int encoding = encoding_label(label);
      if (encoding) {
        return encoding;
      }
    }
    if (n->first_child) {
      n = n->first_child;
      continue;
    }
    while (n != root && !n->next_sibling) {
      n = n->parent;
    }
    if (n == root) {
      break;
    }
    n = n->next_sibling;
  }
  return 0;
}

static Node *blob_document(ZxRuntime *r, ZxValue resource) {
  BlobData *blob = zx_userdata_data(resource, &blob_class);
  if (!blob) {
    dom_exception(r, "NetworkError", "object URL is unavailable");
  }
  char *type = zx_to_utf8(r, field(r, resource, "type"));
  int encoding = encoding_label(charset_parameter(type));
  type[strcspn(type, "; \t")] = 0;
  if (xml_mime(type)) {
    Node *doc = parse_xml_document(r, blob->bytes, blob->size, type);
    free(type);
    return doc;
  }
  int plain = !strcmp(type, "text/plain"), html = !strcmp(type, "text/html");
  free(type);
  if (!plain && !html) {
    zx_error("unsupported object URL document type");
  }
  const char *bytes = blob->bytes;
  size_t length = blob->size;
  if (length >= 3 && !memcmp(bytes, "\xef\xbb\xbf", 3)) {
    bytes += 3;
    length -= 3;
    encoding = 1;
  }
  HtmlDocument *parsed = NULL;
  if (html && encoding != 2) {
    parsed = html_document_parse(bytes, length);
    if (!parsed) {
      zx_error("cannot parse HTML document");
    }
    if (!encoding) {
      encoding = meta_encoding(html_document_root(parsed));
    }
  }
  ZxValue text = zx_void();
  if (encoding == 2) {
    html_document_free(parsed);
    parsed = NULL;
    if (length > SIZE_MAX / sizeof(uint16_t)) {
      zx_error("document too large");
    }
    uint16_t *units = malloc((length ? length : 1) * sizeof *units);
    if (!units) {
      zx_error("out of memory");
    }
    for (size_t i = 0; i < length; i++) {
      units[i] = html_windows_1252((unsigned char)bytes[i]);
    }
    text = zx_string(r, units, length);
    free(units);
  } else if (plain) {
    text = zx_utf8_bytes(r, bytes, length);
  }
  Node *doc;
  if (plain) {
    doc = new_html_document(r);
    Node *pre = create_element(r, zx_utf8(r, "pre"));
    append(r, pre, text_node(r, text));
    append(r, unwrap(find_element(doc, "body", 0)), pre);
  } else {
    doc = parsed ? import_tree(r, parsed) : parse_html_document(r, text);
  }
  doc->plain_text = plain;
  doc->windows_1252 = encoding == 2;
  return doc;
}
