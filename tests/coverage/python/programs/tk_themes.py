# Covers: ttk.Notebook ttk.Progressbar ttk.Button ttk.LabelFrame ttk.Entry ttk.Checkbutton ttk.Radiobutton ttk.Scrollbar ttk.Separator ttk.Sizegrip ttk.Scale ttk.Menubutton ttk.Spinbox ttk.PanedWindow
import tkinter as tk
from tkinter import ttk
root = tk.Tk()
book = ttk.Notebook(root)
page = ttk.LabelFrame(book, text='Page')
book.add(page, text='First')
book.pack()
progress = ttk.Progressbar(page, maximum=100)
progress.step(5)
print(len(book.tabs()), int(progress['value']))
for widget in [ttk.Button, ttk.Entry, ttk.Checkbutton, ttk.Radiobutton, ttk.Scrollbar,
               ttk.Separator, ttk.Sizegrip, ttk.Scale, ttk.Menubutton, ttk.Spinbox, ttk.PanedWindow]:
    instance = widget(page)
    instance.pack()
    print(instance.winfo_class(), instance.winfo_manager())
root.destroy()
