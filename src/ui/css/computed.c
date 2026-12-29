#include "internal.h"
#include <stdint.h>

/* Exact ancestry keys include selector state. Cache eviction changes only work,
 * never styling. Keep storage bounded across long, changing application lists. */
typedef struct Entry {
  struct Entry *next, **link;
  struct Entry *older, *newer;
  uint64_t hash, identity;
  size_t length;
  uint64_t blocks;
  size_t packed;
  char key[];
} Entry;

static Entry *buckets[512];
static Entry *oldest, *newest;
/* The UI computes selection and placeholder styles immediately after the field. */
static const Entry *last_origin;
static Style origin_style;
static size_t bytes;
static char key[8192];
static size_t key_length;
static uint64_t key_hash;
/* A retained tree may outlive the cache. Never reissue its identities. */
static uint64_t last_identity;
static const CssNode *key_node;

/* A partial style pass can reach the same unstyled ancestor from many
 * branches. Keep large inline themes out of the bounded ancestry key. The
 * cache owns the bytes, since the UI's string arena rotates between trees. */
enum { LONG_TEXT_SLOTS = 8, LONG_TEXT_LIMIT = 65536 };

static struct {
  char *data;
  size_t length;
  uint64_t identity;
} long_text[LONG_TEXT_SLOTS];

static uint64_t last_text;

typedef struct {
  const CssNode *node;
  const Style *computed;
  uint64_t identity;
} Ancestor;

/* Keep a token for a verified ancestry, never a pointer into the LRU. A
 * token stays unique even after the entry that supplied it is evicted.
 * Node addresses are only valid within a single tree pass, where ancestors
 * have already been styled and are immutable. */
/* A descendant can hash to the same slot as the list it belongs to.
 * Keep the recently used parent when the next sibling takes that slot. */
static Ancestor ancestors[512][2];
static int cache_tree;
static unsigned long hits;

unsigned long css_cache_hits(void) {
  return hits;
}

static void clear_ancestors(void) {
  for (size_t i = 0; i < sizeof ancestors / sizeof *ancestors; i++) {
    ancestors[i][0].node = ancestors[i][1].node = NULL;
  }
}

void css_cache_tree(int active) {
  clear_ancestors();
  css_relation_pass(active);
  cache_tree = active;
}

static Ancestor *ancestor_slot(const CssNode *node) {
  uintptr_t address = (uintptr_t)node;
  Ancestor *pair = ancestors[((address >> 3) ^ (address >> 11)) %
                             (sizeof ancestors / sizeof *ancestors)];
  if (pair[0].node != node && pair[1].node == node) {
    Ancestor first = pair[0];
    pair[0] = pair[1];
    pair[1] = first;
  }
  return pair;
}

static void store_ancestor(const CssNode *node, const Style *computed,
                           uint64_t identity) {
  Ancestor *pair = ancestor_slot(node);
  if (pair[0].node != node) {
    pair[1] = pair[0];
  }
  pair[0] = (Ancestor){node, computed, identity};
}

static void remember_ancestor(const Entry *entry, const Style *computed) {
  if (key_node) {
    last_origin = entry;
    memcpy(&origin_style, computed, sizeof origin_style);
    store_ancestor(key_node, computed, entry->identity);
  }
}

/* A builder that verified the same selector inputs, ancestry and stylesheet
 * can carry this identity with the computed style across tree passes. This
 * keeps a changed child's key identical to the one from the initial build. */
uint64_t css_cache_identity(const CssNode *node) {
  const Ancestor *saved = ancestor_slot(node);
  return saved->node == node && saved->computed == node->computed ? saved->identity : 0;
}

void css_cache_reuse(const CssNode *node, uint64_t identity) {
  if (cache_tree && identity) {
    store_ancestor(node, node->computed, identity);
  }
}

void css_cache_clear(void) {
  clear_ancestors();
  for (size_t i = 0; i < 512; i++) {
    Entry *entry = buckets[i];
    while (entry) {
      Entry *next = entry->next;
      free(entry);
      entry = next;
    }
    buckets[i] = NULL;
  }
  bytes = key_length = 0;
  for (size_t i = 0; i < LONG_TEXT_SLOTS; i++) {
    free(long_text[i].data);
  }
  memset(long_text, 0, sizeof long_text);
  last_text = 0;
  key_node = NULL;
  last_origin = NULL;
  oldest = newest = NULL;
}

static void unlink_recency(Entry *entry) {
  if (entry->older) {
    entry->older->newer = entry->newer;
  } else {
    oldest = entry->newer;
  }
  if (entry->newer) {
    entry->newer->older = entry->older;
  } else {
    newest = entry->older;
  }
}

