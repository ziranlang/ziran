# Covers: stdlib.tkinter
# Observe: widget
"""Compare classic and themed pane configuration, sashes and child ordering."""
import tkinter as tk
from tkinter import ttk


def exercise(widget, themed):
    widget.pack(fill='both', expand=True)
    a = tk.Frame(widget, name='left', width=65, height=60)
    b = tk.Frame(widget, name='right', width=90, height=60)
    c = tk.Frame(widget, name='third', width=20, height=60)
    widget.add(a)
    widget.add(b)
    root.update()
    print(tuple(map(str, widget.panes())))
    if themed:
        widget.insert(1, c, weight=3)
        print(tuple(map(str, widget.panes())))
        print(widget.pane(1), widget.pane(c, 'weight'))
        print(widget.pane(a, weight=2), widget.pane(a))
        root.update()
        print(widget.sashpos(0), widget.sashpos(0, 40), widget.sashpos(0))
        # Ttk inherits classic methods even when the Tcl command rejects them.
        for operation in (lambda: widget.panecget(a, 'width'), lambda: widget.paneconfigure(a),
                          lambda: widget.paneconfig(b, width=70), lambda: widget.proxy('coord'),
                          lambda: widget.proxy_coord(), lambda: widget.proxy_place(8, 8),
                          lambda: widget.proxy_forget(), lambda: widget.sash('coord', 0),
                          lambda: widget.sash_coord(0), lambda: widget.sash_mark(0),
                          lambda: widget.sash_place(0, 5, 6)):
            try:
                print(operation())
            except tk.TclError as error:
                print(str(error))
    else:
        widget.add(c, minsize=12)
        print(type(widget.panecget(c, "minsize")).__name__, type(widget.panecget(c, "height")).__name__)
        print(widget.panecget(c, 'minsize'), widget.paneconfigure(a, 'minsize'))
        print(widget.paneconfig(b, minsize=22), widget.paneconfigure(b)['minsize'])
        root.update()
        x, y = widget.sash_coord(0)
        print(x, y, widget.identify(x, y + 5), widget.identify(2, 2))
        print(widget.sash_mark(0), widget.sash_place(0, 54, 12), widget.sash('coord', 0))
        print(widget.proxy_place(56, 18), widget.proxy_coord(), widget.proxy('coord'))
        root.update()
        print(widget.proxy_forget())
        root.update_idletasks()
    widget.forget(a)
    widget.remove(c)
    print(tuple(map(str, widget.panes())))
    root.update_idletasks()
    widget.destroy()


root = tk.Tk()
root.geometry('320x180+0+0')
exercise(tk.PanedWindow(root, name='classic', orient='horizontal'), False)
exercise(ttk.Panedwindow(root, name='modern', orient='horizontal'), True)
exercise(ttk.PanedWindow(root, name='alias', orient='horizontal'), True)
root.destroy()
