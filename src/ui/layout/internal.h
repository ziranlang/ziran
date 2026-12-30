#ifndef ZIRAN_UI_LAYOUT_INTERNAL_H
#define ZIRAN_UI_LAYOUT_INTERNAL_H

#include "../../bundle_internal.h"
#include "../../platform.h"
#include "../../elements.h"
#include "../text_layout.h"

typedef struct {
  int x, y, width, available;
  int content_x, content_y;
  int first_line_advance;
  int padding[4], margin_bottom, height;
  float size;
  int font, weight, italic, radius, border;
  unsigned long color, border_color;
} LayoutBox;

/* Box sizing and element defaults. */
int layout_node_kind(const Bundle *b, const Node *node);
void layout_elem_defaults(int tag, int *margin, int *padding, float *size);
int layout_box_edges_x(const Style *style, int default_padding, int include_border);
int layout_box_edges_y(const Style *style, int default_padding, int include_border);
int layout_limit_height(const Style *style, int height, int edges_y);
int layout_limit_width(const Style *style, int width, int available, int edges_x);
int layout_resolve_width(const Style *style, int available, int margins, int edges_x);
int layout_resolve_height(const Style *style, int edges_y);
int layout_node_visible(Bundle *b, int index);
int layout_out_of_flow(const Style *style);
int layout_sticky(const Bundle *b, int container);
void layout_stick(Bundle *b, int container, int top, LayoutMark end);

/* Default colors. Text without a color is black on white, or white on dark gray
 * where the page declares a dark color-scheme. */
unsigned long layout_page_text(const Style *style);
unsigned long layout_page_background(const Style *style);
/* The color behind TEXT in a field and its list. Without a background of its own,
 * or with one that the platform's text color can't be read on, it suits the text. */
unsigned long layout_field_background(const Style *style, unsigned long text);
unsigned long layout_list_background(unsigned long text);
/* The face that the platform draws for a control in STATE. */
AppAppearance layout_appearance(const Style *style, unsigned kind, unsigned state);
/* The platform draws the control and chooses its text color. */
int layout_themed(const Style *style);

/* Scene construction and placement. */
void layout_paint(Bundle *b, int kind, int index);
void layout_add_text(Bundle *b, int x, int y, float size, int font, int weight,
                     int italic, unsigned long color, const char *s);
int layout_add_rect(Bundle *b, int x, int y, int w, int h, unsigned long color,
                    int radius, int border, unsigned long border_color);
void layout_add_button(Bundle *b, int x, int y, int w, int h, unsigned long color,
                       const char *label, int event, int arg, unsigned char kind,
                       float size, int font, int weight, int italic, int radius,
                       int border, unsigned long border_color);
void layout_register_gestures(Bundle *b, Node *n);
LayoutMark layout_scene_mark(const Bundle *b);
void layout_scene_restore(Bundle *, LayoutMark);
void layout_scene_shift(Bundle *b, LayoutMark from, LayoutMark to, int dx, int dy);
void layout_scene_scroll(Bundle *b, LayoutContents content, int dx, int dy,
                         const AppClip *port);
void layout_shift_nodes(Bundle *b, int index, int dx, int dy);
AppClip layout_content_clip(const Bundle *, int index);
void layout_clip_contents(Bundle *b, int index, int first_paint);
void layout_clear_clips(Bundle *b, int index);
/* Paint-time transform and basic-shape clip application. */
void ui_layout_clip_path(Bundle *b, int index, int first_paint, int end_paint,
                         LayoutMark all_from);
int ui_layout_transform_reserve(const Bundle *b, int index);
void ui_layout_transform(Bundle *b, int index, int reserved, LayoutMark from);
/* The inset of a side in pixels, or INT_MIN for auto. */
int layout_inset(const Style *style, int side, int extent);
void ui_layout_moved(const Bundle *b, int index, int *dx, int *dy);
/* The matrix element INDEX would have with this transform, in scene coordinates. */
void ui_layout_transform_at(const Bundle *b, int index, const float transform[6],
                            const float percent[4], float out[6]);
/* Gives the finished transform group of element INDEX the matrix and opacity of
 * its current style. Fails when the scene needs a new layout for them. */
int ui_layout_repaint_group(Bundle *b, int index, int was_faded);
/* The PaintTransformEnd closing the transform group opened at OPEN. */
int layout_group_end(const Bundle *b, int open);
void ui_shape_propagate(Bundle *b, int index, const AppShape *shape);
void layout_scroll_contents(Bundle *, int index, LayoutContents);
int layout_scroll_reveal(Bundle *, int index);
int layout_scroll_reveal_box(Bundle *, int index, AppClip box);
void layout_compose_scene(Bundle *parent, Bundle *child, int x, int y);

/* Text formatting and wrapping. */
/* The node's text as it is drawn; the caller owns it. */
char *layout_styled_text(const Node *, const Style *);
void layout_append_line(Bundle *b, int x, int y, float size, int font, int weight,
                        int italic, unsigned long color, const char *line, int length);
/* Paints a line of a text without boxes. X is where its words begin on the left. */
void layout_paint_row(Bundle *, TextLayout *, size_t row, int x, int y,
                      unsigned long color);
/* Paints a text in a single line, INSET from the side of ROOM where it starts, and
 * clips it to ROOM unless that is empty. */
void layout_label(Bundle *, const Style *, const char *text, TextFont, AppClip room,
                  int inset, int y, unsigned long color);
