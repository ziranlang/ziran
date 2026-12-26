# Covers: stdlib.tkinter.EventType.Activate stdlib.tkinter.EventType.ButtonPress stdlib.tkinter.EventType.ButtonRelease stdlib.tkinter.EventType.Circulate stdlib.tkinter.EventType.CirculateRequest stdlib.tkinter.EventType.ClientMessage stdlib.tkinter.EventType.Colormap stdlib.tkinter.EventType.Configure stdlib.tkinter.EventType.ConfigureRequest stdlib.tkinter.EventType.Create stdlib.tkinter.EventType.Deactivate stdlib.tkinter.EventType.Destroy stdlib.tkinter.EventType.Enter stdlib.tkinter.EventType.Expose stdlib.tkinter.EventType.FocusIn stdlib.tkinter.EventType.FocusOut stdlib.tkinter.EventType.GraphicsExpose stdlib.tkinter.EventType.Gravity stdlib.tkinter.EventType.KeyPress stdlib.tkinter.EventType.KeyRelease stdlib.tkinter.EventType.Keymap stdlib.tkinter.EventType.Leave stdlib.tkinter.EventType.Map stdlib.tkinter.EventType.MapRequest stdlib.tkinter.EventType.Mapping stdlib.tkinter.EventType.Motion stdlib.tkinter.EventType.MouseWheel stdlib.tkinter.EventType.NoExpose stdlib.tkinter.EventType.Property stdlib.tkinter.EventType.Reparent stdlib.tkinter.EventType.ResizeRequest stdlib.tkinter.EventType.Selection stdlib.tkinter.EventType.SelectionClear stdlib.tkinter.EventType.SelectionRequest stdlib.tkinter.EventType.Unmap stdlib.tkinter.EventType.VirtualEvent stdlib.tkinter.EventType.Visibility
"""Compare public Tk event codes and dispatch real window events by those codes."""
import tkinter as tk

codes = (
    tk.EventType.Activate, tk.EventType.ButtonPress, tk.EventType.ButtonRelease,
    tk.EventType.Circulate, tk.EventType.CirculateRequest, tk.EventType.ClientMessage,
    tk.EventType.Colormap, tk.EventType.Configure, tk.EventType.ConfigureRequest,
    tk.EventType.Create, tk.EventType.Deactivate, tk.EventType.Destroy, tk.EventType.Enter,
    tk.EventType.Expose, tk.EventType.FocusIn, tk.EventType.FocusOut,
    tk.EventType.GraphicsExpose, tk.EventType.Gravity, tk.EventType.KeyPress,
    tk.EventType.KeyRelease, tk.EventType.Keymap, tk.EventType.Leave, tk.EventType.Map,
    tk.EventType.MapRequest, tk.EventType.Mapping, tk.EventType.Motion,
    tk.EventType.MouseWheel, tk.EventType.NoExpose, tk.EventType.Property,
    tk.EventType.Reparent, tk.EventType.ResizeRequest, tk.EventType.Selection,
    tk.EventType.SelectionClear, tk.EventType.SelectionRequest, tk.EventType.Unmap,
    tk.EventType.VirtualEvent, tk.EventType.Visibility,
)
for code in codes:
    print(str(code), int(code), code == str(int(code)))
print(len(set(codes)))
root = tk.Tk()
root.geometry('160x80+0+0')
root.update()
expected = {tk.EventType.ButtonPress: 'press', tk.EventType.ButtonRelease: 'release',
            tk.EventType.Motion: 'motion', tk.EventType.VirtualEvent: 'virtual'}

def check(event):
    print(expected[event.type], event.x, event.y)

for sequence in ('<ButtonPress-1>', '<ButtonRelease-1>', '<Motion>', '<<Sample>>'):
    root.bind(sequence, check)
    root.event_generate(sequence, x=7, y=13)
root.destroy()
