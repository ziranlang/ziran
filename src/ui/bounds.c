#include "bounds.h"
#include <stdlib.h>
#include <string.h>

void ui_bounds_begin(UiBounds *cache, int scroll) {
    cache->scroll = scroll;
    for (size_t i = 0; i < cache->count; i++) cache->items[i].read = 0;
}

static UiMeasurement *measurement(UiBounds *cache, const char *id) {
    size_t at = 0;
    while (at < cache->count && strcmp(cache->items[at].id,id)) at++;
    if (at == cache->count) {
        UiMeasurement *items = realloc(cache->items,(at+1)*sizeof *items);
        if (!items) bundle_fatal("out of memory");
        cache->items = items;
        char *copy = strdup(id);
        if (!copy) bundle_fatal("out of memory");
        items[at] = (UiMeasurement){.id=copy};
        cache->count++;
    }
    return &cache->items[at];
}

int ui_bounds_read(UiBounds *cache, const char *id, UiBox *box) {
    UiMeasurement *item = measurement(cache,id);
    item->read = 1;
    if (!item->found) return 0;
    *box = item->box;
    box->y -= cache->scroll;
    return 1;
}

int ui_bounds_commit(UiBounds *cache, const Bundle *bundle, int scroll) {
    int changed = 0;
    size_t kept = 0;
    for (size_t i = 0; i < cache->count; i++) {
        UiMeasurement item = cache->items[i];
        UiBox box = {0};
        int found = 0;
        for (int n = 0; n < bundle->nnode && !found; n++) {
            const Node *node = &bundle->node[n];
            for (int a = 0; a < node->nsem; a++) {
                const SemAttr *attr = &node->sem[a];
                if (attr->key==SEM_ID && attr->type==SEM_STRING && !strcmp(attr->str,item.id)) {
                    box = (UiBox){node->x,node->y,node->w,node->h};
                    found = 1;
                    break;
                }
            }
        }
        if (!found && !item.read) {free(item.id);continue;}
        if (item.read && (found!=item.found || (found && (box.x!=item.box.x || box.y!=item.box.y ||
            box.width!=item.box.width || box.height!=item.box.height || scroll!=cache->scroll)))) changed = 1;
        item.found = found;item.box = box;
        cache->items[kept++] = item;
    }
    cache->count = kept;
    // Retain the committed scene's other IDs too, so an event handler can
    // measure an element that was not queried while rendering.
    for (int n = 0; n < bundle->nnode; n++) {
        const Node *node = &bundle->node[n];
        for (int a = 0; a < node->nsem; a++) {
            const SemAttr *attr = &node->sem[a];
            if (attr->key!=SEM_ID || attr->type!=SEM_STRING) continue;
            UiMeasurement *item = measurement(cache,attr->str);
            item->found=1;item->box=(UiBox){node->x,node->y,node->w,node->h};
        }
    }
    cache->scroll = scroll;
    return changed;
}

void ui_bounds_dispose(UiBounds *cache) {
    for (size_t i = 0; i < cache->count; i++) free(cache->items[i].id);
    free(cache->items);
    *cache = (UiBounds){0};
}