/* What a node writes with, by its own style and those around it. */
TextFont layout_node_font(const Bundle *, const Node *);
int layout_text_width(const Node *, const Style *, TextFont);
int layout_breaks_line(Bundle *, int);
int layout_lines_width(Bundle *, const Node *, int, TextFont, int);
int layout_flow(Bundle *, Node *, size_t, int, LayoutBox *);
/* Whether a node is a br in the text of its parent. It has no box then. */
int layout_line_break(const Node *);
int layout_text_parted(const Node *, const Style *);
char *layout_text_piece(const Bundle *, const Node *, int, size_t *);
/* The narrowest width the text needs with its style's line breaks. */
int layout_text_minimum(const Node *, const Style *, TextFont);
/* Where the style lets lines end. */
TextBreakMode layout_break_mode(const Style *, const char *text);

/* A stretch of the text between FROM and TO in the lines of element OWNER that begin
 * at byte PART of its own text. OBJECT is the element in place of it, or -1. WHOLE is
 * the element with user-select: all around it, or -1. */
typedef struct {
  int owner, object, whole, select;
  size_t part, from, to;
  const char *text;
} LayoutTextRun;

void layout_text_runs(Bundle *b, int index, size_t start, size_t end,
                      void (*take)(void *, const LayoutTextRun *), void *context);

/* A line of an element's text as it stands on the screen, from the corner of the
 * element. ASCENT and DESCENT are those of its largest font, which has SIZE. */
typedef struct {
  int x, y, width, height, ascent, descent;
  float size;
  const char *text;
  size_t length;
} LayoutTextLine;

/* All lines of a node that is laid out, also those that it does not show. */
void layout_text_lines(Bundle *, int index,
                       void (*take)(void *, const LayoutTextLine *), void *context);
/* The room that VALUE takes in the field at INDEX, with the padding of the field. */
void layout_field_contents(Bundle *, int index, const char *value, int *width,
                           int *height);

/* Where text in one font stands in a line of its own, counted from the line's top. */
typedef struct {
  int height;         /* Of the line. */
  int above, letters; /* The top and height of the font's own box, for backgrounds. */
  int top;            /* Where the text is drawn. */
  int base;           /* The baseline, or -1 where texts stand in the middle instead. */
} LayoutLine;

/* A line of HEIGHT, or below 0 one of `line-height: normal`. A page makes it from the
 * font's own measures as browsers do, a window adds a pixel above and below. */
LayoutLine layout_line(TextFont font, int height);
int layout_line_height(const Style *style, float size, int font, int weight,
                       int italic);
/* The same between two lines of a field, which a window sets without those pixels. */
int layout_field_line(const Style *style, TextFont font);
int layout_node_text(Bundle *b, Node *node, int width, const LayoutBox *box);
int layout_list_marked(const Bundle *b, int index);
int layout_list_marker(Bundle *b, int index, int width, const LayoutBox *box);
int layout_side(const Bundle *b, int index, int down, int room, int align, int turned);
long long layout_list_ordinal(const Bundle *b, int index);

/* Width with margins that an element's contents ask for. */
enum {
  SIZE_IN_BUTTON = 1, /* Inside a button that has no width yet. */
  SIZE_MINIMUM = 2    /* The narrowest width instead of the one without line breaks. */
};

int layout_preferred_width(Bundle *b, int index, int available, float size, int font,
                           int weight, int italic, int sizing);
/* The preferred width, cut to AVAILABLE as far as the contents allow. */
int layout_fitted_width(Bundle *b, int index, int available, float size, int font,
                        int weight, int italic);
int layout_node_text_range(Bundle *b, Node *node, size_t start, size_t end, int width,
                           const LayoutBox *box);

/* Recursive flow and leaf controls. */
int layout_node(Bundle *b, int index, int x, int y, int available, unsigned long color,
                float size, int font, int weight, int italic);
int layout_content_width(Bundle *, const Node *, int, float, int, int, int, int);
int layout_flex_row(Bundle *b, Node *n, Style *style, int x, int y, int width,
                    int content_width, int content_y, unsigned long color, float size,
                    int font, int weight, int italic, int fixed_height);
int layout_flex_column(Bundle *b, Node *n, Style *style, int x, int y, int width,
                       int content_width, int content_y, unsigned long color,
                       float size, int font, int weight, int italic, int fixed_height);
int layout_grid(Bundle *, Node *, Style *, int, int, int, int, int, unsigned long,
                float, int, int, int, int);
/* For Bundle.baseline_wanted: BOX at Y has the first baseline of its child ITEM, which
 * FROM to TO paint. The paints of all its children begin at START. */
void layout_set_baseline(Bundle *b, Node *box, int y, int item, LayoutMark from,
                         LayoutMark to, LayoutMark start);
void flex_order_items(Bundle *b, int *kids, int count);
/* Adds REMAINING to the sizes by weight. An item that reaches its minimum or maximum
 * stays there and the others share the rest. */
void flex_share(int count, int remaining, const double *factors, const double *weights,
                const int *minimum, const int *maximum, int *sizes);
/* An item that scrolls or names a minimum itself has no automatic one. */
int layout_ratio_width(const Style *, int padding);
int layout_automatic_minimum(const Style *, int minimum_flag);

/* List boxes and text areas reserve space for a vertical scrollbar. */
enum { CONTROL_GUTTER = 15, LIST_LABEL_INSET = 2 };

/* Zeroed working memory for COUNT items; free() it. */
void *layout_items(int count, size_t size);
int layout_input(Bundle *b, int index, const LayoutBox *box);
/* Intrinsic field width from columns or content, including the caret. */
int layout_field_width(Bundle *b, const Node *node, TextFont font);
/* How far below the top of its box the text of a field begins, if SPARE is left. */
int layout_field_offset(const Style *style, int multiline, int spare);
int layout_button(Bundle *b, int index, const LayoutBox *box);
int layout_image(Bundle *b, int index, const LayoutBox *box);
void layout_image_size(Bundle *, int index, int width, int height, int available,
                       int edges_x, int edges_y, int *image_width, int *image_height);

#endif
