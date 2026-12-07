#include "text_field.h"
#include "../../ui/text_layout.h"
#include <limits.h>
#include <stdlib.h>

void x11_text_field_draw(Display *display, Window window, GC gc, XftDraw *draw, XftFont *font,
                         const XftColor *foreground, const XftColor *selected_text,
                         unsigned long background, unsigned long selection,
                         const AppEditor *editor) {
    int width = editor->w-editor->padding_left-editor->padding_right;
    int height = editor->h-editor->padding_top-editor->padding_bottom;
    if (width < 1) width = 1;
    if (height < 1) height = 1;
    int x = editor->x + editor->padding_left - editor->scroll;
    int y = editor->y + editor->padding_top;
    y += editor->multiline ? -editor->scroll_y : (height-font->height)/2;
    XRectangle clip = {editor->x+editor->padding_left,editor->y+editor->padding_top,
        (unsigned short)width,(unsigned short)height};
    XSetClipRectangles(display,gc,0,0,&clip,1,Unsorted);
    XftDrawSetClipRectangles(draw,0,0,&clip,1);
    XSetForeground(display,gc,background);
    XFillRectangle(display,window,gc,clip.x,clip.y,clip.width,clip.height);
    TextLayout layout;
    text_layout_init(&layout,editor->text,width,editor->multiline,
        (TextFont){editor->font,editor->size,editor->weight,editor->italic});
    size_t low = editor->cursor < editor->anchor ? editor->cursor : editor->anchor;
    size_t high = editor->cursor > editor->anchor ? editor->cursor : editor->anchor;
    for (size_t i = 0; i < layout.count; i++) {
        TextLine line = layout.lines[i];
        int top = y + (int)i*font->height;
        if (top+font->height <= clip.y || top >= clip.y+height) continue;
        size_t a = low > line.start ? low : line.start;
        size_t b = high < line.end ? high : line.end;
        int selected = high > line.start && low < line.next;
        if (selected) {
            if (a > line.end) a = line.end;
            if (b < a) b = a;
            int left = text_layout_width(&layout,line.start,a);
            int right = text_layout_width(&layout,line.start,b);
            if (high > line.end && line.next > line.end) right += 3;
            XSetForeground(display,gc,selection);
            XFillRectangle(display,window,gc,x+left,top,(unsigned)(right-left),(unsigned)font->height);
        }
        if (line.end-line.start > INT_MAX) abort();
        XftDrawStringUtf8(draw,foreground,font,x,top+font->ascent,
            (const FcChar8 *)editor->text+line.start,(int)(line.end-line.start));
        if (selected && b > a) {
            int left = text_layout_width(&layout,line.start,a);
            XftDrawStringUtf8(draw,selected_text,font,x+left,top+font->ascent,
                (const FcChar8 *)editor->text+a,(int)(b-a));
        }
    }
    size_t row = text_layout_row(&layout,editor->cursor,editor->upstream);
    TextLine line = layout.lines[row];
    int caret = text_layout_width(&layout,line.start,editor->cursor);
    XSetForeground(display,gc,foreground->pixel);
    int top = y + (int)row*font->height;
    XDrawLine(display,window,gc,x+caret,top,x+caret,top+font->height-1);
    text_layout_dispose(&layout);
    XSetClipMask(display,gc,None);
    XftDrawSetClip(draw,NULL);
}
