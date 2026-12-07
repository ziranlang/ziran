#include "ui/select.h"
#include "ui/choice.h"
#include "ui/range.h"
#include "ui/labels.h"
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bundle_internal.h"
#include "accessibility.h"
#include "elements.h"
#include "platform.h"
#include "ui/text_layout.h"
#include "ui/svg.h"

static const unsigned char elem_kinds[] = {
#define X(n, k, m, p, s) k,
    ELEMENTS(X)
#undef X
};
static const char *const elem_names[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};

static const short elem_margins[] = {
#define X(n, k, m, p, s) m,
    ELEMENTS(X)
#undef X
};

static const short elem_paddings[] = {
#define X(n, k, m, p, s) p,
    ELEMENTS(X)
#undef X
};

static const short elem_sizes[] = {
#define X(n, k, m, p, s) s,
    ELEMENTS(X)
#undef X
};

typedef struct {
    int text;
    int rect;
    int button;
    int image;
} Mark;

static void paint(Bundle *b, int kind, int index) {
    if (b->scene.npaint >= MAX_PAINT) bundle_fatal("too many paint commands");
    b->scene.paint[b->scene.npaint++] = (AppPaint){kind, index};
}

static int elem_kind(int tag) {
    if (!bundle_tag_valid(tag)) bundle_fatal("invalid element tag %d", tag);
    return elem_kinds[tag - 1];
}

static int node_kind(const Bundle *b,const Node *node) {
    if(node->kind==NODE_TEXT) return ELEM_INLINE;
    int kind=elem_kind(node->tag);
    const Style *style=&b->style[node->style_id];
    if(kind==ELEM_INLINE && (style->flags&STYLE_DISPLAY) &&
       (style->display==STYLE_DISPLAY_BLOCK || style->display==STYLE_DISPLAY_FLEX)) return ELEM_BLOCK;
    return kind;
}

static void elem_defaults(int tag, int *margin, int *padding, int *size) {
    if (!bundle_tag_valid(tag)) bundle_fatal("invalid element tag %d", tag);
    *margin = elem_margins[tag - 1];
    *padding = elem_paddings[tag - 1];
    *size = elem_sizes[tag - 1];
}

static int resolve_slot(Bundle *b, Node *n, int si) {
    int slot;

    if (si >= n->nslots) return 0;
    slot = n->slots[si];
    if (n->slotflags[si] & 2) slot += b->iter < 0 ? 0 : b->iter;
    if ((n->slotflags[si] & 4) && n->slotcode_len[si])
        slot += bundle_eval(b, b->whenpool + n->slotcode_off[si],
                            n->slotcode_len[si]);
    if (slot < 0 || slot >= BUNDLE_MAX_STATE) return 0;
    return slot;
}

static void format_node(Bundle *b, Node *n, char *out, size_t cap) {
    const char *f = n->text ? n->text : "";
    int o = 0;
    int si = 0;

    while (*f && o < (int)cap - 1) {
        if (f[0] == '%' && (f[1] == 'd' || f[1] == 's') && si < n->nslots) {
            int slot = resolve_slot(b, n, si++);
            int w;
            if (f[1] == 's') {
                const char *s = b->state_text[slot] ? b->state_text[slot] : "";
                w = snprintf(out + o, cap - (size_t)o, "%s", s);
            } else {
                w = snprintf(out + o, cap - (size_t)o, "%d", b->state[slot]);
            }
            if (w < 0) w = 0;
            o += w;
            if (o > (int)cap - 1) o = (int)cap - 1;
            f += 2;
        } else if (f[0] == '%' && f[1] == '%') {
            out[o++] = '%';
            f += 2;
        } else {
            out[o++] = *f++;
        }
    }
    if (*f) bundle_fatal("formatted text too long");
    out[o] = 0;
}

static void add_text(Bundle *b, int x, int y, int size, int font,
                     int weight, int italic, unsigned long color,
                     const char *s) {
    AppText *t;

    if (b->scene.ntext >= MAX_TEXT) bundle_fatal("too many text lines");
    t = &b->scene.text[b->scene.ntext++];
    memset(t,0,sizeof *t);
    t->x = x;
    t->y = y;
    t->size = size;
    t->font = font;
    t->weight = (unsigned char)weight;
    t->italic = (unsigned char)italic;
    t->color = color;
    t->text = (char *)s;
    paint(b, PaintText, b->scene.ntext - 1);
}

static int add_rect(Bundle *b, int x, int y, int w, int h, unsigned long color,
                    int radius, int border, unsigned long border_color) {
    AppRect *r;

    if (b->scene.nrect >= MAX_RECT) bundle_fatal("too many rectangles");
    r = &b->scene.rect[b->scene.nrect++];
    memset(r,0,sizeof *r);
    r->x = x;
    r->y = y;
    r->w = w;
    r->h = h;
    r->color = color;
    r->radius = (unsigned char)radius;
    r->border = (unsigned char)border;
    r->border_color = border_color;
    paint(b, PaintRect, b->scene.nrect - 1);
    return b->scene.nrect - 1;
}

