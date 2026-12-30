#ifndef ZIRAN_UI_SCROLL_H
#define ZIRAN_UI_SCROLL_H
#include "../bundle_internal.h"

typedef AppSlideClip ScrollClip;

enum { SCROLL_STATIC, SCROLL_SIMPLE, SCROLL_PAN };

/* Optional UI state. Element keys and structural ancestry survive tree refreshes;
 * removed elements release their offsets, as they do in the browser host. */
typedef struct ScrollBox {
  uint64_t identity;
  struct ScrollBox *same; /* The next box in its bucket while the tree is read. */
  int index, seen, x, y, max_x, max_y;
  int begin_x;        /* Where the contents begin: at MAX_X from right to left. */
  int measured;       /* The limits are those of the last layout. */
  int asked, asked_y; /* A frame callback asked for this place, within any limit. */
  LayoutContents content;
  int retained;
  AppShape shape; /* The round corners of a box that slides. */
  int slides; /* CONTENT and CLIPS tell all that it takes to move the contents alone. */
  int placed; /* A list box has moved to its first choice. */
  ScrollClip *clips;
  int clip_count, paint_clips, clip_capacity;
  /* The paints and then the elements whose round corners come from the contents and
   * move with them. */
  int *shaped;
  int shaped_count, shaped_paints, shaped_capacity;
  int layout_x, layout_y;
  int hidden, hidden_from; /* How much of a sticky header a scroll hid, and to where. */
  int ready_from, ready_to; /* Vertical offsets covered by the mounted rows. */
  int reported_x, reported_y, reported_w, reported_h, observing;
  AppClip viewport;
  /* Its bar fades from BAR_UNTIL on and shows again when the place is another. */
  double bar_until;
  int bar_x, bar_y, bar_known;
  /* The place its rules last asked for, and when it last told of one. */
  int started, start_x, start_y;
  double told_at;
  /* The row that keeps its place while others come and go around it. */
  char *held;
  int held_at;
  struct ScrollBox *next;
} ScrollBox;

typedef struct {
  ScrollBox *first;
} UiScroll;

static inline int ui_scroll_box_style(const Style *style) {
  return style->overflow_x >= OVERFLOW_HIDDEN || style->overflow_y >= OVERFLOW_HIDDEN;
}

void ui_scroll_sync(UiScroll *, Bundle *);
void ui_scroll_remeasure(UiScroll *);
void ui_scroll_commit(UiScroll *);
void ui_scroll_wheel(Bundle *, int index, int *x, int *y);
ScrollBox *ui_scroll_pan(Bundle *, UiScroll *);
int ui_scroll_reposition(Bundle *, UiScroll *, AppScrollPaint *);
void ui_scroll_dispose(UiScroll *);

/* Whether an element shows its contents in the mirrored direction. */
int ui_scroll_mirrored(const Bundle *, int index, int vertical);
/* The box that a finger on INDEX moves along one axis, wherever its contents stand. A
 * box that yields leaves the finger to one around it. Or NULL. */
ScrollBox *ui_scroll_owner(Bundle *, int index, int vertical);
/* The nearest box from INDEX up that moves by PIXELS along one axis, or NULL. */
ScrollBox *ui_scroll_mover(Bundle *, int index, int vertical, int pixels);
/* The axis along which an element moves its contents: 1 is vertical, 0 horizontal and
 * -1 neither. */
int ui_scroll_axis(Bundle *, int index);
/* The place X as scripts know it. It is 0 where the contents begin and from right to
 * left goes below that, as in browsers; React Native counts up. */
int ui_scroll_left(const Bundle *, const ScrollBox *);
/* And the place that they call X. */
double ui_scroll_place(const Bundle *, const ScrollBox *, double x);
/* Shortens PIXELS to the way left in the box. */
int ui_scroll_room(Bundle *, const ScrollBox *, int vertical, int pixels);
#endif
