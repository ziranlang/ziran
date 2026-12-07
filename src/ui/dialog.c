#include "dialog.h"
#include "../elements.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

static const char *const tags[]={
#define X(n,k,m,p,s) #n,
    ELEMENTS(X)
#undef X
};
static int tag(const Node *n,const char *name) {return bundle_tag_valid(n->tag) && !strcmp(tags[n->tag-1],name);}
static int flag(const Node *n,int key) {
    for(int i=0;i<n->nsem;i++) if(n->sem[i].key==key)
        return n->sem[i].type==SEM_BOOL || n->sem[i].type==SEM_INT ? n->sem[i].int_value!=0 : 1;
    return 0;
}
static const char *id(const Node *n) {
    for(int i=0;i<n->nsem;i++) if(n->sem[i].key==SEM_ID && n->sem[i].type==SEM_STRING) return n->sem[i].str;
    return "";
}
static char *copy(const char *s) {char *p=strdup(s?s:"");if(!p) bundle_fatal("cannot allocate dialog state");return p;}
static int by_id(const Bundle *b,const char *value) {
    if(value && *value) for(int i=0;i<b->nnode;i++) if(!strcmp(id(&b->node[i]),value)) return i;
    return -1;
}
static int contains(const Bundle *b,int root,int index) {
    if(root==index) return 1;
    const Node *n=&b->node[root];
    for(int i=0;i<n->nkids;i++) if(contains(b,n->kids[i],index)) return 1;
    return 0;
}
static int visible_path(const Bundle *b,int root,int index) {
    const Node *n=&b->node[root];const Style *style=&b->style[n->style_id];
    if(flag(n,SEM_ARIA_HIDDEN) || ((style->flags&STYLE_DISPLAY) && style->display==STYLE_DISPLAY_NONE)) return 0;
    if(root==index) return 1;
    for(int i=0;i<n->nkids;i++) if(visible_path(b,n->kids[i],index)) return 1;
    return 0;
}
int ui_dialog_allows(const Bundle *b,int index) {
    return !b->modal_root || contains(b,b->modal_root-1,index);
}
static int tabindex(const Node *n,int *value) {
    for(int i=0;i<n->nsem;i++) if(n->sem[i].key==SEM_TABINDEX) {
        const SemAttr *a=&n->sem[i];
        if(a->type==SEM_INT) {*value=a->int_value;return 1;}
        if(a->type==SEM_STRING && a->str) {
            char *end;long v=strtol(a->str,&end,10);
            if(end!=a->str) {*value=v<INT_MIN?INT_MIN:v>INT_MAX?INT_MAX:(int)v;return 1;}
        }
    }
    return 0;
}
int ui_dialog_focusable(const Bundle *b,int index) {
    if(index<0 || index>=b->nnode) return 0;
    const Node *n=&b->node[index];const Style *s=&b->style[n->style_id];
    int order=0,explicit=tabindex(n,&order);
    if(tag(n,"input")) for(int i=0;i<n->nsem;i++)
        if(n->sem[i].key==SEM_TYPE && n->sem[i].str && !strcmp(n->sem[i].str,"hidden")) return 0;
    int visible=0;
    for(int i=0;i<b->nrootkids;i++) if(visible_path(b,b->rootkids[i],index)) {visible=1;break;}
    return visible && ui_dialog_allows(b,index) && !flag(n,SEM_DISABLED) && !flag(n,SEM_ARIA_DISABLED)
        && !((s->flags&STYLE_DISPLAY) && s->display==STYLE_DISPLAY_NONE)
        && (explicit || tag(n,"button") || tag(n,"input") || tag(n,"textarea") || tag(n,"select") || (n->svg && n->event!=0xffff) || (tag(n,"a") && n->event!=0xffff));
}
int ui_dialog_focused(const DialogState *state,const Bundle *b) {return by_id(b,state->focus);}
void ui_dialog_focus(DialogState *state,const Bundle *b,int index,int keyboard) {
    char *value=copy(index>=0 && index<b->nnode ? id(&b->node[index]) : "");
    free(state->focus);state->focus=value;state->keyboard=keyboard;
}
int ui_dialog_tab(DialogState *state,const Bundle *b,int backwards) {
    int current=ui_dialog_focused(state,b),nodes[BUNDLE_MAX_NODE],orders[BUNDLE_MAX_NODE],count=0;
    for(int n=0;n<b->nnode;n++) if(ui_dialog_focusable(b,n)) {
        int order=0;tabindex(&b->node[n],&order);
        if(order<0) continue;
        int at=count++;
        while(at>0 && order>0 && (orders[at-1]==0 || orders[at-1]>order)) {
            nodes[at]=nodes[at-1];orders[at]=orders[at-1];at--;
        }
        nodes[at]=n;orders[at]=order;
    }
    if(!count) return -1;
    for(int i=0;i<count;i++) if(nodes[i]==current) {
        int next=(i+(backwards?-1:1)+count)%count;
        ui_dialog_focus(state,b,nodes[next],1);return nodes[next];
    }
    /* A programmatically focused negative tabindex starts at its DOM position. */
    if(current>=0) for(int n=0;n<count;n++) {
        int at=backwards?count-1-n:n;
        if(orders[at]==0 && (backwards?nodes[at]<current:nodes[at]>current)) {
            ui_dialog_focus(state,b,nodes[at],1);return nodes[at];
        }
    }
    int at=backwards?count-1:0;
    ui_dialog_focus(state,b,nodes[at],1);return nodes[at];
}
int ui_dialog_sync(DialogState *state,Bundle *b) {
    int nodes[BUNDLE_MAX_NODE],count=0;
    for(int i=0;i<b->nnode;i++) if(b->node[i].dialog_open) {
        for(int k=0;k<b->nrootkids;k++) if(visible_path(b,b->rootkids[k],i)) {nodes[count++]=i;break;}
    }
    b->modal_root=count ? nodes[count-1]+1 : 0;
    size_t same=0;
    while(same<state->count && same<(size_t)count && !strcmp(state->layers[same].id,id(&b->node[nodes[same]]))) same++;
    int changed=same!=state->count || same!=(size_t)count;
    while(state->count>same) {
        DialogLayer *layer=&state->layers[--state->count];
        free(state->focus);state->focus=layer->restore;free(layer->id);
        state->keyboard=1;
    }
    for(size_t i=same;i<(size_t)count;i++) {
        DialogLayer *p=realloc(state->layers,(state->count+1)*sizeof *p);
        if(!p) bundle_fatal("cannot allocate dialog layer");
        state->layers=p;b->modal_root=nodes[i]+1;
        state->layers[state->count++]=(DialogLayer){.id=copy(id(&b->node[nodes[i]])),.restore=copy(state->focus)};
        int first=-1;
        for(int n=nodes[i]+1;n<b->nnode;n++) if(contains(b,nodes[i],n) && ui_dialog_focusable(b,n)) {
            if(first<0) first=n;
            if(flag(&b->node[n],SEM_AUTOFOCUS)) {first=n;break;}
        }
        ui_dialog_focus(state,b,first>=0?first:nodes[i],1);
    }
    b->modal_root=count ? nodes[count-1]+1 : 0;
    return changed;
}
void ui_dialog_layout(DialogState *state,Bundle *b,int document_scroll,int reveal) {
    for(size_t i=0;i<state->count;i++) {
        DialogLayer *layer=&state->layers[i];int at=by_id(b,layer->id);
        if(at<0) continue;
        if(b->scene.npaint>=MAX_PAINT) bundle_fatal("too many paint commands");
        b->scene.paint[b->scene.npaint++]=(AppPaint){PaintBackdrop,82};
        int focus=reveal && i==state->count-1 ? ui_dialog_focused(state,b) : -1;
        layer->maximum=bundle_layout_overlay(b,at,&layer->scroll,document_scroll,focus);
        if(layer->scroll>layer->maximum) layer->scroll=layer->maximum;
    }
}
int ui_dialog_scroll(DialogState *state,int pixels) {
    if(!state->count) return 0;
    DialogLayer *layer=&state->layers[state->count-1];
    double next=(double)layer->scroll+pixels;
    layer->scroll=next<0?0:next>layer->maximum?layer->maximum:(int)next;
    return 1;
}
void ui_dialog_focus_paint(const DialogState *state,Bundle *b) {
    int index=ui_dialog_focused(state,b);
    if(!state->keyboard || index<0 || !ui_dialog_focusable(b,index)) return;
    Node *n=&b->node[index];
    const Style *style=&b->style[n->style_id];
    int width=(style->flags&STYLE_OUTLINE)?style->outline:2;
    if(!width) return;
    int offset=(style->flags&STYLE_OUTLINE_OFFSET)?style->outline_offset:0;
    int outset=offset+width;
    int radius=style->radius+outset;if(radius<0) radius=0;if(radius>255) radius=255;
    if(b->scene.nrect>=MAX_RECT || b->scene.npaint>=MAX_PAINT) bundle_fatal("too many focus rectangles");
    int rect=b->scene.nrect++;
    b->scene.rect[rect]=(AppRect){.x=n->x-outset,.y=n->y-outset,.w=n->w+outset*2,.h=n->h+outset*2,
        .radius=(unsigned char)radius,.border=(unsigned char)width,
        .border_color=(style->flags&STYLE_OUTLINE)?style->outline_color:0x00864b};
    b->scene.paint[b->scene.npaint++]=(AppPaint){PaintRect,rect};
}
void ui_dialog_dispose(DialogState *state) {
    for(size_t i=0;i<state->count;i++) {free(state->layers[i].id);free(state->layers[i].restore);}
    free(state->layers);free(state->focus);*state=(DialogState){0};
}
