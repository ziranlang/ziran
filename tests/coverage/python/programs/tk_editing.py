# Covers: stdlib.tkinter
# Observe: widget
"""Compare text edits, selection boundaries and scrolling in single-line widgets."""
import tkinter as tk
from tkinter import ttk


def unsupported(operation):
    try:
        print(operation())
    except tk.TclError as err:
        print(str(err))


def edit(widget, themed=False, spin=False):
    widget.pack()
    widget.update()
    print(widget.delete(0, 'end'), widget.insert(0, 'αβγ0123456789' * 4))
    print(widget.icursor(4), widget.index('insert'), widget.index('end'), widget.get())
    print(widget.bbox(2))
    if themed:
        # The ttk command only accepts clear, present and range.
        unsupported(lambda: widget.selection_from(2))
        unsupported(lambda: widget.selection_to(6))
        unsupported(lambda: widget.selection_adjust(7))
        widget.selection_range(1, 5)
        print(widget.selection_present())
    else:
        widget.selection_from(2)
        widget.selection_to(6)
        print(widget.selection_adjust(7), widget.selection_present(),
              widget.index('sel.first'), widget.index('sel.last'))
    print(widget.selection_clear(), widget.selection_present())
    if spin and not themed:
        print(widget.selection('present'), repr(widget.selection_element('buttonup')),
              widget.selection_element())
    widget.selection_range(3, 8)
    print(widget.index('sel.first'), widget.index('sel.last'))
    if not spin or themed:
        widget.select_clear()
        print(widget.select_present())
        if themed:
            unsupported(lambda: widget.select_from(1))
            unsupported(lambda: widget.select_to(9))
            unsupported(lambda: widget.select_adjust(2))
        else:
            widget.select_from(1)
            widget.select_to(9)
            widget.select_adjust(2)
            print(widget.select_present(), widget.index('sel.first'), widget.index('sel.last'))
        widget.select_range(2, 4)
        print(widget.index('sel.first'), widget.index('sel.last'))
    if themed:
        print(widget.validate())
        widget.configure(validatecommand=lambda: False)
        print(widget.validate(), widget.instate(['invalid']))
    widget.xview_moveto(0.5)
    print(widget.xview())
    widget.xview_scroll(-2, 'units')
    print(widget.xview())
    try:
        print(widget.scan_mark(8))
    except tk.TclError as err:
        print(str(err))
    try:
        print(widget.scan_dragto(17), widget.xview())
    except tk.TclError as err:
        print(str(err))
    if spin and not themed:
        print(widget.scan('mark', 3), widget.selection('range', 1, 4), widget.selection_element())
        unsupported(lambda: widget.selection('element'))
        for option in ('present', 'pre'):
            try:
                print(widget.selection(option))
            except TypeError as err:
                print(str(err))
        print(widget.identify(3, 3), widget.invoke('buttonup'), widget.get())
    if themed and spin:
        print(widget.set('5'), widget.get())
    widget.destroy()


def choose(widget):
    print(repr(widget.current(1)), widget.get(), widget.current())
    print(repr(widget.current(newindex=0)), widget.current(None))
    widget.set('other')
    print(widget.get(), widget.current())
    edit(widget, True)


def rows(widget):
    widget.pack()
    for i in range(12):
        widget.insert('end', str(i) + '-abcdefghijklmnopqrstuvwxyz')
    widget.update()
    widget.itemconfig(1, background='gold')
    widget.itemconfigure(2, foreground='blue')
    print(widget.itemcget(1, 'background'), widget.itemcget(2, 'foreground'))
    print(widget.size(), widget.get(0, 1), widget.bbox(1), widget.bbox(10))
    widget.activate(2)
    print(widget.index('active'), widget.nearest(21) + 1)
    widget.selection_anchor(1)
    widget.selection_set(1, 4)
    widget.selection_clear(2)
    print(widget.index('anchor'), widget.curselection(), widget.selection_includes(2))
    widget.select_anchor(3)
    widget.select_set(2)
    widget.select_clear(4)
    print(widget.index('anchor'), widget.curselection(), widget.select_includes(2))
    widget.xview_moveto(0.4)
    widget.yview_moveto(0.5)
    print(widget.xview(), widget.yview())
    widget.xview_scroll(1, 'units')
    widget.yview_scroll(-2, 'units')
    print(widget.xview(), widget.yview())
    widget.scan_mark(5, 7)
    widget.scan_dragto(8, 13)
    print(widget.xview(), widget.yview())
    widget.see(11)
    print(widget.yview())
    widget.delete(1, 3)
    print(widget.size(), widget.get(1))
    widget.destroy()


root = tk.Tk()
edit(tk.Entry(root, width=10))
edit(tk.Spinbox(root, width=10, from_=0, to=9), spin=True)
edit(ttk.Entry(root, width=10), True)
edit(ttk.Spinbox(root, width=10), True, True)
choose(ttk.Combobox(root, width=10, values=('red', 'blue')))
rows(tk.Listbox(root, width=10, height=4))
root.destroy()
