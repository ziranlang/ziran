#ifndef BUNDLE_INTERNAL_H
#define BUNDLE_INTERNAL_H

#include <stddef.h>

#include "app.h"
#include "bundle_format.h"

typedef struct {
    unsigned char key;
    unsigned char type;
    const char *str;
    int code_off;
    int code_len;
    int int_value;
} SemAttr;

typedef struct {
    int kind;
    int tag;
    int style_id;
    char *text;
    int when_off;
    int when_len;
    int nslots;
    unsigned char slots[BUNDLE_MAX_SLOTS];
    int event;
    int arg;
    int nkids;
    int kids[BUNDLE_MAX_KIDS];
    int x, y, w, h;
    SemAttr sem[BUNDLE_MAX_SEM];
    int nsem;
} Node;

typedef struct {
    int event;
    int len;
    unsigned char code[BUNDLE_MAX_CODE];
} Handler;

typedef struct {
    App scene;
    int has_window;
    Node node[BUNDLE_MAX_NODE];
    int nnode;
    int rootkids[BUNDLE_MAX_KIDS];
    int nrootkids;
    int state[BUNDLE_MAX_STATE];
    int nstate;
    int state_dirty;
    TaoStyle style[BUNDLE_MAX_STYLE];
    int nstyle;
    unsigned char whenpool[BUNDLE_MAX_WHEN];
    size_t when_used;
    Handler handlers[BUNDLE_MAX_HANDLERS];
    int nhandlers;
    char strpool[BUNDLE_MAX_STR];
    size_t pool_used;
    char linepool[MAX_TEXT][160];
    int nlines;
    char btnpool[MAX_BUTTON][64];
} Bundle;

void bundle_fatal(const char *fmt, ...);
Bundle *bundle_active(void);
int bundle_tag_valid(int tag);
int bundle_read_memory(Bundle *b, const unsigned char *data, size_t len);
int bundle_eval(Bundle *b, const unsigned char *code, int len);
void bundle_layout_all(Bundle *b);
void bundle_run_handler(Bundle *b, int event, int arg);

#endif
