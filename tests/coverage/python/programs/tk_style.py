# Covers: stdlib.tkinter
# Observe: widget
"""Round trip nested layouts, state maps, inherited elements and Tcl quoting."""
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
widget = ttk.Style(root)
base = widget.theme_use()
name = 'Changes.TLabel'
widget.configure(name, foreground='navy')
widget.map(name, foreground=[('active', 'red'), ('disabled', 'gray')])
print(widget.map(name, 'foreground'), widget.lookup(name, 'foreground', ('active',)))
layout = [('Label.padding', {'sticky': 'nswe', 'children': [('Label.label', {'side': 'right'})]})]
widget.layout(name, layout)
print(widget.layout(name))
widget.element_create('Changes.border', 'from', base, 'border')
print('Changes.border' in widget.element_names())
widget.theme_create('alternate-test', parent=base, settings={name: {'configure': {'background': 'yellow'}}})
print('alternate-test' in widget.theme_names(), widget.theme_use() == base)
widget.theme_settings('alternate-test', {name: {'configure': {'caption': 'A $b [c]', 'foreground': 'purple'}}})
widget.theme_use('alternate-test')
print(widget.lookup(name, 'background'), widget.lookup(name, 'foreground'), widget.lookup(name, 'caption'))
widget.theme_use(base)
print(widget.lookup(name, 'foreground'))
root.destroy()
