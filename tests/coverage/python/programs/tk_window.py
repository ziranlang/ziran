# Covers: stdlib.tkinter tkinter.Tk tkinter.StringVar tkinter.Button tkinter.Canvas ttk.Label
import tkinter as tk
from tkinter import ttk
root = tk.Tk()
root.geometry('360x240')
root.title('Ziran Tk')
name = tk.StringVar(value='hello {世界} $foo [ok]')
label = ttk.Label(root, textvariable=name)
label.pack()


def clicked():
    name.set('changed')


button = tk.Button(root, text='Run', command=clicked)
button.pack()
print(root.title(), name.get(), button['text'])
button['text'] = 'Start'
print(button.cget('text'))
button.invoke()
root.update()
print(name.get(), root.winfo_width(), len(root.winfo_children()))
canvas = tk.Canvas(root, width=120, height=90)
canvas.pack()
item = canvas.create_rectangle(1, 2, 30, 40, fill='green')
canvas.move(item, 4, 2)
print(canvas.itemcget(item, 'fill'), int(canvas.coords(item)[0]))
root.after(10, root.destroy)
root.mainloop()
print('closed')
