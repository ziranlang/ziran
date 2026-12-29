/* Playback tracks have their own selection state. Selecting a video track must
 * never change the MediaStreamTrack's enabled flag for other consumers. */
static const ZxClass video_track_class = {"VideoTrack", NULL, NULL};
static void select_capture(ZxRuntime *, Node *, ZxValue);

static ZxValue video_track_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  ZxValue *state = fn.heap->items;
  char name[64] = "";
  if (args[1].type == ZX_STRING) {
    member_name(args[1], name);
  }
  if (!strcmp(name, "selected")) {
    if (count == 3 && zx_truth(state[2]) != zx_truth(args[2])) {
      state[2] = zx_boolean(zx_truth(args[2]));
      if (state[0].type != ZX_VOID) {
        Node *node = unwrap(state[0]);
        ZxValue items = field(r, node->media, "videoTracks");
        if (zx_truth(state[2])) {
          for (size_t i = 0; i < items.heap->length; i++) {
            ZxValue item = items.heap->items[i];
            item.heap->items[0].heap->items[2] = zx_boolean(item.heap == args[0].heap);
          }
        }
        select_capture(r, node, zx_truth(state[2]) ? state[1] : zx_void());
        queue_event(r, field(r, node->media, "videoList"),
                    new_event(r, "Event", "change"));
      }
    }
    return state[2];
  }
  if (count == 2) {
    if (token_in("id label", name)) {
      return field(r, state[1], name);
    }
    if (!strcmp(name, "kind")) {
      return zx_utf8(r, "main");
    }
    if (!strcmp(name, "language")) {
      return zx_utf8(r, "");
    }
  }
  return zx_void();
}

static ZxValue playback_list(ZxRuntime *r, Node *node, int video) {
  const char *name = video ? "videoList" : "audioList";
  ZxValue view = field(r, node->media, name);
  if (view.type == ZX_VOID) {
    const ZxClass *type = video ? &video_list_class : &audio_list_class;
    ZxValue source = field(r, node->media, video ? "videoTracks" : "audioTracks");
    ZxValue kept[] = {source, target_object(r, type->name)};
    view = zx_userdata(r, type, NULL, zx_native_closure(r, track_list_access, kept, 2));
    link_parent(r, view, class_prototype(r, class_fields(r), type->name));
    put(r, node->media, name, view);
  }
  return view;
}

static void playback_track_event(ZxRuntime *r, Node *node, ZxValue track, int added) {
  ZxValue event = new_event(r, "TrackEvent", added ? "addtrack" : "removetrack");
  set_part(r, event, "track", track);
  queue_event(r, playback_list(r, node, 1), event);
}

static void replace_video_tracks(ZxRuntime *r, Node *node, ZxValue tracks) {
  ZxValue items = field(r, node->media, "videoTracks");
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue old = items.heap->items[i];
    old.heap->items[0].heap->items[0] = zx_void();
    playback_track_event(r, node, old, 0);
  }
  items.heap->length = 0;
  if (tracks.type != ZX_ARRAY || !element_in(node, "video")) {
    return;
  }
  for (size_t i = 0; i < tracks.heap->length; i++) {
    ZxValue source = tracks.heap->items[i];
    if (!zx_same_value(field(r, source, "kind"), zx_utf8(r, "video")) ||
        zx_same_value(field(r, source, "readyState"), zx_utf8(r, "ended"))) {
      continue;
    }
    ZxValue state[] = {node->self, source, zx_boolean(!items.heap->length)};
    ZxValue track = zx_userdata(r, &video_track_class, NULL,
                                zx_native_closure(r, video_track_access, state, 3));
    push(r, items, track);
    link_parent(r, track, class_prototype(r, class_fields(r), "VideoTrack"));
    playback_track_event(r, node, track, 1);
  }
}