static void append_recency(Entry *entry) {
  entry->older = newest;
  entry->newer = NULL;
  if (newest) {
    newest->newer = entry;
  } else {
    oldest = entry;
  }
  newest = entry;
}

static int append(const void *data, size_t length) {
  if (length > sizeof key - key_length) {
    return 0;
  }
  memcpy(key + key_length, data, length);
  key_length += length;
  return 1;
}

static int text(const char *value) {
  size_t length = value ? strlen(value) : 0;
  if (length <= 512) {
    return append(&length, sizeof length) && append(value ? value : "", length);
  }
  if (length > LONG_TEXT_LIMIT) {
    return 0;
  }
  /* Length distinguishes a token from literal bytes. Never recycle a token
   * while an entry using it might still be in the computed style cache. */
  size_t slot = 0;
  while (slot < LONG_TEXT_SLOTS && (long_text[slot].length != length ||
                                    memcmp(long_text[slot].data, value, length))) {
    slot++;
  }
  if (slot == LONG_TEXT_SLOTS) {
    if (last_text == UINT64_MAX) {
      return 0;
    }
    slot = last_text % LONG_TEXT_SLOTS;
    char *data = realloc(long_text[slot].data, length);
    if (!data) {
      return 0;
    }
    long_text[slot].data = memcpy(data, value, length);
    long_text[slot].length = length;
    long_text[slot].identity = ++last_text;
  }
  return append(&length, sizeof length) &&
         append(&long_text[slot].identity, sizeof long_text[slot].identity);
}

static int append_node(const CssNode *p, unsigned observed) {
  unsigned state = css_cache_state(p) & observed;
  const char *id = css_selector_observes_id(p->id) ? p->id : NULL;
  /* Repeated rows can share a style if every observed tree predicate has
   * the same result. Only :nth-* requires the actual sibling positions. */
  unsigned char position = css_cache_position(p);
  if (!append(&state, sizeof state) || !text(p->tag) || !text(id) ||
      !text(p->classes) || !text(p->inline_style) || !text(p->pseudo_element) ||
      !append(&position, sizeof position) ||
      !append(&p->text_rtl, sizeof p->text_rtl)) {
    return 0;
  }
  if (css_indexed_positions() && (!append(&p->child_index, sizeof p->child_index) ||
                                  !append(&p->child_count, sizeof p->child_count) ||
                                  !append(&p->type_index, sizeof p->type_index) ||
                                  !append(&p->type_count, sizeof p->type_count))) {
    return 0;
  }
  size_t attribute_count = 0, count_position = key_length;
  if (!append(&attribute_count, sizeof attribute_count)) {
    return 0;
  }
  for (size_t i = 0; i < p->attribute_count; i++) {
    const CssAttribute *a = &p->attributes[i];
    if (css_selector_observes_attribute(a->name)) {
      if (!text(a->name) || !text(a->value)) {
        return 0;
      }
      attribute_count++;
    }
  }
  memcpy(key + count_position, &attribute_count, sizeof attribute_count);
  for (int i = 0; i < css_relation_words(); i++) {
    uint64_t related = css_relation_word(p, i);
    if (!append(&related, sizeof related)) {
      return 0;
    }
  }
  return 1;
}

/* Most declarations touch only a few regions of Style. Preserve the exact
 * object representation, including pointers and the final partial block. */
enum { BLOCK_BYTES = 32 };

_Static_assert(sizeof(Style) <= 64 * BLOCK_BYTES, "Style exceeds cache block mask");

static size_t pack_style(const Style *style, uint64_t *blocks, char *out) {
  static const char zero[BLOCK_BYTES];
  size_t used = 0;
  *blocks = 0;
  for (size_t i = 0; i < sizeof *style; i += BLOCK_BYTES) {
    size_t n = sizeof *style - i < BLOCK_BYTES ? sizeof *style - i : BLOCK_BYTES;
    const char *block = (const char *)style + i;
    if (memcmp(block, zero, n)) {
      *blocks |= UINT64_C(1) << (i / BLOCK_BYTES);
      memcpy(out + used, block, n);
      used += n;
    }
  }
  return used;
}

static void unpack_style(const Entry *entry, Style *style) {
  const char *data = entry->key + entry->length;
  memset(style, 0, sizeof *style);
  uint64_t blocks = entry->blocks;
  for (size_t i = 0; blocks; i += BLOCK_BYTES, blocks >>= 1) {
    if (blocks & 1) {
      size_t n = sizeof *style - i < BLOCK_BYTES ? sizeof *style - i : BLOCK_BYTES;
      memcpy((char *)style + i, data, n);
      data += n;
    }
  }
}

