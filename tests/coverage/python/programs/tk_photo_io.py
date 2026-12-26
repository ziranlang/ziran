# Covers: stdlib.tkinter
# Observe: widget
"""Verify image formats, region copies, scaling and a PNG round trip."""
import tkinter as tk

root = tk.Tk()
mono = '#define mask_width 2\n#define mask_height 1\nstatic char mask_bits[] = { 0x01 };'
widget = tk.BitmapImage(master=root, data=mono)
widget.configure(background='yellow')
widget.config(foreground='red')
print(widget.type(), widget.width(), widget.height(), widget['foreground'])
for widget in (tk.Image('photo', master=root), tk.PhotoImage(master=root)):
    widget.configure(width=4)
    widget.config(height=4)
    print(widget.type(), widget.width(), widget.height())
print(tk.Image("photo", master=root, width=4)["width"])
print(widget.cget('width'))
widget.put('#002244', to=(0, 0, 4, 4))
widget.put('#102030', to=(2, 1))
print(widget.data(from_coords=(1, 1, 3, 2)))
print(widget.data(format='png')[:8])
source = widget
widget = widget.copy(from_coords=(1, 0, 4, 3), zoom=2)
print(widget.width(), widget.height(), widget.get(2, 2))
widget.copy_replace(source, from_coords=(1, 1, 3, 3), to=(0, 0), shrink=True, compositingrule='set')
print(widget.width(), widget.height(), widget.get(1, 0))
widget = widget.zoom(3, 2)
print(widget.width(), widget.height(), widget.get(3, 0))
widget = widget.subsample(3, 2)
print(widget.width(), widget.height())
widget.write('pixels.png', format='png')
widget = tk.PhotoImage(master=root)
widget.read('pixels.png', format='png', to=(1, 1))
print(widget.width(), widget.height(), widget.get(2, 1))
root.destroy()
