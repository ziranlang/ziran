#include "dom_webvtt.h"

typedef struct {
  ZxRuntime *runtime;
  ZxValue track;
} TrackReader;

static void add_vtt_cue(void *context, const VttCue *input) {
  TrackReader *reader = context;
  ZxRuntime *r = reader->runtime;
  ZxValue args[] = {zx_number(input->start), zx_number(input->end),
                    zx_utf8(r, input->text)};
  ZxValue cue = vtt_cue(r, zx_void(), args, 3);
  put(r, cue, "id", zx_utf8(r, input->id));
  zx_call(r, field(r, reader->track, "addCue"), &cue, 1);
}

static ZxValue load_track(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  Node *node = unwrap(fn.heap->items[0]);
  if (node->track_generation != (unsigned)fn.heap->items[1].number || !parent(node) ||
      !element_in(parent(node), "audio video")) {
    return zx_void();
  }
  Node *doc = unwrap(field(r, node->self, "ownerDocument"));
  const char *source = attribute(node, "src");
  int loaded = 0;
  if (source && *source && doc->window.type != ZX_VOID) {
    ZxValue url = resolve_url(r, zx_utf8(r, source), document_base(r, doc));
    ZxValue method = zx_utf8(r, "GET");
    ZxValue blob = acquire_blob_url(r, doc, url, method);
    FetchResult result = fetch_resource(r, doc, url, method,
                                        new_headers(r, zx_void(), 1), NULL, 0, 0, blob);
    if (result.status >= 200 && result.status < 300) {
      BlobData *data = zx_userdata_data(result.body, &blob_class);
      if (data && data->size) {
        char *text = zx_to_utf8(r, zx_utf8_bytes(r, data->bytes, data->size));
        TrackReader reader = {r, element_track(r, node)};
        loaded = vtt_parse(text, add_vtt_cue, &reader);
        free(text);
      }
    }
  }
  node->track_state = loaded ? 2 : 3;
  fire_event(r, node, loaded ? "onload" : "onerror", 0, 0);
  return zx_void();
}

static void request_track(ZxRuntime *r, Node *node, int reset) {
  if (reset) {
    node->track_generation++;
    node->track_state = 0;
    if (node->media.type == ZX_OBJECT) {
      ZxValue data = text_track_data(r, node->media), cues = field(r, data, "cues");
      for (size_t i = 0; i < cues.heap->length; i++) {
        put(r, cues.heap->items[i], "track", zx_null());
      }
      cues.heap->length = 0;
      field(r, data, "activeCues").heap->length = 0;
    }
  }
  if (node->track_state || !parent(node) || !element_in(parent(node), "audio video")) {
    return;
  }
  if (node->media.type != ZX_OBJECT && !attribute(node, "default")) {
    return;
  }
  ZxValue data = text_track_data(r, element_track(r, node));
  if (zx_same_value(field(r, data, "mode"), zx_utf8(r, "disabled"))) {
    if (!attribute(node, "default")) {
      return;
    }
    put(r, data, "mode", zx_utf8(r, "showing"));
  }
  node->track_state = 1;
  ZxValue pair[] = {node->self, zx_number(++node->track_generation)};
  queue_task(r, zx_native_closure(r, load_track, pair, 2), zx_array(r, NULL, 0), 0, 0,
             0);
}
