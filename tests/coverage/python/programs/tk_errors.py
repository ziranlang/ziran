# Covers: stdlib.tkinter.TclError.args stdlib.tkinter.TclError.add_note stdlib.tkinter.TclError.with_traceback
import tkinter as tk

root = tk.Tcl()
try:
    root.tk.call('error', 'missing data')
except tk.TclError as error:
    print(tk.TclError.args.__get__(error))
    tk.TclError.add_note(error, 'context')
    print(error.__notes__, tk.TclError.with_traceback(error, None) is error)
