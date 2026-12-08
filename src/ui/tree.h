#ifndef ZIRAN_UI_TREE_H
#define ZIRAN_UI_TREE_H
#include "../bundle_internal.h"
int ui_node_tag(const Node *, const char *);
int ui_node_flag(const Node *, int key);
const char *ui_node_id(const Node *);
int ui_node_find(const Bundle *, const char *id);
int ui_node_contains(const Bundle *, int root, int index);
int ui_node_pointer_hit(const Bundle *, int root, int x, int y);
int ui_node_visible(const Bundle *, int root, int index);
int ui_node_rendered(const Bundle *, int root, int index);
#endif