static void add_button(Bundle *b, int x, int y, int w, int h,
                       unsigned long color, const char *label, int event,
                       int arg, unsigned char kind, int iter,
                       int size, int font, int weight, int italic,
                       int radius, int border, unsigned long border_color) {
    AppButton *btn;

    if (b->scene.nbutton >= MAX_BUTTON) bundle_fatal("too many buttons");
    btn = &b->scene.button[b->scene.nbutton++];
    memset(btn,0,sizeof *btn);
    btn->owner = b;
    btn->x = x;
    btn->y = y;
    btn->w = w;
    btn->h = h;
    btn->size = size;
    btn->font = font;
    btn->weight = (unsigned char)weight;
    btn->italic = (unsigned char)italic;
    btn->color = color;
    btn->label = (char *)label;
    btn->event = event;
    btn->arg = arg;
    btn->radius = (unsigned char)radius;
    btn->border = (unsigned char)border;
    btn->border_color = border_color;
    btn->kind = kind;
    btn->iter = iter;
    btn->foreground = 0xffffff;
    if (kind == 0) paint(b, PaintButton, b->scene.nbutton - 1);
}

static void register_gestures(Bundle *b, Node *n) {
    if(label_target(b,(int)(n-b->node))>=0 && n->w>0 && n->h>0)
        add_button(b,n->x,n->y,n->w,n->h,0,NULL,0,(int)(n-b->node),7,0,0,0,0,0,0,0,0);
    if (n->drag_event != 0xFFFF && n->w > 0 && n->h > 0) {
        int arg = n->drag_arg < 0 ? (b->iter < 0 ? 0 : b->iter) : n->drag_arg;
        add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drag_event, arg, 1,
                   0, 13, 0, 0, 0, 0, 0, 0);
    }
    if (n->drop_event != 0xFFFF && n->w > 0 && n->h > 0) {
        int arg = n->drop_arg < 0 ? (b->iter < 0 ? 0 : b->iter) : n->drop_arg;
        add_button(b, n->x, n->y, n->w, n->h, 0, NULL, n->drop_event, arg, 2,
                   0, 13, 0, 0, 0, 0, 0, 0);
    }
}

static void append_line(Bundle *b, int x, int y, int size, int font,
                        int weight, int italic, unsigned long color,
                        const char *line, int len) {
    char *buf;

    if (b->nlines >= MAX_TEXT) bundle_fatal("too many wrapped lines");
    if (len < 0) bundle_fatal("invalid line length");
    buf = malloc((size_t)len+1);
    if (!buf) bundle_fatal("cannot allocate text line");
    b->linepool[b->nlines++] = buf;
    memcpy(buf, line, (size_t)len);
    buf[len] = 0;
    add_text(b, x, y, size, font, weight, italic, color, buf);
}

/* Child bundles carry their own font-stack tables; translate their scene
 * font indices into the parent's scene table, appending missing stacks. */
static int remap_child_font(Bundle *parent, Bundle *child, int font) {
    App *dst = &parent->scene;
    int i, j;

    if (font <= 0 || font >= child->nfontstacks) return 0;
    for (i = 1; i < dst->nfontstacks; i++) {
        if (dst->fontstack_len[i] != child->fontstack_len[font]) continue;
        for (j = 0; j < child->fontstack_len[font]; j++)
            if (strcmp(dst->fontstacks[i][j], child->fontstacks[font][j]))
                break;
        if (j == child->fontstack_len[font]) return i;
    }
    if (dst->nfontstacks >= 64) return 0;
    i = dst->nfontstacks++;
    dst->fontstack_len[i] = child->fontstack_len[font];
    for (j = 0; j < child->fontstack_len[font]; j++)
        memcpy(dst->fontstacks[i][j], child->fontstacks[font][j], 64);
    return i;
}

static void compose_scene(Bundle *parent, Bundle *child, int ox, int oy) {
    App *dst = &parent->scene;
    const App *src = &child->scene;
    int bases[] = {dst->nrect, dst->ntext, dst->nbutton, dst->nimage};
    for (int i = 0; i < src->npaint; i++)
        paint(parent, src->paint[i].kind, src->paint[i].index + bases[src->paint[i].kind]);

    for (int i = 0; i < src->nimage; i++) {
        if (dst->nimage >= MAX_IMAGE) bundle_fatal("too many images");
        AppImage *image = &dst->image[dst->nimage++];
        *image = src->image[i];
        image->x += ox;
        image->y += oy;
    }

    for (int i = 0; i < src->nrect; i++) {
        AppRect *r;
        if (dst->nrect >= MAX_RECT) bundle_fatal("too many rects");
        r = &dst->rect[dst->nrect++];
        *r = src->rect[i];
        r->x += ox;
        r->y += oy;
    }
    for (int i = 0; i < src->ntext; i++) {
        AppText *t;
        if (dst->ntext >= MAX_TEXT) bundle_fatal("too many text entries");
        t = &dst->text[dst->ntext++];
        *t = src->text[i];
        t->font = remap_child_font(parent, child, t->font);
        t->x += ox;
        t->y += oy;
        if (t->clip_w) { t->clip_x += ox; t->clip_y += oy; }
    }
    for (int i = 0; i < src->nbutton; i++) {
        AppButton *btn;
        if (dst->nbutton >= MAX_BUTTON) bundle_fatal("too many buttons");
        btn = &dst->button[dst->nbutton++];
        *btn = src->button[i];
        btn->font = remap_child_font(parent, child, btn->font);
        btn->x += ox;
        btn->y += oy;
        if (!btn->owner) btn->owner = child;
    }
}

