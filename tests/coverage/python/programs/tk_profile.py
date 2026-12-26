# Covers: stdlib.tkinter
# Observe: widget
"""The suite gives each GUI program a fresh working directory as its home."""
import tkinter as tk

widget = tk.Tcl()
widget.loadtk()
print(widget.winfo_exists())
widget.tk.eval('set f [open .ziran_class.tcl w]; puts $f {set loaded class}; close $f')
widget.tk.eval('set f [open .ziran_base.tcl w]; puts $f {lappend loaded base}; close $f')
widget.readprofile('ziran_base', 'ziran_class')
print(widget.tk.eval('set loaded'))
print(widget.report_callback_exception(ValueError, ValueError('callback failure'), None))
widget.destroy()
