#ifndef ZIRAN_UI_LAYOUT_INTERNAL_H
#define ZIRAN_UI_LAYOUT_INTERNAL_H

#include "../../bundle_internal.h"
#include "../../platform.h"
#include "../../elements.h"
#include "../text_layout.h"

// Private shared metrics and scene offsets; bundle_layout_* remains the public API.
typedef struct {
    int text;
    int rect;
    int button;
    int image;
    int paint;
    int lines;
} LayoutMark;
typedef struct {LayoutMark from,to;} LayoutContents;

typedef struct {
    int x, y, width, available;
    int content_x, content_y;
    int padding[4], margin_bottom, height;
    int size, font, weight, italic, radius, border;
    unsigned long color, border_color;
} LayoutBox;

/* Box sizing and element defaults. */
int layout_node_kind(const Bundle *b, const Node *node);
void layout_elem_defaults(int tag, int *margin, int *padding, int *size);
int layout_limit_height(const Style *style, int height);
int layout_limit_width(const Style *style, int width, int available);
int layout_resolve_width(const Style *style, int available, int margins);
int layout_resolve_height(const Style *style);
int layout_node_visible(Bundle *b, int index);

/* Scene construction and placement. */
void layout_paint(Bundle *b, int kind, int index);
void layout_add_text(Bundle *b, int x, int y, int size, int font,
                     int weight, int italic, unsigned long color, const char *s);
int layout_add_rect(Bundle *b, int x, int y, int w, int h, unsigned long color,
                    int radius, int border, unsigned long border_color);
void layout_add_button(Bundle *b, int x, int y, int w, int h,
                       unsigned long color, const char *label, int event,
                       int arg, unsigned char kind, int iter,
                       int size, int font, int weight, int italic,
                       int radius, int border, unsigned long border_color);
void layout_register_gestures(Bundle *b, Node *n);
LayoutMark layout_scene_mark(const Bundle *b);
void layout_scene_restore(Bundle *,LayoutMark);
void layout_scene_shift(Bundle *b, LayoutMark from, LayoutMark to, int dx, int dy);
void layout_shift_nodes(Bundle *b, int index, int dx, int dy);
void layout_clip_contents(Bundle *b,int index,int first_paint);
void layout_clear_clips(Bundle *b,int index);
void layout_scroll_contents(Bundle *,int index,LayoutContents);
int layout_scroll_reveal(Bundle *,int index);
void layout_compose_scene(Bundle *parent, Bundle *child, int x, int y);

/* Text formatting and wrapping. */
/* The caller owns the formatted string. */
char *layout_format_node(Bundle *b, Node *n);
void layout_append_line(Bundle *b, int x, int y, int size, int font,
                        int weight, int italic, unsigned long color,
                        const char *line, int length);
int layout_line_height(const Style *style, int size, int font, int weight, int italic);
int layout_wrap_text(Bundle *b, int x, int y, int width, int size, int font,
                     int weight, int italic, unsigned long color,
                     const char *text, const Style *style);

/* Recursive flow and leaf controls. */
int layout_node(Bundle *b, int index, int x, int y, int available,
                unsigned long color, int size, int font, int weight, int italic);
int layout_flex_row(Bundle *b, Node *n, Style *style, int x, int y,
                    int width, int content_width, int content_y,
                    unsigned long color, int size, int font, int weight,
                    int italic, int fixed_height);
int layout_flex_column(Bundle *b, Node *n, Style *style, int x, int y,
                       int width, int content_width, int content_y,
                       unsigned long color, int size, int font, int weight,
                       int italic, int fixed_height);
int layout_input(Bundle *b, int index, const LayoutBox *box);
int layout_button(Bundle *b, int index, const LayoutBox *box);
int layout_image(Bundle *b, int index, const LayoutBox *box);

#endif
