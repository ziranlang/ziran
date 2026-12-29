/* Headless adapter test: real compiled UI and real timestamps, no desktop. */
#include "../../src/zx/ui/internal.h"
#include "../../src/zx/styles.h"
#include "../../src/zx/events.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

static unsigned descendant_checks;
int __real_css_state_affects_descendants(const CssNode *, unsigned);

int __wrap_css_state_affects_descendants(const CssNode *node, unsigned changed) {
  descendant_checks++;
  return __real_css_state_affects_descendants(node, changed);
}

static unsigned encodings, scroll_scans;
void __real_ui_scroll_sync(UiScroll *, Bundle *);

void __wrap_ui_scroll_sync(UiScroll *state, Bundle *bundle) {
  scroll_scans++;
  __real_ui_scroll_sync(state, bundle);
}

size_t __real_zx_encode_utf8(const ZxHeap *, char *);

size_t __wrap_zx_encode_utf8(const ZxHeap *string, char *out) {
  encodings++;
  return __real_zx_encode_utf8(string, out);
}

static unsigned outside_directions, select_passes, live_styles;
int __real_css_direction_auto(const CssNode *);

int __wrap_css_direction_auto(const CssNode *node) {
  if (node->id && !strcmp(node->id, "outside")) {
    outside_directions++;
  }
  return __real_css_direction_auto(node);
}

void __real_select_prepare(SelectMenu *, Bundle *);

void __wrap_select_prepare(SelectMenu *menu, Bundle *bundle) {
  select_passes++;
  __real_select_prepare(menu, bundle);
}

static int count_allocations;
static unsigned steady_styles, outside_styles, slide_styles, total_styles;
void __real_css_compute(const CssNode *, Style *);

void __wrap_css_compute(const CssNode *element, Style *style) {
  total_styles++;
  if (element->id && !strcmp(element->id, "live")) {
    live_styles++;
  }
  if (element->classes &&
      (!strcmp(element->classes, "slide") || !strcmp(element->classes, "caption"))) {
    slide_styles++;
  }
  if (element->id && !strcmp(element->id, "steady")) {
    steady_styles++;
  }
  if (element->id && !strcmp(element->id, "outside")) {
    outside_styles++;
  }
  __real_css_compute(element, style);
}

static size_t allocation_requests, requested_bytes;
void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);

void *__wrap_malloc(size_t size) {
  if (count_allocations) {
    allocation_requests++;
    requested_bytes += size;
  }
  return __real_malloc(size);
}

void *__wrap_calloc(size_t count, size_t size) {
  if (count_allocations) {
    allocation_requests++;
    requested_bytes += count * size;
  }
  return __real_calloc(count, size);
}

void *__wrap_realloc(void *pointer, size_t size) {
  if (count_allocations) {
    allocation_requests++;
    requested_bytes += size;
  }
  return __real_realloc(pointer, size);
}

void zx_view_prepare(ZxRuntime *);
static unsigned collections, root_calls, id_reads;
static double clicked;

static ZxValue collect(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  assert(n == 1);
  id_reads += zx_ui_key_is(args[0], "after");
  zx_collect(r);
  collections++;
  return args[0];
}

static ZxValue root(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  root_calls++;
  return zx_void();
}

static ZxValue stamp(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  assert(n == 1);
  clicked = args[0].number;
  return zx_void();
}

static Node *node(const char *id) {
  int index = ui_node_find(zx_ui.bundle, id);
  assert(index >= 0);
  return &zx_ui.bundle->node[index];
}

static uint64_t hash_bytes(uint64_t h, const void *data, size_t n) {
  const unsigned char *s = data;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ s[i]) * 1099511628211ULL;
  }
  return h;
}

static uint64_t text(uint64_t h, const char *s) {
  return hash_bytes(h, s ? s : "", s ? strlen(s) + 1 : 1);
}

static uint64_t snapshot(void) {
  uint64_t h = 1469598103934665603ULL;
  Bundle *b = zx_ui.bundle;
  h = hash_bytes(h, &b->nnode, sizeof b->nnode);
  for (int i = 0; i < b->nnode; i++) {
    Node *n = &b->node[i];
    h = hash_bytes(h, &n->tag, sizeof n->tag);
    h = text(h, n->key);
    h = text(h, n->text);
    h = hash_bytes(h, &n->inline_offset, sizeof n->inline_offset);
    h = hash_bytes(h, &n->inline_object, sizeof n->inline_object);
    h = hash_bytes(h, &n->nkids, sizeof n->nkids);
    h = hash_bytes(h, n->kids, n->nkids * sizeof *n->kids);
    h = hash_bytes(h, &b->style[n->style_id], sizeof(Style));
    h = hash_bytes(h, &n->nsem, sizeof n->nsem);
    for (int j = 0; j < n->nsem; j++) {
      SemAttr *a = &n->sem[j];
      h = hash_bytes(h, &a->key, sizeof a->key);
      h = hash_bytes(h, &a->type, sizeof a->type);
      if (a->type == SEM_STRING) {
        h = text(h, a->str);
      } else {
        h = hash_bytes(h, &a->int_value, sizeof a->int_value);
      }
    }
  }
  return h;
}

