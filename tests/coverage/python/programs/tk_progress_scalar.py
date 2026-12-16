# Covers: ttk.Progressbar
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
progress = ttk.Progressbar(root)
for amount in [5, 0.25, -1.5]:
    progress.step(amount)
    value = progress['value']
    print(int(value), float(value) == 5 + (0 if amount == 5 else 0.25 if amount == 0.25 else -1.25))
label = ttk.Label(root, text='5.0')
print(label['text'] == '5.0')
for text in ['5.0', label['text']]:
    try:
        int(text)
    except ValueError:
        print('ValueError')
root.destroy()
