/* The track list is a live view over declarative and scripted tracks. Cue
 * lists retain the backing array, including while the track is disabled. */
static const ZxClass track_list_class = {"TextTrackList", NULL, NULL};
static const ZxClass cue_list_class = {"TextTrackCueList", NULL, NULL};
static const ZxClass video_list_class = {"VideoTrackList", NULL, NULL};
static const ZxClass audio_list_class = {"AudioTrackList", NULL, NULL};
static ZxValue media_tracks(ZxRuntime *, Node *);
static void update_active_cues(ZxRuntime *, ZxValue, double);

static ZxValue track_items(ZxRuntime *r, ZxValue view) {
  ZxValue source = view.heap->items[0].heap->items[0];
  return source.type == ZX_ARRAY ? source : media_tracks(r, unwrap(source));
}

static ZxValue track_list_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  ZxValue key = args[1];
  char name[64] = "";
  if (key.type == ZX_STRING) {
    member_name(key, name);
  }
  int tracks = args[0].heap->userdata_class != &cue_list_class;
  if (count == 2 && args[0].heap->userdata_class == &video_list_class &&
      !strcmp(name, "selectedIndex")) {
    ZxValue items = track_items(r, args[0]);
    for (size_t i = 0; i < items.heap->length; i++) {
      if (zx_truth(field(r, items.heap->items[i], "selected"))) {
        return zx_number((double)i);
      }
    }
    return zx_number(-1);
  }
  if (tracks && token_in("onaddtrack onremovetrack onchange", name)) {
    ZxValue store = fn.heap->items[1];
    if (count == 3) {
      zx_set(r, store, key, handler_value(args[2]));
    }
    return handler_value(zx_get(r, store, key));
  }
  if (count != 2) {
    return zx_void();
  }
  if (tracks && token_in("addEventListener removeEventListener dispatchEvent", name)) {
    return listener_method(r, args[0], name);
  }
  double index = key.type == ZX_NUMBER ? key.number : named_index(name);
  if (index >= 0 || !strcmp(name, "length")) {
    ZxValue items = track_items(r, args[0]);
    if (index < 0) {
      return zx_number((double)items.heap->length);
    }
    if (index < items.heap->length && floor(index) == index) {
      return items.heap->items[(size_t)index];
    }
  }
  return zx_void();
}

static ZxValue track_list_view(ZxRuntime *r, ZxValue source) {
  const ZxClass *type = source.type == ZX_ARRAY ? &cue_list_class : &track_list_class;
  ZxValue kept[] = {source,
                    source.type == ZX_ARRAY ? zx_void() : target_object(r, type->name)};
  ZxValue view =
      zx_userdata(r, type, NULL, zx_native_closure(r, track_list_access, kept, 2));
  link_parent(r, view, class_prototype(r, class_fields(r), type->name));
  return view;
}

static ZxValue track_lookup(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  const ZxClass *types[] = {&cue_list_class, &track_list_class, &audio_list_class,
                            &video_list_class};
  const ZxClass *type = types[(int)args[0].number];
  if (call[0].type != ZX_USERDATA || call[0].heap->userdata_class != type ||
      args[1].heap->length < 2) {
    dom_exception(r, "TypeError", "expected a track list and id");
  }
  ZxValue id = exception_text(r, call[1]), items = track_items(r, call[0]);
  for (size_t i = 0; i < items.heap->length; i++) {
    ZxValue item = items.heap->items[i];
    if (zx_same_value(field(r, item, "id"), id)) {
      return item;
    }
  }
  return zx_null();
}

static ZxValue text_track_data(ZxRuntime *r, ZxValue track) {
  return webidl_state(r, hidden_state(r, track), HOST_TEXT_TRACK_KEY);
}

static ZxValue text_track_property(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items, data = text_track_data(r, call[0]);
  int op = (int)args[0].number;
  if (op == 0) {
    if (args[1].heap->length > 1) {
      ZxValue mode = exception_text(r, call[1]);
      if (zx_same_value(mode, zx_utf8(r, "showing")) ||
          zx_same_value(mode, zx_utf8(r, "hidden")) ||
          zx_same_value(mode, zx_utf8(r, "disabled"))) {
        if (zx_same_value(field(r, data, "mode"), mode)) {
          return zx_void();
        }
        put(r, data, "mode", mode);
        Node *owner = unwrap(field(r, data, "owner"));
        if (element_in(owner, "track") && parent(owner)) {
          if (!zx_same_value(mode, zx_utf8(r, "disabled"))) {
            request_track(r, owner, 0);
          }
          owner = parent(owner);
        }
        update_active_cues(r, call[0], owner->media_time);
        if (element_in(owner, "video audio") && owner->media.type == ZX_OBJECT) {
          ZxValue list = field(r, owner->media, "trackList");
          if (list.type == ZX_USERDATA) {
            queue_event(r, list, new_event(r, "Event", "change"));
          }
        }
      }
    }
    return field(r, data, "mode");
  }
  if (zx_same_value(field(r, data, "mode"), zx_utf8(r, "disabled"))) {
    return zx_null();
  }
  return field(r, data, op == 1 ? "cueView" : "activeView");
}

