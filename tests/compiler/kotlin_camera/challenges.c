#include "services.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>

void zx_crypto_register(ZxRuntime *, void *);
void zx_activity_lifecycle_prepare(ZxRuntime *, void *);
void zx_react_prepare(ZxRuntime *, void *);
void zx_scroll_prepare(ZxRuntime *, void *);
void zx_private_storage_prepare(ZxRuntime *, void *);

static int polls, opened, closed, checked, unbound;
static const char *mode, *path;

static ZxValue respond(ZxRuntime *r, void *state, ZxValue value) {
  char *req = zx_to_utf8(r, value);
  const char *reply = "{}";

  char data[512];
  if (!strcmp(state, "activity-results")) {
    if (!strcmp(req, "{\"op\":\"newIntents\"}")) {
      free(req);
      return zx_utf8(r, "{\"ok\":true,\"intents\":[]}");
    }
    assert(!strcmp(req, "{\"op\":\"currentIntent\"}"));
    snprintf(data, sizeof(data),
             "{\"ok\":true,\"intent\":{\"component\":{\"className\":\"xyz.waozi.sleep."
             "CameraActivity\"},\"action\":\"%s\"}}",
             mode);
    reply = data;
  }
  if (!strcmp(state, "gatt")) {
    checked++;
    reply = !strcmp(path, "denied") ? "{\"ok\":true,\"result\":-1}"
                                    : "{\"ok\":true,\"result\":0}";
  }
  if (!strcmp(req, "status")) {
    checked++;
    reply = !strcmp(path, "missing") ? "0" : "2";
  }
  if (!strcmp(req, "nfc:1")) {
    reply = "true";
  }
  if (!strcmp(req, "open")) {
    opened++;
    reply = "1";
  }
  if (!strcmp(req, "unbind:1")) {
    unbound++;
    reply = "true";
  }
  if (!strcmp(req, "close:1")) {
    closed++;
    reply = "true";
  }
  if (!strcmp(req, "poll:1")) {
    if (!polls) {
      reply = "{\"kind\": 6, \"text\": \"{\\\"index\\\": 1, \\\"inventory\\\": "
              "[{\\\"facing\\\": 1, \\\"orientation\\\": 270}, {\\\"facing\\\": 0, "
              "\\\"orientation\\\": 90}], \\\"sizes\\\": [{\\\"width\\\": 640, "
              "\\\"height\\\": 480}, {\\\"width\\\": 1280, \\\"height\\\": 720}], "
              "\\\"orientation\\\": 90, \\\"rotation\\\": 0, \\\"width\\\": 1280, "
              "\\\"height\\\": 720, \\\"focusModes\\\": []}\"}";
    }
    if (polls == 1) {
      reply = "{\"kind\":1,\"text\":\"hello\"}";
    }
    if (!strcmp(mode, "Barcode") && polls == 1) {
      reply = "{\"kind\":1,\"text\":\"EAN_13:1234567890128\"}";
    }
    if (!strcmp(mode, "NFC")) {
      reply = polls ? "{}" : "{\"kind\":1,\"text\":\"00ff023a\"}";
    }
    if (!strcmp(mode, "Smile")) {
      reply = !strcmp(path, "failure") ? "{\"kind\":2}"
                                       : "{\"kind\":4,\"count\":1,\"probability\":0.9}";
    }
    polls++;
  }
  free(req);
  return zx_utf8(r, reply);
}

static ZxValue child(ZxRuntime *r, ZxValue v) {
  return zx_get(r, zx_get(r, v, zx_utf8(r, "children")), zx_number(0));
}

int main(int argc, char **argv) {
  assert(argc == 4);
  mode = argv[2];
  path = argv[3];
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long len = ftell(f);
  rewind(f);
  unsigned char *b = malloc(len);
  assert(fread(b, 1, len, f) == len);
  fclose(f);
  ZxRuntime runtime = {0}, *r = &runtime;
  zx_load(r, b, len);
  zx_crypto_register(r, NULL);
  zx_react_prepare(r, NULL);
  zx_scroll_prepare(r, NULL);
  zx_activity_lifecycle_prepare(r, NULL);
  zx_private_storage_prepare(r, NULL);
  char *names[] = {"camera-preview", "gatt", "activity-results"};
  for (int i = 0; i < 3; i++) {
    zx_register_service(r, names[i], respond, names[i], NULL);
  }
  ZxValue view = child(r, child(r, zx_start(r)));
  r->window_state(r, "created");
  r->window_state(r, "active");
  for (int i = 0; i < 30; i++) {
    ZxValue v = zx_call(r, view, NULL, 0);
    if (v.type == ZX_FUNCTION) {
      zx_call(r, v, NULL, 0);
    }
    zx_async_pump(r);
    usleep(10000);
  }
  r->window_state(r, "destroyed");
  zx_dispose(r);
  free(b);
  assert(checked);
  int expected = strcmp(path, "denied") && strcmp(path, "missing");
  assert(opened == expected && closed == expected);
  assert(!expected || polls > 0);
  if (!strcmp(mode, "Smile") && expected) {
    assert(unbound == 1);
  }
  return 0;
}
