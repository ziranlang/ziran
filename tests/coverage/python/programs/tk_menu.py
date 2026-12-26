# Covers: stdlib.tkinter
# Observe: widget
"""Check menu types, commands, popup geometry and invalid layout requests."""
import tkinter as tk

root = tk.Tk()
widget = tk.Menu(root, tearoff=False)
child = tk.Menu(widget, tearoff=False)
actions = []
widget.add('command', label='Open')
widget.add_command(label='Save', command=lambda: actions.append('save'))
widget.invoke(1)
widget.add_cascade(label='Nested', menu=child)
widget.add_checkbutton(label='Auto')
widget.add_radiobutton(label='Next')
widget.add_separator()
print(actions, widget.entrycget(0, 'label'), [widget.type(i) for i in range(widget.index('end') + 1)])
widget.insert(0, 'command', label='Top')
widget.insert_command(1, label='Inspect')
widget.insert_separator(2)
widget.insert_checkbutton(3, label='Enabled')
widget.insert_radiobutton(4, label='Selected')
widget.insert_cascade(5, label='Items', menu=child)
widget.entryconfig(0, label='Start')
widget.entryconfigure(1, state='disabled')
print(widget.entrycget(0, 'label'), widget.entrycget(1, 'state'))
print([widget.type(i) for i in range(widget.index('end') + 1)])
widget.delete(1, 3)
widget.post(35, 35)
root.update()
widget.activate(0)
print(widget.index('active'), widget.location(1, 2), widget.xposition(0), widget.yposition(1))
widget.unpost()
widget.tk_popup(40, 40)
print(widget.winfo_ismapped())
widget.grab_release()
widget.unpost()
for apply in (lambda: widget.pack(), lambda: widget.pack_configure(), lambda: widget.pack_info(),
              lambda: widget.info(), lambda: widget.place(), lambda: widget.place_configure(),
              lambda: widget.grid(), lambda: widget.grid_configure()):
    try:
        print(apply())
    except tk.TclError as error:
        print(str(error))
print(widget.grid_info(), widget.place_info())
print(widget.pack_forget(), widget.forget(), widget.grid_remove(), widget.grid_forget(), widget.place_forget())
widget.destroy()
print(widget.winfo_exists())
widget = tk.BaseWidget(root, 'frame')
widget.destroy()
print(widget.winfo_exists())
root.destroy()
