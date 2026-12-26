# Covers: stdlib.tkinter
# Observe: widget
"""Check classic and themed scales and scrollbar fractions after layout."""
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
root.geometry('310x225+10+10')
for cls in (tk.Scale, ttk.Scale):
    widget = cls(root, from_=-4, to=12, orient='horizontal')
    widget.pack(fill='x')
    root.update()
    widget.set(6)
    print(widget.get(), widget.coords(3))
    if cls is tk.Scale:
        print(widget.identify(20, 15))
    widget.destroy()
for cls in (tk.Scrollbar, ttk.Scrollbar):
    widget = cls(root, orient='horizontal')
    widget.pack(fill='x')
    root.update()
    widget.set(0.125, 0.625)
    root.update_idletasks()
    print(widget.get(), widget.delta(15, 0), widget.fraction(55, 6))
    try:
        widget.activate('slider')
        print(widget.activate())
    except tk.TclError as error:
        print(str(error))
    print(widget.identify(20, 5))
    widget.destroy()
choice = tk.StringVar(root)
widget = ttk.OptionMenu(root, choice, 'A', 'A', 'B')
widget.set_menu('C', 'C', 'D', 'E')
print(choice.get())
widget['menu'].invoke(2)
print(choice.get())
widget = ttk.Notebook(root)
widget.pack()
page = ttk.Frame(widget)
widget.add(page, text='New')
widget.tab(page, text='Saved', underline=1)
print(widget.tab(page, 'text'), widget.tab(page)['underline'])
widget.enable_traversal()
print(bool(root.bind('<Control-Tab>')))
root.destroy()
