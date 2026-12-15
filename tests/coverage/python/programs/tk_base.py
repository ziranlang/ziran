# Covers: tkinter.BaseWidget tkinter.Widget tkinter.Grid tkinter.Wm tkinter.Misc tkinter.Pack tkinter.Place tkinter.XView tkinter.YView tkinter.CallWrapper tkinter.NoDefaultRoot tkinter.Image
import tkinter as tk

root = tk.Tk()
tk.Wm.title(root, 'Geometry')
frame = tk.BaseWidget(root, 'frame')
tk.Pack.pack(frame)
child = tk.Widget(frame, 'label', {'text': 'Python'})
tk.Grid.grid(child, row=3, column=1)
print(tk.Wm.title(root), tk.Misc.winfo_class(frame), child.cget('text'))
print(tk.Grid.grid_info(child)['row'], tk.Pack.pack_info(frame)['side'])
canvas = tk.Canvas(root, scrollregion=(0, 0, 1000, 1000), width=50, height=50)
tk.Place.place(canvas, x=4, y=5)
root.update()
tk.XView.xview_moveto(canvas, 0.5)
tk.YView.yview_moveto(canvas, 0.25)
print(tk.Place.place_info(canvas)['x'], tk.XView.xview(canvas)[0] > 0.4,
      tk.YView.yview(canvas)[0] > 0.2)
image = tk.Image('photo', master=root, width=4, height=9)
print(image.width(), image.height())
wrapper = tk.CallWrapper(lambda x: x + 1, None, root)
print(wrapper(8))
root.destroy()
tk.NoDefaultRoot()
try:
    tk.Label(text='missing master')
except RuntimeError:
    print('explicit master required')
