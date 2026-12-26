# Covers: stdlib.tkinter
# Observe: widget
"""Measure Tk image dimensions and validate pixel changes through the Tk image API."""
import tkinter as tk
from tkinter import font

root = tk.Tk()


def dimensions(widget):
    print(str(widget), widget.width(), widget.height(), str(widget) in tk.image_names())


dimensions(tk.Image('photo', master=root, width=6, height=2))
v = tk.StringVar(root)
face = font.Font(root=root, size=12)
print(str(v), str(face))
explicit = tk.PhotoImage(master=root, name="custom", width=1, height=2)
print(str(explicit))
mono = '#define sample_width 2\n#define sample_height 1\nstatic char sample_bits[] = { 0x03 };'
dimensions(tk.BitmapImage(master=root, data=mono))
widget = tk.PhotoImage(master=root, width=4, height=3)
dimensions(widget)
print(widget.transparency_get(1, 1))
widget.put('#ff8040', to=(0, 0, 3, 2))
print(widget.get(2, 1), widget.transparency_get(2, 1), widget.transparency_get(3, 2))
print(widget.transparency_set(2, 1, True), widget.transparency_get(2, 1))
widget.transparency_set(2, 1, False)
print(widget.get(2, 1), widget.transparency_get(2, 1))
print(widget.blank(), widget.transparency_get(0, 0))
try:
    widget.get(4, 0)
except tk.TclError as error:
    print(str(error))
print(str(tk.BooleanVar(root)), str(font.Font(root=root, size=10)))
root.destroy()
