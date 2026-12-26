# Covers: stdlib.tkinter
# Observe: widget
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
widget = tk.Frame(root)
widget.pack()
for flag in (False, True, 0, 1):
    print(widget.pack_propagate(flag), widget.grid_propagate(flag))
    print(widget.pack_propagate(), widget.propagate(), widget.grid_propagate())
    print(widget.pack_propagate(flag=None), widget.grid_propagate(flag=None))
    print(widget.pack_propagate(flag=not flag), widget.grid_propagate(flag=not flag))
    print(widget.pack_propagate(), widget.grid_propagate())

canvas = tk.Canvas(root)
text = canvas.create_text(30, 20, text='target')
tree = ttk.Treeview(root)
row = tree.insert('', 'end', iid='42', text='target')
canvas.pack()
tree.pack()
root.update()
root.focus_force()
for widget, item in ((canvas, text), (tree, row)):
    print(repr(widget.focus()), widget.focus_get() == root)
    print(repr(widget.focus(item)), repr(widget.focus()), repr(widget.focus(None)), widget.focus_get() == root)
    print(repr(widget.focus('')), repr(widget.focus()), widget.focus_get() == root)
print(repr(tree.focus(item=row)), repr(tree.focus()))
root.destroy()
