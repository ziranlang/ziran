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

static ChoiceValue *find(const ChoiceState *state, const char *id) {
  for (size_t i = 0; i < state->count; i++) {
    if (!strcmp(state->values[i].id, id)) {
      return &state->values[i];
    }
  }
  return NULL;
}

/* Clears the others in the group of VALUE. */
static void choose(ChoiceState *state, const ChoiceValue *value) {
  for (size_t i = 0; *value->group && i < state->count; i++) {
    ChoiceValue *other = &state->values[i];
    if (other != value && other->radio == value->radio &&
        other->details == value->details && !other->controlled &&
        !strcmp(other->group, value->group)) {
      other->checked = 0;
    }
  }
}

/* The reader opens and closes a details element. So does a new value of its property.
 * If several with one name are open from the start, only the first stays so. */
int choice_unfold(ChoiceState *state, const char *id, const char *group, int open) {
  int known = find(state, id) != NULL;
  choice_prepare(state, id, group, 0, 0, open);
  ChoiceValue *value = find(state, id);
  value->details = 1;
  if (!known) {
    for (size_t i = 0; *group && i < state->count; i++) {
      const ChoiceValue *other = &state->values[i];
      if (other != value && other->details && other->seen && other->checked &&
          !strcmp(other->group, group)) {
        value->checked = 0;
      }
    }
  } else if (value->given != open) {
    value->checked = open;
    if (open) {
      choose(state, value);
    }
  }
  value->given = open;
  return value->checked;
}

int choice_unfolded(const ChoiceState *state, const char *id) {
  return find(state, id)->checked;
}

int choice_untold(ChoiceState *state, const char *id) {
  ChoiceValue *value = find(state, id);
  int untold = value->told != value->checked;
  value->told = value->checked;
  return untold;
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
  ChoiceValue *value = find(state, id);
  if (!value) {
    return 0;
  }
  int checked = value->radio ? 1 : !value->checked;
  if (value->radio || (value->details && checked)) {
    choose(state, value);
  }
  if (!value->controlled) {
    value->checked = checked;
  }
  return checked;
}

void choice_dispose(ChoiceState *state) {
  for (size_t i = 0; i < state->count; i++) {
    free(state->values[i].id);
    free(state->values[i].group);
  }
  free(state->values);
  *state = (ChoiceState){0};
}
