#include "internal.h"

int bundle_layout_overlay(Bundle *b, int index, int *scroll, int document_scroll, int focus) {
    Node *n=&b->node[index];Style *style=&b->style[n->style_id],saved=*style;
    int available=b->scene.w>32?b->scene.w-32:1;
    int width=layout_resolve_width(style,available,0);
    if(width>available) width=available;
    style->flags|=STYLE_WIDTH;style->width_mode=STYLE_PX;style->width=width;
    b->overlay_root=index+1;
    LayoutMark mark=layout_scene_mark(b);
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
    layout_scene_shift(b,mark,layout_scene_mark(b),dx,dy);layout_shift_nodes(b,index,dx,dy);
    *style=saved;b->overlay_root=0;
    return maximum;
}

int bundle_layout_popover(Bundle *b,int index,int anchor,int *scroll,int document_scroll,int focus) {
    Node *n=&b->node[index],*a=anchor>=0?&b->node[anchor]:NULL;
    if(!n->popover_point && (!a || a->w<=0 || a->h<=0)) return 0;
    Style *style=&b->style[n->style_id],saved=*style;
    int margin=b->scene.w>16?8:0,available=b->scene.w-margin*2;
    if(available<1) available=1;
    int width=layout_resolve_width(style,available,0);if(width>available) width=available;
    style->flags|=STYLE_WIDTH;style->width_mode=STYLE_PX;style->width=width;
    b->overlay_root=index+1;LayoutMark mark=layout_scene_mark(b);
    layout_node(b,index,0,0,available,0x0b0b0b,14,0,0,0);
    int above=a?a->y-document_scroll-4:0,below=a?b->scene.h-(a->y-document_scroll+a->h+4):0;
    int up=n->popover_above;
    if(n->h>(up?above:below) && (up?below:above)>(up?above:below)) up=!up;
    int top=n->popover_point?n->popover_y:up?a->y-document_scroll-4-n->h:a->y-document_scroll+a->h+4;
    int maximum=n->h>b->scene.h?n->h-b->scene.h:0;
    if(!n->popover_point) {
        if(top+n->h>b->scene.h) top=b->scene.h-n->h;
        if(top<0) top=0;
    }
    if(focus>=0 && maximum) {
        Node *control=&b->node[focus];
        if(control->y-*scroll<0) *scroll=control->y;
        if(control->y+control->h-*scroll>b->scene.h) *scroll=control->y+control->h-b->scene.h;
    }
    if(*scroll<0) *scroll=0;
    if(*scroll>maximum) *scroll=maximum;
    int left=n->popover_point?n->popover_x:n->popover_end?a->x+a->w-n->w:a->x;
    if(!n->popover_point) {
        if(left+n->w>b->scene.w-margin) left=b->scene.w-margin-n->w;
        if(left<margin) left=margin;
    }
    int dx=left-n->x,dy=top-n->y-*scroll+document_scroll;
    layout_scene_shift(b,mark,layout_scene_mark(b),dx,dy);layout_shift_nodes(b,index,dx,dy);
    *style=saved;b->overlay_root=0;return maximum;
}
