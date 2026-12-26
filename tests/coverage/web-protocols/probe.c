#include "http/transport.h"
#include "http/sse.h"
#include "websocket/transport.h"
#include <assert.h>
#include <stdio.h>
#include <poll.h>
static char body[4096];
static size_t used;
static ZxSse stream;
static int events;

static void emit(const ZxSse *s, void *ctx) {
  (void)ctx;
  assert(s->has_retry && s->retry_ms == 42 && s->id_length == 1 && s->id[0] == '7');
  if (!events) {
    assert(s->event_length == 4 && !memcmp(s->event, "note", 4));
    assert(s->used == 5 && !memcmp(s->data, "é\nok", 5));
  } else {
    assert(!s->event_length && !s->used);
  }
  events++;
}

static size_t receive(char *p, size_t size, size_t count, void *ctx) {
  size_t n = size * count;
  if (n >= sizeof body - used) {
    return 0;
  }
  memcpy(body + used, p, n);
  used += n;
  body[used] = 0;
  if (ctx) {
    for (size_t i = 0; i < n; i++) {
      assert(zx_sse_feed(&stream, p + i, 1, emit, NULL));
    }
  }
  return n;
}

#define OK(expr)                                                                       \
  do {                                                                                 \
    CURLcode rc = (expr);                                                              \
    if (rc != CURLE_OK) {                                                              \
      fprintf(stderr, "%s: %s\n", #expr, curl_easy_strerror(rc));                      \
      exit(1);                                                                         \
    }                                                                                  \
  } while (0)
#include <stdlib.h>

static void ws(CURL *easy) {
  OK(curl_easy_perform(easy));
  curl_socket_t fd;
  OK(curl_easy_getinfo(easy, CURLINFO_ACTIVESOCKET, &fd));
  struct pollfd poller = {fd, POLLIN, 0};
  for (int i = 0; i < 2; i++) {
    const char *msg = i ? "\0\xff" : "hi";
    size_t sent = 0;
    unsigned flags = i ? CURLWS_BINARY : CURLWS_TEXT;
    OK(curl_ws_send(easy, msg, 2, &sent, 0, flags));
    assert(sent == 2);
    char buf[16];
    const struct curl_ws_frame *info;
    size_t got = 0;
    CURLcode r;
    while ((r = curl_ws_recv(easy, buf, sizeof buf, &got, &info)) == CURLE_AGAIN) {
      assert(poll(&poller, 1, 3000) == 1);
    }
    OK(r);
    assert((info->flags & flags) && got == 2 && !memcmp(buf, msg, 2));
  }
  size_t sent;
  OK(curl_ws_send(easy, "\x03\xe8", 2, &sent, 0, CURLWS_CLOSE));
  assert(sent == 2);
}

int main(int argc, char **argv) {
  assert(argc == 5);
  const char *mode = argv[1], *url = argv[2];
  CURL *e = curl_easy_init();
  assert(e);
  OK(curl_easy_setopt(e, CURLOPT_TIMEOUT_MS, 6000L));
  if (strcmp(argv[3], "-")) {
    OK(curl_easy_setopt(e, CURLOPT_CAINFO, argv[3]));
  }
  if (!strcmp(mode, "ws")) {
    OK(zx_ws_transport(e, url, 0, NULL));
    ws(e);
    curl_easy_cleanup(e);
    return 0;
  }
  long version = !strcmp(mode, "h3")   ? CURL_HTTP_VERSION_3ONLY
                 : !strcmp(mode, "h2") ? CURL_HTTP_VERSION_2TLS
                                       : CURL_HTTP_VERSION_1_1;
  OK(zx_http_transport(e, url, version, !strcmp(mode, "local")));
  OK(curl_easy_setopt(e, CURLOPT_WRITEFUNCTION, receive));
  OK(curl_easy_setopt(e, CURLOPT_WRITEDATA, !strcmp(mode, "sse") ? &stream : NULL));
  CURLcode result = curl_easy_perform(e);
  if (!strcmp(mode, "reject")) {
    assert(result == CURLE_PEER_FAILED_VERIFICATION);
    curl_easy_cleanup(e);
    return 0;
  }
  OK(result);
  long status, negotiated;
  OK(curl_easy_getinfo(e, CURLINFO_HTTP_VERSION, &negotiated));
  OK(curl_easy_getinfo(e, CURLINFO_RESPONSE_CODE, &status));
  assert(negotiated == (version == CURL_HTTP_VERSION_3ONLY  ? CURL_HTTP_VERSION_3
                        : version == CURL_HTTP_VERSION_2TLS ? CURL_HTTP_VERSION_2_0
                                                            : CURL_HTTP_VERSION_1_1));
  if (!strcmp(mode, "redirect")) {
    char *location = NULL;
    OK(curl_easy_getinfo(e, CURLINFO_REDIRECT_URL, &location));
    assert(status == 302 && location && strstr(location, "/target"));
  } else {
    assert(status == 200);
    if (!strcmp(mode, "sse")) {
      assert(events == 2);
    } else {
      assert(!strcmp(body, argv[4]));
    }
  }
  if (!strcmp(mode, "cookie")) {
    assert(!http_valid_header("Cookie", "sid=7"));
    used = 0;
    OK(curl_easy_perform(e));
    assert(!strcmp(body, "clean"));
  }
  if (!strcmp(mode, "cache")) {
    struct curl_header *h = NULL;
    assert(!curl_easy_header(e, "ETag", 0, CURLH_HEADER, -1, &h));
    assert(!strcmp(h->value, "\"v1\""));
    char line[64];
    snprintf(line, sizeof line, "If-None-Match: %s", h->value);
    struct curl_slist *headers = curl_slist_append(NULL, line);
    assert(headers);
    OK(curl_easy_setopt(e, CURLOPT_HTTPHEADER, headers));
    used = 0;
    OK(curl_easy_perform(e));
    OK(curl_easy_getinfo(e, CURLINFO_RESPONSE_CODE, &status));
    assert(status == 304 && !used);
    curl_slist_free_all(headers);
  }
  curl_easy_cleanup(e);
  return 0;
}
