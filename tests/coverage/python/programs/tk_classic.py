# Covers: tkinter.Label tkinter.Frame tkinter.LabelFrame tkinter.Menubutton tkinter.Message tkinter.PanedWindow tkinter.Scale tkinter.Scrollbar tkinter.Spinbox
import tkinter as tk
root = tk.Tk()
frame = tk.Frame(root)
frame.pack()
for widget in [tk.Label, tk.LabelFrame, tk.Menubutton, tk.Message, tk.PanedWindow,
               tk.Scale, tk.Scrollbar, tk.Spinbox]:
    instance = widget(frame)
    instance.grid(row=0, column=len(frame.winfo_children()))
    print(instance.winfo_class(), instance.winfo_manager())
root.destroy()
