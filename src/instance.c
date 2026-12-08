#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bundle_internal.h"
#include "data.h"

static int persistent(const Bundle *b) {
  for (int i = 0; i < b->nstate; i++) {
    if (b->data_key[i]) {
      return 1;
    }
  }
  return 0;
}

static Bundle *instantiate(ModuleGraph *graph, const unsigned char *bytes,
                           size_t length, const DataOps *ops, DataStore *data,
                           const char *data_root, const char *name,
                           const Bundle *parent, int depth) {
  Bundle *b = calloc(1, sizeof *b);
  if (!b) {
    bundle_fatal("cannot allocate application instance");
  }
  if (bundle_read_memory(b, bytes, length) < 0) {
    bundle_fatal("invalid application bundle");
  }
  if (!parent && !module_graph_link(graph, &b->module)) {
    bundle_fatal("%s", module_graph_error(graph));
  }
  if (depth >= 64) {
    bundle_fatal("application nesting is too deep");
  }
  for (const Bundle *p = parent; p; p = p->parent) {
    if (!strcmp(p->module.id, b->module.id)) {
      bundle_fatal("cyclic application embedding: %s", b->module.id);
    }
  }
  b->parent = parent;
  b->graph = graph;
  b->instance = strdup(name);
  if (!b->instance) {
    bundle_fatal("cannot allocate application namespace");
  }
  b->data = data;
  b->data_ops = ops;
  if (!parent && data_root) {
    b->data_root = strdup(data_root);
    if (!b->data_root) {
      bundle_fatal("cannot allocate data root");
    }
  }
  /* Open lazily: an app without durable data needs no database. */
  if (persistent(b) && ops) {
    Bundle *root = b;
    while (root->parent) {
      root = (Bundle *)root->parent;
    }
    if (!root->data) {
      if (!root->data_root ||
          !(root->data = ops->open(root->data_root, root->module.id))) {
        bundle_fatal("cannot open app data for %s", root->module.id);
      }
    }
    b->data = root->data;
    for (int i = 0; i < b->nstate; i++) {
      if (!b->data_key[i]) {
        continue;
      }
      DataValue dv;
      dv.key = b->data_key[i];
      dv.kind = b->state_text[i] ? STATE_STR : STATE_INT;
      dv.value = 0;
      dv.text = NULL;
      if (!ops->get(b->data, name, b->data_key[i], &dv)) {
        bundle_fatal("cannot read app data");
      }
      if (dv.kind == STATE_STR) {
        free(b->state_text[i]);
        b->state_text[i] = strdup(dv.text ? dv.text : "");
        if (!b->state_text[i]) {
          bundle_fatal("cannot read app data");
        }
      } else {
        b->state[i] = dv.value;
      }
    }
  }
  for (int i = 0; i < b->nnode; i++) {
    Node *node = &b->node[i];
    if (!node->embed_module) {
      continue;
    }
    const Module *target =
        module_graph_import(graph, &b->module, node->embed_module, 1);
    if (!target) {
      bundle_fatal("%s", module_graph_error(graph));
    }
    ModuleImage *image = module_graph_load(graph, target->id, 1);
    size_t child_length;
    const unsigned char *child_bytes = module_image_bytes(image, &child_length);
    size_t n = strlen(name) + strlen(node->embed_instance) + strlen(target->id) + 3;
    char *child_name = malloc(n);
    if (!child_name) {
      bundle_fatal("cannot allocate child namespace");
    }
    snprintf(child_name, n, "%s/%s:%s", name, node->embed_instance, target->id);
    for (int j = 0; j < i; j++) {
      if (b->node[j].embed_instance &&
          !strcmp(b->node[j].embed_instance, node->embed_instance)) {
        bundle_fatal("duplicate embedded app instance: %s", node->embed_instance);
      }
    }
    node->child = instantiate(graph, child_bytes, child_length, ops, b->data, NULL,
                              child_name, b, depth + 1);
    free(child_name);
    if (!node->child->has_window) {
      bundle_fatal("embedded app has no view: %s", target->id);
    }
  }
  return b;
}

Bundle *bundle_instance(ModuleGraph *graph, const unsigned char *bytes, size_t length,
                        const DataOps *ops, const char *data_root) {
  if (!ops) {
    bundle_fatal("application execution requires a data provider");
  }
  return instantiate(graph, bytes, length, ops, NULL, data_root, "main", NULL, 0);
}

Bundle *bundle_view(ModuleGraph *graph, const unsigned char *bytes, size_t length) {
  return instantiate(graph, bytes, length, NULL, NULL, NULL, "main", NULL, 0);
}

int bundle_save(Bundle *b) {
  if (b->state_dirty && persistent(b)) {
    static DataValue values[BUNDLE_MAX_STATE];
    size_t count = 0;
    for (int i = 0; i < b->nstate; i++) {
      if (!b->data_key[i]) {
        continue;
      }
      values[count].key = b->data_key[i];
      values[count].kind = b->state_text[i] ? STATE_STR : STATE_INT;
      values[count].value = b->state[i];
      values[count].text = b->state_text[i];
      count++;
    }
    if (!b->data_ops || !b->data_ops->put(b->data, b->instance, values, count)) {
      return 0;
    }
  }
  b->state_dirty = 0;
  for (int i = 0; i < b->nnode; i++) {
    if (b->node[i].child && !bundle_save(b->node[i].child)) {
      return 0;
    }
  }
  return 1;
}

void bundle_instance_free(Bundle *b) {
  if (!b) {
    return;
  }
  for (int i = 0; i < b->nnode; i++) {
    bundle_instance_free(b->node[i].child);
  }
  if (!b->parent && b->data) {
    b->data_ops->close(b->data);
  }
  bundle_dispose(b);
  free(b->instance);
  free(b->data_root);
  free(b);
}