static int line_height(const Style *s,int size,int font,int weight,int italic) {
    if((s->flags&STYLE_LINE_HEIGHT) && s->line_height>=0)
        return (int)lroundf(s->line_height*(s->line_height_relative?size:1));
    return platform_text_height(font,size,weight,italic)+2;
}
static int limit_height(const Style *s,int height) {
    if((s->flags&STYLE_MAX_HEIGHT) && height>s->max_height) height=s->max_height;
    if((s->flags&STYLE_MIN_HEIGHT) && height<s->min_height) height=s->min_height;
    return height;
}
static int wrap_text(Bundle *b, int x, int y, int width, int size, int font,
                     int weight, int italic, unsigned long color,
                     const char *para,const Style *style) {
    TextFont f={font,size,weight,italic,style->letter_spacing};
    TextLayout layout;text_layout_init(&layout,para,width,1,f);
    int height=line_height(style,size,font,weight,italic);
    int inset=(height-platform_text_height(font,size,weight,italic))/2;
    for(size_t i=0;i<layout.count;i++) {
        TextLine line=layout.lines[i];int dx=0;
        if(style->text_align) {
            int spare=width-text_layout_width(&layout,line.start,line.end);
            dx=style->text_align==1?spare/2:spare;
        }
        append_line(b,x+dx,y+inset,size,font,weight,italic,color,para+line.start,(int)(line.end-line.start));
        b->scene.text[b->scene.ntext-1].letter_spacing=f.spacing;
        y+=height;
    }
    text_layout_dispose(&layout);return y;
}

static Mark scene_mark(const Bundle *b) {
    Mark m;
    m.text = b->scene.ntext;
    m.rect = b->scene.nrect;
    m.button = b->scene.nbutton;
    m.image = b->scene.nimage;
    return m;
}

static void scene_shift(Bundle *b, Mark from, Mark to, int dx, int dy) {
    for (int i = from.text; i < to.text; i++) {
        b->scene.text[i].x += dx;
        b->scene.text[i].y += dy;
        if (b->scene.text[i].clip_w) {
            b->scene.text[i].clip_x += dx;
            b->scene.text[i].clip_y += dy;
        }
    }
    for (int i = from.rect; i < to.rect; i++) {
        b->scene.rect[i].x += dx;
        b->scene.rect[i].y += dy;
    }
    for (int i = from.button; i < to.button; i++) {
        b->scene.button[i].x += dx;
        b->scene.button[i].y += dy;
    }
    for (int i = from.image; i < to.image; i++) {
        b->scene.image[i].x += dx;
        b->scene.image[i].y += dy;
    }
}

static void shift_nodes(Bundle *b, int index, int dx, int dy) {
    Node *n = &b->node[index];
    n->x += dx;
    n->y += dy;
    for (int i = 0; i < n->nkids; i++) shift_nodes(b, n->kids[i], dx, dy);
}

static int limit_width(const Style *st,int width,int available) {
    if(st->flags&STYLE_MAX_WIDTH) {
        int maximum=st->max_width_mode==STYLE_PERCENT ? available*st->max_width/100 : st->max_width;
        if(width>maximum) width=maximum;
    }
    if(st->flags&STYLE_MIN_WIDTH) {
        int minimum=st->min_width_mode==STYLE_PERCENT ? available*st->min_width/100 : st->min_width;
        if(width<minimum) width=minimum;
    }
    return width;
}
static int resolve_width(const Style *st,int avail,int margins) {
    int width=avail-margins;
    if((st->flags&STYLE_WIDTH) && st->width_mode==STYLE_PX) width=st->width;
    else if((st->flags&STYLE_WIDTH) && st->width_mode==STYLE_PERCENT) width=avail*st->width/100;
    return limit_width(st,width,avail);
}

static int resolve_height(const Style *st) {
    if (!(st->flags & STYLE_HEIGHT)) return 0;
    if (st->height_mode == STYLE_PERCENT) return 0;
    if (st->height_mode == STYLE_PX) return st->height;
    return 0;
}

static int layout_node(Bundle *b, int idx, int x, int y, int avail,
                       unsigned long inh_color, int inh_size, int inh_font,
                       int inh_weight, int inh_italic);

static int node_visible(Bundle *b, int idx) {
    Node *n = &b->node[idx];
    Style *st = &b->style[n->style_id];

    if ((n->dialog_open || n->popover_open) && b->overlay_root != idx+1) return 0;

    if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE)
        return 0;
    return !(n->when_len &&
             !bundle_eval(b, b->whenpool + n->when_off, n->when_len));
}

/* Preferred outer width for a flex item. Text and controls retain their
 * natural size; only explicit flex-grow items consume spare row space. */
