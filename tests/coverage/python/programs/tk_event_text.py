# Covers: stdlib.tkinter
# Calls: stdlib.tkinter.EventType.capitalize stdlib.tkinter.EventType.casefold stdlib.tkinter.EventType.center stdlib.tkinter.EventType.count stdlib.tkinter.EventType.encode stdlib.tkinter.EventType.endswith stdlib.tkinter.EventType.expandtabs stdlib.tkinter.EventType.find stdlib.tkinter.EventType.format stdlib.tkinter.EventType.format_map stdlib.tkinter.EventType.index stdlib.tkinter.EventType.isalnum stdlib.tkinter.EventType.isalpha stdlib.tkinter.EventType.isascii stdlib.tkinter.EventType.isdecimal stdlib.tkinter.EventType.isdigit stdlib.tkinter.EventType.isidentifier stdlib.tkinter.EventType.islower stdlib.tkinter.EventType.isnumeric stdlib.tkinter.EventType.isprintable stdlib.tkinter.EventType.isspace stdlib.tkinter.EventType.istitle stdlib.tkinter.EventType.isupper stdlib.tkinter.EventType.join stdlib.tkinter.EventType.ljust stdlib.tkinter.EventType.lower stdlib.tkinter.EventType.lstrip stdlib.tkinter.EventType.maketrans stdlib.tkinter.EventType.partition stdlib.tkinter.EventType.removeprefix stdlib.tkinter.EventType.removesuffix stdlib.tkinter.EventType.replace stdlib.tkinter.EventType.rfind stdlib.tkinter.EventType.rindex stdlib.tkinter.EventType.rjust stdlib.tkinter.EventType.rpartition stdlib.tkinter.EventType.rsplit stdlib.tkinter.EventType.rstrip stdlib.tkinter.EventType.split stdlib.tkinter.EventType.splitlines stdlib.tkinter.EventType.startswith stdlib.tkinter.EventType.strip stdlib.tkinter.EventType.swapcase stdlib.tkinter.EventType.title stdlib.tkinter.EventType.translate stdlib.tkinter.EventType.upper stdlib.tkinter.EventType.zfill
import tkinter as tk

code = tk.EventType.VirtualEvent
print(code.capitalize(), code.casefold(), code.lower(), code.upper(), code.swapcase(), code.title())
print(code.count('5'), code.find('5'), code.index('3'), code.rfind('3'), code.rindex('5'))
print(code.isalnum(), code.isalpha(), code.isascii(), code.isdecimal(), code.isdigit(), code.isidentifier())
print(code.islower(), code.isnumeric(), code.isprintable(), code.isspace(), code.istitle(), code.isupper())
print(code.center(8, '-'), code.ljust(5, '.'), code.rjust(5, '.'), code.zfill(7))
print(code.split('3'), code.rsplit('5'), code.splitlines(), code.partition('3'), code.rpartition('5'))
print(code.lstrip('3'), code.rstrip('5'), code.strip('35'), code.removeprefix('3'), code.removesuffix('5'))
print(code.startswith('3'), code.endswith('5'), code.replace('5', '6'), code.join(('event', 'code')))
print(code.format(1), code.format_map({'a': 1}), code.expandtabs(2), code.encode('ascii'))
table = code.maketrans('35', 'xy')
print(table[51], table[53], code.translate(table))
