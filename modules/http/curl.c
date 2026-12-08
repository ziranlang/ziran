#include "protocol.h"
#include "../host/services.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct {
  int id, done, oversized;
  CURL *easy;
  CURLcode result;
  struct curl_slist *headers;
  char *upload, *body;
  size_t length, capacity, limit;
} Transfer;

typedef struct {
  CURLM *multi;
  int next_id;
  Transfer transfers[HTTP_CAPACITY];
} Http;

static size_t receive(char *bytes, size_t size, size_t count, void *state) {
  Transfer *t = state;
  if (size && count > SIZE_MAX / size) {
    return 0;
  }
  size_t n = size * count;
  if (n > t->limit - t->length) {
    t->oversized = 1;
    return 0;
  }
  size_t needed = t->length + n;
  if (needed > t->capacity) {
    size_t capacity = t->capacity ? t->capacity : 4096;
    while (capacity < needed) {
      capacity *= 2;
    }
    if (capacity > t->limit) {
      capacity = t->limit;
    }
    char *body = realloc(t->body, capacity);
    if (!body) {
      return 0;
    }
    t->body = body;
    t->capacity = capacity;
  }
  if (n) {
    memcpy(t->body + t->length, bytes, n);
  }
  t->length += n;
  return n;
}

static void clear(Http *h, Transfer *t) {
  if (t->easy) {
    curl_multi_remove_handle(h->multi, t->easy);
    curl_easy_cleanup(t->easy);
  }
  curl_slist_free_all(t->headers);
  free(t->upload);
  free(t->body);
  memset(t, 0, sizeof *t);
}

static void dispose(void *state) {
  Http *h = state;
  for (int i = 0; i < HTTP_CAPACITY; i++) {
    clear(h, &h->transfers[i]);
  }
  curl_multi_cleanup(h->multi);
  free(h);
  curl_global_cleanup();
}

static ZxValue start(ZxRuntime *r, Http *h, ZxHttpRequest *q) {
  Transfer *t = NULL;
  for (int i = 0; i < HTTP_CAPACITY; i++) {
    if (!h->transfers[i].id) {
      t = &h->transfers[i];
      break;
    }
  }
  if (!t || h->next_id == 2147483647) {
    return zx_http_error(r, "capacity");
  }
  t->easy = curl_easy_init();
  if (!t->easy) {
    return zx_http_error(r, "network");
  }
  t->limit = q->max_bytes;
#define SET(option, value)                                                             \
  do {                                                                                 \
    if (curl_easy_setopt(t->easy, option, value) != CURLE_OK)                          \
      goto failed;                                                                     \
  } while (0)
  SET(CURLOPT_URL, q->url);
  SET(CURLOPT_PROTOCOLS_STR, "http,https");
  SET(CURLOPT_FOLLOWLOCATION, 0L);
  SET(CURLOPT_NOSIGNAL, 1L);
  SET(CURLOPT_TIMEOUT_MS, q->timeout);
  SET(CURLOPT_WRITEFUNCTION, receive);
  SET(CURLOPT_WRITEDATA, t);
  SET(CURLOPT_PRIVATE, t);
  SET(CURLOPT_ACCEPT_ENCODING, "");
  /* Never infer credentials from ~/.netrc or retain a shared cookie jar. */
  SET(CURLOPT_NETRC, (long)CURL_NETRC_IGNORED);
  if (!strcmp(q->method, "HEAD")) {
    SET(CURLOPT_NOBODY, 1L);
  } else if (strcmp(q->method, "GET")) {
    t->upload = q->body;
    q->body = NULL;
    SET(CURLOPT_POSTFIELDS, t->upload);
    SET(CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)q->body_length);
  }
  SET(CURLOPT_CUSTOMREQUEST, q->method);
  for (size_t i = 0; i < q->header_count; i++) {
    size_t n = strlen(q->names[i]) + strlen(q->values[i]) + 3;
    char *line = malloc(n);
    if (!line) {
      goto failed;
    }
    snprintf(line, n, *q->values[i] ? "%s: %s" : "%s;%s", q->names[i], q->values[i]);
    struct curl_slist *headers = curl_slist_append(t->headers, line);
    free(line);
    if (!headers) {
      goto failed;
    }
    t->headers = headers;
  }
  SET(CURLOPT_HTTPHEADER, t->headers);
  if (curl_multi_add_handle(h->multi, t->easy) != CURLM_OK) {
    goto failed;
  }
  int running;
  if (curl_multi_perform(h->multi, &running) != CURLM_OK) {
    goto failed;
  }
  t->id = ++h->next_id;
  char reply[64];
  snprintf(reply, sizeof reply, "{\"state\":\"started\",\"id\":%d}", t->id);
  return zx_utf8(r, reply);
failed:
  clear(h, t);
  return zx_http_error(r, "network");
#undef SET
}

static ZxValue call(ZxRuntime *r, void *state, ZxValue request) {
  Http *h = state;
  ZxHttpRequest q = {0};
  if (!zx_http_request(r, request, &q)) {
    zx_http_request_free(&q);
    return zx_http_error(r, "request");
  }
  if (q.op == HTTP_START) {
    ZxValue reply = start(r, h, &q);
    zx_http_request_free(&q);
    return reply;
  }
  Transfer *t = NULL;
  for (int i = 0; i < HTTP_CAPACITY; i++) {
    if (h->transfers[i].id == q.id) {
      t = &h->transfers[i];
    }
  }
  if (!t) {
    return zx_http_error(r, "unknown");
  }
  if (q.op == HTTP_CANCEL) {
    clear(h, t);
    return zx_utf8(r, "{\"state\":\"cancelled\"}");
  }
  int running;
  if (curl_multi_perform(h->multi, &running) != CURLM_OK) {
    clear(h, t);
    return zx_http_error(r, "network");
  }
  CURLMsg *message;
  int remaining;
  while ((message = curl_multi_info_read(h->multi, &remaining))) {
    if (message->msg != CURLMSG_DONE) {
      continue;
    }
    Transfer *completed = NULL;
    curl_easy_getinfo(message->easy_handle, CURLINFO_PRIVATE, &completed);
    if (completed) {
      completed->done = 1;
      completed->result = message->data.result;
    }
  }
  if (!t->done) {
    return zx_utf8(r, "{\"state\":\"pending\"}");
  }
  long status = 0;
  curl_easy_getinfo(t->easy, CURLINFO_RESPONSE_CODE, &status);
  ZxValue reply = t->oversized                            ? zx_http_error(r, "size")
                  : t->result == CURLE_OPERATION_TIMEDOUT ? zx_http_error(r, "timeout")
                  : t->result != CURLE_OK
                      ? zx_http_error(r, "network")
                      : zx_http_done(r, status, t->body ? t->body : "", t->length);
  clear(h, t);
  return reply;
}

void zx_http_prepare(ZxRuntime *r, void *platform) {
  (void)platform;
  if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
    zx_error("cannot initialize HTTP");
  }
  if (!(curl_version_info(CURLVERSION_NOW)->features & CURL_VERSION_ASYNCHDNS)) {
    zx_error("HTTP requires libcurl with asynchronous DNS");
  }
  Http *h = calloc(1, sizeof *h);
  if (!h || !(h->multi = curl_multi_init())) {
    zx_error("cannot initialize HTTP");
  }
  zx_register_service(r, "http", call, h, dispose);
}