static void rotate_pages(ZxRuntime *r) {
  /* Same length and sampled units, different full contents. Eviction must
   * leave the first result intact for other nodes in this tree. */
  const char *first = zx_css_text(r, zx_utf8(r, "a1bcd"));
  assert(!strcmp(zx_css_text(r, zx_utf8(r, "a2bcd")), "a2bcd"));
  assert(!strcmp(first, "a1bcd"));
  Bundle *b = zx_ui.bundle;
  int timing = zx_ui.frame_timing;
  zx_ui.frame_timing = 1;
  assert(zx_frames_call(&zx_ui.frames, b, r, zx_ui.events, 1) == ZX_FRAME_REBUILD);
  zx_ui.frame_timing = timing;
  zx_ui_tree_refresh();
  for (int page = 1; page >= 0; page--) {
    zx_event_call(
        r,
        zx_ui.events.heap->items[node(page ? "pages-next" : "pages-previous")->event],
        zx_void());
    encodings = total_styles = slide_styles = steady_styles = 0;
    zx_ui_tree_refresh();
    unsigned calls = total_styles, converted = encodings;
    assert(!strcmp(node("active")->text, page ? "Selected 1" : "Selected 0"));
    assert(!!(node("entry")->control_state & CSS_DISABLED) == page);
    assert(b->style[node("tone")->style_id].color == (page ? 0xabcdef : 0x123456));
    zx_event_call(r, zx_ui.events.heap->items[node("action")->event], zx_void());
    assert(clicked == page);
    assert(!slide_styles && !steady_styles);
    uint64_t rotated = snapshot();
    /* Force a fresh cascade without changing any matching declarations. */
    css_add_text(page ? ".unused1 { color: blue }" : ".unused2 { color: green }");
    encodings = total_styles = slide_styles = 0;
    zx_ui_tree_refresh();
    assert(snapshot() == rotated);
    assert(!!(node("direct")->control_state & CSS_DISABLED) == page);
    assert(converted < encodings);
    printf("UTF8 %u vs %u fresh\n", converted, encodings);
    printf("carousel page %d: %u CSS calls vs %u fresh\n", page, calls, total_styles);
    assert(slide_styles == 6 && calls < total_styles);
  }
  /* Matching inputs remain live even if the element has no rules for
   * this combination of pointer states. */
  int plain = node("steady")->arg;
  unsigned before = steady_styles;
  descendant_checks = 0;
  zx_ui.pointer.state[plain] = CSS_ACTIVE | CSS_FOCUS_VISIBLE | CSS_FOCUS_WITHIN;
  zx_ui_tree_restyle(1);
  assert((node("steady")->control_state & zx_ui.pointer.state[plain]) ==
         zx_ui.pointer.state[plain]);
  zx_ui.pointer.state[plain] = 0;
  zx_ui_tree_restyle(1);
  assert(steady_styles == before);
  assert(descendant_checks == 2);
  assert(zx_ui_tree_restyle(0) == ZX_RESTYLE_SAME);
  assert(descendant_checks == 2);
  css_add_text("#steady { color: #a13627 } #steady:hover { color: #010203 }"
               ".slide > #active:nth-child(3) { color: #123456 }"
               ".caption + #active { color: #654321 }"
               "#direct:hover { color: #314159 }"
               "#direct:hover + #steady { color: #271828 }");
  zx_ui_tree_refresh();
  assert(b->style[node("steady")->style_id].color == 0xa13627);
  assert(b->style[node("active")->style_id].color == 0x123456);
  /* Publish the hovered input before matching its sibling. The input has
   * its own local rule too. Neither selector can affect a slide. */
  int direct = node("direct")->arg;
  slide_styles = 0;
  zx_ui.pointer.state[direct] = CSS_HOVER;
  zx_ui_tree_restyle(1);
  assert(b->style[node("direct")->style_id].color == 0x314159);
  assert(b->style[node("steady")->style_id].color == 0x271828);
  zx_ui.pointer.state[direct] = 0;
  zx_ui_tree_restyle(1);
  assert(b->style[node("steady")->style_id].color == 0xa13627);
  assert(!slide_styles);
  int footer = node("steady")->arg;
  zx_ui.pointer.state[footer] = CSS_HOVER | CSS_ACTIVE;
  zx_ui_tree_restyle(1);
  assert(b->style[node("steady")->style_id].color == 0x010203);
  zx_ui.pointer.state[footer] = 0;
  zx_event_call(r, zx_ui.events.heap->items[node("pages-next")->event], zx_void());
  zx_ui_tree_refresh();
  assert(b->style[node("steady")->style_id].color == 0xa13627);
  assert(b->style[node("active")->style_id].color == 0x654321);
}

