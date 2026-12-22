/* Frameset tracks consume fixed lengths, then percentages of the available
 * axis, then weighted shares of the space left over. */
static double viewport_size(ZxRuntime *, Node *, int);

static double frame_track(Node *frame, const char *list, double extent,
                          int horizontal) {
  if (!list || !*list) {
    return extent;
  }
  size_t index = 0, count = 1, cols = 1;
  for (Node *n = frame->previous; n; n = n->previous) {
    if (element_in(n, "frame frameset")) {
      index++;
    }
  }
  const char *columns = attribute(parent(frame), "cols");
  for (const char *p = columns; p && *p; p++) {
    cols += *p == ',';
  }
  index = horizontal ? index % cols : index / cols;
  double totals[3] = {0}, weight = 0;
  int kind = 0;
  for (const char *p = list; *p;) {
    p += strspn(p, " \n\t\r\f");
    char *end;
    double value = ascii_strtod(p, &end);
    end += strspn(end, " \n\t\r\f");
    int unit = *end == '*' ? 2 : *end == '%' ? 1 : 0;
    if (!isfinite(value) || value < 0) {
      value = 0;
    }
    if (unit == 2 && value == 0) {
      value = 1;
    }
    totals[unit] += value;
    if (count - 1 == index) {
      kind = unit;
      weight = value;
    }
    p += strcspn(p, ",");
    if (*p) {
      p++;
      count++;
    }
  }
  double border = fmax(0, number_attr(parent(frame), "border", 6));
  extent = fmax(0, extent - (count - 1) * border);
  double fixed = fmin(extent, totals[0]);
  double percentage = fmin(extent - fixed, totals[1] * extent / 100);
  double extra = extent - fixed - percentage;
  if (!totals[2]) {
    if (totals[1]) {
      percentage += extra;
    } else if (totals[0]) {
      fixed += extra;
    } else {
      return floor(extent / count);
    }
  }
  double allocated = kind == 2 ? extra : kind == 1 ? percentage : fixed;
  return totals[kind] > 0 ? floor(weight * allocated / totals[kind]) : 0;
}

static double frameset_size(ZxRuntime *r, Node *frame, int horizontal) {
  Node *owner = parent(frame);
  double extent = element_in(parent(owner), "frameset")
                      ? frameset_size(r, owner, horizontal)
                      : viewport_size(r, tree_root(owner), horizontal);
  return frame_track(frame, attribute(owner, horizontal ? "cols" : "rows"), extent,
                     horizontal);
}
