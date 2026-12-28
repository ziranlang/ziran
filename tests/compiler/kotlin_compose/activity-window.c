/* Exercise the generated Kotlin entry without a TSX wrapper. Supply only the
 * intent boundary here. The lifecycle transitions use the native provider. */
#include "services.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void zx_native_bind(ZxRuntime *);
void zx_private_storage_prepare(ZxRuntime *, void *);

static const char *arrival;
static unsigned flags;
static char saved[2048]; /* The last state that the program saved. */

static ZxValue intent(ZxRuntime *r, void *data, ZxValue request) {
  unsigned *starts = data;
  char *body = zx_to_utf8(r, request);
  if (!strcmp(body, "{\"op\":\"newIntents\"}")) {
    free(body);
    const char *reply = arrival ? arrival : "{\"ok\":true,\"intents\":[]}";
    arrival = NULL;
    return zx_utf8(r, reply);
  }
  if (strstr(body, "windowFlags")) {
    flags = flags * 2 +
            (strcmp(body, flags ? "{\"op\":\"windowFlags\",\"add\":0,\"clear\":1}"
                                : "{\"op\":\"windowFlags\",\"add\":128,\"clear\":0}")
                 ? 100
                 : 1);
    free(body);
    return zx_utf8(r, "{\"ok\":true}");
  }
  static const char save[] = "{\"op\":\"saveState\",\"state\":";
  if (!strncmp(body, save, sizeof save - 1)) {
    int length = snprintf(saved, sizeof saved, "%s", body + sizeof save - 1);
    assert(length < (int)sizeof saved);
    saved[length - 1] = 0; /* The object that held the string ends here. */
    free(body);
    return zx_utf8(r, "{\"ok\":true}");
  }
  assert(!strcmp(body, "{\"op\":\"currentIntent\"}"));
  free(body);
  if (++*starts == 4) {
    char reply[sizeof saved + 200];
    snprintf(reply, sizeof reply,
             "{\"ok\":true,\"intent\":{\"component\":{\"className\":\"probe.Launch\"},"
             "\"action\":\"again\"},\"fontScale\":1.5,\"saved\":%s}",
             saved);
    return zx_utf8(r, reply);
  }
  return zx_utf8(
      r, "{\"ok\":true,\"intent\":{\"component\":{\"className\":\"probe.Launch\"},"
         "\"action\":\"search\"},\"fontScale\":1.5}");
}

static ZxValue field(ZxRuntime *r, ZxValue obj, const char *name) {
  return zx_get(r, obj, zx_utf8(r, name));
}

static ZxValue child(ZxRuntime *r, ZxValue obj) {
  return zx_get(r, field(r, obj, "children"), zx_number(0));
}

static void render(ZxRuntime *r, ZxValue view, const char *expected) {
  ZxValue value = zx_call(r, view, NULL, 0);
  /* JSX child expressions evaluate to a deferred view callback. */
  if (value.type == ZX_FUNCTION) {
    value = zx_call(r, value, NULL, 0);
  }
  if (!expected) {
    assert(value.type == ZX_NULL);
    return;
  }
  char *text = zx_to_utf8(r, value);
  if (strcmp(text, expected)) {
    fprintf(stderr, "expected %s, rendered %s\n", expected, text);
    abort();
  }
  free(text);
}

int main(int argc, char **argv) {
  assert(argc == 2);
  FILE *file = fopen(argv[1], "rb");
  assert(file && !fseek(file, 0, SEEK_END));
  long size = ftell(file);
  assert(size > 0);
  rewind(file);
  unsigned char *bytes = malloc(size);
  assert(bytes && fread(bytes, 1, size, file) == (size_t)size);
  fclose(file);
  ZxRuntime runtime = {0}, *r = &runtime;
  unsigned starts = 0;
  zx_load(r, bytes, size);
  zx_native_bind(r);
  zx_private_storage_prepare(r, NULL);
  zx_register_service(r, "activity-results", intent, &starts, NULL);
  ZxValue area = child(r, zx_start(r));
  ZxValue view = child(r, area);
  ZxValue handler = field(r, field(r, area, "props"), "onDocumentKeyDown");
  assert(!starts && view.type == ZX_FUNCTION && handler.type == ZX_FUNCTION);
  ZxValue key = zx_utf8(r, "key"), escape = zx_utf8(r, "Escape");
  ZxValue back = zx_object(r, &key, &escape, 1);
  ZxRoots root = {r->roots, &back, 1};
  r->roots = &root;
  for (unsigned i = 1; i <= 3; ++i) {
    r->window_state(r, "created");
    r->window_state(r, "active");
    render(r, view, "search:search");
    assert(zx_truth(zx_call(r, handler, &back, 1)));
    render(r, view, "search:show");
    /* An open window reads the intents that arrived before it resumed. */
    arrival =
        "{\"ok\":true,\"intents\":[{\"action\":\"first\"},{\"action\":\"last\"}]}";
    r->window_state(r, "background");
    render(r, view, "search:show");
    r->window_state(r, "active");
    render(r, view, "search:last");
    assert(!arrival);
    assert(starts == i);
    /* A change made by an effect asks for a frame after the one it ran in. */
    arrival = "{\"ok\":true,\"intents\":[{\"action\":\"awake\"}]}";
    flags = 0;
    r->window_state(r, "background");
    r->window_state(r, "active");
    assert(flags == 3);
    while (zx_async_ready(r)) {
      zx_async_step(r, 100);
    }
    render(r, view, "search:awake");
    assert(zx_async_ready(r));
    zx_async_step(r, 100);
    render(r, view, "search:shown");
    r->window_state(r, "destroyed");
    assert(!zx_truth(zx_call(r, handler, &back, 1)));
    render(r, view, NULL);
  }
  /* Android recreated the activity with what it saved. */
  assert(*saved);
  r->window_state(r, "created");
  render(r, view, "search:again");
  r->window_state(r, "destroyed");
  r->roots = root.parent;
  zx_dispose(r);
  free(bytes);
  puts("Activity window passed");
}