static int preferred_width(Bundle *b, int idx, int available, int size,
                           int font, int weight, int italic) {
    Node *n = &b->node[idx];
    Style *st = &b->style[n->style_id];
    int dm, dp, ds;
    elem_defaults(n->tag, &dm, &dp, &ds);
    int margins = (st->flags & STYLE_MARGIN)
        ? st->margin[1] + st->margin[3] : dm * 2;
    int padding = (st->flags & STYLE_PADDING)
        ? st->padding[1] + st->padding[3] : dp * 2;
    if ((st->flags & STYLE_WIDTH) && st->width_mode != STYLE_AUTO)
        return resolve_width(st, available, 0) + margins;
    if ((st->flags & STYLE_GROW) && st->grow) return margins + padding;
    size = (st->flags & STYLE_SIZE) ? st->size : (ds ? ds : size);
    font = (st->flags & STYLE_FONT) ? st->font : font;
    weight = (st->flags & STYLE_WEIGHT) ? st->weight : weight;
    italic = (st->flags & STYLE_ITALIC) ? st->italic : italic;
    int kind = node_kind(b,n);
    if (kind == ELEM_INPUT) return limit_width(st,140,available)+margins;
    if (kind == ELEM_IMG) return limit_width(st,n->child ? n->child->scene.w : 100,available)+margins;
    char text[1024];
    format_node(b, n, text, sizeof text);
    int width = text_font_width((TextFont){font,size,weight,italic,st->letter_spacing}, text);
    int row = (st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX
        && st->direction != FLEX_COLUMN;
    int children = 0, count = 0;
    for (int i = 0; i < n->nkids; i++) {
        int child = n->kids[i];
        if (!node_visible(b, child) || node_kind(b,&b->node[child]) == ELEM_INLINE)
            continue;
        int w = preferred_width(b, child, available, size, font, weight, italic);
        if (row) children += w;
        else if (w > children) children = w;
        count++;
    }
    if (row && count > 1 && (st->flags & STYLE_GAP)) children += st->gap * (count - 1);
    if (children > width) width = children;
    return limit_width(st,width+padding,available)+margins;
}

static int flex_row(Bundle *b, Node *n, Style *st, int bx, int by,
                    int bw, int cw, int cy, unsigned long color, int size,
                    int font, int weight, int italic, int fixed_h) {
    int kids[BUNDLE_MAX_KIDS];
    int nk = 0;
    int gap = (st->flags & STYLE_GAP) ? st->gap : 0;
    int widths[BUNDLE_MAX_KIDS];
    int heights[BUNDLE_MAX_KIDS];
    Mark marks[BUNDLE_MAX_KIDS];
    Mark ends[BUNDLE_MAX_KIDS];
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
        if (node_visible(b, n->kids[i])) kids[nk++] = n->kids[i];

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
        widths[i]=limit_width(cs,widths[i],cw);
        if(widths[i]<0) widths[i]=0;
    }

    for (int i = 0; i < nk; i++) {
        int bottom;
        marks[i] = scene_mark(b);
        if (i) xcur += gap;
        Style *cs = &b->style[b->node[kids[i]].style_id];
        Style saved = *cs;
        int dm, dp, ds;
        elem_defaults(b->node[kids[i]].tag, &dm, &dp, &ds);
        int margins = (cs->flags & STYLE_MARGIN)
            ? cs->margin[1] + cs->margin[3] : dm * 2;
        cs->flags |= STYLE_WIDTH;
        cs->width_mode = STYLE_PX;
        cs->width = widths[i] > margins ? widths[i] - margins : 0;
        bottom = layout_node(b, kids[i], bx + st->padding[3] + xcur, cy,
                             widths[i], color, size, font, weight, italic);
        *cs = saved;
        heights[i] = bottom - cy;
        ends[i] = scene_mark(b);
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
            scene_shift(b, marks[i], ends[i], 0, dy);
            shift_nodes(b, kids[i], 0, dy);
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
                scene_shift(b, marks[i], ends[i], dx, 0);
                shift_nodes(b, kids[i], dx, 0);
            }
        }
    }

    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = fixed_h ? fixed_h : maxh + st->padding[0] + st->padding[2];
    return by + n->h;
}

