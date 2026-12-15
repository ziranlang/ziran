"""Identical UI workload for CPython and Ziran. No timing until the window is mapped."""
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
root.geometry('480x320+50+50')
root.title('Tk counter')
frame = ttk.Frame(root, padding=12)
frame.pack(fill='both', expand=True)
status = tk.StringVar(master=root, value='Ready')
label = ttk.Label(frame, textvariable=status, font=('DejaVu Sans', 14))
label.pack(anchor='w')
canvas = tk.Canvas(frame, width=440, height=186, background='#18253a', highlightthickness=0)
canvas.pack(pady=8)
items = []
for i in range(20):
    x = 10 + i * 21
    items.append(canvas.create_rectangle(x, 156 - i * 6, x + 15, 176, fill='#51dec2', outline=''))
count = 0

def advance():
    global count
    count += 1
    status.set('Frame ' + str(count))
    for i in range(20):
        y = 18 + ((count * 7 + i * 13) % 132)
        x = 10 + i * 21
        canvas.coords(items[i], x, y, x + 15, 176)

button = ttk.Button(frame, text='Advance', command=advance)
button.pack(anchor='w')
root.update()
ready = int(root.tk.call('clock', 'microseconds'))
for step in range(120):
    button.invoke()
    root.update_idletasks()
finished = int(root.tk.call('clock', 'microseconds'))
print(ready, finished - ready)
print(status.get(), len(canvas.find_all()), int(canvas.coords(items[0])[1]), root.winfo_width(), root.winfo_height())
if int(root.tk.call('info', 'exists', 'env(ZIRAN_TK_SNAPSHOT)')):
    root.title('Tk validation ready')
    root.after(1500, root.destroy)
else:
    root.after(0, root.destroy)
root.mainloop()
