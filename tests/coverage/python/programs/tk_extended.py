# Covers: tkinter.getboolean tkinter.getint tkinter.getdouble tkinter.TkVersion tkinter.TclVersion tkinter.image_names tkinter.image_types tkinter.BitmapImage ttk.Labelframe ttk.Panedwindow ttk.tclobjs_to_py tkinter.Event tkinter.EventType tkinter.mainloop
import tkinter as tk
from tkinter import ttk
root = tk.Tk()
print(tk.getint('3'), tk.getdouble('1.5'), tk.getboolean('yes'))
print(tk.TkVersion, tk.TclVersion, 'photo' in tk.image_types())
image = tk.BitmapImage(data='#define im_width 1\n#define im_height 1\nstatic char im_bits[] = { 0x01 };')
print(image.width(), image.height(), str(image) in tk.image_names())
print(ttk.tclobjs_to_py({'values': ('1', 'hello', '42')}))
print(ttk.Labelframe(root).winfo_class(), ttk.Panedwindow(root).winfo_class())
root.update()
root.bind('<<Wake>>', lambda e: print(isinstance(e, tk.Event), e.type == tk.EventType.VirtualEvent))
root.event_generate('<<Wake>>')
root.after_idle(root.destroy)
tk.mainloop()
