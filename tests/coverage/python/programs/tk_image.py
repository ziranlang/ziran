# Covers: tkinter.Tk tkinter.PhotoImage tkinter.BOTH ttk.Style ttk.Label
from tkinter import Tk, PhotoImage, BOTH
from tkinter import ttk


class App(Tk):
    def __init__(self):
        super().__init__()
        self.title('App')


app = App()
style = ttk.Style(app)
style.configure('My.TLabel', foreground='green')
print(app.title(), style.lookup('My.TLabel', 'foreground'), style.theme_use() in style.theme_names())
im = PhotoImage(master=app, width=2, height=3)
im.put('#123456', to=(1, 1))
print(im.width(), im.height(), im.get(1, 1), im.transparency_get(0, 0))
label = ttk.Label(app, image=im)
label.pack(fill=BOTH)
app.update()
print(label.winfo_exists(), len(app.winfo_children()))
app.destroy()
