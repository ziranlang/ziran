#ifndef ZIRAN_UI_TREE_H
#define ZIRAN_UI_TREE_H
#include "../bundle_internal.h"
#include "../elements.h"

/* The bundle format numbers element names from one in ELEMENTS order. */
#define UI_TAG_ID(name, kind, margin, padding, size) UI_TAG_##name,

enum { UI_TAG_INVALID, ELEMENTS(UI_TAG_ID) UI_TAG_LIMIT };

#undef UI_TAG_ID

typedef struct {
  const char *name;
  unsigned char length, kind;
  short margin, padding, size;
} UiElement;

extern const UiElement ui_elements[UI_TAG_LIMIT];

int ui_node_tag(const Node *, const char *);
const SemAttr *ui_node_attribute(const Node *, int key);
int ui_node_flag(const Node *, int key);
const char *ui_node_id(const Node *);
int ui_node_find(const Bundle *, const char *id);
int ui_node_contains(const Bundle *, int root, int index);
int ui_node_pointer_hit(const Bundle *, int root, int x, int y);
int ui_node_visible(const Bundle *, int index);
int ui_node_rendered(const Bundle *, int index);
int ui_form_control(const Node *);
int ui_form_disabled_by_fieldset(const Bundle *, int index);
int ui_form_owner(const Bundle *, int index);
int ui_form_submit_button(const Bundle *, int index);

enum { UI_FORM_ENTER_IGNORED = -2, UI_FORM_ENTER_BLOCKED = -1 };

int ui_form_implicit_target(const Bundle *, int index);
#endif
