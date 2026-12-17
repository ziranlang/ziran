#include "fields.h"
#include "select.h"
#include <stdlib.h>
#include <string.h>

void field_begin(FieldState *state) {
  for (size_t i = 0; i < state->count; i++) {
    state->values[i].seen = 0;
  }
}

void field_end(FieldState *state) {
  size_t kept = 0;
  for (size_t i = 0; i < state->count; i++) {
    FieldValue value = state->values[i];
    if (value.seen) {
      state->values[kept++] = value;
    } else {
      free(value.id);
      free(value.text);
    }
  }
  state->count = kept;
}

static char *copy(const char *text) {
  char *result = strdup(text ? text : "");
  if (!result) {
    bundle_fatal("cannot allocate field text");
  }
  return result;
}

static FieldValue *find(FieldState *state, const Node *n) {
  const char *id = select_string(n, SEM_ID);
  for (size_t i = 0; i < state->count; i++) {
    if (!strcmp(state->values[i].id, id)) {
      return &state->values[i];
    }
  }
  return NULL;
}

static void publish(Node *n, const char *text) {
  SemAttr *attribute = NULL;
  for (int i = 0; i < n->nsem; i++) {
    if (n->sem[i].key == SEM_VALUE) {
      attribute = &n->sem[i];
    }
  }
  if (!attribute) {
    if (n->nsem == BUNDLE_MAX_SEM) {
      bundle_fatal("too many field attributes");
    }
    attribute = &n->sem[n->nsem++];
  } else if (attribute->type == SEM_STRING) {
    free((void *)attribute->str);
  }
  *attribute = (SemAttr){.key = SEM_VALUE, .type = SEM_STRING, .str = copy(text)};
}

void field_prepare(FieldState *state, Node *n, const char *initial) {
  FieldValue *entry = find(state, n);
  if (!entry) {
    FieldValue *values = realloc(state->values, (state->count + 1) * sizeof *values);
    if (!values) {
      bundle_fatal("cannot allocate field state");
    }
    state->values = values;
    entry = &values[state->count++];
    *entry = (FieldValue){.id = copy(select_string(n, SEM_ID)), .text = copy(initial)};
  }
  entry->seen = 1;
  publish(n, entry->text);
}

int field_store(FieldState *state, Node *n, const char *text) {
  FieldValue *entry = find(state, n);
  if (!entry) {
    return 0;
  }
  if (strcmp(entry->text, text)) {
    char *next = copy(text);
    free(entry->text);
    entry->text = next;
  }
  publish(n, entry->text);
  return 1;
}

void field_dispose(FieldState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->values[i].id);
    free(state->values[i].text);
  }
  free(state->values);
  *state = (FieldState){0};
}
