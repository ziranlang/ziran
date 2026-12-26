"""Exercise direct-call attribution without opening a display."""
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

    def test_no_credit_for_loaded_methods(self):
        with self.assertRaisesRegex(ValueError, 'No calls observed'):
            observe('import tkinter as tk\nwidget = tk.Tcl()\nmethod = widget.winfo_name',
                    'unused.py', 'widget')


if __name__ == '__main__':
    unittest.main()
