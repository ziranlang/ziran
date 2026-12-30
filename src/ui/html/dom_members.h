/* Members of the engine's own classes that library/members.js defines. The script runs
 * when a page first uses one of them. */
enum { MEMBER_READ = -1, MEMBER_WRITE = -2 };

static const struct {
  const char *owner, *names;
  int kind; /* MEMBER_READ, MEMBER_WRITE, or a method with that many parameters */
} library_member_names[] = {
    {"Element",
     "ariaActiveDescendantElement ariaControlsElements ariaDescribedByElements "
     "ariaDetailsElements ariaErrorMessageElements ariaFlowToElements "
     "ariaLabelledByElements ariaOwnsElements",
     MEMBER_WRITE},
    {"Element", "webkitMatchesSelector", 1},
    {"HTMLInputElement", "webkitEntries", MEMBER_READ},
    {"HTMLMediaElement", "mediaKeys", MEMBER_READ},
    {"HTMLMediaElement", "setMediaKeys", 1},
    {"Animation", "overallProgress", MEMBER_READ},
    {"AnimationTimeline", "duration", MEMBER_READ},
    {"Performance", "eventCounts interactionCount", MEMBER_READ}};

/* Whether NAME is the reference of an element to others. */
static int library_reference(const char *name) {
  return !strncmp(name, "aria", 4) && token_in(library_member_names[0].names, name);
}

/* The context holds the document and the name of the function in the script. */
static ZxValue library_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  Node *doc = unwrap(args[0].heap->items[0]);
  ZxValue function =
      zx_get(r, library_value(r, doc, "_members"), args[0].heap->items[1]);
  return zx_call(r, function, args[1].heap->items, args[1].heap->length);
}

static void library_members(ZxRuntime *r, Node *doc, ZxValue fields) {
  for (size_t i = 0; i < sizeof library_member_names / sizeof *library_member_names;
       i++) {
    const char *owner = library_member_names[i].owner,
               *at = library_member_names[i].names;
    int kind = library_member_names[i].kind, number = node_class_named(owner);
    ZxValue proto = number >= 0 ? node_prototype(r, doc, number)
                                : class_prototype(r, fields, owner);
    char name[64], label[72];
    for (int length; sscanf(at, "%63s%n", name, &length) == 1; at += length) {
      ZxValue pair[] = {doc->self, zx_utf8(r, name)};
      if (kind >= 0) {
        put(r, proto, name,
            receiver_function(r, library_member, zx_array(r, pair, 2), name, kind));
        continue;
      }
      ZxValue desc = zx_object(r, NULL, NULL, 0);
      snprintf(label, sizeof label, "get %s", name);
      put(r, desc, "get",
          receiver_function(r, library_member, zx_array(r, pair, 2), label, 0));
      if (kind == MEMBER_WRITE) {
        snprintf(label, sizeof label, "set %s", name);
        pair[1] = zx_utf8(r, label);
        put(r, desc, "set",
            receiver_function(r, library_member, zx_array(r, pair, 2), label, 1));
      }
      put(r, desc, "enumerable", zx_boolean(1));
      put(r, desc, "configurable", zx_boolean(1));
      define_with(r, proto, zx_utf8(r, name), desc);
    }
  }
}
