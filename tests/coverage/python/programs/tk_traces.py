# Covers: stdlib.tkinter
# Observe: variable
import tkinter as tk


def exercise(variable, first, second):
    changes = []

    def record(name, index, mode):
        changes.append((name == str(variable), index, mode, variable.get()))

    variable.initialize(first)
    print(variable.get())
    token = variable.trace_add('write', record)
    modes, command = variable.trace_info()[0]
    print(modes, command == token)
    variable.set(second)
    variable.trace_remove('write', token)
    variable.set(first)
    print(changes, variable.trace_info())
    token = variable.trace('w', record)
    mode, command = variable.trace_vinfo()[0]
    print(mode, command == token)
    variable.set(second)
    variable.trace_vdelete('w', token)
    token = variable.trace_variable('w', record)
    variable.initialize(first)
    variable.trace_vdelete('w', token)
    print(changes, variable.trace_vinfo())


root = tk.Tk()
exercise(tk.Variable(root), 'abc', 'd e')
exercise(tk.StringVar(root), '', 'Ω')
exercise(tk.BooleanVar(root), False, True)
exercise(tk.IntVar(root), 12, -45)
exercise(tk.DoubleVar(root), 1.5, -2.25)
root.destroy()