/* Cue markup is a restricted language. Only create WebVTT formatting nodes,
 * never arbitrary HTML supplied by the caption author. */
static ZxValue cue_fragment(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  ZxValue cue = args[1].heap->items[0];
  (void)webidl_state(r, hidden_state(r, cue), HOST_VTT_CUE_KEY);
  Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT), *current = fragment;
  char *text = zx_to_utf8(r, zx_text(r, field(r, cue, "text")));
  for (char *p = text; *p;) {
    if (*p != '<') {
      char *end = p + strcspn(p, "<");
      ZxValue value = zx_utf8_bytes(r, p, (size_t)(end - p));
      if (memchr(p, '&', (size_t)(end - p))) {
        value = text_content(r, parse_fragment(r, NULL, value));
      }
      append(r, current, text_node(r, value));
      p = end;
      continue;
    }
    char *end = strchr(p, '>');
    if (!end) {
      break;
    }
    *end = 0;
    char *tag = p + 1;
    p = end + 1;
    int closing = *tag == '/';
    tag += closing;
    char *annotation = strpbrk(tag, " \t\n");
    if (annotation) {
      *annotation++ = 0;
      annotation += strspn(annotation, " \t\n");
    }
    char *classes = strchr(tag, '.');
    if (classes) {
      *classes++ = 0;
      for (char *q = classes; *q; q++) {
        if (*q == '.') {
          *q = ' ';
        }
      }
    }
    if (!*tag || !token_in("i b u ruby rt c v lang", tag)) {
      continue;
    }
    const char *html = token_in("c v lang", tag) ? "span" : tag;
    if (closing) {
      if (!strcmp(tag, "ruby") && element_in(current, "rt")) {
        current = parent(current);
      }
      if (current != fragment && element_in(current, html)) {
        current = parent(current);
      }
      continue;
    }
    if (!strcmp(tag, "rt") && !element_in(current, "ruby")) {
      continue;
    }
    Node *child = create_element(r, zx_utf8(r, html));
    if (classes) {
      write_attribute(r, child, "class", zx_utf8(r, classes), 0);
    }
    if (annotation && token_in("v lang", tag)) {
      write_attribute(r, child, !strcmp(tag, "v") ? "title" : "lang",
                      zx_utf8(r, annotation), 0);
    }
    append(r, current, child);
    current = child;
  }
  free(text);
  return fragment->self;
}

static void text_track_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue event = class_prototype(r, fields, "EventTarget");
  ZxValue track = webidl_interface(r, fields, "TextTrack");
  link_parent(r, track, event);
  om_accessor(r, track, "mode", text_track_property, 0, 1);
  webidl_getter(r, track, "cues", text_track_property, 1);
  webidl_getter(r, track, "activeCues", text_track_property, 2);
  ZxValue cue = webidl_interface(r, fields, "TextTrackCue");
  link_parent(r, cue, event);
  ZxValue vtt = class_prototype(r, fields, "VTTCue");
  link_parent(r, vtt, cue);
  om_method(r, vtt, "getCueAsHTML", cue_fragment, zx_void(), 0);
  webidl_interface(r, fields, "AudioTrack");
  webidl_interface(r, fields, "VideoTrack");
  const char *lists[] = {"TextTrackCueList", "TextTrackList", "AudioTrackList",
                         "VideoTrackList"};
  for (int i = 0; i < 4; i++) {
    ZxValue proto = webidl_interface(r, fields, lists[i]);
    if (i) {
      link_parent(r, proto, event);
    }
    om_method(r, proto, i ? "getTrackById" : "getCueById", track_lookup, zx_number(i),
              1);
    ZxValue key = well_known(r, "iterator");
    define_with(r, proto, key,
                property_of(r, zx_get(r, zx_array(r, NULL, 0), key), 1, 0));
  }
}
