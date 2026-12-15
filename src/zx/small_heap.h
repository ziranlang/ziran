#ifndef ZIRAN_ZX_SMALL_HEAP_H
#define ZIRAN_ZX_SMALL_HEAP_H
#include "runtime.h"
#include <stdlib.h>
#include <string.h>

/* Fixed payloads follow the header. The flexible member also supplies the
   alignment required by ZxValue on 32-bit hosts. */
typedef struct {
  ZxHeap header;
  ZxValue items[];
} FixedHeap;

size_t zx_table_live_bytes(const ZxHeap *);

/* Nonmoving pages for short-lived values. No reference into a live object
   changes during collection. When the last slot dies, even a page omitted
   from the allocation list because it was full is returned immediately. */
enum { ZX_PAGE_BYTES = 32768, ZX_SIZE_CLASSES = 64, ZX_SLOT_STEP = 16 };
typedef struct ZxHeapPage ZxHeapPage;

typedef union {
  ZxHeapPage *page;
  double alignment;
} ZxSlotHeader;

struct ZxHeapPage {
  ZxHeapPage *next, **prev, **head;
  ZxHeap *free_slot;
  unsigned live, used, count;
  ZxSlotHeader data[];
};

struct ZxHeapPool {
  ZxHeapPage *available[ZX_SIZE_CLASSES];
};

static inline void zx_page_add(ZxHeapPage *page) {
  page->next = *page->head;
  page->prev = page->head;
  if (page->next) {
    page->next->prev = &page->next;
  }
  *page->head = page;
}

static inline void zx_page_remove(ZxHeapPage *page) {
  if (page->next) {
    page->next->prev = page->prev;
  }
  *page->prev = page->next;
  page->prev = NULL;
}

static inline void *zx_heap_block(ZxRuntime *r, size_t bytes, size_t clear) {
  ZxSlotHeader *slot;
  if (bytes > ZX_SIZE_CLASSES * ZX_SLOT_STEP) {
    if (bytes > SIZE_MAX - sizeof *slot) {
      zx_error("heap allocation size overflow");
    }
    slot = malloc(sizeof *slot + bytes);
    if (!slot) {
      zx_error("out of memory");
    }
    slot->page = NULL;
  } else {
    unsigned bucket = (bytes - 1) / ZX_SLOT_STEP;
    unsigned stride = sizeof *slot + (bucket + 1) * ZX_SLOT_STEP;
    if (!r->heap_pool) {
      r->heap_pool = calloc(1, sizeof *r->heap_pool);
      if (!r->heap_pool) {
        zx_error("out of memory");
      }
    }
    ZxHeapPage **head = &r->heap_pool->available[bucket];
    ZxHeapPage *page = *head;
    if (!page) {
      page = malloc(ZX_PAGE_BYTES);
      if (!page) {
        zx_error("out of memory");
      }
      *page =
          (ZxHeapPage){.head = head, .count = (ZX_PAGE_BYTES - sizeof *page) / stride};
      zx_page_add(page);
    }
    if (page->free_slot) {
      ZxHeap *reuse = page->free_slot;
      page->free_slot = reuse->next;
      slot = (ZxSlotHeader *)reuse - 1;
    } else {
      slot = (ZxSlotHeader *)((unsigned char *)page->data + page->used++ * stride);
      slot->page = page;
    }
    if (++page->live == page->count) {
      zx_page_remove(page);
    }
  }
  return memset(slot + 1, 0, clear);
}

static inline void zx_heap_drop(ZxHeap *heap) {
  if (!heap) {
    return;
  }
  ZxSlotHeader *slot = (ZxSlotHeader *)heap - 1;
  ZxHeapPage *page = slot->page;
  if (!page) {
    free(slot);
    return;
  }
  if (!page->prev) {
    zx_page_add(page);
  }
  if (!--page->live) {
    zx_page_remove(page);
    free(page);
    return;
  }
  heap->next = page->free_slot;
  page->free_slot = heap;
}
#endif
