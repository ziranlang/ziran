# Covers: tkinter.OptionMenu ttk.OptionMenu ttk.LabeledScale ttk.setup_master
import tkinter as tk
from tkinter import ttk, font
root = tk.Tk()
choice = tk.StringVar(root, 'a')
menu = tk.OptionMenu(root, choice, 'a', 'b', command=lambda value: print('selected', value))
menu['menu'].invoke(1)
print(choice.get())
themed = ttk.OptionMenu(root, choice, 'b', 'a', 'b')
themed['menu'].invoke(0)
print(choice.get(), ttk.setup_master() == root)
scale = ttk.LabeledScale(root, from_=2, to=20)
scale.pack()
root.update()
scale.value = 7
root.update()
print(scale.value, int(scale.scale.get()))
f = font.Font(root=root, size=15, family='DejaVu Sans')
print(f.cget('size'), f.measure('Hello') > 0, f.metrics('linespace') > 0)
root.destroy()