int css_cache_get(const CssNode *node, Style *style) {
  key_length = 0;
  key_node = cache_tree && !node->pseudo_element ? node : NULL;
  const Style *inherited = node->pseudo_element ? node->computed
                           : node->parent       ? node->parent->computed
                                                : NULL;
  /* During a tree pass the direct parent's identity already identifies its
   * exact computed style. Avoid copying and hashing that style for each child.
   * A pseudo-element inherits from its origin, which is outside this chain. */
  const Ancestor *parent =
      key_node && node->parent ? ancestor_slot(node->parent) : NULL;
  int known_parent = parent && parent->node == node->parent;
  unsigned char inheritance = !inherited                                      ? 0
                              : known_parent && parent->computed == inherited ? 2
                                                                              : 1;
  /* A frame can override the computed origin before its pseudo-elements are
   * styled. Only substitute the unique cache identity for an exact match.
   * Keep the full selector and ancestry key for the pseudo-element itself. */
  if (cache_tree && node->pseudo_element && inherited && last_origin &&
      !memcmp(inherited, &origin_style, sizeof *inherited)) {
    inheritance = 3;
  }
  if (!append(&inheritance, sizeof inheritance) ||
      (inheritance == 3 &&
       !append(&last_origin->identity, sizeof last_origin->identity)) ||
      (inheritance == 1 && !append(inherited, sizeof *inherited))) {
    key_length = 0;
    return 0;
  }
  unsigned observed = css_ancestor_states();
  uint64_t ancestor = 0;
  for (const CssNode *p = node; p; p = p->parent) {
    if (cache_tree && p != node) {
      const Ancestor *saved = ancestor_slot(p);
      if (saved->node == p) {
        ancestor = saved->identity;
        break;
      }
    }
    if (!append_node(p, p == node || css_sibling_info_needed() ? ~0u : observed)) {
      key_length = 0;
      return 0;
    }
    size_t limit = css_sibling_limit(p), count = 0, offset = key_length;
    if (!append(&count, sizeof count)) {
      key_length = 0;
      return 0;
    }
    for (const CssNode *q = p->previous_sibling; q && count < limit;
         q = q->previous_sibling) {
      if (!append_node(q, ~0u)) {
        key_length = 0;
        return 0;
      }
      count++;
    }
    memcpy(key + offset, &count, sizeof count);
  }
  if (!append(&ancestor, sizeof ancestor)) {
    key_length = 0;
    return 0;
  }
  key_hash = UINT64_C(14695981039346656037);
  size_t i = 0;
  for (; key_length - i >= sizeof(uint64_t); i += sizeof(uint64_t)) {
    uint64_t word;
    memcpy(&word, key + i, sizeof word);
    key_hash = (key_hash ^ word) * UINT64_C(1099511628211);
    key_hash ^= key_hash >> 32;
  }
  for (; i < key_length; i++) {
    key_hash = (key_hash ^ (unsigned char)key[i]) * UINT64_C(1099511628211);
  }
  for (Entry *entry = buckets[key_hash % 512]; entry; entry = entry->next) {
    if (entry->hash == key_hash && entry->length == key_length &&
        !memcmp(entry->key, key, key_length)) {
      if (entry != newest) {
        unlink_recency(entry);
        append_recency(entry);
      }
      unpack_style(entry, style);
      remember_ancestor(entry, style);
      hits++;
      return 1;
    }
  }
  return 0;
}

void css_cache_put(const Style *style) {
  if (!key_length) {
    return;
  }
  if (last_identity == UINT64_MAX) {
    return;
  }
  char data[sizeof *style];
  uint64_t blocks;
  size_t packed = pack_style(style, &blocks, data);
  size_t size = sizeof(Entry) + key_length + packed;
  while (bytes + size > 2 * 1024 * 1024 && oldest) {
    Entry *entry = oldest;
    if (entry == last_origin) {
      last_origin = NULL;
    }
    unlink_recency(entry);
    *entry->link = entry->next;
    if (entry->next) {
      entry->next->link = entry->link;
    }
    bytes -= sizeof *entry + entry->length + entry->packed;
    free(entry);
  }
  Entry *entry = malloc(size);
  if (!entry) {
    fputs("css: cannot allocate computed style cache\n", stderr);
    exit(1);
  }
  Entry **bucket = &buckets[key_hash % 512];
  *entry = (Entry){.next = *bucket,
                   .link = bucket,
                   .hash = key_hash,
                   .identity = ++last_identity,
                   .length = key_length,
                   .blocks = blocks,
                   .packed = packed};
  memcpy(entry->key, key, key_length);
  memcpy(entry->key + key_length, data, packed);
  if (entry->next) {
    entry->next->link = &entry->next;
  }
  *bucket = entry;
  append_recency(entry);
  bytes += size;
  remember_ancestor(entry, style);
}
