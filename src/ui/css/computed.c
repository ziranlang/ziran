#include "internal.h"
#include <stdint.h>

/* Exact ancestry keys include selector state. Cache eviction changes only work,
 * never styling. Keep storage bounded across long, changing application lists. */
typedef struct Entry {
  struct Entry *next;
  uint64_t hash, used;
  size_t length;
  Style style;
  char key[];
} Entry;

static Entry *buckets[512];
static size_t bytes;
static uint64_t clock_value;
static char key[8192];
static size_t key_length;
static uint64_t key_hash;

void css_cache_clear(void) {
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
  clock_value = 0;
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

int css_cache_get(const CssNode *node, Style *style) {
  key_length = 0;
  unsigned observed = css_ancestor_states();
  for (const CssNode *p = node; p; p = p->parent) {
    unsigned state = p == node ? p->state : p->state & observed;
    if (!append(&state, sizeof state) || !text(p->tag) || !text(p->id) ||
        !text(p->classes) || !text(p->inline_style) || !text(p->pseudo_element) ||
        (p->computed && !append(p->computed, sizeof *p->computed)) ||
        !append(&p->attribute_count, sizeof p->attribute_count)) {
      key_length = 0;
      return 0;
    }
    for (size_t i = 0; i < p->attribute_count; i++) {
      if (!text(p->attributes[i].name) || !text(p->attributes[i].value)) {
        key_length = 0;
        return 0;
      }
    }
  }
  key_hash = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < key_length; i++) {
    key_hash = (key_hash ^ (unsigned char)key[i]) * UINT64_C(1099511628211);
  }
  for (Entry *entry = buckets[key_hash % 512]; entry; entry = entry->next) {
    if (entry->hash == key_hash && entry->length == key_length &&
        !memcmp(entry->key, key, key_length)) {
      entry->used = ++clock_value;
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
  while (bytes + size > 2 * 1024 * 1024) {
    Entry **oldest = NULL;
    for (size_t i = 0; i < 512; i++) {
      for (Entry **at = &buckets[i]; *at; at = &(*at)->next) {
        if (!oldest || (*at)->used < (*oldest)->used) {
          oldest = at;
        }
      }
    }
    if (!oldest) {
      return;
    }
    Entry *entry = *oldest;
    *oldest = entry->next;
    bytes -= sizeof *entry + entry->length;
    free(entry);
  }
  Entry *entry = malloc(size);
  if (!entry) {
    fputs("css: cannot allocate computed style cache\n", stderr);
    exit(1);
  }
  *entry = (Entry){.next = buckets[key_hash % 512],
                   .hash = key_hash,
                   .used = ++clock_value,
                   .length = key_length,
                   .style = *style};
  memcpy(entry->key, key, key_length);
  buckets[key_hash % 512] = entry;
  bytes += size;
}
