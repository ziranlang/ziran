#include "choice.h"
#include "select.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int choice_kind(const Node *node) {
  if (!select_tag(node, "input")) {
    return 0;
  }
  const char *type = select_string(node, SEM_TYPE);
  return !strcasecmp(type, "checkbox") ? 1 : !strcasecmp(type, "radio") ? 2 : 0;
}

int choice_prepare(ChoiceState *state, const char *id, const char *group, int radio,
                   int controlled, int checked) {
  size_t at = 0;
  while (at < state->count && strcmp(state->values[at].id, id)) {
    at++;
  }
  if (at == state->count) {
    ChoiceValue *values = realloc(state->values, (state->count + 1) * sizeof *values);
    if (!values) {
      bundle_fatal("cannot allocate choice state");
    }
    state->values = values;
    values[at] = (ChoiceValue){.id = strdup(id), .checked = checked};
    state->count++;
  }
  ChoiceValue *value = &state->values[at];
  value->seen = 1;
  if (controlled) {
    value->checked = checked;
  }
  value->controlled = controlled;
  value->radio = radio;
  free(value->group);
  value->group = strdup(group);
  if (!value->id || !value->group) {
    bundle_fatal("cannot allocate choice state");
  }
  return value->checked;
}

/* The reader opens and closes a details element. So does a new value of its property.
 */
int choice_unfold(ChoiceState *state, const char *id, int open) {
  choice_prepare(state, id, "", 0, 0, open);
  ChoiceValue *value = state->values;
  while (strcmp(value->id, id)) {
    value++;
  }
  if (value->given != open) {
    value->given = value->checked = open;
  }
  return value->checked;
}

void choice_begin(ChoiceState *state) {
  for (size_t i = 0; i < state->count; i++) {
    state->values[i].seen = 0;
  }
}

void choice_end(ChoiceState *state) {
  size_t kept = 0;
  for (size_t i = 0; i < state->count; i++) {
    ChoiceValue value = state->values[i];
    if (value.seen) {
      state->values[kept++] = value;
    } else {
      free(value.id);
      free(value.group);
    }
  }
  state->count = kept;
}

int choice_store(ChoiceState *state, const char *id) {
  for (size_t i = 0; i < state->count; i++) {
    ChoiceValue *value = &state->values[i];
    if (strcmp(value->id, id)) {
      continue;
    }
    int checked = value->radio ? 1 : !value->checked;
    if (value->radio && *value->group) {
      for (size_t k = 0; k < state->count; k++) {
        ChoiceValue *other = &state->values[k];
        if (k != i && other->radio && !other->controlled &&
            !strcmp(other->group, value->group)) {
          other->checked = 0;
        }
      }
    }
    if (!value->controlled) {
      value->checked = checked;
    }
    return checked;
  }
  return 0;
}

void choice_dispose(ChoiceState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->values[i].id);
    free(state->values[i].group);
  }
  free(state->values);
  *state = (ChoiceState){0};
}
