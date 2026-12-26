"""Exercise direct-call attribution using Tcl and a private Tk display."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from observe import observe


class ObservationTests(unittest.TestCase):
    def test_only_called_names_on_the_selected_receiver(self):
        source = '''
import tkinter as tk

def check(widget, other):
    widget.winfo_name
    if False:
        widget.pack()
    other.getint('3')
    widget.getboolean('0')
    widget.getboolean('1')
    widget.getdouble('1.25')

# Use an actual Tcl interpreter without a Tk display.
interp = tk.Tcl()
check(interp, interp)
'''
        self.assertEqual(observe(source, 'calls.py', 'widget'), [
            'stdlib.tkinter.Tk.getboolean', 'stdlib.tkinter.Tk.getdouble'])

    def test_public_constructor_aliases(self):
        source = '''
import tkinter as tk
from tkinter import ttk
from types import SimpleNamespace

root = tk.Tk()
def check(widget):
    widget.winfo_name()
    if False:
        widget.pack()

if False:
    check(ttk.PanedWindow(root))
check(ttk.LabelFrame(root))
check(ttk.Labelframe(root))
check(ttk.Panedwindow(root))

def shadowed(ttk):
    check(ttk.PanedWindow(root))

shadowed(SimpleNamespace(PanedWindow=ttk.Panedwindow))
# A different namespace cannot establish use of the public alias.
ttk = SimpleNamespace(PanedWindow=ttk.Panedwindow)
check(ttk.PanedWindow(root))
root.destroy()
'''
        here = Path(__file__).resolve().parent
        environment = {**os.environ, 'HARMONY_DESKTOP_RECOVERY': '0'}
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
            environment.pop(key, None)
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / 'aliases.py'
            output = Path(directory) / 'calls.json'
            script.write_text(source)
            subprocess.run([here.parents[2] / 'tools/private-display', sys.executable, '-I',
                            here / 'observe.py', script, 'widget', output], check=True,
                           env=environment, timeout=30)
            self.assertEqual(json.loads(output.read_text()), [
                'stdlib.tkinter.ttk.LabelFrame.winfo_name',
                'stdlib.tkinter.ttk.Labelframe.winfo_name',
                'stdlib.tkinter.ttk.Panedwindow.winfo_name'])

    def test_no_credit_for_loaded_methods(self):
        with self.assertRaisesRegex(ValueError, 'No calls observed'):
            observe('import tkinter as tk\nwidget = tk.Tcl()\nmethod = widget.winfo_name',
                    'unused.py', 'widget')


if __name__ == '__main__':
    unittest.main()
