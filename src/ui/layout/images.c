#include "internal.h"
#include <string.h>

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

void layout_compose_scene(Bundle *parent, Bundle *child, int ox, int oy) {
    App *dst = &parent->scene;
    const App *src = &child->scene;
    int bases[] = {dst->nrect, dst->ntext, dst->nbutton, dst->nimage};
    for (int i = 0; i < src->npaint; i++) {
        AppPaint command=src->paint[i];
        if(command.kind!=PaintBackdrop) command.index+=bases[command.kind];
        if(command.clipped) {command.clip.x+=ox;command.clip.y+=oy;}
        if(dst->npaint>=MAX_PAINT) bundle_fatal("too many paint commands");
        dst->paint[dst->npaint++]=command;
    }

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

int layout_image(Bundle *b, int idx, const LayoutBox *box) {
    Node *n = &b->node[idx];
    Style *st = &b->style[n->style_id];
    int bx = box->x, by = box->y, bw = box->width, avail = box->available;
    int fixed_h = box->height, mb = box->margin_bottom;
    int radius = box->radius, border = box->border;
    unsigned long border_color = box->border_color;
    if(n->child) {
        Bundle *child = n->child;
        int iw = (st->flags & STYLE_WIDTH) ? bw : child->scene.w;
        int ih = fixed_h ? fixed_h : child->scene.h;

        bundle_layout_all(child);
        layout_compose_scene(b, child, bx, by);
        n->x = bx;
        n->y = by;
        n->w = iw;
        n->h = ih;
        layout_register_gestures(b, n);
        return by + ih + mb;
    }

    int iw = layout_limit_width(st,(st->flags & STYLE_WIDTH) ? bw : 100,avail);
    int ih = fixed_h ? fixed_h : 60;
    if (n->image.bytes) {
        if (b->scene.nimage >= MAX_IMAGE) bundle_fatal("too many images");
        AppImage *image = &b->scene.image[b->scene.nimage++];
        *image = n->image;
        image->x = bx; image->y = by; image->w = iw; image->h = ih;
        image->radius = radius;
        layout_paint(b, PaintImage, b->scene.nimage - 1);
    } else {
        layout_add_rect(b, bx, by, iw, ih, (st->flags & STYLE_BG) ? st->bg : 0x444444,
                 radius, border, border_color);
    }
    n->x = bx;
    n->y = by;
    n->w = iw;
    n->h = ih;
    layout_register_gestures(b, n);
    return by + ih + mb;
}
