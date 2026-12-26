# Covers: stdlib.tkinter
# Calls: stdlib.tkinter.messagebox.askokcancel stdlib.tkinter.messagebox.askquestion stdlib.tkinter.messagebox.askretrycancel stdlib.tkinter.messagebox.askyesno stdlib.tkinter.messagebox.askyesnocancel stdlib.tkinter.messagebox.showerror stdlib.tkinter.messagebox.showinfo stdlib.tkinter.messagebox.showwarning
import tkinter as tk
from tkinter import messagebox

root = tk.Tk()
root.tk.eval('''
proc pressWhenReady {button} {
    if {[winfo exists $button] && [winfo ismapped $button]} {
        $button invoke
    } else {
        after 10 [list pressWhenReady $button]
    }
}
''')


def press(button):
    root.tk.eval('after idle {pressWhenReady .__tk__messagebox.' + button + '}')


press('ok')
print(messagebox.showinfo('Saved', 'Saved file', parent=root))
press('ok')
print(messagebox.showwarning('Storage', 'Low capacity', parent=root))
press('ok')
print(messagebox.showerror('Read failed', 'Bad input', parent=root))
press('yes')
print(messagebox.askquestion('Read', 'Try again?', parent=root))
press('ok')
print(messagebox.askokcancel('Write', 'Save file?', parent=root))
press('cancel')
print(messagebox.askretrycancel('Read', 'Retry read?', parent=root))
press('no')
print(messagebox.askyesno('Read', 'Keep trying?', parent=root))
press('cancel')
print(messagebox.askyesnocancel('Quit', 'Save edits?', parent=root))
root.destroy()
