# Covers: stdlib.tkinter
# Observe: widget
"""Exercise the same operations on each classic and themed widget instance."""
import tkinter as tk
from tkinter import ttk


def events(widget):
    received = []
    widget.event_add('<<Example>>', '<Control-Key-F5>')
    print(widget.event_info('<<Example>>'))
    widget.event_delete('<<Example>>', '<Control-Key-F5>')
    print(widget.event_info('<<Example>>'))
    original = widget.bindtags()
    widget.bindtags((str(widget), 'ExampleClass', 'all'))
    print(widget.bindtags()[1:])
    token = widget.bind('<<Example>>', lambda e: received.append((e.x, e.y, e.widget == widget)))
    widget.bind_class('ExampleClass', '<<Example>>', lambda e: received.append('class'))
    widget.bind_all('<<Example>>', lambda e: received.append('all'))
    widget.event_generate('<<Example>>', x=13, y=17)
    print(received)
    widget.unbind('<<Example>>', token)
    widget.unbind_class('ExampleClass', '<<Example>>')
    widget.unbind_all('<<Example>>')
    widget.event_generate('<<Example>>')
    print(received)
    widget.bindtags(original)
    command = widget.register(lambda arg: arg + '!!')
    print(widget.tk.call(command, 'check'))
    widget.deletecommand(command)
    print(bool(widget.tk.call('info', 'commands', command)))
    timer = widget.after(30000, lambda: received.append('late'))
    print(timer in widget.after_info(), widget.after_info(timer)[1])
    widget.after_cancel(timer)
    print(timer in widget.after_info())
    widget.after_idle(lambda: received.append('idle'))
    widget.update()
    print(received)
    ready = tk.StringVar(root, 'waiting')
    widget.after(1, lambda: ready.set('first'))
    widget.wait_variable(ready)
    print(ready.get())
    widget.after(1, lambda: ready.set('second'))
    widget.waitvar(ready)
    print(ready.get())
    dialog = tk.Toplevel(root)
    widget.wait_visibility(dialog)
    print(dialog.winfo_viewable())
    widget.after(1, dialog.destroy)
    widget.wait_window(dialog)
    print(dialog.winfo_exists())
    widget.after_idle(lambda: (received.append('end'), widget.quit()))
    widget.mainloop()
    print(received)


def focus_and_input(widget):
    widget.focus_force()
    print(widget.focus_get() == widget)
    root.focus_set()
    widget.focus_set()
    print(widget.focus_displayof() == widget)
    root.focus_set()
    widget.focus()
    print(widget.focus_lastfor() == widget, widget.tk_focusNext() == widget,
          widget.tk_focusPrev() == widget)
    widget.grab_set()
    print(widget.grab_current() == widget, widget.grab_status())
    widget.grab_release()
    print(widget.grab_current() is None)
    widget.grab_set_global()
    print(widget.grab_status())
    widget.grab_release()
    widget.selection_handle(lambda offset, size: 'sample text')
    widget.selection_own()
    print(widget.selection_get(), widget.selection_own_get() == widget)
    if widget.winfo_class() in ('Listbox', 'Entry', 'TEntry', 'Spinbox', 'TSpinbox', 'TCombobox'):
        root.selection_clear()
    else:
        widget.selection_clear()
        print(widget.selection_own_get() is None)
    widget.tk_busy(cursor='watch')
    print(widget in widget.tk_busy_current(), widget.tk_busy_cget('cursor'))
    widget.tk_busy_config(cursor='cross')
    print(widget.tk_busy_cget('cursor'))
    widget.tk_busy_configure(cursor='arrow')
    print(widget.tk_busy_cget('cursor'))
    widget.tk_busy_forget()
    print(widget.tk_busy_status())
    widget.tk_busy_hold()
    print(widget.tk_busy_status())
    widget.tk_busy_forget()
    widget.busy(cursor='arrow')
    print(widget in widget.busy_current(), widget.busy_cget('cursor'))
    widget.busy_config(cursor='watch')
    print(widget.busy_cget('cursor'))
    widget.busy_configure(cursor='cross')
    print(widget.busy_cget('cursor'))
    widget.busy_forget()
    print(widget.busy_status())
    widget.busy_hold()
    print(widget.busy_status())
    widget.busy_forget()


