# Covers: stdlib.tkinter stdlib.tkinter.getdouble.as_integer_ratio stdlib.tkinter.getdouble.conjugate stdlib.tkinter.getdouble.fromhex stdlib.tkinter.getdouble.hex stdlib.tkinter.getdouble.imag stdlib.tkinter.getdouble.is_integer stdlib.tkinter.getdouble.real stdlib.tkinter.getint.as_integer_ratio stdlib.tkinter.getint.bit_count stdlib.tkinter.getint.bit_length stdlib.tkinter.getint.conjugate stdlib.tkinter.getint.denominator stdlib.tkinter.getint.from_bytes stdlib.tkinter.getint.imag stdlib.tkinter.getint.is_integer stdlib.tkinter.getint.numerator stdlib.tkinter.getint.real stdlib.tkinter.getint.to_bytes
import tkinter as tk

amount = tk.getint('258')
print(tk.getint.bit_length(amount), tk.getint.bit_count(amount))
print(tk.getint.as_integer_ratio(amount), tk.getint.conjugate(amount), tk.getint.is_integer(amount))
print(tk.getint.to_bytes(amount, 2, 'big'), tk.getint.from_bytes(b'\x02\x01', 'little'))
print(tk.getint.real.__get__(amount), tk.getint.imag.__get__(amount))
print(tk.getint.numerator.__get__(amount), tk.getint.denominator.__get__(amount))
number = tk.getdouble('-2.75')
print(tk.getdouble.hex(number), tk.getdouble.fromhex('-0x1.6p+1'))
print(tk.getdouble.as_integer_ratio(number), tk.getdouble.conjugate(number), tk.getdouble.is_integer(number))
print(tk.getdouble.real.__get__(number), tk.getdouble.imag.__get__(number))
count = tk.getint.bit_count
decode = tk.getint.from_bytes
parse = tk.getdouble.fromhex
format_hex = tk.getdouble.hex
print(count(15), decode(b'\x02'), format_hex(parse('1.2')))
try:
    count(number)
except TypeError as error:
    print(str(error))
