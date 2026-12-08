#include "internal.h"
#include <math.h>
#include <stdlib.h>

static int preferred_width(Bundle *b, int idx, int available, int size,
                           int font, int weight, int italic) {
    Node *n = &b->node[idx];
    Style *st = &b->style[n->style_id];
    int dm, dp, ds;
    layout_elem_defaults(n->tag, &dm, &dp, &ds);
    int margins = (st->flags & STYLE_MARGIN)
        ? st->margin[1] + st->margin[3] : dm * 2;
    int padding = (st->flags & STYLE_PADDING)
        ? st->padding[1] + st->padding[3] : dp * 2;
    if ((st->flags & STYLE_WIDTH) && st->width_mode != STYLE_AUTO)
        return layout_resolve_width(st, available, 0) + margins;
    if ((st->flags & STYLE_GROW) && st->grow) return margins + padding;
    size = (st->flags & STYLE_SIZE) ? st->size : (ds ? ds : size);
    font = (st->flags & STYLE_FONT) ? st->font : font;
    weight = (st->flags & STYLE_WEIGHT) ? st->weight : weight;
    italic = (st->flags & STYLE_ITALIC) ? st->italic : italic;
    int kind = layout_node_kind(b,n);
    if (kind == ELEM_INPUT) return layout_limit_width(st,140,available)+margins;
    if (kind == ELEM_IMG) return layout_limit_width(st,n->child ? n->child->scene.w : 100,available)+margins;
    char *text = layout_format_node(b, n);
    int width = text_font_width((TextFont){font,size,weight,italic,st->letter_spacing}, text);
    free(text);
    int row = (st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX
        && st->direction != FLEX_COLUMN;
    int children = 0, count = 0;
    for (int i = 0; i < n->nkids; i++) {
        int child = n->kids[i];
        if (!layout_node_visible(b, child) || layout_node_kind(b,&b->node[child]) == ELEM_INLINE)
            continue;
        int w = preferred_width(b, child, available, size, font, weight, italic);
        if (row) children += w;
        else if (w > children) children = w;
        count++;
    }
    if (row && count > 1 && (st->flags & STYLE_GAP)) children += st->gap * (count - 1);
    if (children > width) width = children;
    return layout_limit_width(st,width+padding,available)+margins;
}

int layout_flex_row(Bundle *b, Node *n, Style *st, int bx, int by,
                    int bw, int cw, int cy, unsigned long color, int size,
                    int font, int weight, int italic, int fixed_h) {
    int kids[BUNDLE_MAX_KIDS];
    int nk = 0;
    int gap = (st->flags & STYLE_GAP) ? st->gap : 0;
    int widths[BUNDLE_MAX_KIDS];
    int heights[BUNDLE_MAX_KIDS];
    LayoutMark marks[BUNDLE_MAX_KIDS];
    LayoutMark ends[BUNDLE_MAX_KIDS];
    int fixed_sum = 0;
    double weight_sum = 0;
    int remaining;
    int xcur = 0;
    int maxh = 0;
    int total = 0;
    int extra;
    int justify = (st->flags & STYLE_JUSTIFY) ? st->justify : JUSTIFY_START;
    int align = (st->flags & STYLE_ALIGN) ? st->align : ALIGN_START;

    for (int i = 0; i < n->nkids; i++)
        if (layout_node_visible(b, n->kids[i])) kids[nk++] = n->kids[i];

    if (nk == 0) {
        n->x = bx;
        n->y = by;
        n->w = bw;
        n->h = fixed_h ? fixed_h : st->padding[0] + st->padding[2];
        return by + n->h;
    }

    for (int i = 0; i < nk; i++) {
        Style *cs = &b->style[b->node[kids[i]].style_id];
        widths[i] = preferred_width(b, kids[i], cw, size, font, weight, italic);
        fixed_sum += widths[i];
        if (cs->flags & STYLE_GROW) weight_sum += cs->grow;
    }
    remaining = cw - gap * (nk - 1) - fixed_sum;
    double shrink_sum=0;
    for(int i=0;i<nk;i++) {
        Style *cs=&b->style[b->node[kids[i]].style_id];
        shrink_sum+=widths[i]*((cs->flags&STYLE_SHRINK)?cs->shrink:1);
    }
    double distributed=0;int previous=0;
    for(int i=0;i<nk;i++) {
        Style *cs=&b->style[b->node[kids[i]].style_id];
        double share=0;
        if(remaining>0 && weight_sum && (cs->flags&STYLE_GROW)) share=remaining*cs->grow/weight_sum;
        else if(remaining<0 && shrink_sum) share=remaining*widths[i]*((cs->flags&STYLE_SHRINK)?cs->shrink:1)/shrink_sum;
        distributed+=share;
        int cumulative=(int)round(distributed);
        widths[i]+=cumulative-previous;previous=cumulative;
        widths[i]=layout_limit_width(cs,widths[i],cw);
        if(widths[i]<0) widths[i]=0;
    }

    for (int i = 0; i < nk; i++) {
        int bottom;
        marks[i] = layout_scene_mark(b);
        if (i) xcur += gap;
        Style *cs = &b->style[b->node[kids[i]].style_id];
        Style saved = *cs;
        int dm, dp, ds;
        layout_elem_defaults(b->node[kids[i]].tag, &dm, &dp, &ds);
        int margins = (cs->flags & STYLE_MARGIN)
            ? cs->margin[1] + cs->margin[3] : dm * 2;
        cs->flags |= STYLE_WIDTH;
        cs->width_mode = STYLE_PX;
        cs->width = widths[i] > margins ? widths[i] - margins : 0;
        bottom = layout_node(b, kids[i], bx + st->padding[3] + xcur, cy,
                             widths[i], color, size, font, weight, italic);
        *cs = saved;
        heights[i] = bottom - cy;
        ends[i] = layout_scene_mark(b);
        if (heights[i] > maxh) maxh = heights[i];
        xcur += widths[i];
    }
    if (fixed_h > maxh + st->padding[0] + st->padding[2])
        maxh = fixed_h - st->padding[0] - st->padding[2];
    for (int i = 0; i < nk; i++) {
        int dy = 0;
        if (align == ALIGN_CENTER) dy = (maxh - heights[i]) / 2;
        else if (align == ALIGN_END) dy = maxh - heights[i];
        if (dy) {
            layout_scene_shift(b, marks[i], ends[i], 0, dy);
            layout_shift_nodes(b, kids[i], 0, dy);
        }
    }
    total = gap * (nk - 1);
    for (int i = 0; i < nk; i++) total += widths[i];
    extra = cw - total;
    if (extra < 0) extra = 0;
    if (justify != JUSTIFY_START && extra > 0) {
        int base = 0;
        int step = 0;
        if (justify == JUSTIFY_CENTER) base = extra / 2;
        else if (justify == JUSTIFY_END) base = extra;
        else if (justify == JUSTIFY_SPACE_BETWEEN && nk > 1) step = extra / (nk - 1);
        else if (justify == JUSTIFY_SPACE_AROUND) {
            step = extra / nk;
            base = step / 2;
        }
        for (int i = 0; i < nk; i++) {
            int dx = base + step * i;
            if (dx) {
                layout_scene_shift(b, marks[i], ends[i], dx, 0);
                layout_shift_nodes(b, kids[i], dx, 0);
            }
        }
    }

    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = fixed_h ? fixed_h : maxh + st->padding[0] + st->padding[2];
    return by + n->h;
}

int layout_flex_column(Bundle *b, Node *n, Style *st, int bx, int by,
                       int bw, int cw, int cy, unsigned long color, int size,
                       int font, int weight, int italic, int fixed_h) {
    int kids[BUNDLE_MAX_KIDS];
    int nk = 0;
    int gap = (st->flags & STYLE_GAP) ? st->gap : 0;
    int widths[BUNDLE_MAX_KIDS];
    LayoutMark marks[BUNDLE_MAX_KIDS];
    LayoutMark ends[BUNDLE_MAX_KIDS];
    int ycur = 0;
    int align = (st->flags & STYLE_ALIGN) ? st->align : ALIGN_START;
    int justify = (st->flags & STYLE_JUSTIFY) ? st->justify : JUSTIFY_START;

    for (int i = 0; i < n->nkids; i++)
        if (layout_node_visible(b, n->kids[i])) kids[nk++] = n->kids[i];

    for (int i = 0; i < nk; i++) {
        int bottom;
        marks[i] = layout_scene_mark(b);
        if (i) ycur += gap;
        bottom = layout_node(b, kids[i], bx + st->padding[3], cy + ycur,
                             cw, color, size, font, weight, italic);
        widths[i] = b->node[kids[i]].w;
        ends[i] = layout_scene_mark(b);
        ycur = bottom - cy;
    }
    for (int i = 0; i < nk; i++) {
        int dx = 0;
        int orig = b->node[kids[i]].x - (bx + st->padding[3]);
        if (align == ALIGN_CENTER) dx = (cw - widths[i]) / 2 - orig;
        else if (align == ALIGN_END) dx = cw - widths[i] - orig;
        if (dx) {
            layout_scene_shift(b, marks[i], ends[i], dx, 0);
            layout_shift_nodes(b, kids[i], dx, 0);
        }
    }
    if (fixed_h && justify != JUSTIFY_START) {
        int inner = fixed_h - st->padding[0] - st->padding[2];
        int extra = inner - ycur;
        if (extra > 0) {
            int base = 0;
            int step = 0;
            if (justify == JUSTIFY_CENTER) base = extra / 2;
            else if (justify == JUSTIFY_END) base = extra;
            else if (justify == JUSTIFY_SPACE_BETWEEN && nk > 1) step = extra / (nk - 1);
            else if (justify == JUSTIFY_SPACE_AROUND) {
                step = extra / nk;
                base = step / 2;
            }
            for (int i = 0; i < nk; i++) {
                int dy = base + step * i;
                if (dy) {
                    layout_scene_shift(b, marks[i], ends[i], 0, dy);
                    layout_shift_nodes(b, kids[i], 0, dy);
                }
            }
        }
    }

    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = fixed_h ? fixed_h : ycur + st->padding[0] + st->padding[2];
    return by + n->h;
}