def layout(widget):
    widget.grid_anchor('sw')
    print(widget.tk.call('grid', 'anchor', widget))
    widget.anchor('ne')
    print(widget.tk.call('grid', 'anchor', widget))
    widget.grid_columnconfigure(1, weight=3)
    widget.grid_rowconfigure(2, weight=1)
    print(widget.grid_columnconfigure(1, 'weight'), widget.grid_rowconfigure(2, 'weight'))
    widget.columnconfigure(1, weight=4)
    widget.rowconfigure(2, weight=3)
    print(widget.columnconfigure(1, 'weight'), widget.rowconfigure(2, 'weight'))
    print(widget.grid_propagate(), widget.pack_propagate(), widget.propagate())
    # Keep the widget's requested size independent of its test child.
    widget.grid_propagate(False)
    widget.pack_propagate(False)
    child = tk.Frame(widget, width=10, height=12)
    child.grid(row=1, column=1)
    widget.update_idletasks()
    print(widget.grid_size(), widget.grid_bbox(), widget.grid_location(1, 2),
          widget.grid_slaves() == [child], widget.grid_propagate())
    if widget.winfo_class() != 'Listbox':
        print(widget.size())
    if widget.winfo_class() not in ('Text', 'Listbox', 'Canvas', 'Treeview', 'Spinbox',
                                   'TSpinbox', 'TCombobox', 'TEntry', 'Entry'):
        print(widget.bbox())
    child.pack()
    print(widget.pack_slaves() == [child], widget.slaves() == [child],
          widget.pack_propagate(), widget.propagate())
    child.place(x=3, y=2)
    print(widget.place_slaves() == [child])
    child.destroy()


def resources(widget):
    widget.option_readfile('widget.options', priority=60)
    print(widget.option_get('probeColor', 'ProbeColor'))
    widget.tk_bisque()
    print(widget.option_get('background', 'Background'))
    widget.tk_setPalette(background='#cafe89', foreground='#123456')
    print(widget.option_get('background', 'Background'), widget.option_get('foreground', 'Foreground'))
    widget.tk_focusFollowsMouse()
    print('focus' in widget.tk.call('bind', 'all', '<Enter>'))
    widget.option_clear()


def themed_state(widget):
    print(widget.state(['disabled']), widget.instate(['disabled']), widget.state())
    print(widget.state(['!disabled']), widget.instate(['!disabled']), widget.state())
    if widget.winfo_class() == 'Treeview':
        print(widget.identify('region', 3, 3))
    else:
        print(widget.identify(3, 3))


def common(widget):
    widget.update_idletasks()
    print(widget.winfo_class(), widget.winfo_exists(), widget.winfo_ismapped(),
          widget.winfo_viewable(), widget.winfo_geometry(), widget.winfo_manager())
    print(widget.winfo_parent(), widget.winfo_toplevel() == root,
          widget.nametowidget(str(widget)) == widget,
          widget.winfo_name() == str(widget).split('.')[-1], len(widget.winfo_children()))
    print(widget.winfo_x(), widget.winfo_y(), widget.winfo_width(), widget.winfo_height(),
          widget.winfo_rootx(), widget.winfo_rooty(), widget.winfo_reqwidth(),
          widget.winfo_reqheight(), widget.winfo_containing(20, 27) == widget)
    print(widget.winfo_rgb('#abcd12'), widget.winfo_pixels('3p'),
          round(widget.winfo_fpixels('2m') * 100), widget.winfo_depth(),
          widget.winfo_cells(), widget.winfo_colormapfull(), widget.winfo_visual(),
          widget.winfo_visualid(), len(widget.winfo_visualsavailable()))
    print(widget.winfo_screen().startswith(':'), widget.winfo_screenwidth(),
          widget.winfo_screenheight(), widget.winfo_screenmmwidth(), widget.winfo_screenmmheight(),
          widget.winfo_screencells(), widget.winfo_screendepth(), widget.winfo_screenvisual(),
          widget.winfo_vrootx(), widget.winfo_vrooty(), widget.winfo_vrootwidth(),
          widget.winfo_vrootheight(), 'X11' in widget.winfo_server())
    print(widget.winfo_pointerx(), widget.winfo_pointery(), widget.winfo_pointerxy(),
          widget.winfo_pathname(widget.winfo_id()) == str(widget),
          widget.winfo_atomname(widget.winfo_atom('ZIRAN_PROBE')), len(widget.winfo_interps()))
    widget.configure(cursor='cross')
    print('cursor' in widget.keys(), widget.cget('cursor'))
    widget.config(cursor='watch')
    print(widget.cget('cursor'), widget.getint('42'), widget.getdouble('2.75'),
          widget.getboolean('off'), str(widget.info_patchlevel()), 'bitmap' in widget.image_types(),
          '::tk::icons::error' in widget.image_names())
    widget.setvar('probe', 'Ω test')
    print(widget.getvar('probe'))
    widget.option_add('*probeColor', 'gold')
    print(widget.option_get('probeColor', 'ProbeColor'))
    widget.option_clear()
    print(widget.option_get('probeColor', 'ProbeColor') == '')
    widget.clipboard_clear()
    widget.clipboard_append('First')
    widget.clipboard_append(' Ω')
    print(widget.clipboard_get())
    events(widget)
    focus_and_input(widget)
    print(widget.tk_strictMotif(), widget.bell())
    print(widget.send(root.tk.call('tk', 'appname'), 'expr', '11*13'))
    if widget.winfo_class() == 'Canvas':
        a = widget.create_rectangle(2, 3, 10, 11)
        b = widget.create_oval(3, 4, 6, 7)
        widget.lower(b)
        print(widget.find_all())
        widget.lift(b)
        print(widget.find_all())
        widget.tkraise(a)
        print(widget.find_all(), widget.bbox('all'))
    else:
        print(widget.lower(), widget.lift(), widget.tkraise())
    layout(widget)
    resources(widget)


