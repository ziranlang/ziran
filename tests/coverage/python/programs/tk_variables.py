# Covers: tkinter.BooleanVar tkinter.DoubleVar tkinter.Variable tkinter.Radiobutton tkinter.Menu tkinter.Toplevel
import tkinter as tk
root = tk.Tk()
window = tk.Toplevel(root)
enabled = tk.BooleanVar(root, False)
number = tk.DoubleVar(root, 2.5)
choice = tk.Variable(root, 'first')
button = tk.Radiobutton(window, variable=choice, value='second')
button.invoke()
menu = tk.Menu(root, tearoff=False)
menu.add_command(label='Enable', command=lambda: enabled.set(True))
menu.invoke(0)
print(choice.get(), enabled.get(), number.get(), menu.entrycget(0, 'label'))
root.destroy()
