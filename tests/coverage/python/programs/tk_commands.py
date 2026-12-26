# Covers: stdlib.tkinter
# Observe: widget
"""Compare callbacks, variable updates and disabled commands on real Tk buttons."""
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
state = tk.StringVar(root, value='off')
calls = []


def command():
    calls.append(state.get())
    return 'chosen'


def check(widget, classic, kind):
    widget.pack()
    root.update()
    if classic:
        print(widget.flash())
        if kind != 'plain':
            widget.select()
            print('selected', state.get())
            widget.deselect()
            print('cleared', state.get())
        if kind == 'check':
            widget.toggle()
            print('toggled', state.get())
    print(widget.invoke(), state.get(), calls)
    widget.configure(state='disabled')
    print(widget.invoke(), state.get(), calls)
    widget.destroy()
    state.set('off')


for module, classic in ((tk, True), (ttk, False)):
    check(module.Button(root, command=command), classic, 'plain')
    check(module.Checkbutton(root, variable=state, onvalue='on', offvalue='off', command=command),
          classic, 'check')
    check(module.Radiobutton(root, variable=state, value='this', command=command), classic, 'radio')
root.destroy()
