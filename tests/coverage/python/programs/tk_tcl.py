# Covers: tkinter.Tcl tkinter.TclError
import tkinter as tk
interp = tk.Tcl()
print(interp.eval('expr {6 * 7}'))
try:
    interp.tk.call('no_such_command')
except tk.TclError:
    print('invalid command')
