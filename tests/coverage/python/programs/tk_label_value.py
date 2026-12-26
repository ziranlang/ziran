# Covers: stdlib.tkinter.ttk.LabeledScale.value
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
level = tk.IntVar(root)
scale = ttk.LabeledScale(root, variable=level, from_=2, to=10)
ttk.LabeledScale.value.__set__(scale, 8)
print(level.get(), scale.value)
level.set(5)
print(ttk.LabeledScale.value.__get__(scale))
print(ttk.LabeledScale.value.__get__(None, ttk.LabeledScale) is ttk.LabeledScale.value)
print(ttk.LabeledScale.value.__set__(scale, 6), scale.value)
root.destroy()