static int flex_column(Bundle *b, Node *n, Style *st, int bx, int by,
                       int bw, int cw, int cy, unsigned long color, int size,
                       int font, int weight, int italic, int fixed_h) {
    int kids[BUNDLE_MAX_KIDS];
    int nk = 0;
    int gap = (st->flags & STYLE_GAP) ? st->gap : 0;
    int widths[BUNDLE_MAX_KIDS];
    Mark marks[BUNDLE_MAX_KIDS];
    Mark ends[BUNDLE_MAX_KIDS];
    int ycur = 0;
    int align = (st->flags & STYLE_ALIGN) ? st->align : ALIGN_START;
    int justify = (st->flags & STYLE_JUSTIFY) ? st->justify : JUSTIFY_START;

    for (int i = 0; i < n->nkids; i++)
        if (node_visible(b, n->kids[i])) kids[nk++] = n->kids[i];

    for (int i = 0; i < nk; i++) {
        int bottom;
        marks[i] = scene_mark(b);
        if (i) ycur += gap;
        bottom = layout_node(b, kids[i], bx + st->padding[3], cy + ycur,
                             cw, color, size, font, weight, italic);
        widths[i] = b->node[kids[i]].w;
        ends[i] = scene_mark(b);
        ycur = bottom - cy;
    }
    for (int i = 0; i < nk; i++) {
        int dx = 0;
        int orig = b->node[kids[i]].x - (bx + st->padding[3]);
        if (align == ALIGN_CENTER) dx = (cw - widths[i]) / 2 - orig;
        else if (align == ALIGN_END) dx = cw - widths[i] - orig;
        if (dx) {
            scene_shift(b, marks[i], ends[i], dx, 0);
            shift_nodes(b, kids[i], dx, 0);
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
                    scene_shift(b, marks[i], ends[i], 0, dy);
                    shift_nodes(b, kids[i], 0, dy);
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

static int layout_node(Bundle *b, int idx, int x, int y, int avail,
                       unsigned long inh_color, int inh_size, int inh_font,
                       int inh_weight, int inh_italic) {
    Node *n = &b->node[idx];
    Style *st = &b->style[n->style_id];
    int dm, dp, ds;
    int mt, mr, mb, ml;
    int pt, pr, pb, pl;
    int size, kind, fixed_h;
    int font, weight, italic;
    unsigned long color;
    int bx, by, bw, cx, cy, cw;
    int bgrect = -1;
    if ((n->dialog_open || n->popover_open) && b->overlay_root != idx+1) return y;
    int radius = (st->flags & STYLE_RADIUS) ? st->radius : 0;
    int border = (st->flags & STYLE_BORDER) ? st->border : 0;
    unsigned long border_color = (st->flags & STYLE_BORDER_COLOR) ? st->border_color : 0;

    if (n->when_len &&
        !bundle_eval(b, b->whenpool + n->when_off, n->when_len))
        return y;

    /* Inline markup and semantic text are already represented by the parent's
     * flattened text; keep them out of the paint scene while retaining the
     * bundle's accessibility order. */
    if (n->kind == NODE_TEXT || node_kind(b,n) == ELEM_INLINE) return y;

    elem_defaults(n->tag, &dm, &dp, &ds);
    if (st->flags & STYLE_MARGIN) {
        mt = st->margin[0];
        mr = st->margin[1];
        mb = st->margin[2];
        ml = st->margin[3];
    } else {
        mt = mr = mb = ml = dm;
    }
    if (st->flags & STYLE_PADDING) {
        pt = st->padding[0];
        pr = st->padding[1];
        pb = st->padding[2];
        pl = st->padding[3];
    } else {
        pt = pr = pb = pl = dp;
    }
    if (pt < 0) pt = 0;
    if (pr < 0) pr = 0;
    if (pb < 0) pb = 0;
    if (pl < 0) pl = 0;
    if (mt < 0) mt = 0;
    if (mr < 0) mr = 0;
    if (mb < 0) mb = 0;
    if (ml < 0) ml = 0;
    size = (st->flags & STYLE_SIZE) ? st->size : (ds ? ds : inh_size);
    color = (st->flags & STYLE_COLOR) ? st->color : inh_color;
    font = (st->flags & STYLE_FONT) ? st->font : inh_font;
    weight = (st->flags & STYLE_WEIGHT) ? st->weight : inh_weight;
    italic = (st->flags & STYLE_ITALIC) ? st->italic : inh_italic;
    kind = node_kind(b,n);

    fixed_h = resolve_height(st);

    if (kind == ELEM_NONE ||
        ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_NONE))
        return y;
    if (n->when_len &&
        !bundle_eval(b, b->whenpool + n->when_off, n->when_len))
        return y;
    bx = x + ml;
    by = y + mt;
    bw = resolve_width(st, avail, ml + mr);
    if (bw < 0) bw = 0;
    cx = bx + pl;
    cy = by + pt;
    cw = bw - pl - pr;
    if (cw < 0) cw = 0;

    if (kind == ELEM_EACH) {
        int count = 0, outer = b->iter, cy2 = cy;
        for (int i = 0; i < n->nsem; i++)
            if (n->sem[i].key == SEM_EACH_COUNT && n->sem[i].type == SEM_CODE)
                count = bundle_eval(b, b->whenpool + n->sem[i].code_off,
                                    n->sem[i].code_len);
        if (count < 0) count = 0;
        for (int i = 0; i < count; i++) {
            b->iter = i;
            for (int k = 0; k < n->nkids; k++)
                if (node_visible(b, n->kids[k]))
                    cy2 = layout_node(b, n->kids[k], cx, cy2, cw, color, size,
                                      font, weight, italic);
        }
        b->iter = outer;
        n->x = bx;
        n->y = by;
        n->w = bw;
        n->h = fixed_h ? fixed_h : (cy2 - by + pb);
        if (n->h < 0) n->h = 0;
        return by + n->h + mb;
    }

    if (kind == ELEM_BR) {
        n->x = bx;
        n->y = by;
        n->w = bw;
        n->h = platform_text_height(font, size, weight, italic) + 2;
        return by + n->h + mb;
    }
    if (kind == ELEM_HR) {
        add_rect(b, bx, by, bw, 1, 0x555555, 0, 0, 0);
        n->x = bx;
        n->y = by;
        n->w = bw;
        n->h = 1;
        return by + 1 + mb;
    }
    if (kind == ELEM_SVG) {
        n->x=bx;n->y=by;n->w=bw;n->h=fixed_h?fixed_h:150;
        svg_layout(b,idx,bx,by,n->w,n->h,color);
        return by+n->h+mb;
    }
    if (kind == ELEM_SHAPE) bundle_fatal("SVG shape outside svg");
    if (kind == ELEM_IMG && n->child) {
        Bundle *child = n->child;
        int iw = (st->flags & STYLE_WIDTH) ? bw : child->scene.w;
        int ih = fixed_h ? fixed_h : child->scene.h;

        bundle_layout_all(child);
        compose_scene(b, child, bx, by);
        n->x = bx;
        n->y = by;
        n->w = iw;
        n->h = ih;
        register_gestures(b, n);
        return by + ih + mb;
    }
    if (kind == ELEM_IMG) {
        int iw = limit_width(st,(st->flags & STYLE_WIDTH) ? bw : 100,avail);
        int ih = fixed_h ? fixed_h : 60;
        if (n->image.bytes) {
            if (b->scene.nimage >= MAX_IMAGE) bundle_fatal("too many images");
            AppImage *image = &b->scene.image[b->scene.nimage++];
            *image = n->image;
            image->x = bx; image->y = by; image->w = iw; image->h = ih;
            image->radius = radius;
            paint(b, PaintImage, b->scene.nimage - 1);
        } else {
            add_rect(b, bx, by, iw, ih, (st->flags & STYLE_BG) ? st->bg : 0x444444,
                     radius, border, border_color);
        }
        n->x = bx;
        n->y = by;
        n->w = iw;
        n->h = ih;
        register_gestures(b, n);
        return by + ih + mb;
    }
    if (kind == ELEM_INPUT) {
        if(range_kind(n)) {
            int iw=limit_width(st,(st->flags&STYLE_WIDTH)?bw:140,avail);
            int ih=limit_height(st,fixed_h?fixed_h:32);
            range_paint(b,n,bx,by,iw,ih,color);
            register_gestures(b,n);
            return by+ih+mb;
        }
        int choice=choice_kind(n);
        if(choice) {
            int iw=limit_width(st,(st->flags&STYLE_WIDTH)?bw:20,avail);
            int ih=limit_height(st,fixed_h?fixed_h:20);
            int checked=select_flag(n,SEM_CHECKED),mixed=choice==1 && n->indeterminate;
            unsigned long accent=(st->flags&STYLE_ACCENT)?st->accent:color;
            int corner=choice==2?(iw<ih?iw:ih)/2:radius;
            add_rect(b,bx,by,iw,ih,(st->flags&STYLE_BG)?st->bg:STYLE_TRANSPARENT,corner,
                border?border:2,(checked||mixed)?accent:border_color);
            if(checked && choice==2) {
                int inset=(iw<ih?iw:ih)/4;
                add_rect(b,bx+inset,by+inset,iw-2*inset,ih-2*inset,accent,corner,0,0);
            } else if(checked || mixed) {
                add_rect(b,bx,by,iw,ih,accent,corner,0,0);
                unsigned long mark=color;
                if(mark==accent) mark=(((accent>>16)&255)+((accent>>8)&255)+(accent&255))>384?0:0xffffff;
                if(mixed) {
                    int inset=iw/4,height=ih/8;if(height<2) height=ih<2?ih:2;
                    add_rect(b,bx+inset,by+(ih-height)/2,iw-2*inset,height,mark,0,0,0);
                } else add_text(b,bx+(iw-16)/2,by+(ih-platform_text_height(font,16,70,0))/2,16,font,70,0,mark,"✓");
            }
            n->x=bx;n->y=by;n->w=iw;n->h=ih;
            add_button(b,bx,by,iw,ih,0,NULL,0,idx,6,0,size,font,weight,italic,corner,0,0);
            register_gestures(b,n);
            return by+ih+mb;
        }
        int iw = limit_width(st,(st->flags & STYLE_WIDTH) ? bw : 140,avail);
        int ih = limit_height(st,fixed_h ? fixed_h : line_height(st,size,font,weight,italic)+pt+pb);
        char para[256];
        const SemAttr *val = NULL;
        n->value_slot = -1;
        for (int i = 0; i < n->nsem; i++)
            if (n->sem[i].key == SEM_VALUE) val = &n->sem[i];
        if (val && val->type == SEM_INT) n->value_slot = val->int_value;
        else if (val && val->type == SEM_CODE)
            n->value_slot = bundle_eval(b, b->whenpool + val->code_off,
                                        val->code_len);
        if (n->value_slot < 0 || n->value_slot >= BUNDLE_MAX_STATE)
            n->value_slot = -1;
        add_rect(b, bx, by, iw, ih, (st->flags & STYLE_BG) ? st->bg : 0x222222,
                 radius, border, border_color);
        b->scene.rect[b->scene.nrect-1].shadows=st->shadows;
        int first_text = b->scene.ntext;
        if (n->select_prepared) {
            int text_y=by+(ih-platform_text_height(font,size,weight,italic))/2;
            add_text(b,bx+pl,text_y,size,font,weight,italic,color,select_label(b,n));
            if (b->scene.ntext>first_text) {
                AppText *line=&b->scene.text[b->scene.ntext-1];
                line->clip_x=bx+pl;line->clip_y=by+1;line->clip_w=iw-pl-pr-20;line->clip_h=ih-2;
                if (line->clip_w<1) line->clip_w=1;
            }
            add_text(b,bx+iw-pr-12,text_y,size,font,weight,italic,color,"▾");
        } else if (val && val->type == SEM_STRING) {
            const char *value = val->str;
            if (!*value) for (int i = 0; i < n->nsem; i++)
                if (n->sem[i].key == SEM_PLACEHOLDER && n->sem[i].type == SEM_STRING) value = n->sem[i].str;
            if (*value && !strcmp(elem_names[n->tag-1],"textarea")) {
                TextLayout text;
                text_layout_init(&text,value,iw-pl-pr,1,(TextFont){font,size,weight,italic,st->letter_spacing});
                int line_height = (st->flags&STYLE_LINE_HEIGHT) && st->line_height>=0 ? (int)lroundf(st->line_height*(st->line_height_relative?size:1)) : platform_text_height(font,size,weight,italic);
                for (size_t i = 0; i < text.count && (int)i*line_height < ih-pt-pb; i++) {
                    TextLine line = text.lines[i];
                    append_line(b,cx,cy+(int)i*line_height,size,font,weight,italic,color,
                        value+line.start,(int)(line.end-line.start));
                }
                text_layout_dispose(&text);
            } else if (*value) add_text(b,cx,cy,size,font,weight,italic,color,value);
        } else if (n->value_slot >= 0 && b->state_text[n->value_slot] &&
            b->state_text[n->value_slot][0]) {
            append_line(b, cx, cy, size, font, weight, italic, color,
                        b->state_text[n->value_slot],
                        (int)strlen(b->state_text[n->value_slot]));
        } else {
            format_node(b, n, para, sizeof para);
            if (*para)
                append_line(b, cx, cy, size, font, weight, italic, color, para,
                            (int)strlen(para));
        }
        for (int i = first_text; i < b->scene.ntext; i++) {
            AppText *line = &b->scene.text[i];
            line->letter_spacing=st->letter_spacing;
            if (n->select_prepared && i==first_text) continue;
            line->clip_x = bx+1; line->clip_y = by+1;
            line->clip_w = iw > 2 ? iw-2 : 1; line->clip_h = ih > 2 ? ih-2 : 1;
            for (int j = 0; j < n->nsem; j++)
                if (n->sem[j].key == SEM_TYPE && n->sem[j].type == SEM_STRING && !strcmp(n->sem[j].str,"password") &&
                    (!val || val->type != SEM_STRING || *val->str)) line->password = 1;
        }
        n->x = bx;
        n->y = by;
        n->w = iw;
        n->h = ih;
        add_button(b, bx, by, iw, ih, 0, NULL, 0, idx, n->select_prepared ? 4 : 3, 0, size,
                   font, weight, italic, radius, 0, 0);
        b->scene.button[b->scene.nbutton - 1].foreground = color;
        register_gestures(b, n);
        return by + ih + mb;
    }
    if (kind == ELEM_BUTTON) {
        char *label;
        int tw, bh, bwidth;
        unsigned long bb = (st->flags & STYLE_BG) ? st->bg : 0x333333;

        if (b->scene.nbutton >= MAX_BUTTON) bundle_fatal("too many buttons");
        label = b->btnpool[b->scene.nbutton];
        format_node(b, n, label, sizeof b->btnpool[0]);
        tw = text_font_width((TextFont){font,size,weight,italic,st->letter_spacing},label);
        bh = limit_height(st,fixed_h ? fixed_h : line_height(st,size,font,weight,italic)+pt+pb);
        bwidth = limit_width(st,(st->flags & STYLE_WIDTH) ? bw : tw + pl + pr,avail);
        n->x = bx;
        n->y = by;
        n->w = bwidth;
        n->h = bh;
        {
            int barg = n->arg;
            if (barg < 0) barg = b->iter < 0 ? 0 : b->iter;
            add_button(b, bx, by, bwidth, bh, bb, label, n->event, barg, 0,
                       0, size, font, weight, italic, radius, border,
                       border_color);
        }
        b->scene.button[b->scene.nbutton - 1].foreground = color;
        b->scene.button[b->scene.nbutton - 1].letter_spacing=st->letter_spacing;
        b->scene.button[b->scene.nbutton - 1].shadows=st->shadows;
        int visual_children = 0;
        for (int i = 0; i < n->nkids; i++)
            if (node_visible(b, n->kids[i]) && node_kind(b,&b->node[n->kids[i]]) != ELEM_INLINE)
                visual_children++;
        if (visual_children) {
            b->scene.button[b->scene.nbutton - 1].label = NULL;
            if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX && st->direction != FLEX_COLUMN)
                flex_row(b, n, st, bx, by, bwidth, bwidth - pl - pr, cy, color, size, font, weight, italic, bh);
            else
                flex_column(b, n, st, bx, by, bwidth, bwidth - pl - pr, cy, color, size, font, weight, italic, bh);
        }
        register_gestures(b, n);
        return by + bh + mb;
    }

    if (((st->flags & STYLE_BG) && st->bg!=STYLE_TRANSPARENT) || st->shadows.count)
        bgrect = add_rect(b, bx, by, bw, 0, (st->flags&STYLE_BG)?st->bg:STYLE_TRANSPARENT, radius, border, border_color);
    else if (border)
        bgrect = add_rect(b, bx, by, bw, 0, STYLE_TRANSPARENT, radius, border, border_color);

    if(bgrect>=0) b->scene.rect[bgrect].shadows=st->shadows;

    if ((st->flags & STYLE_DISPLAY) && st->display == STYLE_DISPLAY_FLEX) {
        if (st->direction == FLEX_COLUMN)
            flex_column(b, n, st, bx, by, bw, cw, cy, color, size, font,
                        weight, italic, fixed_h);
        else
            flex_row(b, n, st, bx, by, bw, cw, cy, color, size, font,
                     weight, italic, fixed_h);
        n->h=limit_height(st,n->h);
        if (bgrect >= 0) b->scene.rect[bgrect].h = n->h;
        register_gestures(b, n);
        return by + n->h + mb;
    }

    if (kind == ELEM_ROW) {
        int kids[BUNDLE_MAX_KIDS];
        int nk = 0;
        int slotw;
        int maxbottom = cy;
        int xcur = cx;

        for (int i = 0; i < n->nkids; i++)
            if (node_visible(b, n->kids[i])) kids[nk++] = n->kids[i];
        slotw = nk ? cw / nk : cw;
        for (int i = 0; i < nk; i++) {
            int bottom = layout_node(b, kids[i], xcur, cy, slotw, color, size,
                                     font, weight, italic);
            if (bottom > maxbottom) maxbottom = bottom;
            xcur += slotw;
        }
        n->x = bx;
        n->y = by;
        n->w = bw;
        n->h = fixed_h ? fixed_h : (maxbottom - by + pb);
        if (n->h < 0) n->h = 0;
        n->h=limit_height(st,n->h);
        if (bgrect >= 0) b->scene.rect[bgrect].h = n->h;
        register_gestures(b, n);
        return by + n->h + mb;
    }

    {
        char para[1024];
        format_node(b, n, para, sizeof para);
        if (*para)
            cy = wrap_text(b, cx, cy, cw, size, font, weight, italic, color,
                           para,st);
    }
    for (int i = 0; i < n->nkids; i++)
        cy = layout_node(b, n->kids[i], cx, cy, cw, color, size,
                         font, weight, italic);

    n->x = bx;
    n->y = by;
    n->w = bw;
    n->h = fixed_h ? fixed_h : (cy - by + pb);
    n->h=limit_height(st,n->h);
    if (n->h < 0) n->h = 0;
    if (bgrect >= 0) b->scene.rect[bgrect].h = n->h;
    register_gestures(b, n);
    return by + n->h + mb;
}

void bundle_layout_all(Bundle *b) {
    int y = 0;

    for (int i = 0; i < b->nlines; i++) free(b->linepool[i]);

    b->scene.ntext = 0;
    b->scene.nbutton = 0;
    b->scene.nrect = 0;
    b->scene.nimage = 0;
    b->scene.npaint = 0;
    b->scene.nfontstacks = b->nfontstacks;
    memcpy(b->scene.fontstack_len, b->fontstack_len,
           sizeof b->scene.fontstack_len);
    memcpy(b->scene.fontstacks, b->fontstacks, sizeof b->scene.fontstacks);
    b->nlines = 0;
    a11y_layout_changed();
    for (int i = 0; i < b->nrootkids; i++)
        y = layout_node(b, b->rootkids[i], 0, y, b->scene.w, 0xFFFFFF, 16,
                        0, 0, 0);
}

int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll, int focus) {
    Node *n=&b->node[index];Style *style=&b->style[n->style_id],saved=*style;
    int available=b->scene.w>32?b->scene.w-32:1;
    int width=resolve_width(style,available,0);
    if(width>available) width=available;
    style->flags|=STYLE_WIDTH;style->width_mode=STYLE_PX;style->width=width;
    b->overlay_root=index+1;
    Mark mark=scene_mark(b);
    layout_node(b,index,0,0,available,0x0b0b0b,14,0,0,0);
    int maximum=n->h+32>b->scene.h?n->h+32-b->scene.h:0;
    int top=maximum?16:(b->scene.h-n->h)/2;
    if(focus>=0 && maximum) {
        Node *control=&b->node[focus];
        if(control->y+top-*scroll<16) *scroll=control->y+top-16;
        if(control->y+control->h+top-*scroll>b->scene.h-16) *scroll=control->y+control->h+top-b->scene.h+16;
    }
    if(*scroll<0) *scroll=0;
    if(*scroll>maximum) *scroll=maximum;
    int dx=(b->scene.w-n->w)/2-n->x;
    int dy=top-n->y-*scroll+document_scroll;
    scene_shift(b,mark,scene_mark(b),dx,dy);shift_nodes(b,index,dx,dy);
    *style=saved;b->overlay_root=0;
    return maximum;
}

