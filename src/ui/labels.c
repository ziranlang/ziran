#include "labels.h"
#include "select.h"
#include <string.h>
#include <strings.h>

static int labelable(const Node *node) {
  if (node->kind != NODE_ELEMENT) {
    return 0;
  }
  return (select_tag(node, "input") &&
          strcasecmp(select_string(node, SEM_TYPE), "hidden")) ||
         select_tag(node, "select") || select_tag(node, "textarea") ||
         select_tag(node, "button") || select_tag(node, "meter") ||
         select_tag(node, "output") || select_tag(node, "progress");
}

static int descendant(const Bundle *b, int at) {
  const Node *node = &b->node[at];
  for (int i = 0; i < node->nkids; i++) {
    int child = node->kids[i];
    if (labelable(&b->node[child])) {
      return child;
    }
    int found = descendant(b, child);
    if (found >= 0) {
      return found;
    }
  }
  return -1;
}

int label_target(const Bundle *b, int index) {
  const Node *label = &b->node[index];
  if (label->kind != NODE_ELEMENT || !select_tag(label, "label")) {
    return -1;
  }
  const char *target = select_string(label, SEM_FOR);
  if (select_flag(label, SEM_FOR)) {
    if (!*target) {
      return -1;
    }
    for (int i = 0; i < b->nnode; i++) {
      if (!strcmp(select_string(&b->node[i], SEM_ID), target)) {
        return labelable(&b->node[i]) ? i : -1;
      }
    }
    return -1;
  }
  return descendant(b, index);
}