int main(int argc, char **argv) {
  assert(argc == 4);
  int recording = !strcmp(argv[3], "record");
  FILE *f = fopen(argv[1], "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  rewind(f);
  unsigned char *bytes = malloc((size_t)n);
  assert(fread(bytes, 1, (size_t)n, f) == (size_t)n);
  fclose(f);
  ZxRuntime r = {0};
  zx_load(&r, bytes, (size_t)n);
  zx_view_prepare(&r);
  zx_register_native(&r, "test.collect", collect);
  zx_register_native(&r, "test.root", root);
  zx_register_native(&r, "test.stamp", stamp);
  zx_start(&r);
  /* A layout listener can trigger collection before reading its argument. */
  ZxRoots *prior_roots = r.roots;
  ZxValue listener = zx_native_closure(&r, collect, NULL, 0);
  ZxValue place = zx_event_call(&r, listener, zx_layout_event(&r, 1, 2, 320, 180));
  assert(r.roots == prior_roots);
  assert(zx_get(&r, place, zx_utf8(&r, "width")).number == 320);
  assert(zx_get(&r, place, zx_utf8(&r, "height")).number == 180);
  css_reset();
  zx_ui.runtime = &r;
  zx_ui.bundle = calloc(1, sizeof *zx_ui.bundle);
  assert(zx_ui.bundle);
  zx_ui_tree_refresh();
  if (!strcmp(argv[3], "carousel")) {
    rotate_pages(&r);
    goto cleanup;
  }
  /* Leaving a memoized list must not force a full build on the next tick.
   * The new screen's producers collect while the old row is still cached. */
  zx_event_call(&r, zx_ui.events.heap->items[node("open")->event], zx_void());
  zx_ui_tree_refresh();
  unsigned mounted = root_calls;
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 14) ==
         ZX_FRAME_LAYOUT);
  assert(root_calls == mounted && strstr(node("clock")->text, "Time 2"));
  /* The renderer and accessibility read the same ID during each build. */
  assert(id_reads == 1 && node("after"));
  /* Compare two disjoint mounts with an ordinary rebuild. Force a collection
   * inside a producer while the release result is live. */
  zx_ui_tree_refresh();
  assert(id_reads == 2 && node("after"));
  ZxValue ids = zx_array(&r, NULL, 0);
  ZxRoots guard = {r.roots, &ids, 1};
  r.roots = &guard;
  zx_set(&r, ids, zx_number(0), zx_utf8(&r, "live"));
  zx_set(&r, ids, zx_number(1), zx_utf8(&r, "second"));
  /* Stable names reuse the filter. Adding and removing .active changes
   * the ancestor :has() rule that styles a sibling outside the batch. */
  for (int tick = 12; tick <= 14; tick++) {
    unsigned initial_roots = root_calls;
    zx_event_call(&r, zx_ui.events.heap->items[zx_ui.frames.items[0].event],
                  zx_number(tick));
    /* Repeat without a full build across multiple CSS arena rotations. */
    for (int repeat = 0; repeat < 64; repeat++) {
      live_styles = 0;
      outside_styles = 0;
      outside_directions = select_passes = 0;
      ScrollBox *live = node("live")->scroll;
      assert(live);
      live->measured = 1;
      scroll_scans = 0;
      assert(zx_ui_refresh_targets(ids));
      assert(node("live")->scroll == live && !live->measured);
      assert((node("sibling")->scroll != NULL) == (tick == 13));
      if (repeat) {
        assert(!scroll_scans);
      }
      assert(!select_passes);
      if (repeat) {
        /* Keep the mounted style and leave unrelated navigation alone. */
        assert(!live_styles && !outside_styles && !outside_directions);
      } else if (tick == 12) {
        /* The first targeted edit after mounting changes text and progress,
         * but the enclosing control has exactly its original selector inputs. */
        assert(!live_styles);
      } else {
        assert(live_styles);
      }
    }
    assert(root_calls == initial_roots);
    uint64_t partial = snapshot();
    zx_ui_tree_refresh();
    assert(partial == snapshot());
  }
  zx_set(&r, ids, zx_number(0), zx_utf8(&r, "removed-target"));
  assert(!zx_ui_refresh_targets(ids));
  r.roots = guard.parent;
  FILE *reference_file = fopen(argv[2], recording ? "wb" : "rb");
  assert(reference_file);
  assert(steady_styles > 0);
  steady_styles = 0;
  size_t event_count = zx_ui.events.heap->length;
  int node_count = zx_ui.bundle->nnode, style_count = zx_ui.bundle->nstyle;
  zx_ui.focused_input = strdup("entry");
  text_input_sync(&zx_ui.editor, "typed input");
  text_input_place(&zx_ui.editor, 7, 2);
  size_t allocated_before = r.allocation_bytes;
  count_allocations = 1;
  for (int i = 1; i <= 240; i++) {
    unsigned before = root_calls;
    if (recording) {
      for (size_t j = 0; j < zx_ui.frames.count; j++) {
        zx_event_call(&r, zx_ui.events.heap->items[zx_ui.frames.items[j].event],
                      zx_number(i));
      }
      zx_ui_tree_refresh();
    } else {
      int result = zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, i);
      assert(result == ZX_FRAME_LAYOUT);
    }
    assert(recording || root_calls == before);
    assert(zx_ui.events.heap->length == event_count);
    assert(zx_ui.bundle->nnode == node_count && zx_ui.bundle->nstyle == style_count);
    zx_event_call(&r, zx_ui.events.heap->items[node("action")->event], zx_void());
    assert(clicked == i);
    assert(zx_ui.bundle->style[node("clock")->style_id].color ==
           (unsigned long)(i % 2 ? 0x765432 : 0x234567));
    assert(zx_ui.bundle->style[node("sibling")->style_id].color ==
           (unsigned long)(i % 2 ? 0xff0000 : 0x123456));
    if (recording) {
      zx_ui_tree_refresh();
    } else {
      ZxValue req = zx_object(&r, NULL, NULL, 0);
      ZxRoots guard = {r.roots, &req, 1};
      r.roots = &guard;
      zx_set(&r, req, zx_utf8(&r, "bindings"), zx_boolean(1));
      assert(zx_ui_bindings_frame(ui_node_find(zx_ui.bundle, "live"), req) ==
             ZX_FRAME_LAYOUT);
      r.roots = guard.parent;
    }
    assert(!strcmp(zx_ui.editor.value, "typed input"));
    assert(zx_ui.editor.cursor == 7 && zx_ui.editor.anchor == 2);
    uint64_t current = snapshot(), expected = 0;
    if (recording) {
      assert(fwrite(&current, sizeof current, 1, reference_file) == 1);
    } else {
      assert(fread(&expected, sizeof expected, 1, reference_file) == 1);
      if (current != expected) {
        fprintf(stderr, "frame %d: retained=%016llx reference=%016llx\n", i,
                (unsigned long long)current, (unsigned long long)expected);
        abort();
      }
    }
  }
  count_allocations = 0;
  printf("%s: %u style computations outside the changing branches\n",
         recording ? "reference" : "retained", steady_styles);
  assert(recording ? steady_styles >= 240 : steady_styles == 0);
  if (!recording) {
    /* An update that leaves every selector input alone restyles only its own
     * nodes, although structural selectors match elsewhere. */
    ZxValue req = zx_object(&r, NULL, NULL, 0);
    ZxRoots guard = {r.roots, &req, 1};
    r.roots = &guard;
    zx_set(&r, req, zx_utf8(&r, "bindings"), zx_boolean(1));
    uint64_t settled = snapshot();
    outside_styles = 0;
    assert(zx_ui_bindings_frame(ui_node_find(zx_ui.bundle, "quiet"), req) ==
           ZX_FRAME_LAYOUT);
    assert(outside_styles == 0);
    assert(snapshot() == settled);
    /* Update the list alone: no later full pass can hide a stale style. Each
     * step must match a rebuild, across "", " " and "4" in #empty. */
    for (int time = 1; time <= 48; time++) {
      int quiet = ui_node_find(zx_ui.bundle, "quiet");
      for (size_t j = 0; j < zx_ui.frames.count; j++) {
        if (zx_ui.frames.items[j].node == quiet) {
          zx_event_call(&r, zx_ui.events.heap->items[zx_ui.frames.items[j].event],
                        zx_number(time));
        }
      }
      assert(zx_ui_bindings_frame(quiet, req) == ZX_FRAME_LAYOUT);
      uint64_t updated = snapshot();
      zx_ui_tree_refresh();
      assert(snapshot() == updated);
    }
    r.roots = guard.parent;
  }
  struct rusage usage;
  assert(getrusage(RUSAGE_SELF, &usage) == 0);
  printf("native %s: %.2f wrapped allocation requests/frame, %.2f requested "
         "bytes/frame; process peakRSS=%ldKiB (headless full adapter, excludes "
         "dynamic-library allocation call sites)\n",
         recording ? "full reference" : "retained", allocation_requests / 240.0,
         requested_bytes / 240.0, usage.ru_maxrss);
  char *old_clock = strdup(node("clock")->text);
  unsigned idle_roots = root_calls;
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 900) ==
         ZX_FRAME_LAYOUT);
  assert(root_calls == idle_roots && !strcmp(old_clock, node("clock")->text));
  free(old_clock);
  /* Stylesheet changes must invalidate a branch outside the active binding. */
  css_add_text("#steady { color: #a13627 }");
  steady_styles = 0;
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 900) ==
         ZX_FRAME_LAYOUT);
  assert(steady_styles == 1);
  assert(zx_ui.bundle->style[node("steady")->style_id].color == 0xa13627);
  unsigned before = root_calls;
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 500) ==
         ZX_FRAME_REBUILD);
  assert(root_calls == before);
  zx_ui_tree_refresh();
  assert(node("added"));
  /* The rebuilt tree now contains a select and automatic direction. A local
   * update must refresh both even after a run without either feature. */
  assert(!zx_ui.bundle->style[node("automatic")->style_id].text_direction);
  int choice = node("choice")->select_choice;
  assert(choice >= 0);
  zx_event_call(&r, zx_ui.events.heap->items[zx_ui.frames.items[0].event],
                zx_number(501));
  ids = zx_array(&r, NULL, 0);
  guard.parent = r.roots;
  r.roots = &guard;
  zx_set(&r, ids, zx_number(0), zx_utf8(&r, "second"));
  select_passes = 0;
  assert(zx_ui_refresh_targets(ids));
  assert(select_passes == 1 && node("choice")->select_choice == choice + 1);
  assert(zx_ui.bundle->style[node("automatic")->style_id].text_direction);
  r.roots = guard.parent;
  if (recording) {
    for (size_t j = 0; j < zx_ui.frames.count; j++) {
      zx_event_call(&r, zx_ui.events.heap->items[zx_ui.frames.items[j].event],
                    zx_number(600));
    }
  } else {
    assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 600) ==
           ZX_FRAME_REBUILD);
  }
  zx_ui_tree_refresh();
  assert(zx_ui.bundle->style[node("sibling")->style_id].display == STYLE_DISPLAY_FLEX);
  /* Match the ordinary builder's text attachment, including its structural
     selector pass. Do not invent a different inline layout for retained UI. */
  assert(!strcmp(node("sibling")->text, "Unchanged producer child"));
  assert(!strcmp(node("relocated")->text, " child"));
  assert(node("relocated")->inline_offset && !node("relocated")->inline_object);
  uint64_t attachment = snapshot(), reference_attachment = 0;
  if (recording) {
    assert(fwrite(&attachment, sizeof attachment, 1, reference_file) == 1);
  } else {
    assert(fread(&reference_attachment, sizeof reference_attachment, 1,
                 reference_file) == 1);
    assert(attachment == reference_attachment);
  }
  fclose(reference_file);
  assert(zx_frames_call(&zx_ui.frames, zx_ui.bundle, &r, zx_ui.events, 901) ==
         ZX_FRAME_REBUILD);
  assert(collections >= 720);
  printf("bindings: 240 uninterrupted exact full-rebuild comparisons, real Material "
         "progress + second consumer, CSS/ARIA/text, rebound events, "
         "topology/booleans, %u forced GC; events=%zu\n",
         collections, event_count);
  printf("VM live bytes: start=%zu end=%zu; native node=%zu style=%zu\n",
         allocated_before, r.allocation_bytes, sizeof(Node), sizeof(Style));
cleanup:
  free(zx_ui.focused_input);
  zx_ui.focused_input = NULL;
  text_input_dispose(&zx_ui.editor);
  zx_ui_tree_clear();
  zx_css_storage_clear(1);
  free(zx_ui.bundle);
  zx_ui.bundle = NULL;
  zx_frames_dispose(&zx_ui.frames);
  css_reset();
  zx_dispose(&r);
  free(bytes);
}
