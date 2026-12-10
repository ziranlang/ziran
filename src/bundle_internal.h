#ifndef BUNDLE_INTERNAL_H
#define BUNDLE_INTERNAL_H

#include <stddef.h>

#include "app.h"
#include "bundle_format.h"
#include "data.h"
#include "module.h"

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
  size_t text_length;
  size_t inline_offset;
  int when_off;
  int when_len;
  int nslots;
  unsigned short slots[BUNDLE_MAX_SLOTS];
  unsigned char slotflags[BUNDLE_MAX_SLOTS];
  unsigned int slotcode_off[BUNDLE_MAX_SLOTS];
  unsigned short slotcode_len[BUNDLE_MAX_SLOTS];
  int event;
  int arg;
  int drag_event;
  int drag_arg;
  unsigned char drag_argiter;
  int drop_event;
  int drop_arg;
  unsigned char drop_argiter;
  int input_event;
  int change_event;
  int selection_event;
  int key_event;
  unsigned char input_argiter;
  int value_slot;
  int nkids;
  int kids[BUNDLE_MAX_KIDS];
  int parent;
  char *key;
  struct ScrollBox *scroll;
  int x, y, w, h;
  int clipped;
  AppClip clip;
  SemAttr sem[BUNDLE_MAX_SEM];
  int nsem;
  const char *embed_module;
  const char *embed_instance;
  struct Bundle *child;
  AppImage image;
  struct SvgNode *svg;
  struct Scene3dNode *scene3d;
  char *option_label, *option_value;
  int select_prepared, select_choice, select_open, select_visible, select_disabled;
  int dialog_open, cancel_event;
  unsigned int dialog_backdrop;
  unsigned int selection_bg, selection_color;
  unsigned char selection_style, editing;
  int placeholder_style;
  int popover_open, popover_order, dismiss_event, popover_end, popover_above;
  char *popover_anchor;
  int popover_point, popover_x, popover_y;
  int pointer_event[6];
  int pointer_middle;
  int wheel_event;
  int context_event;
  struct RangeModel *range;
  int indeterminate;
  unsigned control_state;
  int retained_end;
  struct LayoutCache *layout_cache;
} Node;

typedef struct {
  int event;
  int len;
  unsigned char code[BUNDLE_MAX_CODE];
} Handler;

typedef struct {
  char key[BUNDLE_MAX_META_KEY];
  char value[BUNDLE_MAX_META_VALUE];
} MetaValue;

typedef struct {
  int id;
  int format;
  int len;
  unsigned char data[BUNDLE_MAX_ASSET];
} Asset;

typedef struct {
  int text;
  int rect;
  int button;
  int image;
  int paint;
  int lines;
} LayoutMark;

typedef struct {
  LayoutMark from, to;
} LayoutContents;

typedef struct Bundle {
  App scene;
  char app_id[BUNDLE_MAX_APP_ID];
  MetaValue meta[BUNDLE_MAX_META];
  int nmeta;
  Asset asset[2];
  int nasset;
  int has_window;
  int modal_root, overlay_root;
  Node node[BUNDLE_MAX_NODE];
  int nnode;
  int rootkids[BUNDLE_MAX_KIDS];
  int nrootkids;
  int state[BUNDLE_MAX_STATE];
  char *state_text[BUNDLE_MAX_STATE];
  int nstate;
  char *sreg[BUNDLE_SREGS];
  const char *strlit_store[BUNDLE_MAX_STRLIT];
  const char **strlit;
  int nstrlit;
  int iter;
  int last_sret;
  int focus_node;
  int focus_slot;
  int drag_active;
  int state_dirty;
  Style style[BUNDLE_MAX_STYLE];
  int nfontstacks;
  int fontstack_len[BUNDLE_MAX_FONTSTACKS];
  char fontstacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  int nstyle;
  unsigned char whenpool[BUNDLE_MAX_WHEN];
  size_t when_used;
  Handler handlers[BUNDLE_MAX_HANDLERS];
  int nhandlers;
  char strpool[BUNDLE_MAX_STR];
  size_t pool_used;
  char *linepool[MAX_TEXT + MAX_BUTTON];
  int nlines;
  Module module;
  const struct Bundle *parent;
  ModuleGraph *graph;
  char *instance;
  DataStore *data;
  const DataOps *data_ops;
  char *data_root;
  char *data_key[BUNDLE_MAX_STATE];
} Bundle;

void bundle_fatal(const char *fmt, ...);
Bundle *bundle_active(void);
void bundle_dispose(Bundle *b);
int bundle_tag_valid(int tag);
int bundle_read_memory(Bundle *b, const unsigned char *data, size_t len);
int bundle_eval(Bundle *b, const unsigned char *code, int len);
void bundle_layout_all(Bundle *b);
void bundle_layout_cache_free(struct LayoutCache *cache);
int bundle_layout_cache_rebase(struct LayoutCache *, int, int, size_t, size_t, int,
                               int);
int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll,
                          int focus);
int bundle_layout_popover(Bundle *, int index, int anchor, int *scroll,
                          int document_scroll, int focus);
void bundle_run_handler(Bundle *b, int event, int arg);
Bundle *bundle_instance(ModuleGraph *graph, const unsigned char *bytes, size_t length,
                        const DataOps *ops, const char *data_root);
Bundle *bundle_view(ModuleGraph *graph, const unsigned char *bytes, size_t length);
int bundle_save(Bundle *b);
void bundle_instance_free(Bundle *b);

#endif
