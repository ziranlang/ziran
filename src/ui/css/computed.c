#include "internal.h"
#include <stdint.h>

/* Exact ancestry keys include selector state. Cache eviction changes only work,
 * never styling. Keep storage bounded across long, changing application lists. */
typedef struct Entry {
  struct Entry *next, **link;
  struct Entry *older, *newer;
  uint64_t hash;
  size_t length;
  Style style;
  char key[];
} Entry;

static Entry *buckets[512];
static Entry *oldest, *newest;
static size_t bytes;
static char key[8192];
static size_t key_length;
static uint64_t key_hash;

typedef struct {
  const CssNode *node;
  size_t length;
  char key[4096];
} Ancestor;

static Ancestor ancestors[32];
static int cache_tree;

static void clear_ancestors(void) {
  for (size_t i = 0; i < sizeof ancestors / sizeof *ancestors; i++) {
    ancestors[i].node = NULL;
  }
}

void css_cache_tree(int active) {
  clear_ancestors();
  cache_tree = active;
}

static Ancestor *ancestor_slot(const CssNode *node) {
  uintptr_t address = (uintptr_t)node;
  return &ancestors[((address >> 3) ^ (address >> 11)) %
                    (sizeof ancestors / sizeof *ancestors)];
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
  return append(&length, sizeof length) && append(value ? value : "", length);
}

static int append_node(const CssNode *p, unsigned observed) {
  unsigned state = p->state & observed;
  const char *id = css_selector_observes_id(p->id) ? p->id : NULL;
  if (!append(&state, sizeof state) || !text(p->tag) || !text(id) ||
      !text(p->classes) || !text(p->inline_style) || !text(p->pseudo_element) ||
      !append(&p->child_index, sizeof p->child_index) ||
      !append(&p->child_count, sizeof p->child_count) ||
      !append(&p->child_elements, sizeof p->child_elements) ||
      !append(&p->type_index, sizeof p->type_index) ||
      !append(&p->type_count, sizeof p->type_count)) {
    return 0;
  }
  unsigned char empty_text = css_text_is_empty(p->text);
  if (!append(&empty_text, sizeof empty_text)) {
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
  return 1;
}

int css_cache_get(const CssNode *node, Style *style) {
  key_length = 0;
  /* Ancestry keys cannot describe the descendants observed by :has(). */
  if (css_relative_info_needed()) {
    return 0;
  }
  const Style *inherited = node->pseudo_element ? node->computed
                           : node->parent       ? node->parent->computed
                                                : NULL;
  unsigned char has_inherited = inherited != NULL;
  if (!append(&has_inherited, sizeof has_inherited) ||
      (inherited && !append(inherited, sizeof *inherited))) {
    key_length = 0;
    return 0;
  }
  unsigned observed = css_ancestor_states();
  size_t start = key_length;
  for (const CssNode *p = node; p; p = p->parent) {
    if (cache_tree && p != node) {
      const Ancestor *saved = ancestor_slot(p);
      if (saved->node == p) {
        if (!append(saved->key, saved->length)) {
          key_length = 0;
          return 0;
        }
        break;
      }
    }
    if (!append_node(p, p == node || css_sibling_info_needed() ? ~0u : observed)) {
      key_length = 0;
      return 0;
    }
    if (css_sibling_info_needed()) {
      size_t count = 0;
      for (const CssNode *q = p->previous_sibling; q; q = q->previous_sibling) {
        count++;
      }
      if (!append(&count, sizeof count)) {
        key_length = 0;
        return 0;
      }
      for (const CssNode *q = p->previous_sibling; q; q = q->previous_sibling) {
        if (!append_node(q, ~0u)) {
          key_length = 0;
          return 0;
        }
      }
    }
  }
  if (cache_tree && !node->pseudo_element) {
    size_t length = key_length - start;
    Ancestor *saved = ancestor_slot(node);
    if (length <= sizeof saved->key) {
      unsigned state = node->state & (css_sibling_info_needed() ? ~0u : observed);
      memcpy(saved->key, &state, sizeof state);
      memcpy(saved->key + sizeof state, key + start + sizeof state,
             length - sizeof state);
      saved->length = length;
      saved->node = node;
    }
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
      *style = entry->style;
      return 1;
    }
  }
  return 0;
}

void css_cache_put(const Style *style) {
  if (!key_length) {
    return;
  }
  size_t size = sizeof(Entry) + key_length;
  while (bytes + size > 2 * 1024 * 1024 && oldest) {
    Entry *entry = oldest;
    unlink_recency(entry);
    *entry->link = entry->next;
    if (entry->next) {
      entry->next->link = entry->link;
    }
    bytes -= sizeof *entry + entry->length;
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
                   .length = key_length,
                   .style = *style};
  memcpy(entry->key, key, key_length);
  if (entry->next) {
    entry->next->link = &entry->next;
  }
  *bucket = entry;
  append_recency(entry);
  bytes += size;
}