/* Anchored top-layer layout shares the normal painter and retained damage. A
 * long surface scrolls within the viewport; it never expands document flow. */
int bundle_layout_popover(Bundle *b,int index,int anchor,int *scroll,int document_scroll,int focus) {
    Node *n=&b->node[index],*a=&b->node[anchor];
    if(a->w<=0 || a->h<=0) return 0;
    Style *style=&b->style[n->style_id],saved=*style;
    int margin=b->scene.w>16?8:0,available=b->scene.w-margin*2;
    if(available<1) available=1;
    int width=resolve_width(style,available,0);if(width>available) width=available;
    style->flags|=STYLE_WIDTH;style->width_mode=STYLE_PX;style->width=width;
    b->overlay_root=index+1;Mark mark=scene_mark(b);
    layout_node(b,index,0,0,available,0x0b0b0b,14,0,0,0);
    int above=a->y-document_scroll-4,below=b->scene.h-(a->y-document_scroll+a->h+4);
    int up=n->popover_above;
    if(n->h>(up?above:below) && (up?below:above)>(up?above:below)) up=!up;
    int top=up?a->y-document_scroll-4-n->h:a->y-document_scroll+a->h+4;
    int maximum=n->h>b->scene.h?n->h-b->scene.h:0;
    if(top+n->h>b->scene.h) top=b->scene.h-n->h;
    if(top<0) top=0;
    if(focus>=0 && maximum) {
        Node *control=&b->node[focus];
        if(control->y-*scroll<0) *scroll=control->y;
        if(control->y+control->h-*scroll>b->scene.h) *scroll=control->y+control->h-b->scene.h;
    }
    if(*scroll<0) *scroll=0;
    if(*scroll>maximum) *scroll=maximum;
    int left=n->popover_end?a->x+a->w-n->w:a->x;
    if(left+n->w>b->scene.w-margin) left=b->scene.w-margin-n->w;
    if(left<margin) left=margin;
    int dx=left-n->x,dy=top-n->y-*scroll+document_scroll;
    scene_shift(b,mark,scene_mark(b),dx,dy);shift_nodes(b,index,dx,dy);
    *style=saved;b->overlay_root=0;return maximum;
}
