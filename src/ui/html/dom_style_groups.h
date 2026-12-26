/* Shorthands whose parts use distinct grammars. Keep slash delimiters inside
 * functions intact by using the tokenizer's top-level pieces. */
static const char *const synthesis_parts[] = {"weight", "style", "small-caps"};

static int split_group(const char *name, const char *value, const Piece *pieces,
                       size_t count, char names[MAX_PARTS][64], size_t parts,
                       Declarations *out, int important) {
  if (!count || count == 64 || !css_supports_declaration(name, value)) {
    return 0;
  }
  if (!strcmp(name, "marker")) {
    for (size_t i = 0; i < parts; i++) {
      put_text(out, names[i], value, important);
    }
    return 1;
  }
  if (!strcmp(name, "font-synthesis")) {
    for (size_t i = 0; i < parts; i++) {
      int enabled = 0;
      for (size_t j = 0; j < count; j++) {
        enabled |= piece_is(pieces[j], synthesis_parts[i]);
      }
      put_text(out, names[i], enabled ? "auto" : "none", important);
    }
    return 1;
  }
  if (!strcmp(name, "animation-range") && count == 1 && piece_is(pieces[0], "normal")) {
    put_initial(out, names[0], important);
    put_initial(out, names[1], important);
    return 1;
  }
  int grid = token_in("grid grid-template", name);
  if (!grid && strcmp(name, "container")) {
    return 0;
  }
  if (grid && count == 1 && piece_is(pieces[0], "none")) {
    for (size_t i = 0; i < parts; i++) {
      put_initial(out, names[i], important);
    }
    return 1;
  }
  size_t slash = count;
  for (size_t i = 0; i < count; i++) {
    if (piece_is(pieces[i], "/")) {
      slash = i;
    } else if (grid && (piece_is(pieces[i], "auto-flow") || *pieces[i].at == '"' ||
                        *pieces[i].at == '\'')) {
      return 0;
    }
  }
  if (!slash || slash + 1 == count || (grid && slash == count)) {
    return 0;
  }
  const char *end = pieces[slash - 1].at + pieces[slash - 1].length;
  put_part(out, names[0], pieces[0].at, (size_t)(end - pieces[0].at), important);
  if (slash < count) {
    put_text(out, names[1], pieces[slash + 1].at, important);
  } else {
    put_initial(out, names[1], important);
  }
  for (size_t i = 2; i < parts; i++) {
    put_initial(out, names[i], important);
  }
  return 1;
}

static int join_group(ComputedText *out, const char *name, char names[MAX_PARTS][64],
                      size_t parts, const char *const *v, size_t same) {
  if (!strcmp(name, "marker") && same == parts) {
    computed_put(out, v[0]);
  } else if (!strcmp(name, "font-synthesis")) {
    for (size_t i = 0; i < parts; i++) {
      if (!strcmp(v[i], "auto")) {
        if (out->length) {
          computed_put(out, " ");
        }
        computed_put(out, synthesis_parts[i]);
      } else if (strcmp(v[i], "none")) {
        return 0;
      }
    }
    if (!out->length) {
      computed_put(out, "none");
    }
  } else if (!strcmp(name, "animation-range") && same == parts &&
             !strcmp(v[0], "normal")) {
    computed_put(out, "normal");
  } else if (token_in("grid grid-template container", name)) {
    for (size_t i = 2; i < parts; i++) {
      if (!is_initial(names[i], v[i])) {
        return 0;
      }
    }
    computed_put(out, v[0]);
    if (!is_initial(names[1], v[1]) || (parts > 2 && !is_initial(names[0], v[0]))) {
      computed_put(out, " / ");
      computed_put(out, v[1]);
    }
  }
  return out->length != 0;
}
