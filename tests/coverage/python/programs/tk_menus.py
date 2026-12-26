# Covers: tkinter.OptionMenu ttk.OptionMenu ttk.LabeledScale ttk.setup_master
import tkinter as tk
from tkinter import ttk, font
root = tk.Tk()
choice = tk.StringVar(root, 'a')
menu = tk.OptionMenu(root, choice, 'a', 'b', command=lambda value: print('selected', value))
print(str(menu), menu.widgetName, menu.menuname, menu.cget('menu'), str(menu['menu']))
for key in ('borderwidth', 'indicatoron', 'relief', 'anchor', 'highlightthickness'):
    print(key, str(menu.cget(key)))
menu['menu'].invoke(1)
print(choice.get())
themed = ttk.OptionMenu(root, choice, 'b', 'a', 'b')
print(str(themed), themed.widgetName, themed.cget('menu'), str(themed['menu']))
themed.set_menu('', 'a', 'b')
print(choice.get())
themed['menu'].invoke(0)
print(choice.get(), ttk.setup_master() == root)
for factory in (tk.OptionMenu, ttk.OptionMenu):
    try:
        factory(root, choice, 'a', cursor='watch')
    except tk.TclError as error:
        print(str(error))
scale = ttk.LabeledScale(root, from_=2, to=20)
scale.pack()
root.update()
scale.value = 7
root.update()
print(scale.value, int(scale.scale.get()))
f = font.Font(root=root, size=15, family='DejaVu Sans')
print(f.cget('size'), f.measure('Hello') > 0, f.metrics('linespace') > 0)
root.destroy()