def exercise(widget, themed=False):
    widget.place(x=12, y=17, width=137, height=66)
    common(widget)
    if themed:
        themed_state(widget)
    print(widget.location(1, 2))
    widget.place_configure(x=23)
    print(widget.place_info()['x'], widget.place_info()['y'])
    widget.place_forget()
    print(widget.winfo_manager())
    widget.pack(side='bottom')
    print(widget.pack_info()['side'])
    widget.pack_configure(side='left')
    print(widget.info()['side'])
    widget.pack_forget()
    print(widget.winfo_manager())
    if widget.winfo_class() not in ('Panedwindow', 'TPanedwindow', 'TNotebook'):
        widget.pack()
        widget.forget()
        print(widget.winfo_manager())
    widget.grid(row=1, column=2)
    print(widget.grid_info()['row'], widget.grid_info()['column'])
    widget.grid_configure(row=4, sticky='we')
    print(widget.grid_info()['row'], widget.grid_info()['sticky'])
    widget.grid_remove()
    print(widget.winfo_manager())
    widget.grid()
    print(widget.grid_info()['row'])
    widget.grid_forget()
    print(widget.winfo_manager())
    widget.destroy()
    print(widget.winfo_exists())


root = tk.Tk()
# Tk reads its option database from Tcl's filesystem. Use the same interpreter
# to create the resource in each backend's isolated working directory.
options = root.tk.call('open', 'widget.options', 'w')
root.tk.call('puts', options, '*probeColor: dark blue')
root.tk.call('close', options)
root.geometry('360x220+0+0')
root.update()
for factory in (tk.Button, tk.Canvas, tk.Checkbutton, tk.Entry, tk.Frame, tk.Label,
                tk.LabelFrame, tk.Listbox, tk.Menubutton, tk.Message, tk.PanedWindow,
                tk.Radiobutton, tk.Scale, tk.Scrollbar, tk.Spinbox, tk.Text):
    exercise(factory(root))
for factory in (ttk.Button, ttk.Checkbutton, ttk.Combobox, ttk.Entry, ttk.Frame,
                ttk.Label, ttk.Labelframe, ttk.Menubutton, ttk.Notebook, ttk.Panedwindow,
                ttk.Progressbar, ttk.Radiobutton, ttk.Scale, ttk.Scrollbar, ttk.Separator,
                ttk.Sizegrip, ttk.Spinbox, ttk.Treeview):
    exercise(factory(root), True)
# The capital-W and capital-F constructors are separate public exports.
exercise(ttk.LabelFrame(root), True)
exercise(ttk.PanedWindow(root), True)
exercise(tk.Widget(root, 'frame'))
choice = tk.StringVar(root, 'a')
exercise(tk.OptionMenu(root, choice, 'a', 'b'))
exercise(ttk.OptionMenu(root, choice, 'a', 'a', 'b'), True)
exercise(ttk.LabeledScale(root, from_=1, to=12), True)
base = tk.BaseWidget(root, 'frame')
tk.Place.place(base, x=12, y=17, width=137, height=66)
common(base)
base.destroy()
menu = tk.Menu(root, tearoff=False)
menu.add_command(label='Sample')
menu.post(12, 17)
common(menu)
menu.unpost()
menu.destroy()
window = tk.Toplevel(root)
window.geometry('180x120+0+0')
common(window)
window.destroy()
common(root)
root.destroy()
