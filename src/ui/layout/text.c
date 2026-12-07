#include "internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

void layout_format_node(Bundle *b, Node *n, char *out, size_t cap) {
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

void layout_append_line(Bundle *b, int x, int y, int size, int font,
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
    layout_add_text(b, x, y, size, font, weight, italic, color, buf);
}

int layout_line_height(const Style *s,int size,int font,int weight,int italic) {
    if((s->flags&STYLE_LINE_HEIGHT) && s->line_height>=0)
        return (int)lroundf(s->line_height*(s->line_height_relative?size:1));
    return platform_text_height(font,size,weight,italic)+2;
}

int layout_wrap_text(Bundle *b, int x, int y, int width, int size, int font,
                     int weight, int italic, unsigned long color,
                     const char *para,const Style *style) {
    TextFont f={font,size,weight,italic,style->letter_spacing};
    TextLayout layout;text_layout_init(&layout,para,width,1,f);
    int height=layout_line_height(style,size,font,weight,italic);
    int inset=(height-platform_text_height(font,size,weight,italic))/2;
    for(size_t i=0;i<layout.count;i++) {
        TextLine line=layout.lines[i];int dx=0;
        if(style->text_align) {
            int spare=width-text_layout_width(&layout,line.start,line.end);
            dx=style->text_align==1?spare/2:spare;
        }
        layout_append_line(b,x+dx,y+inset,size,font,weight,italic,color,para+line.start,(int)(line.end-line.start));
        b->scene.text[b->scene.ntext-1].letter_spacing=f.spacing;
        y+=height;
    }
    text_layout_dispose(&layout);return y;
}
